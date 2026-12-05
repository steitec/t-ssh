#pragma once
// Saved SSH connections ("hosts") and known host keys, as plain data + JSON (de)serialisation.
// File access is done by the caller (storage/Store.cpp on the device, strings in the tests).
#include <stdint.h>
#include <string>
#include <vector>

struct Host {
    uint32_t id = 0;          // stable id (unique within the list)
    std::string name;         // nickname shown in the list; empty -> user@host
    std::string host;
    uint16_t port = 22;
    std::string user;
    std::string password;     // empty -> ask when connecting
    std::string keyFile;      // private key on the SD card (e.g. "/ssh/id_ed25519"); empty -> password
    bool favorite = false;
    uint32_t lastUsed = 0;    // increasing counter of the last connect (0 = never)
    uint32_t useCount = 0;

    std::string label() const;    // name, or user@host
    std::string address() const;  // user@host[:port]
};

class HostList {
public:
    std::vector<Host>& hosts() { return hosts_; }
    const std::vector<Host>& hosts() const { return hosts_; }

    // Adds (id == 0) or replaces the host with the same id; returns its id.
    uint32_t upsert(Host h);
    bool remove(uint32_t id);
    Host* find(uint32_t id);
    void markUsed(uint32_t id);  // lastUsed = newest, useCount++
    void toggleFavorite(uint32_t id);

    // Display order: favourites by name first, then the rest, most recently used first.
    std::vector<const Host*> sorted() const;

    std::string toJson() const;
    bool fromJson(const std::string& json);  // false: invalid JSON, list unchanged

private:
    std::vector<Host> hosts_;
    uint32_t clock_ = 0;   // last "lastUsed" value handed out
};

// "user@host:port", "host", "user@host", "host:2222", "user@[::1]:22" -> Host. False if no host.
bool parseQuickConnect(const std::string& s, Host& out);

// Known host keys (trust on first use): one line per host "host:port sha256-fingerprint".
class KnownHosts {
public:
    enum class Result { Match, Unknown, Changed };
    Result check(const std::string& host, uint16_t port, const std::string& fingerprint) const;
    void set(const std::string& host, uint16_t port, const std::string& fingerprint);
    std::string serialize() const;
    void parse(const std::string& text);
    size_t size() const { return entries_.size(); }

private:
    static std::string key(const std::string& host, uint16_t port);
    std::vector<std::pair<std::string, std::string>> entries_;
};
