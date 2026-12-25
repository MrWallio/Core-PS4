#pragma once
// Reads and edits GoldHEN's settings files. Only the value we need changes; everything else keeps its exact bytes.

#include <string>

namespace core {

constexpr const char* afr_plugin = "/data/GoldHEN/plugins/afr.prx";
constexpr const char* store_plugin = "/data/GoldHEN/plugins/coreps4.prx";  // Ours, see plugin/coreps4.cpp

// Finds "key<spaces>=<spaces>value" at the start of a line in [from, to). Gives the value's position and length.
inline bool find_value(const std::string& text, const std::string& key, size_t from, size_t to,
                       size_t& start, size_t& length) {
    for (size_t line = from; line < to;) {
        size_t end = text.find_first_of("\r\n", line);
        if (end == std::string::npos || end > to) end = to;
        if (text.compare(line, key.size(), key) == 0) {
            size_t at = line + key.size();
            while (at < end && text[at] == ' ') ++at;
            if (at < end && text[at] == '=') {
                for (++at; at < end && text[at] == ' ';) ++at;
                start = at;
                length = end - at;
                return true;
            }
        }
        line = text.find_first_not_of("\r\n", end);
        if (line == std::string::npos) break;
    }
    return false;
}

// Reads the "Enable Plugins Loader" switch from config.ini. Core-PS4 never changes it: GoldHEN only reads the file when it
// starts, so changing it here would make the file say something GoldHEN is not doing.
inline bool plugin_loader_on(const std::string& config) {
    size_t start, length;
    return find_value(config, "PluginLoader_Enabled", 0, config.size(), start, length) && config.compare(start, length, "1") == 0;
}

// Finds the lines under "[title]". Gives where the header ends and where the next section starts.
inline bool find_section(const std::string& text, const std::string& title, size_t& body, size_t& end) {
    const std::string header = "[" + title + "]";
    const size_t section = text.compare(0, header.size(), header) == 0 ? 0 : text.find("\n" + header);
    if (section == std::string::npos) return false;
    body = section + (text[section] == '\n') + header.size();
    end = text.find("\n[", body);
    if (end == std::string::npos) end = text.size();
    return true;
}

// Turns a plugin on or off for one title in plugins.ini, adding the lines if needed.
inline void set_plugin(std::string& text, const std::string& plugin, const std::string& title, bool on) {
    const std::string value = on ? "true" : "false";
    const std::string newline = text.empty() || text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    size_t body, end, start, length;
    if (!find_section(text, title, body, end)) {
        if (!on) return;
        if (!text.empty() && text.back() != '\n') text += newline;
        text += "[" + title + "]" + newline + plugin + "=" + value + newline;
    } else if (find_value(text, plugin, body, end, start, length)) {
        text.replace(start, length, value);
    } else if (on) {
        text.insert(body, newline + plugin + "=" + value);
    }
}

// Takes a plugin's line for one title out of plugins.ini.
inline void remove_plugin(std::string& text, const std::string& plugin, const std::string& title) {
    size_t body, end, start, length;
    if (!find_section(text, title, body, end) || !find_value(text, plugin, body, end, start, length)) return;
    const size_t line = text.rfind('\n', start) + 1;
    const size_t next = text.find('\n', start);
    text.erase(line, next == std::string::npos ? next : next + 1 - line);
}

}  // namespace core
