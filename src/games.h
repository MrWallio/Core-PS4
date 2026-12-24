#pragma once
// Works out which installed game is Fortnite and which version it is.

#include "title_metadata.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

namespace core {

// The versions Core Launcher marks as fully supported (KnownBuilds.cs). Add new ones here as Core gains them.
constexpr const char* core_versions[] = {
    "1.1", "1.2", "1.7", "1.8", "1.9", "1.10", "1.11", "2.1", "2.2", "2.3", "2.4", "2.5", "3.0", "3.1",
    "3.2", "3.3", "3.5", "3.6", "4.0", "4.1", "4.2", "4.4", "4.5", "5.0", "5.10", "5.21", "5.30", "5.40",
    "5.41", "6.00", "6.01", "6.02", "6.10", "6.20", "6.21", "6.22", "6.30", "6.31", "7.00", "7.10", "7.20",
    "7.30", "7.40", "8.00", "8.20", "8.30", "8.40", "8.50", "8.51", "9.00", "9.01", "9.10", "9.20", "9.21",
    "9.30", "9.40", "9.41", "10.00", "10.10", "10.20", "10.30", "10.31", "10.40", "11.00", "11.01", "11.10",
    "11.11", "11.20", "11.21", "11.30", "11.31", "11.40", "11.50", "12.00", "12.10", "12.21", "12.30",
    "12.40", "12.41", "12.50", "12.60", "12.61", "13.00", "13.20", "13.30", "13.40",
};

struct Game {
    std::string id, name;
    std::string version;   // The package's own number, for example 01.59
    std::string fortnite;  // The Fortnite version, for example 4.1, or empty if unknown
    bool is_fortnite() const {
        std::string lower = name;
        for (char& c : lower) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        return id == "CUSA07022" || lower.find("fortnite") != std::string::npos;
    }
    bool is_tested() const { return fortnite == "4.1"; }
    bool in_core() const {
        const std::string main = fortnite.substr(0, fortnite.find('.', fortnite.find('.') + 1));  // 7.40.2 counts as 7.40
        return std::any_of(std::begin(core_versions), std::end(core_versions), [&](const char* known) { return main == known; });
    }
};

// Every Fortnite package lists its updates in readable text, such as app_ver="01.59" ... "4.1.0 Release - Stability fixes".
// Returns the Fortnite version for a package number, or nothing if the list does not say (before 1.11).
inline std::string fortnite_version(const std::string& updates, const std::string& package) {
    std::string newest;
    bool listed = false;
    for (size_t at = 0; (at = updates.find("<changes app_ver=\"", at)) != std::string::npos;) {
        at += 18;
        const std::string number = updates.substr(at, updates.find('"', at) - at);
        const std::string text = updates.substr(at, updates.find("</changes>", at) - at);
        const size_t end = text.find(" Release");
        std::string version;
        if (end != std::string::npos) {
            size_t start = end;
            while (start > 0 && ((text[start - 1] >= '0' && text[start - 1] <= '9') || text[start - 1] == '.')) --start;
            version = text.substr(start, end - start);
        }
        if (std::count(version.begin(), version.end(), '.') == 2 && version.substr(version.size() - 2) == ".0") version.resize(version.size() - 2);
        if (version.find('.') == std::string::npos || version[0] == '.') version.clear();
        if (number == package) {
            listed = true;
            if (!version.empty()) return version;
        }
        if (newest.empty()) newest = version;
    }
    return listed ? "" : newest;  // Repackaged games can have a number of their own. The newest update is what they contain.
}

// Finds that list inside a package. read(offset, size) returns part of the package file.
template <typename Read>
std::string package_updates(Read read) {
    const auto number = [](const std::string& data, size_t at) {
        uint32_t value = 0;
        for (size_t i = 0; i < 4; ++i) value = value << 8 | static_cast<uint8_t>(data[at + i]);
        return value;
    };
    const std::string header = read(0, 32);
    if (header.size() != 32 || header.compare(0, 4, "\x7F" "CNT") != 0) return {};
    const uint32_t count = number(header, 16);
    if (count > 1024) return {};
    const std::string table = read(number(header, 24), count * 32);
    if (table.size() != count * 32) return {};
    for (size_t entry = 0; entry < table.size(); entry += 32) {
        constexpr uint32_t update_list = 0x1260, encrypted = 0x80000000, limit = 1 << 20;
        const uint32_t size = number(table, entry + 20);
        if (number(table, entry) == update_list && !(number(table, entry + 8) & encrypted) && size < limit)
            return read(number(table, entry + 16), size);
    }
    return {};
}

inline bool read_game(const std::string& sfo, const std::string& id, Game& game) {
    core_poc::TitleMetadata details;
    if (!core_poc::read_title_metadata(reinterpret_cast<const uint8_t*>(sfo.data()), sfo.size(), id.c_str(), details)) return false;
    // Retail updates raise APP_VER. Repackaged builds often leave it at 01.00 and use VERSION, so take the higher one.
    game = {id, details.name, std::max(std::string(details.app_version), std::string(details.content_version)), ""};
    return true;
}

// Fortnite 4.1 first, then other Fortnite versions, then everything else by name.
inline void sort_games(std::vector<Game>& games) {
    std::sort(games.begin(), games.end(), [](const Game& a, const Game& b) {
        if (a.is_tested() != b.is_tested()) return a.is_tested();
        if (a.is_fortnite() != b.is_fortnite()) return a.is_fortnite();
        return a.name != b.name ? a.name < b.name : a.id < b.id;
    });
}

// Prefers the player's saved choice, then Fortnite. Returns -1 if the player has to choose. Needs sorted games.
inline int choose_game(const std::vector<Game>& games, const std::string& saved) {
    for (size_t i = 0; i < games.size(); ++i) if (!saved.empty() && games[i].id == saved) return static_cast<int>(i);
    return !games.empty() && games[0].is_fortnite() ? 0 : -1;
}

}  // namespace core
