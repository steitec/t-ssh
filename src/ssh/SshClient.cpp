#include "SshClient.h"

#include <Arduino.h>
#include <libssh/libssh.h>

#include "libssh_esp32.h"

namespace {
constexpr size_t kRxSize = 16384;
constexpr size_t kTxSize = 2048;
constexpr uint32_t kStack = 40960;

struct Lock {
    explicit Lock(SemaphoreHandle_t m) : m_(m) { xSemaphoreTake(m_, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(m_); }
    SemaphoreHandle_t m_;
};
}  // namespace

bool SshClient::busy() const { return running_.load(); }

bool SshClient::start(const Params& p) {
    if (running_.load()) return false;
    static bool libInit = false;
    if (!libInit) {
        libssh_begin();
        libInit = true;
    }
    if (!lock_) lock_ = xSemaphoreCreateMutex();
    if (!answer_) answer_ = xSemaphoreCreateBinary();
    if (!rx_) rx_ = xStreamBufferCreate(kRxSize, 1);
    if (!tx_) tx_ = xStreamBufferCreate(kTxSize, 1);
    xStreamBufferReset(rx_);
    xStreamBufferReset(tx_);
    xSemaphoreTake(answer_, 0);
    params_ = p;
    stop_ = false;
    resizePending_ = false;
    {
        Lock l(lock_);
        message_ = "Connecting to " + p.host + "...";
        fingerprint_.clear();
        keyType_.clear();
        prompt_.clear();
    }
    state_ = State::Connecting;
    running_ = true;
    if (xTaskCreatePinnedToCore(taskEntry, "ssh", kStack, this, 2, nullptr, 0) != pdPASS) {
        running_ = false;
        finish(State::Failed, "Not enough memory for the SSH task");
        return false;
    }
    return true;
}

std::string SshClient::message() const {
    if (!lock_) return "";
    Lock l(lock_);
    return message_;
}

std::string SshClient::hostKeyFingerprint() const {
    Lock l(lock_);
    return fingerprint_;
}

std::string SshClient::hostKeyType() const {
    Lock l(lock_);
    return keyType_;
}

std::string SshClient::passwordPrompt() const {
    Lock l(lock_);
    return prompt_;
}

void SshClient::setMessage(const std::string& m) {
    Lock l(lock_);
    message_ = m;
}

void SshClient::finish(State s, const std::string& msg) {
    setMessage(msg);
    state_ = s;
}

// Answers change the state right away, so the UI does not ask the same question twice.
void SshClient::answerHostKey(bool accept) {
    State expected = State::AskHostKey;
    if (!state_.compare_exchange_strong(expected, State::Authenticating)) return;
    setMessage(accept ? "Authenticating..." : "Cancelled");
    accepted_ = accept;
    xSemaphoreGive(answer_);
}

void SshClient::answerPassword(const std::string& pw, bool cancel) {
    State expected = State::AskPassword;
    if (!state_.compare_exchange_strong(expected, State::Authenticating)) return;
    setMessage("Authenticating...");
    answerText_ = pw;
    accepted_ = !cancel;
    xSemaphoreGive(answer_);
}

bool SshClient::waitAnswer() {
    while (!stop_.load()) {
        if (xSemaphoreTake(answer_, pdMS_TO_TICKS(100)) == pdTRUE) return accepted_;
    }
    return false;
}

size_t SshClient::read(uint8_t* buf, size_t max) {
    if (!rx_) return 0;
    return xStreamBufferReceive(rx_, buf, max, 0);
}

void SshClient::write(const char* data, size_t len) {
    if (!tx_ || state_.load() != State::Open) return;
    xStreamBufferSend(tx_, data, len, pdMS_TO_TICKS(50));
}

void SshClient::resize(int cols, int rows) {
    newCols_ = cols;
    newRows_ = rows;
    resizePending_ = true;
}

void SshClient::disconnect() {
    stop_ = true;
    if (answer_) xSemaphoreGive(answer_);
}

void SshClient::taskEntry(void* arg) {
    auto* self = static_cast<SshClient*>(arg);
    self->run();
    self->running_ = false;
    vTaskDelete(nullptr);
}

bool SshClient::authenticate(void* sessionPtr) {
    ssh_session session = static_cast<ssh_session>(sessionPtr);
    const char* user = params_.user.empty() ? nullptr : params_.user.c_str();
    state_ = State::Authenticating;
    setMessage("Authenticating...");

    int rc = ssh_userauth_none(session, user);
    if (rc == SSH_AUTH_SUCCESS) return true;
    const int methods = ssh_userauth_list(session, user);

    if (!params_.keyData.empty() && (methods & SSH_AUTH_METHOD_PUBLICKEY)) {
        ssh_key key = nullptr;
        // the password field doubles as the key's passphrase
        const char* pass = params_.password.empty() ? nullptr : params_.password.c_str();
        if (ssh_pki_import_privkey_base64(params_.keyData.c_str(), pass, nullptr, nullptr, &key) == SSH_OK) {
            setMessage("Authenticating with key...");
            rc = ssh_userauth_publickey(session, user, key);
            ssh_key_free(key);
            if (rc == SSH_AUTH_SUCCESS) return true;
            setMessage("Key was not accepted");
        } else {
            setMessage("Cannot read the private key (format or passphrase)");
        }
    }

    if (!(methods & (SSH_AUTH_METHOD_PASSWORD | SSH_AUTH_METHOD_INTERACTIVE))) {
        finish(State::Failed, "Server accepts no password login (key needed)");
        return false;
    }

    std::string password = params_.keyData.empty() ? params_.password : "";
    for (int attempt = 0; attempt < 3 && !stop_.load(); ++attempt) {
        if (password.empty() || attempt > 0) {
            {
                Lock l(lock_);
                prompt_ = (attempt > 0 ? "Wrong password. " : "") + std::string("Password for ") +
                          (params_.user.empty() ? "" : params_.user + "@") + params_.host;
            }
            state_ = State::AskPassword;
            if (!waitAnswer()) {
                finish(State::Failed, "Cancelled");
                return false;
            }
            password = answerText_;
            state_ = State::Authenticating;
            setMessage("Authenticating...");
        }
        if (methods & SSH_AUTH_METHOD_PASSWORD) {
            rc = ssh_userauth_password(session, user, password.c_str());
            if (rc == SSH_AUTH_SUCCESS) return true;
        }
        if (methods & SSH_AUTH_METHOD_INTERACTIVE) {
            // keyboard-interactive: answer every hidden prompt with the password
            rc = ssh_userauth_kbdint(session, user, nullptr);
            for (int round = 0; rc == SSH_AUTH_INFO && round < 5; ++round) {
                const int n = ssh_userauth_kbdint_getnprompts(session);
                for (int i = 0; i < n; ++i) {
                    char echo = 0;
                    ssh_userauth_kbdint_getprompt(session, i, &echo);
                    ssh_userauth_kbdint_setanswer(session, i, echo ? params_.user.c_str() : password.c_str());
                }
                rc = ssh_userauth_kbdint(session, user, nullptr);
            }
            if (rc == SSH_AUTH_SUCCESS) return true;
        }
        if (rc == SSH_AUTH_ERROR) {
            finish(State::Failed, std::string("Authentication error: ") + ssh_get_error(session));
            return false;
        }
    }
    finish(State::Failed, "Authentication failed");
    return false;
}

void SshClient::run() {
    ssh_session session = ssh_new();
    if (!session) {
        finish(State::Failed, "Out of memory");
        return;
    }
    long timeout = 15;
    int port = params_.port;
    ssh_options_set(session, SSH_OPTIONS_HOST, params_.host.c_str());
    ssh_options_set(session, SSH_OPTIONS_PORT, &port);
    if (!params_.user.empty()) ssh_options_set(session, SSH_OPTIONS_USER, params_.user.c_str());
    ssh_options_set(session, SSH_OPTIONS_TIMEOUT, &timeout);

    ssh_channel channel = nullptr;
    std::string endMsg = "Connection closed";
    State endState = State::Closed;

    do {
        if (ssh_connect(session) != SSH_OK) {
            endState = State::Failed;
            endMsg = std::string("Connect failed: ") + ssh_get_error(session);
            break;
        }

        // host key: the UI checks it against known_hosts and may ask the user
        ssh_key srvKey = nullptr;
        if (ssh_get_server_publickey(session, &srvKey) != SSH_OK) {
            endState = State::Failed;
            endMsg = "No host key from the server";
            break;
        }
        unsigned char* hash = nullptr;
        size_t hlen = 0;
        ssh_get_publickey_hash(srvKey, SSH_PUBLICKEY_HASH_SHA256, &hash, &hlen);
        char* fp = hash ? ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256, hash, hlen) : nullptr;
        {
            Lock l(lock_);
            fingerprint_ = fp ? fp : "";
            keyType_ = ssh_key_type_to_char(ssh_key_type(srvKey)) ? ssh_key_type_to_char(ssh_key_type(srvKey)) : "";
        }
        if (fp) ssh_string_free_char(fp);
        if (hash) ssh_clean_pubkey_hash(&hash);
        ssh_key_free(srvKey);
        state_ = State::AskHostKey;
        if (!waitAnswer()) {
            endState = State::Failed;
            endMsg = "Host key not accepted";
            break;
        }
        state_ = State::Authenticating;

        if (!authenticate(session)) {
            endState = State::Failed;
            endMsg = message();
            break;
        }

        setMessage("Opening shell...");
        channel = ssh_channel_new(session);
        if (!channel || ssh_channel_open_session(channel) != SSH_OK ||
            ssh_channel_request_pty_size(channel, "xterm-256color", params_.cols, params_.rows) != SSH_OK ||
            ssh_channel_request_shell(channel) != SSH_OK) {
            endState = State::Failed;
            endMsg = std::string("Cannot open a shell: ") + ssh_get_error(session);
            break;
        }

        setMessage("Connected");
        state_ = State::Open;
        uint8_t buf[1024];
        uint32_t lastKeepalive = millis();
        while (!stop_.load()) {
            bool active = false;
            for (int is_stderr = 0; is_stderr < 2; ++is_stderr) {
                const int n = ssh_channel_read_nonblocking(channel, buf, sizeof(buf), is_stderr);
                if (n == SSH_ERROR) {
                    endMsg = std::string("Connection lost: ") + ssh_get_error(session);
                    stop_ = true;
                    break;
                }
                if (n > 0) {
                    active = true;
                    size_t off = 0;  // block while the terminal is behind: back pressure to the server
                    while (off < static_cast<size_t>(n) && !stop_.load())
                        off += xStreamBufferSend(rx_, buf + off, n - off, pdMS_TO_TICKS(100));
                }
            }
            if (stop_.load()) break;
            if (ssh_channel_is_eof(channel) || ssh_channel_is_closed(channel)) {
                uint32_t code = 0;
                char* sig = nullptr;
                int core = 0;
                if (ssh_channel_get_exit_state(channel, &code, &sig, &core) == SSH_OK)
                    endMsg = "Connection closed (exit " + std::to_string(code) + ")";
                if (sig) ssh_string_free_char(sig);
                break;
            }
            const size_t m = xStreamBufferReceive(tx_, buf, sizeof(buf), 0);
            if (m > 0) {
                active = true;
                if (ssh_channel_write(channel, buf, m) == SSH_ERROR) {
                    endMsg = std::string("Write failed: ") + ssh_get_error(session);
                    break;
                }
            }
            if (resizePending_.exchange(false)) ssh_channel_change_pty_size(channel, newCols_.load(), newRows_.load());
            if (millis() - lastKeepalive > 30000) {  // keeps NAT entries alive
                ssh_send_ignore(session, "");
                lastKeepalive = millis();
            }
            if (active) lastKeepalive = millis();
            else vTaskDelay(pdMS_TO_TICKS(5));
        }
        if (stop_.load() && endMsg == "Connection closed") endMsg = "Disconnected";
    } while (false);

    if (channel) {
        ssh_channel_send_eof(channel);
        ssh_channel_close(channel);
        ssh_channel_free(channel);
    }
    ssh_disconnect(session);
    ssh_free(session);
    finish(endState, endMsg);
}
