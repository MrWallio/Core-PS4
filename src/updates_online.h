#pragma once
// Reads updates/latest.txt from the project's GitHub page. It names the newest app, and carries a game patch update: extra
// Fortnite settings that are added to our patch, so most fixes do not need a new app.
//
//   signature=<hex>      Covers everything below this line
//   app=01.02            Shown as v1.02
//   size=6619136         The package, Core-PS4-v1.02.pkg, next to this file
//   sha256=<hex>
//   pack=3
//   > UserEngine.ini 4.1     Settings for one Fortnite version, or "all". {host} and {port} are filled in.
//   [SystemSettings]
//   r.Example=1

#include "patch.h"
#include "signature.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace core {

constexpr const char* updates_url = "https://raw.githubusercontent.com/MrWallio/Core-PS4/main/updates/";

// "01.02" is shown as "v1.02".
inline std::string shown_version(const std::string& version) { return "v" + version.substr(version[0] == '0' ? 1 : 0); }

struct ExtraSettings { std::string file, version, text; };

struct Update {
    std::string app = "00.00", sha256;
    uint32_t size = 0;
    int pack = 0;
    std::vector<ExtraSettings> settings;
    std::string package() const { return "Core-PS4-" + shown_version(app) + ".pkg"; }
};

inline bool read_update(const std::string& text, Update& update, const std::string& key = UPDATE_KEY) {
    const size_t first = text.find('\n');
    if (first == std::string::npos || text.compare(0, 10, "signature=") != 0 ||
        !signed_by_us(text.substr(first + 1), text.substr(10, first - 10), key)) return false;
    Update read;
    for (size_t at = first + 1; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (line.compare(0, 2, "> ") == 0) {
            const size_t space = line.find(' ', 2);
            if (space == std::string::npos) return false;
            const std::string file = line.substr(2, space - 2);
            if (file != "UserEngine.ini" && file != "UserGame.ini" && file != "UserInput.ini") return false;
            read.settings.push_back({file, line.substr(space + 1), ""});
            continue;
        }
        if (!read.settings.empty()) {
            read.settings.back().text += line + "\n";
            continue;
        }
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string name = line.substr(0, equals), value = line.substr(equals + 1);
        if (name == "app") read.app = value;
        else if (name == "sha256") read.sha256 = value;
        else if (name == "size") read.size = static_cast<uint32_t>(std::strtoul(value.c_str(), nullptr, 10));
        else if (name == "pack") read.pack = static_cast<int>(std::strtol(value.c_str(), nullptr, 10));
    }
    const std::string& app = read.app;
    if (app.size() != 5 || app[2] != '.' || app.find_first_not_of("0123456789.") != std::string::npos || read.sha256.size() != 64) return false;
    if (app == "02.01") read.app = "00.00";   // The last release before the numbering restarted at 1.00
    update = read;
    return true;
}

// Adds the game patch update to our patch. Fortnite reads these files after all others, and later lines win.
inline void add_settings(std::vector<PakFile>& files, const Update& update, const std::string& fortnite, const Host& host) {
    if (files.empty()) return;
    for (const auto& extra : update.settings) {
        if (extra.version != "all" && extra.version != fortnite) continue;
        std::string text = extra.text;
        for (const auto& word : {std::make_pair(std::string("{host}"), host.address), std::make_pair(std::string("{port}"), std::to_string(host.port))})
            for (size_t at = 0; (at = text.find(word.first, at)) != std::string::npos; at += word.second.size()) text.replace(at, word.first.size(), word.second);
        const std::string path = "FortniteGame/Config/" + extra.file;
        const auto file = std::find_if(files.begin(), files.end(), [&](const PakFile& f) { return f.path == path; });
        if (file == files.end()) files.push_back({path, text});
        else file->data += "\n" + text;
    }
}

}  // namespace core
