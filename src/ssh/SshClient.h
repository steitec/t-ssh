#pragma once
// SSH session in its own FreeRTOS task (libssh needs a big stack and blocks while connecting).
// The UI polls state(); questions (host key, password) are answered with answer*().
// Terminal data flows through two stream buffers: read() / write().
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/stream_buffer.h>
#include <string>

class SshClient {
public:
    enum class State : uint8_t {
        Idle,
        Connecting,     // TCP + key exchange
        AskHostKey,     // hostKeyFingerprint() is set, waiting for answerHostKey()
        Authenticating,
        AskPassword,    // passwordPrompt() is set, waiting for answerPassword()
        Open,           // shell running: read()/write()
        Closed,         // ended normally (remote exit / disconnect()); message() says why
        Failed,         // could not connect / authenticate; message() says why
    };

    struct Params {
        std::string host;
        uint16_t port = 22;
        std::string user;
        std::string password;  // may be empty -> asked
        std::string keyData;   // private key (PEM / OpenSSH format), empty -> none
        int cols = 80, rows = 24;
    };

    bool start(const Params& p);
    State state() const { return state_.load(); }
    bool busy() const;                       // task still running
    std::string message() const;             // status / error text
    std::string hostKeyFingerprint() const;  // "SHA256:..."
    std::string hostKeyType() const;         // "ssh-ed25519", ...
    std::string passwordPrompt() const;

    void answerHostKey(bool accept);
    void answerPassword(const std::string& pw, bool cancel);

    size_t read(uint8_t* buf, size_t max);   // non-blocking
    void write(const char* data, size_t len);
    void write(const std::string& s) { write(s.data(), s.size()); }
    void resize(int cols, int rows);
    void disconnect();                       // ends the session (async)

private:
    static void taskEntry(void* arg);
    void run();
    bool authenticate(void* session);
    void setMessage(const std::string& m);
    void finish(State s, const std::string& msg);
    bool waitAnswer();  // false when cancelled / disconnect requested

    Params params_;
    std::atomic<State> state_{State::Idle};
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_{false};
    std::atomic<int> newCols_{0}, newRows_{0};
    std::atomic<bool> resizePending_{false};
    mutable SemaphoreHandle_t lock_ = nullptr;
    SemaphoreHandle_t answer_ = nullptr;
    StreamBufferHandle_t rx_ = nullptr;
    StreamBufferHandle_t tx_ = nullptr;
    std::string message_, fingerprint_, keyType_, prompt_;
    bool accepted_ = false;
    std::string answerText_;
};
