#include "Ui.h"

#include <Arduino.h>
#include <TBootApi.h>
#include <esp_heap_caps.h>
#include <lvgl.h>

#include <string>
#include <vector>

#include "App.h"
#include "TermFonts.h"
#include "config.h"
#include "hw/Input.h"
#include "net/Wifi.h"
#include "storage/Store.h"
#include "term/TermView.h"

namespace {
// --- look ------------------------------------------------------------------------------------
const lv_color_t kBg = lv_color_hex(0x121212);
const lv_color_t kPanel = lv_color_hex(0x1E1E1E);
const lv_color_t kHeader = lv_color_hex(0x00695C);  // teal header like JuiceSSH
const lv_color_t kTeal = lv_color_hex(0x26A69A);
const lv_color_t kAmber = lv_color_hex(0xFFB300);
const lv_color_t kGrey = lv_color_hex(0x9E9E9E);
const lv_color_t kRed = lv_color_hex(0xEF5350);

lv_obj_t* statusLabel = nullptr;  // WiFi + battery in the header of the current screen
lv_timer_t* pollTimer = nullptr;  // per-screen polling (connect, WiFi scan)


void* idPtr(uint32_t id) { return reinterpret_cast<void*>(static_cast<uintptr_t>(id)); }
uint32_t ptrId(lv_event_t* e) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))); }

int batteryPercent() {
    uint32_t sum = 0;
    for (int i = 0; i < 4; ++i) sum += analogReadMilliVolts(PIN_BAT_ADC);
    const int mv = static_cast<int>(sum / 4 * 2);
    return constrain((mv - BAT_MV_EMPTY) * 100 / (BAT_MV_FULL - BAT_MV_EMPTY), 0, 100);
}

void updateStatus() {
    if (!statusLabel) return;
    char buf[48];
    const int bat = batteryPercent();
    snprintf(buf, sizeof(buf), "%s  %d%%", Wifi::connected() ? LV_SYMBOL_WIFI : LV_SYMBOL_CLOSE, bat);
    lv_label_set_text(statusLabel, buf);
}

void stopPoll() {
    if (pollTimer) {
        lv_timer_delete(pollTimer);
        pollTimer = nullptr;
    }
}

