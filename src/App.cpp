#include "App.h"

#include <Arduino.h>
#include <lvgl.h>

#include "hw/Display.h"
#include "hw/Input.h"
#include "hw/PowerSave.h"
#include "storage/Store.h"
#include "term/TermView.h"
#include "ui/Ui.h"
#include "DebugConsole.h"

namespace {
SshClient client;
Host current;
bool terminalMode = false;
}  // namespace

namespace App {
SshClient& ssh() { return client; }
const Host& currentHost() { return current; }
bool inTerminal() { return terminalMode; }

bool connect(const Host& host, std::string& error) {
    if (client.busy()) {
        error = "The previous session is still closing, try again in a moment";
        return false;
    }
    SshClient::Params p;
    p.host = host.host;
    p.port = host.port;
    p.user = host.user;
    p.password = host.password;
    if (!host.keyFile.empty()) {
        if (!Store::readSdFile(host.keyFile.c_str(), p.keyData)) {
            error = "Cannot read the key file " + host.keyFile + " from the SD card";
            return false;
        }
    }
    // size the remote pty for the terminal font
    TermView::setFont(Store::settings().font);
    p.cols = TermView::cols();
    p.rows = TermView::rows();
    current = host;
    if (!client.start(p)) {
        error = client.message();
        return false;
    }
    return true;
}

void enterTerminal() {
    TermView::open(&client, current.label(), current.keyFile.empty() ? current.password : "");
    terminalMode = true;
    Display::setLvglActive(false);
    TermView::redraw();
}

void resumeTerminal() {
    terminalMode = true;
    Display::setLvglActive(false);
    Input::discardTrackball();
    TermView::redraw();
}

void endSession() {
    client.disconnect();
    terminalMode = false;
    Display::setLvglActive(true);
    Ui::showHostList();
}

void enterDemoTerminal(int variant) {
    current = Host();
    current.name = "Raspberry Pi";
    current.host = "raspberrypi.local";
    current.user = "pi";
    TermView::openDemo(variant);
    terminalMode = true;
    Display::setLvglActive(false);
    TermView::redraw();
}

void begin() {}

void loop() {
    DebugConsole::poll();
    PowerSave::loop();
    if (terminalMode) {
        const TermView::Result r = TermView::loop();
        if (r == TermView::Result::Menu) {
            terminalMode = false;
            Display::setLvglActive(true);
            Ui::showSessionMenu();
        } else if (r == TermView::Result::Exit) {
            endSession();
        }
        return;
    }
    lv_timer_handler();
    delay(5);
}
}  // namespace App
