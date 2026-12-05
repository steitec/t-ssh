#include "Store.h"

#include <FS.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <SD.h>
#include <TBootApi.h>
#include <esp_ota_ops.h>

#include "TermFonts.h"
#include "config.h"
#include "hw/Display.h"

namespace {
bool fsOk = false;
bool tboot = false;
String dir;
AppSettings cfg;
HostList hostList;
KnownHosts known;
bool demo = false;  // demo data loaded: never write it over the real files

const char* nvsNamespace() { return tboot ? tbootNvsNamespace() : "tssh"; }

bool readFile(const String& path, std::string& out) {
    File f = LittleFS.open(path, "r");
    if (!f) return false;
    out.clear();
    out.reserve(f.size());
    char buf[256];
    while (f.available()) {
        const int n = f.read(reinterpret_cast<uint8_t*>(buf), sizeof(buf));
        if (n <= 0) break;
        out.append(buf, n);
    }
    return true;
}

// write to a temp file first, then rename: a power cut never leaves a half file
bool writeFile(const String& path, const std::string& data) {
    if (!fsOk) return false;
    const String tmp = path + ".tmp";
    File f = LittleFS.open(tmp, "w");
    if (!f) return false;
    const size_t n = f.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    f.close();
    if (n != data.size()) return false;
    LittleFS.remove(path);
    return LittleFS.rename(tmp, path);
}

String fsPath(const char* name) { return dir + "/" + name; }  // path inside LittleFS
}  // namespace

namespace Store {
void begin() {
    const esp_partition_t* run = esp_ota_get_running_partition();
    tboot = run && (run->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0 || run->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1);

    // Under T-Boot never format: the partition belongs to T-Boot and the other slots.
    fsOk = LittleFS.begin(!tboot, STORAGE_MOUNT, 10, STORAGE_LABEL);
    dir = tboot ? String(tbootDataDir()) : String("/tssh");
    if (fsOk && !LittleFS.exists(dir)) LittleFS.mkdir(dir);

    Preferences p;
    if (p.begin(nvsNamespace(), true)) {
        cfg.font = p.getUChar("font", 1);
        cfg.trackballArrows = p.getBool("tbArrows", true);
        cfg.wifiSsid = p.getString("wifiSsid", "");
        cfg.wifiPass = p.getString("wifiPass", "");
        p.end();
    }
    if (cfg.font >= kTermFontCount) cfg.font = 1;

    std::string s;
    if (fsOk && readFile(fsPath("hosts.json"), s)) hostList.fromJson(s);
    if (fsOk && readFile(fsPath("known_hosts"), s)) known.parse(s);
}

bool underTBoot() { return tboot; }
bool fsReady() { return fsOk; }
String dataDir() { return fsOk ? String(STORAGE_MOUNT) + dir : String(""); }

AppSettings& settings() { return cfg; }

void saveSettings() {
    Preferences p;
    if (!p.begin(nvsNamespace(), false)) return;
    p.putUChar("font", cfg.font);
    p.putBool("tbArrows", cfg.trackballArrows);
    p.putString("wifiSsid", cfg.wifiSsid);
    p.putString("wifiPass", cfg.wifiPass);
    p.end();
}

HostList& hosts() { return hostList; }
void saveHosts() {
    if (!demo) writeFile(fsPath("hosts.json"), hostList.toJson());
}

void loadDemoHosts() {
    demo = true;
    HostList l;
    auto add = [&](const char* name, const char* host, const char* user, uint16_t port, bool fav, uint32_t last,
                   const char* key) {
        Host h;
        h.name = name;
        h.host = host;
        h.user = user;
        h.port = port;
        h.favorite = fav;
        h.lastUsed = last;
        h.keyFile = key;
        l.upsert(h);
    };
    add("Raspberry Pi", "raspberrypi.local", "pi", 22, true, 9, "");
    add("Home server", "192.168.1.10", "admin", 22, true, 7, "/ssh/id_ed25519");
    add("Router", "192.168.1.1", "root", 22, false, 8, "");
    add("Web server", "example.org", "deploy", 2222, false, 5, "/ssh/id_ed25519");
    add("", "nas.local", "backup", 22, false, 3, "");
    add("Build box", "10.0.0.42", "ci", 22, false, 1, "");
    hostList = l;
}

KnownHosts& knownHosts() { return known; }
void saveKnownHosts() {
    if (!demo) writeFile(fsPath("known_hosts"), known.serialize());
}

std::vector<String> listKeyFiles() {
    std::vector<String> out;
    SD.end();
    if (!SD.begin(PIN_SD_CS, Display::spi(), SD_SPI_HZ)) return out;
    File d = SD.open(SD_KEY_DIR);
    if (d && d.isDirectory()) {
        for (File f = d.openNextFile(); f; f = d.openNextFile()) {
            String name = f.name();
            const int slash = name.lastIndexOf('/');
            if (slash >= 0) name = name.substring(slash + 1);
            if (!f.isDirectory() && !name.endsWith(".pub") && !name.startsWith(".") && name != "known_hosts" &&
                f.size() < 16384)
                out.push_back(String(SD_KEY_DIR) + "/" + name);
        }
    }
    SD.end();
    return out;
}

bool readSdFile(const String& path, std::string& out, size_t maxBytes) {
    SD.end();
    if (!SD.begin(PIN_SD_CS, Display::spi(), SD_SPI_HZ)) return false;
    bool ok = false;
    File f = SD.open(path, "r");
    if (f && f.size() <= maxBytes) {
        out.clear();
        char buf[256];
        while (f.available()) {
            const int n = f.read(reinterpret_cast<uint8_t*>(buf), sizeof(buf));
            if (n <= 0) break;
            out.append(buf, n);
        }
        ok = true;
    }
    if (f) f.close();
    SD.end();
    return ok;
}
}  // namespace Store
