#include "HostList.h"

#include <ArduinoJson.h>
#include <algorithm>
#include <stdlib.h>

namespace {
std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}
}  // namespace

std::string Host::label() const {
    if (!name.empty()) return name;
    return user.empty() ? host : user + "@" + host;
}

std::string Host::address() const {
    std::string a = user.empty() ? host : user + "@" + host;
    if (port != 22) a += ":" + std::to_string(port);
    return a;
}

uint32_t HostList::upsert(Host h) {
    if (h.id != 0) {
        for (auto& e : hosts_)
            if (e.id == h.id) {
                e = h;
                return h.id;
            }
    }
    uint32_t maxId = 0;
    for (auto& e : hosts_) maxId = std::max(maxId, e.id);
    h.id = maxId + 1;
    hosts_.push_back(h);
    return h.id;
}

bool HostList::remove(uint32_t id) {
    auto it = std::remove_if(hosts_.begin(), hosts_.end(), [&](const Host& h) { return h.id == id; });
    if (it == hosts_.end()) return false;
    hosts_.erase(it, hosts_.end());
    return true;
}

Host* HostList::find(uint32_t id) {
    for (auto& h : hosts_)
        if (h.id == id) return &h;
    return nullptr;
}

void HostList::markUsed(uint32_t id) {
    Host* h = find(id);
    if (!h) return;
    for (auto& e : hosts_) clock_ = std::max(clock_, e.lastUsed);
    h->lastUsed = ++clock_;
    h->useCount++;
}

void HostList::toggleFavorite(uint32_t id) {
    if (Host* h = find(id)) h->favorite = !h->favorite;
}

std::vector<const Host*> HostList::sorted() const {
    std::vector<const Host*> v;
    for (auto& h : hosts_) v.push_back(&h);
    std::stable_sort(v.begin(), v.end(), [](const Host* a, const Host* b) {
        if (a->favorite != b->favorite) return a->favorite;
        if (a->favorite) return lower(a->label()) < lower(b->label());
        if (a->lastUsed != b->lastUsed) return a->lastUsed > b->lastUsed;
        return lower(a->label()) < lower(b->label());
    });
    return v;
}

std::string HostList::toJson() const {
    JsonDocument doc;
    JsonArray arr = doc["hosts"].to<JsonArray>();
    for (auto& h : hosts_) {
        JsonObject o = arr.add<JsonObject>();
        o["id"] = h.id;
        o["name"] = h.name;
        o["host"] = h.host;
        o["port"] = h.port;
        o["user"] = h.user;
        if (!h.password.empty()) o["pass"] = h.password;
        if (!h.keyFile.empty()) o["key"] = h.keyFile;
        o["fav"] = h.favorite;
        o["last"] = h.lastUsed;
        o["uses"] = h.useCount;
    }
    std::string out;
    serializeJsonPretty(doc, out);
    return out;
}

bool HostList::fromJson(const std::string& json) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) return false;
    std::vector<Host> list;
    for (JsonObject o : doc["hosts"].as<JsonArray>()) {
        Host h;
        h.id = o["id"] | 0u;
        h.name = o["name"] | "";
        h.host = o["host"] | "";
        h.port = o["port"] | 22;
        h.user = o["user"] | "";
        h.password = o["pass"] | "";
        h.keyFile = o["key"] | "";
        h.favorite = o["fav"] | false;
        h.lastUsed = o["last"] | 0u;
        h.useCount = o["uses"] | 0u;
        if (h.host.empty()) continue;
        list.push_back(h);
    }
    // repair missing / duplicate ids
    uint32_t maxId = 0;
    for (auto& h : list) maxId = std::max(maxId, h.id);
    for (size_t i = 0; i < list.size(); ++i) {
        bool dup = list[i].id == 0;
        for (size_t j = 0; j < i && !dup; ++j) dup = list[j].id == list[i].id;
        if (dup) list[i].id = ++maxId;
    }
    hosts_ = list;
    clock_ = 0;
    for (auto& h : hosts_) clock_ = std::max(clock_, h.lastUsed);
    return true;
}

bool parseQuickConnect(const std::string& in, Host& out) {
    std::string s = in;
    while (!s.empty() && s.front() == ' ') s.erase(0, 1);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    if (s.rfind("ssh ", 0) == 0) s = s.substr(4);
    Host h;
    const size_t at = s.rfind('@');
    if (at != std::string::npos) {
        h.user = s.substr(0, at);
        s = s.substr(at + 1);
    }
    if (!s.empty() && s[0] == '[') {  // [ipv6]:port
        const size_t close = s.find(']');
        if (close == std::string::npos) return false;
        h.host = s.substr(1, close - 1);
        s = s.substr(close + 1);
        if (!s.empty() && s[0] == ':') s = s.substr(1);
        else if (!s.empty()) return false;
        if (!s.empty()) h.port = static_cast<uint16_t>(atoi(s.c_str()));
    } else {
        const size_t colon = s.find(':');
        if (colon != std::string::npos && s.find(':', colon + 1) == std::string::npos) {
            h.host = s.substr(0, colon);
            h.port = static_cast<uint16_t>(atoi(s.substr(colon + 1).c_str()));
        } else {
            h.host = s;  // plain host or bare IPv6
        }
    }
    if (h.host.empty() || h.port == 0) return false;
    if (h.host.find(' ') != std::string::npos) return false;
    out = h;
    return true;
}

std::string KnownHosts::key(const std::string& host, uint16_t port) {
    return lower(host) + ":" + std::to_string(port);
}

KnownHosts::Result KnownHosts::check(const std::string& host, uint16_t port, const std::string& fp) const {
    const std::string k = key(host, port);
    for (auto& e : entries_)
        if (e.first == k) return e.second == fp ? Result::Match : Result::Changed;
    return Result::Unknown;
}

void KnownHosts::set(const std::string& host, uint16_t port, const std::string& fp) {
    const std::string k = key(host, port);
    for (auto& e : entries_)
        if (e.first == k) {
            e.second = fp;
            return;
        }
    entries_.emplace_back(k, fp);
}

std::string KnownHosts::serialize() const {
    std::string s;
    for (auto& e : entries_) s += e.first + " " + e.second + "\n";
    return s;
}

void KnownHosts::parse(const std::string& text) {
    entries_.clear();
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t sp = line.find(' ');
        if (line.empty() || line[0] == '#' || sp == std::string::npos) continue;
        std::string fp = line.substr(sp + 1);
        while (!fp.empty() && (fp.back() == '\r' || fp.back() == ' ')) fp.pop_back();
        entries_.emplace_back(line.substr(0, sp), fp);
    }
}
