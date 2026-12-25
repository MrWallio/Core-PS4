#pragma once
// The player's saved hosts and choices, kept in /data/core-ps4/settings.ini.

#include "patch.h"
#include "title_metadata.h"

#include <cstdio>

namespace core {

constexpr size_t most_hosts = 16;

struct Settings {
    std::vector<Host> hosts{{"Host 1", "192.168.1.2"}, {"Host 2", "192.168.1.3"},
                            {"Host 3", "192.168.1.4"}, {"Host 4", "192.168.1.5"}};
    size_t selected = 0;
    Options options;
    std::string title;  // Game picked by the player. Empty means find Fortnite automatically
};

inline std::string write_settings(const Settings& settings) {
    std::string out = "[CorePS4]\ntitle=" + settings.title + "\nselected=" + std::to_string(settings.selected + 1) +
                      "\nconsole=" + (settings.options.console ? "1" : "0") +
                      "\nskip_psn=" + (settings.options.skip_psn ? "1" : "0") + "\n";
    for (const auto& host : settings.hosts) {
        out += "\n[Host]\nname=" + host.name + "\naddress=" + host.address + "\nport=" + std::to_string(host.port) +
               "\nbackend=" + backend_keys[static_cast<int>(host.backend)] + "\n";
    }
    return out;
}

// Accepts files edited by hand. Returns false, leaving `settings` alone, if anything in it is not usable.
inline bool read_settings(const std::string& text, Settings& settings) {
    Settings read;
    read.hosts.clear();
    int selected = 1;
    const auto number = [](const std::string& value, int& out) {
        if (value.empty() || value.size() > 5) return false;
        out = 0;
        for (char c : value) {
            if (c < '0' || c > '9') return false;
            out = out * 10 + (c - '0');
        }
        return true;
    };
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == ';' || line == "[CorePS4]") continue;
        if (line == "[Host]") {
            read.hosts.push_back({});
            continue;
        }
        const size_t equals = line.find('=');
        if (equals == std::string::npos) return false;
        const std::string key = line.substr(0, equals), value = line.substr(equals + 1);
        int flag = 0;
        if (read.hosts.empty()) {
            if (key == "title") {
                if (!value.empty() && !core_poc::valid_ps4_title_id(value.c_str())) return false;
                read.title = value;
            } else if (key == "selected") {
                if (!number(value, selected)) return false;
            } else if (key == "console" || key == "skip_psn") {
                if (!number(value, flag) || flag > 1) return false;
                (key == "console" ? read.options.console : read.options.skip_psn) = flag;
            }
            continue;
        }
        Host& host = read.hosts.back();
        if (key == "name") host.name = value.substr(0, 32);
        else if (key == "address") host.address = value;
        else if (key == "port") { if (!number(value, host.port)) return false; }
        else if (key == "backend" || key == "xmpp") {  // v02.00 called it xmpp
            int found = 0;
            while (found < 3 && value != backend_keys[found]) ++found;
            if (found == 3) return false;
            host.backend = static_cast<Backend>(found);
        }
    }
    if (read.hosts.empty() || read.hosts.size() > most_hosts || selected < 1 ||
        selected > static_cast<int>(read.hosts.size())) return false;
    for (const auto& host : read.hosts) if (host.name.empty() || !valid_host(host)) return false;
    read.selected = selected - 1;
    settings = read;
    return true;
}

// Takes a name from the keyboard. Returns false if there is nothing in it.
inline bool rename_host(std::string name, Host& host) {
    for (char& c : name) if (static_cast<unsigned char>(c) < ' ') c = ' ';  // A line break would end the setting
    name.erase(0, name.find_first_not_of(' '));
    name.resize(std::min<size_t>(name.size(), 32));
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name.empty()) return false;
    host.name = name;
    return true;
}

// Adds a host with the first free "Host 1", "Host 2"... name. Returns false if the list is full.
inline bool add_host(Settings& settings) {
    if (settings.hosts.size() >= most_hosts) return false;
    std::string name;
    for (int number = 1; name.empty(); ++number) {
        name = "Host " + std::to_string(number);
        for (const Host& host : settings.hosts) if (host.name == name) { name.clear(); break; }
    }
    settings.hosts.push_back({name, "192.168.1.2"});
    return true;
}

// Keeps the chosen host chosen. If that is the one deleted, the first host takes its place. The last host has to stay.
inline bool delete_host(Settings& settings, size_t index) {
    if (settings.hosts.size() < 2 || index >= settings.hosts.size()) return false;
    settings.hosts.erase(settings.hosts.begin() + static_cast<std::ptrdiff_t>(index));
    if (settings.selected == index) settings.selected = 0;
    else if (settings.selected > index) --settings.selected;
    return true;
}

// Reads "192.168.1.50:5595" from the keyboard. Without a port, the host keeps the one it has.
inline bool read_address(std::string text, Host& host) {
    text.erase(0, text.find_first_not_of(' '));
    while (!text.empty() && text.back() == ' ') text.pop_back();
    Host edited = host;
    const size_t colon = text.find(':');
    edited.address = text.substr(0, colon);
    if (colon != std::string::npos) {
        const std::string port = text.substr(colon + 1);
        if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos) return false;
        edited.port = std::stoi(port);
    }
    if (!valid_host(edited)) return false;
    // Saves 192.168.001.002 as 192.168.1.2.
    int part[4];
    std::sscanf(edited.address.c_str(), "%d.%d.%d.%d", part, part + 1, part + 2, part + 3);
    edited.address = std::to_string(part[0]) + "." + std::to_string(part[1]) + "." + std::to_string(part[2]) + "." + std::to_string(part[3]);
    host = edited;
    return true;
}

// Used only if the keyboard cannot open. The address row then edits a fixed-width "192.168.001.050:05595", one digit at a time.
inline std::string edit_text(const Host& host) {
    int part[4] = {};
    std::sscanf(host.address.c_str(), "%d.%d.%d.%d", part, part + 1, part + 2, part + 3);
    char out[32];
    std::snprintf(out, sizeof(out), "%03d.%03d.%03d.%03d:%05d", part[0], part[1], part[2], part[3], host.port);
    return out;
}

inline bool finish_edit(const std::string& text, Host& host) {
    int part[4], port;
    if (text.size() != 21 ||
        std::sscanf(text.c_str(), "%3d.%3d.%3d.%3d:%5d", part, part + 1, part + 2, part + 3, &port) != 5) return false;
    char address[32];
    std::snprintf(address, sizeof(address), "%d.%d.%d.%d", part[0], part[1], part[2], part[3]);
    Host edited = host;
    edited.address = address;
    edited.port = port;
    if (!valid_host(edited)) return false;
    host = edited;
    return true;
}

}  // namespace core