// New screen with a header; returns the scrollable content area (flex column).
lv_obj_t* newScreen(const char* title, lv_event_cb_t backCb, lv_obj_t** footerOut = nullptr) {
    stopPoll();
    Input::resetGroup();
    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, kBg, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_pad_row(scr, 0, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* hdr = lv_obj_create(scr);
    lv_obj_set_size(hdr, lv_pct(100), 28);
    lv_obj_set_style_bg_color(hdr, kHeader, 0);
    lv_obj_set_style_radius(hdr, 0, 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_pad_hor(hdr, 4, 0);
    lv_obj_set_style_pad_ver(hdr, 0, 0);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);
    if (backCb) {
        lv_obj_t* back = lv_button_create(hdr);
        lv_obj_set_size(back, 32, 24);
        lv_obj_set_style_bg_opa(back, LV_OPA_TRANSP, 0);
        lv_obj_set_style_shadow_width(back, 0, 0);
        lv_obj_add_event_cb(back, backCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* l = lv_label_create(back);
        lv_label_set_text(l, LV_SYMBOL_LEFT);
        lv_obj_center(l);
    }
    lv_obj_t* t = lv_label_create(hdr);
    lv_label_set_text(t, title);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(t, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(t, lv_color_white(), 0);
    lv_obj_set_flex_grow(t, 1);
    lv_obj_set_style_pad_left(t, backCb ? 0 : 4, 0);
    statusLabel = lv_label_create(hdr);
    lv_obj_set_style_text_font(statusLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(statusLabel, lv_color_white(), 0);
    lv_obj_add_event_cb(statusLabel, [](lv_event_t* e) {
        if (statusLabel == lv_event_get_target(e)) statusLabel = nullptr;
    }, LV_EVENT_DELETE, nullptr);
    updateStatus();

    lv_obj_t* content = lv_obj_create(scr);
    lv_obj_set_width(content, lv_pct(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_radius(content, 0, 0);
    lv_obj_set_style_pad_all(content, 4, 0);
    lv_obj_set_style_pad_row(content, 4, 0);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);

    if (footerOut) {
        lv_obj_t* f = lv_obj_create(scr);
        lv_obj_set_size(f, lv_pct(100), 34);
        lv_obj_set_style_bg_color(f, kPanel, 0);
        lv_obj_set_style_radius(f, 0, 0);
        lv_obj_set_style_border_width(f, 0, 0);
        lv_obj_set_style_pad_all(f, 3, 0);
        lv_obj_set_style_pad_column(f, 3, 0);
        lv_obj_set_flex_flow(f, LV_FLEX_FLOW_ROW);
        lv_obj_remove_flag(f, LV_OBJ_FLAG_SCROLLABLE);
        *footerOut = f;
    }

    // The old screen may own the widget whose event we are in: delete it later, and make sure
    // the click / touch that triggered this does not reach the new screen.
    lv_obj_t* old = lv_screen_active();
    lv_screen_load(scr);
    if (old && old != scr) lv_obj_delete_async(old);
    lv_indev_reset(nullptr, nullptr);
    Input::blockUntilReleased();
    return content;
}

lv_obj_t* button(lv_obj_t* parent, const char* text, lv_event_cb_t cb, void* user = nullptr, bool grow = false) {
    lv_obj_t* b = lv_button_create(parent);
    if (grow) lv_obj_set_flex_grow(b, 1);
    else lv_obj_set_width(b, lv_pct(100));
    lv_obj_set_height(b, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(b, 6, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    lv_obj_t* l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_width(l, LV_SIZE_CONTENT);
    lv_obj_center(l);
    return b;
}

lv_obj_t* label(lv_obj_t* parent, const char* text, const lv_font_t* font = &lv_font_montserrat_14,
                lv_color_t color = lv_color_white()) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, lv_pct(100));
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    return l;
}

// "Label  [textarea]" row
lv_obj_t* field(lv_obj_t* parent, const char* name, const std::string& value, const char* placeholder,
                bool password = false) {
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* l = lv_label_create(row);
    lv_label_set_text(l, name);
    lv_obj_set_width(l, 84);
    lv_obj_set_style_text_color(l, kGrey, 0);
    lv_obj_t* ta = lv_textarea_create(row);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_password_mode(ta, password);
    lv_textarea_set_text(ta, value.c_str());
    if (placeholder) lv_textarea_set_placeholder_text(ta, placeholder);
    lv_obj_set_flex_grow(ta, 1);
    lv_obj_set_style_pad_all(ta, 5, 0);
    // Enter jumps to the next field
    lv_obj_add_event_cb(ta, [](lv_event_t* e) { lv_group_focus_next(Input::group()); }, LV_EVENT_READY, nullptr);
    return ta;
}

std::string text(lv_obj_t* ta) {
    std::string s = lv_textarea_get_text(ta);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(0, 1);
    return s;
}

void showMessage(const char* title, const std::string& msg, lv_event_cb_t okCb) {
    lv_obj_t* c = newScreen(title, okCb);
    label(c, msg.c_str());
    lv_group_focus_obj(button(c, "OK", okCb));
}

void backToList(lv_event_t*) { Ui::showHostList(); }

// --- connecting ---------------------------------------------------------------------------------

enum class Phase { Progress, HostKey, Password, Error };
Phase phase;
lv_obj_t* connBody = nullptr;
lv_obj_t* connMsg = nullptr;
lv_obj_t* pwField = nullptr;
Host connHost;

void cancelConnect(lv_event_t*) {
    App::ssh().disconnect();
    Ui::showHostList();
}

void connectTick(lv_timer_t*);
void setPhase(Phase p);

// Phase changes from a button of connBody must not delete that button inside its own event.
Phase deferredPhase;
void deferPhase(Phase p) {
    deferredPhase = p;
    lv_async_call([](void*) { setPhase(deferredPhase); }, nullptr);
}

void setPhase(Phase p) {
    phase = p;
    lv_obj_clean(connBody);
    connMsg = nullptr;
    pwField = nullptr;
    SshClient& ssh = App::ssh();
    if (p == Phase::Progress) {
        lv_obj_t* sp = lv_spinner_create(connBody);
        lv_obj_set_size(sp, 48, 48);
        lv_obj_set_style_align(sp, LV_ALIGN_CENTER, 0);
        connMsg = label(connBody, ssh.message().c_str());
        lv_obj_set_style_text_align(connMsg, LV_TEXT_ALIGN_CENTER, 0);
        lv_group_focus_obj(button(connBody, "Cancel", cancelConnect));
    } else if (p == Phase::HostKey) {
        const KnownHosts::Result r = Store::knownHosts().check(connHost.host, connHost.port, ssh.hostKeyFingerprint());
        if (r == KnownHosts::Result::Changed) {
            label(connBody, LV_SYMBOL_WARNING " HOST KEY HAS CHANGED!", &lv_font_montserrat_16, kRed);
            label(connBody, "Someone could be intercepting the connection, or the server was reinstalled.",
                  &lv_font_montserrat_12, kRed);
        } else {
            label(connBody, "New host. Trust this key?", &lv_font_montserrat_16, kAmber);
        }
        label(connBody, (connHost.host + ":" + std::to_string(connHost.port) + "  " + ssh.hostKeyType()).c_str(),
              &lv_font_montserrat_12, kGrey);
        label(connBody, ssh.hostKeyFingerprint().c_str(), &lv_font_montserrat_12);
        lv_obj_t* acc = button(connBody, LV_SYMBOL_OK " Accept and save", [](lv_event_t*) {
            Store::knownHosts().set(connHost.host, connHost.port, App::ssh().hostKeyFingerprint());
            Store::saveKnownHosts();
            App::ssh().answerHostKey(true);
            deferPhase(Phase::Progress);
        });
        button(connBody, "Accept once", [](lv_event_t*) {
            App::ssh().answerHostKey(true);
            deferPhase(Phase::Progress);
        });
        lv_obj_t* no = button(connBody, LV_SYMBOL_CLOSE " Cancel", cancelConnect);
        lv_group_focus_obj(r == KnownHosts::Result::Changed ? no : acc);
    } else if (p == Phase::Password) {
        label(connBody, ssh.passwordPrompt().c_str());
        pwField = lv_textarea_create(connBody);
        lv_textarea_set_one_line(pwField, true);
        lv_textarea_set_password_mode(pwField, true);
        lv_obj_set_width(pwField, lv_pct(100));
        auto ok = [](lv_event_t*) {
            if (!pwField) return;
            const std::string pw = lv_textarea_get_text(pwField);
            connHost.password = pw;  // offered later in the session menu ("Send password")
            App::ssh().answerPassword(pw, false);
            pwField = nullptr;
            deferPhase(Phase::Progress);
        };
        lv_obj_add_event_cb(pwField, ok, LV_EVENT_READY, nullptr);
        button(connBody, "Login", ok);
        button(connBody, "Cancel", cancelConnect);
        lv_group_focus_obj(pwField);
    } else {
        label(connBody, LV_SYMBOL_WARNING " Connection failed", &lv_font_montserrat_16, kRed);
        connMsg = label(connBody, ssh.message().c_str());
        lv_obj_t* retry = button(connBody, LV_SYMBOL_REFRESH " Retry", [](lv_event_t*) {
            std::string err;
            if (App::connect(connHost, err)) deferPhase(Phase::Progress);
            else if (connMsg) lv_label_set_text(connMsg, err.c_str());
        });
        if (connHost.id) button(connBody, LV_SYMBOL_EDIT " Edit connection", [](lv_event_t*) { Ui::showHostEdit(connHost.id); });
        button(connBody, "Back", backToList);
        lv_group_focus_obj(retry);
    }
}

void connectTick(lv_timer_t*) {
    SshClient& ssh = App::ssh();
    const SshClient::State s = ssh.state();
    switch (s) {
        case SshClient::State::Connecting:
        case SshClient::State::Authenticating:
            if (phase != Phase::Progress) setPhase(Phase::Progress);
            if (connMsg) {
                const std::string m = ssh.message();
                if (m != lv_label_get_text(connMsg)) lv_label_set_text(connMsg, m.c_str());
            }
            break;
        case SshClient::State::AskHostKey:
            if (phase == Phase::HostKey) break;
            if (Store::knownHosts().check(connHost.host, connHost.port, ssh.hostKeyFingerprint()) ==
                KnownHosts::Result::Match) {
                ssh.answerHostKey(true);  // known key: no question
            } else {
                setPhase(Phase::HostKey);
            }
            break;
        case SshClient::State::AskPassword:
            if (phase != Phase::Password) setPhase(Phase::Password);
            break;
        case SshClient::State::Open: {
            stopPoll();
            if (connHost.id) {
                Store::hosts().markUsed(connHost.id);
                Store::saveHosts();
            }
            App::enterTerminal();
            break;
        }
        case SshClient::State::Failed:
        case SshClient::State::Closed:
            if (phase != Phase::Error && !ssh.busy()) setPhase(Phase::Error);
            break;
        default: break;
    }
}

void startConnect(const Host& h) {
    if (!Wifi::connected()) {
        showMessage("No WiFi", "Not connected to a WiFi network. Set one up under WiFi.", [](lv_event_t*) { Ui::showWifi(); });
        return;
    }
    connHost = h;
    std::string err;
    if (!App::connect(h, err)) {
        showMessage("Cannot connect", err, backToList);
        return;
    }
    connBody = newScreen(h.label().c_str(), cancelConnect);
    lv_obj_set_flex_align(connBody, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    setPhase(Phase::Progress);
    pollTimer = lv_timer_create(connectTick, 100, nullptr);
}

// --- host list ----------------------------------------------------------------------------------

uint32_t focusHostId = 0;  // keeps the focus when coming back to the list

void showHostMenu(uint32_t id);

void hostClicked(lv_event_t* e) {
    const uint32_t id = ptrId(e);
    focusHostId = id;
    if (Host* h = Store::hosts().find(id)) startConnect(*h);
}

void hostLongPressed(lv_event_t* e) {
    const uint32_t id = ptrId(e);
    focusHostId = id;
    showHostMenu(id);
}

lv_obj_t* hostItem(lv_obj_t* parent, const Host& h) {
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_size(b, lv_pct(100), 40);
    lv_obj_set_style_bg_color(b, kPanel, 0);
    lv_obj_set_style_pad_all(b, 4, 0);
    lv_obj_set_style_pad_column(b, 8, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(b, hostClicked, LV_EVENT_SHORT_CLICKED, idPtr(h.id));
    lv_obj_add_event_cb(b, hostLongPressed, LV_EVENT_LONG_PRESSED, idPtr(h.id));

    lv_obj_t* icon = lv_obj_create(b);  // ">_" badge, amber for favourites
    lv_obj_set_size(icon, 30, 30);
    lv_obj_set_style_radius(icon, 15, 0);
    lv_obj_set_style_border_width(icon, 0, 0);
    lv_obj_set_style_bg_color(icon, h.favorite ? kAmber : kTeal, 0);
    lv_obj_remove_flag(icon, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(icon, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_all(icon, 0, 0);
    lv_obj_t* il = lv_label_create(icon);
    lv_label_set_text(il, ">_");
    lv_obj_set_style_text_font(il, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(il, lv_color_black(), 0);
    lv_obj_center(il);

    lv_obj_t* col = lv_obj_create(b);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_height(col, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_set_style_pad_all(col, 0, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* n = lv_label_create(col);
    lv_label_set_text(n, h.label().c_str());
    lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
    lv_obj_set_width(n, lv_pct(100));
    lv_obj_set_style_text_color(n, lv_color_white(), 0);
    lv_obj_t* a = lv_label_create(col);
    std::string addr = h.address();
    if (!h.keyFile.empty()) addr += "  " LV_SYMBOL_SD_CARD " key";
    lv_label_set_text(a, addr.c_str());
    lv_label_set_long_mode(a, LV_LABEL_LONG_DOT);
    lv_obj_set_width(a, lv_pct(100));
    lv_obj_set_style_text_font(a, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(a, kGrey, 0);
    return b;
}

void sectionTitle(lv_obj_t* parent, const char* t, lv_color_t c) {
    lv_obj_t* l = label(parent, t, &lv_font_montserrat_12, c);
    lv_obj_set_style_pad_top(l, 2, 0);
}

// --- host menu / edit -----------------------------------------------------------------------------

uint32_t menuHostId = 0;

void showDeleteConfirm(uint32_t id) {
    Host* h = Store::hosts().find(id);
    if (!h) return Ui::showHostList();
    menuHostId = id;
    lv_obj_t* c = newScreen("Delete", backToList);
    label(c, ("Delete \"" + h->label() + "\"?").c_str());
    button(c, LV_SYMBOL_TRASH " Delete", [](lv_event_t*) {
        Store::hosts().remove(menuHostId);
        Store::saveHosts();
        focusHostId = 0;
        Ui::showHostList();
    });
    lv_group_focus_obj(button(c, "Cancel", backToList));
}

void showHostMenu(uint32_t id) {
    Host* h = Store::hosts().find(id);
    if (!h) return Ui::showHostList();
    menuHostId = id;
    lv_obj_t* c = newScreen(h->label().c_str(), backToList);
    label(c, h->address().c_str(), &lv_font_montserrat_12, kGrey);
    lv_obj_t* first = button(c, LV_SYMBOL_PLAY " Connect", [](lv_event_t*) {
        if (Host* x = Store::hosts().find(menuHostId)) startConnect(*x);
    });
    button(c, LV_SYMBOL_EDIT " Edit", [](lv_event_t*) { Ui::showHostEdit(menuHostId); });
    button(c, h->favorite ? "Remove from favorites" : "Add to favorites", [](lv_event_t*) {
        Store::hosts().toggleFavorite(menuHostId);
        Store::saveHosts();
        Ui::showHostList();
    });
    button(c, LV_SYMBOL_COPY " Duplicate", [](lv_event_t*) {
        if (Host* x = Store::hosts().find(menuHostId)) {
            Host copy = *x;
            copy.id = 0;
            copy.name = x->label() + " (copy)";
            copy.lastUsed = copy.useCount = 0;
            const uint32_t nid = Store::hosts().upsert(copy);
            Store::saveHosts();
            Ui::showHostEdit(nid);
        }
    });
    button(c, LV_SYMBOL_TRASH " Delete", [](lv_event_t*) { showDeleteConfirm(menuHostId); });
    lv_group_focus_obj(first);
}

Host editHost;  // the connection being edited (kept while the key picker is open)
lv_obj_t *taName, *taHost, *taPort, *taUser, *taPass, *cbFav, *keyBtnLabel, *editErr;

void captureEdit() {
    editHost.name = text(taName);
    editHost.host = text(taHost);
    editHost.port = static_cast<uint16_t>(atoi(text(taPort).c_str()));
    editHost.user = text(taUser);
    editHost.password = lv_textarea_get_text(taPass);
    editHost.favorite = lv_obj_has_state(cbFav, LV_STATE_CHECKED);
}

void buildEdit();

void showKeyPicker() {
    captureEdit();
    lv_obj_t* c = newScreen("Private key", [](lv_event_t*) { buildEdit(); });
    label(c, "Keys from the folder /ssh on the SD card (OpenSSH or PEM format).", &lv_font_montserrat_12, kGrey);
    static std::vector<String> files;
    files = Store::listKeyFiles();
    lv_obj_t* first = button(c, "None (password login)", [](lv_event_t*) {
        editHost.keyFile.clear();
        buildEdit();
    });
    for (size_t i = 0; i < files.size(); ++i)
        button(c, (LV_SYMBOL_FILE " " + std::string(files[i].c_str())).c_str(), [](lv_event_t* e) {
            editHost.keyFile = files[reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))].c_str();
            buildEdit();
        }, reinterpret_cast<void*>(i));
    if (files.empty()) label(c, "No SD card or no keys in /ssh.", &lv_font_montserrat_12, kAmber);
    lv_group_focus_obj(first);
}

void saveEdit(lv_event_t*) {
    captureEdit();
    if (editHost.host.empty() || editHost.host.find(' ') != std::string::npos) {
        lv_label_set_text(editErr, "Enter a host name or IP address.");
        lv_group_focus_obj(taHost);
        return;
    }
    if (editHost.port == 0) {
        lv_label_set_text(editErr, "Port must be 1..65535.");
        lv_group_focus_obj(taPort);
        return;
    }
    focusHostId = Store::hosts().upsert(editHost);
    Store::saveHosts();
    Ui::showHostList();
}

void buildEdit() {
    lv_obj_t* footer;
    lv_obj_t* c = newScreen(editHost.id ? "Edit connection" : "New connection", backToList, &footer);
    taName = field(c, "Nickname", editHost.name, "optional");
    taHost = field(c, "Host", editHost.host, "host or IP");
    taPort = field(c, "Port", std::to_string(editHost.port), nullptr);
    lv_textarea_set_accepted_chars(taPort, "0123456789");
    lv_textarea_set_max_length(taPort, 5);
    taUser = field(c, "Username", editHost.user, "e.g. root");
    taPass = field(c, editHost.keyFile.empty() ? "Password" : "Passphrase", editHost.password, "ask each time", true);
    lv_obj_t* kb = button(c, "", [](lv_event_t*) { showKeyPicker(); });
    keyBtnLabel = lv_obj_get_child(kb, 0);
    lv_label_set_text(keyBtnLabel, (LV_SYMBOL_SD_CARD " Key: " + (editHost.keyFile.empty() ? std::string("none") : editHost.keyFile)).c_str());
    cbFav = lv_checkbox_create(c);
    lv_checkbox_set_text(cbFav, "Favorite");
    if (editHost.favorite) lv_obj_add_state(cbFav, LV_STATE_CHECKED);
    editErr = label(c, "", &lv_font_montserrat_12, kRed);
    label(c, "Passwords are stored unencrypted on the device. Leave empty to be asked.", &lv_font_montserrat_12, kGrey);
    button(footer, LV_SYMBOL_SAVE " Save", saveEdit, nullptr, true);
    button(footer, "Cancel", backToList, nullptr, true);
    lv_group_focus_obj(editHost.host.empty() ? taHost : taName);
}

// --- WiFi -------------------------------------------------------------------------------------

lv_obj_t* wifiList = nullptr;
lv_obj_t* wifiInfo = nullptr;
std::vector<WifiNet> nets;
String wifiPickSsid;

void wifiInfoText() {
    if (!wifiInfo) return;
    std::string s;
    if (Wifi::connected())
        s = std::string("Connected to ") + Wifi::ssid().c_str() + "\nIP " + Wifi::ip().c_str() + ", " +
            std::to_string(Wifi::rssi()) + " dBm";
    else if (!Wifi::ssid().isEmpty())
        s = std::string("Connecting to ") + Wifi::ssid().c_str() + "...";
    else
        s = "No network set up.";
    if (Wifi::usingTBootCredentials()) s += "\n(network from T-Boot)";
    lv_label_set_text(wifiInfo, s.c_str());
}

void showWifiPassword() {
    lv_obj_t* c = newScreen(wifiPickSsid.c_str(), [](lv_event_t*) { Ui::showWifi(); });
    label(c, "Password:");
    static lv_obj_t* pw;
    pw = lv_textarea_create(c);
    lv_textarea_set_one_line(pw, true);
    lv_textarea_set_password_mode(pw, true);
    lv_obj_set_width(pw, lv_pct(100));
    auto ok = [](lv_event_t*) {
        Wifi::connect(wifiPickSsid, lv_textarea_get_text(pw));
        Ui::showWifi();
    };
    lv_obj_add_event_cb(pw, ok, LV_EVENT_READY, nullptr);
    button(c, "Connect", ok);
    lv_group_focus_obj(pw);
}

void wifiTick(lv_timer_t*) {
    wifiInfoText();
    updateStatus();
    if (!wifiList || !Wifi::scanDone()) return;
    if (!nets.empty() || lv_obj_get_child_count(wifiList) > 1) return;  // already filled
    nets = Wifi::scanResults();
    lv_obj_clean(wifiList);
    if (nets.empty()) label(wifiList, "No networks found.", &lv_font_montserrat_12, kGrey);
    for (size_t i = 0; i < nets.size(); ++i) {
        std::string t = std::string(nets[i].secure ? LV_SYMBOL_WIFI " " : LV_SYMBOL_WIFI " (open) ") + nets[i].ssid.c_str() +
                        "  " + std::to_string(nets[i].rssi);
        lv_obj_t* b = button(wifiList, t.c_str(), [](lv_event_t* e) {
            const WifiNet& n = nets[reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))];
            wifiPickSsid = n.ssid;
            if (n.secure) showWifiPassword();
            else {
                Wifi::connect(n.ssid, "");
                Ui::showWifi();
            }
        }, reinterpret_cast<void*>(i));
        lv_obj_set_style_text_align(b, LV_TEXT_ALIGN_LEFT, 0);
    }
}

// --- settings ---------------------------------------------------------------------------------

lv_obj_t* fontBtn = nullptr;
lv_obj_t* tbBtn = nullptr;

std::string fontText(int i) {
    const TermFont& f = kTermFonts[i];
    return std::string("Font: ") + f.name + " (" + std::to_string(SCREEN_W / f.width) + "x" +
           std::to_string((SCREEN_H - KEYBAR_H) / f.height) + " chars)";
}

std::string tbText() {
    return std::string("Trackball: ") + (Store::settings().trackballArrows ? "arrow keys" : "scroll history");
}
}  // namespace

namespace Ui {
void begin() {
    lv_display_t* d = lv_display_get_default();
    lv_theme_t* th = lv_theme_default_init(d, kTeal, kAmber, true, &lv_font_montserrat_14);
    lv_display_set_theme(d, th);
    lv_timer_create([](lv_timer_t*) { updateStatus(); }, 5000, nullptr);
}

void showHostList() {
    lv_obj_t* footer;
    lv_obj_t* c = newScreen(APP_NAME, nullptr, &footer);
    const auto list = Store::hosts().sorted();
    lv_obj_t* focus = nullptr;
    bool inFavs = false, inOthers = false;
    for (const Host* h : list) {
        if (h->favorite && !inFavs) {
            sectionTitle(c, "FAVORITES", kAmber);
            inFavs = true;
        } else if (!h->favorite && !inOthers) {
            sectionTitle(c, inFavs ? "CONNECTIONS" : "RECENT CONNECTIONS", kTeal);
            inOthers = true;
        }
        lv_obj_t* item = hostItem(c, *h);
        if (!focus || h->id == focusHostId) focus = item;
    }
    if (list.empty()) {
        label(c, "No connections yet.", &lv_font_montserrat_16);
        label(c, "Press  + New  to add one, or  Quick  for a one-off connection (user@host:port).",
              &lv_font_montserrat_12, kGrey);
        if (!Wifi::connected())
            label(c, "Set up WiFi first (WiFi button), unless T-Boot already has a network.", &lv_font_montserrat_12, kAmber);
    }
    lv_obj_t* nb = button(footer, LV_SYMBOL_PLUS " New", [](lv_event_t*) { showHostEdit(0); }, nullptr, true);
    button(footer, LV_SYMBOL_RIGHT " Quick", [](lv_event_t*) { showQuickConnect(); }, nullptr, true);
    button(footer, LV_SYMBOL_WIFI, [](lv_event_t*) { showWifi(); }, nullptr, true);
    button(footer, LV_SYMBOL_SETTINGS, [](lv_event_t*) { showSettings(); }, nullptr, true);
    lv_group_focus_obj(focus ? focus : nb);
    if (focus) lv_obj_scroll_to_view(focus, LV_ANIM_OFF);
    pollTimer = lv_timer_create([](lv_timer_t*) { updateStatus(); }, 2000, nullptr);
}

void showHostEdit(uint32_t hostId) {
    Host* h = hostId ? Store::hosts().find(hostId) : nullptr;
    editHost = h ? *h : Host();
    buildEdit();
}

void showQuickConnect() {
    lv_obj_t* c = newScreen("Quick connect", backToList);
    label(c, "user@host[:port]", &lv_font_montserrat_12, kGrey);
    static lv_obj_t* ta;
    static lv_obj_t* save;
    static lv_obj_t* err;
    ta = lv_textarea_create(c);
    lv_textarea_set_one_line(ta, true);
    lv_obj_set_width(ta, lv_pct(100));
    save = lv_checkbox_create(c);
    lv_checkbox_set_text(save, "Save to connections");
    auto go = [](lv_event_t*) {
        Host h;
        if (!parseQuickConnect(lv_textarea_get_text(ta), h)) {
            lv_label_set_text(err, "Format: user@host or user@host:port");
            return;
        }
        if (lv_obj_has_state(save, LV_STATE_CHECKED)) {
            h.id = Store::hosts().upsert(h);
            Store::saveHosts();
            focusHostId = h.id;
        }
        startConnect(h);
    };
    lv_obj_add_event_cb(ta, go, LV_EVENT_READY, nullptr);
    button(c, LV_SYMBOL_PLAY " Connect", go);
    err = label(c, "", &lv_font_montserrat_12, kRed);
    lv_group_focus_obj(ta);
}

void showWifi() {
    lv_obj_t* c = newScreen("WiFi", backToList);
    wifiInfo = label(c, "", &lv_font_montserrat_12);
    lv_obj_add_event_cb(wifiInfo, [](lv_event_t* e) {
        if (wifiInfo == lv_event_get_target(e)) wifiInfo = nullptr;
    }, LV_EVENT_DELETE, nullptr);
    wifiInfoText();
    lv_obj_t* scan = button(c, LV_SYMBOL_REFRESH " Scan", [](lv_event_t*) { showWifi(); });
    if (!Store::settings().wifiSsid.isEmpty() && !Wifi::usingTBootCredentials())
        button(c, "Use T-Boot's network", [](lv_event_t*) {
            Wifi::forgetOwn();
            showWifi();
        });
    wifiList = lv_obj_create(c);
    lv_obj_set_size(wifiList, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(wifiList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wifiList, 0, 0);
    lv_obj_set_style_pad_all(wifiList, 0, 0);
    lv_obj_set_style_pad_row(wifiList, 4, 0);
    lv_obj_set_flex_flow(wifiList, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_event_cb(wifiList, [](lv_event_t* e) {
        if (wifiList == lv_event_get_target(e)) wifiList = nullptr;
    }, LV_EVENT_DELETE, nullptr);
    label(wifiList, "Scanning...", &lv_font_montserrat_12, kGrey);
    nets.clear();
    Wifi::startScan();
    lv_group_focus_obj(scan);
    pollTimer = lv_timer_create(wifiTick, 500, nullptr);
}

void showSettings() {
    lv_obj_t* c = newScreen("Settings", backToList);
    label(c, "TERMINAL", &lv_font_montserrat_12, kTeal);
    fontBtn = button(c, fontText(Store::settings().font).c_str(), [](lv_event_t*) {
        AppSettings& s = Store::settings();
        s.font = (s.font + 1) % kTermFontCount;
        Store::saveSettings();
        lv_label_set_text(lv_obj_get_child(fontBtn, 0), fontText(s.font).c_str());
    });
    tbBtn = button(c, tbText().c_str(), [](lv_event_t*) {
        Store::settings().trackballArrows = !Store::settings().trackballArrows;
        Store::saveSettings();
        lv_label_set_text(lv_obj_get_child(tbBtn, 0), tbText().c_str());
    });
    label(c, "SECURITY", &lv_font_montserrat_12, kTeal);
    button(c, ("Forget known host keys (" + std::to_string(Store::knownHosts().size()) + ")").c_str(), [](lv_event_t*) {
        Store::knownHosts().parse("");
        Store::saveKnownHosts();
        showSettings();
    });
    label(c, "SYSTEM", &lv_font_montserrat_12, kTeal);
    button(c, LV_SYMBOL_WIFI " WiFi", [](lv_event_t*) { showWifi(); });
    if (Store::underTBoot())
        button(c, LV_SYMBOL_HOME " Back to T-Boot", [](lv_event_t*) { tbootReturnToLauncher(); });
    char about[200];
    snprintf(about, sizeof(about), "%s %s\nFree RAM %u KB, PSRAM %u KB\nData: %s%s", APP_NAME, TSSH_VERSION,
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             Store::fsReady() ? Store::dataDir().c_str() : "(no storage - nothing is saved!)",
             Store::underTBoot() ? " (T-Boot slot)" : " (standalone)");
    label(c, about, &lv_font_montserrat_12, kGrey);
    lv_group_focus_obj(fontBtn);
}

void showSessionMenu() {
    lv_obj_t* c = newScreen(App::currentHost().label().c_str(), [](lv_event_t*) { App::resumeTerminal(); });
    lv_obj_t* first = button(c, LV_SYMBOL_KEYBOARD " Back to terminal", [](lv_event_t*) { App::resumeTerminal(); });
    fontBtn = button(c, fontText(Store::settings().font).c_str(), [](lv_event_t*) {
        AppSettings& s = Store::settings();
        s.font = (s.font + 1) % kTermFontCount;
        Store::saveSettings();
        TermView::setFont(s.font);
        lv_label_set_text(lv_obj_get_child(fontBtn, 0), fontText(s.font).c_str());
    });
    if (!connHost.password.empty() && connHost.keyFile.empty())
        button(c, "Send password", [](lv_event_t*) {
            TermView::sendText(connHost.password);
            App::resumeTerminal();
        });
    button(c, "Send Ctrl+C", [](lv_event_t*) {
        TermView::sendText("\x03");
        App::resumeTerminal();
    });
    button(c, LV_SYMBOL_CLOSE " Disconnect", [](lv_event_t*) { App::endSession(); });
    if (Store::underTBoot())
        button(c, LV_SYMBOL_HOME " Back to T-Boot", [](lv_event_t*) {
            App::ssh().disconnect();
            delay(300);
            tbootReturnToLauncher();
        });
    lv_group_focus_obj(first);
}
}  // namespace Ui
