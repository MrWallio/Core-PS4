#pragma once
// Everything that touches the console: files, permissions, installing the patch, launching, and the connection test.

#include "browser.h"
#include "games.h"
#include "goldhen.h"
#include "settings.h"
#include "updates.h"

#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <netinet/in.h>
#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>
#include <pthread.h>
#include <sys/socket.h>
#include <type_traits>
#include <unistd.h>

#include "libjbc.h"

namespace core {

constexpr const char* settings_path = "/data/core-ps4/settings.ini";
constexpr const char* goldhen_config = "/data/GoldHEN/config.ini";
constexpr const char* goldhen_plugins = "/data/GoldHEN/plugins.ini";

// This empty file records that Core-PS4 turned on AFR for a game, so Purge only turns it off then.
inline std::string redirector_marker(const std::string& id) { return "/data/core-ps4/turned-on-afr-" + id; }

// Holds the version the PS4 had recorded before v02.01 or v1.00 changed it.
inline std::string updates_marker(const std::string& id) { return "/data/core-ps4/blocked-updates-" + id; }
constexpr const char* app_list = "/system_data/priv/mms/app.db";

// Fortnite looks for paks in engine/content/paks as well as its own folder. Vanilla has no such folder, so AFR
// can supply it without hiding a real one. "_9_p" gives our files priority over the originals.
inline std::string redirect_folder(const std::string& id) { return "/data/GoldHEN/AFR/" + id; }
inline std::string pak_path(const std::string& id) { return redirect_folder(id) + "/engine/content/paks/coreps4_9_p.pak"; }

inline bool read_file(const char* path, std::string& data, size_t limit = 32 << 20) {
    FILE* file = std::fopen(path, "rb");
    if (!file) return false;
    std::string read;
    char buffer[16384];
    size_t count;
    while ((count = std::fread(buffer, 1, sizeof(buffer), file)) > 0 && read.size() <= limit) read.append(buffer, count);
    const bool ok = !std::ferror(file) && read.size() <= limit;
    std::fclose(file);
    if (ok) data.swap(read);
    return ok;
}

// Writes a temporary file, reads it back, then swaps it in, so a failed write never leaves half a file.
inline bool write_file(const char* path, const std::string& data) {
    const std::string temporary = std::string(path) + ".tmp";
    FILE* file = std::fopen(temporary.c_str(), "wb");
    if (!file) return false;
    const bool written = std::fwrite(data.data(), 1, data.size(), file) == data.size();
    const bool closed = std::fclose(file) == 0;
    std::string check;
    if (written && closed && read_file(temporary.c_str(), check) && check == data &&
        sceKernelRename(temporary.c_str(), path) == 0) return true;
    sceKernelUnlink(temporary.c_str());
    return false;
}

inline bool folder_exists(const char* path) {
    const int folder = sceKernelOpen(path, 0x20000, 0)  /* O_DIRECTORY */;
    if (folder < 0) return false;
    sceKernelClose(folder);
    return true;
}

// Asks GoldHEN's kernel hook for full permissions. Needed to read installed game details and to launch a game.
inline bool raise_permissions() {
    jbc_cred credentials;
    return jbc_get_cred(&credentials) == 0 && jbc_jailbreak_cred(&credentials) == 0 &&
           jbc_set_cred(&credentials) == 0;
}

inline bool file_exists(const std::string& path) {
    FILE* file = std::fopen(path.c_str(), "rb");
    if (file) std::fclose(file);
    return file != nullptr;
}

inline std::vector<std::string> list_folder(const char* path) {
    std::vector<std::string> names;
    const int folder = sceKernelOpen(path, 0x20000, 0);
    if (folder < 0) return names;
    alignas(8) char buffer[16384];
    int size;
    while ((size = sceKernelGetdents(folder, buffer, sizeof(buffer))) > 0) {
        // Each entry: 4-byte file number, 2-byte entry length, 1-byte type, 1-byte name length, name
        for (int at = 0; at + 8 <= size;) {
            uint16_t length;
            std::memcpy(&length, buffer + at + 4, sizeof(length));
            const auto name_length = static_cast<uint8_t>(buffer[at + 7]);
            if (length < 8 + name_length || at + length > size) break;
            names.emplace_back(buffer + at + 8, name_length);
            at += length;
        }
    }
    sceKernelClose(folder);
    return names;
}

// The installed package names the Fortnite version. An update replaces what the original package says.
inline std::string read_fortnite_version(const Game& game) {
    for (const char* drive : {"", "/mnt/ext0", "/mnt/ext1"}) {
        for (const char* kind : {"patch/", "app/"}) {
            const std::string folder = std::string(drive) + "/user/" + kind + game.id;
            FILE* file = std::fopen((folder + (kind[0] == 'p' ? "/patch.pkg" : "/app.pkg")).c_str(), "rb");
            if (!file) continue;
            const std::string updates = package_updates([&](uint32_t offset, uint32_t size) {
                std::string data(size, '\0');
                const bool found = std::fseek(file, static_cast<long>(offset), SEEK_SET) == 0;
                data.resize(found ? std::fread(&data[0], 1, size, file) : 0);
                return data;
            });
            std::fclose(file);
            const std::string version = fortnite_version(updates, game.version);
            if (!version.empty()) return version;
        }
    }
    return game.version == "01.59" ? "4.1" : "";
}

inline std::vector<Game> find_games() {
    std::vector<Game> games;
    for (const char* storage : {"/user/app", "/mnt/ext0/user/app", "/mnt/ext1/user/app"}) {
        for (const auto& id : list_folder(storage)) {
            const bool known = std::any_of(games.begin(), games.end(), [&](const Game& game) { return game.id == id; });
            if (known || !core_poc::valid_ps4_title_id(id.c_str()) || id == "CORE00001") continue;
            for (const char* details : {"/system_data/priv/appmeta/", "/system_data/priv/appmeta/external/"}) {
                std::string sfo;
                Game game;
                if (!read_file((details + id + "/param.sfo").c_str(), sfo) || !read_game(sfo, id, game)) continue;
                if (game.is_fortnite()) game.fortnite = read_fortnite_version(game);
                games.push_back(game);
                break;
            }
        }
    }
    sort_games(games);
    return games;
}

struct Result {
    bool ok;
    std::string message;
};

inline bool backup_once(const char* path, const std::string& data) {
    const std::string backup = std::string(path) + ".core-backup";
    std::string existing;
    return read_file(backup.c_str(), existing) || write_file(backup.c_str(), data);
}

// Changes the version in the PS4's app list. "before" receives the version it had.
inline bool record_version(const std::string& id, const std::string& version, std::string& before) {
    std::string db, journal, check;
    read_file((std::string(app_list) + "-journal").c_str(), journal);
    if (change_in_progress(journal) || !read_file(app_list, db)) return false;
    const Edits edits = version_edits(db, id, version, before);
    if (edits.empty()) return before == version;
    if (!backup_once(("/data/core-ps4/app.db-" + id).c_str(), db)) return false;
    FILE* file = std::fopen(app_list, "r+b");
    if (!file) return false;
    bool ok = true;
    for (const auto& edit : edits)
        ok = ok && std::fseek(file, static_cast<long>(edit.first), SEEK_SET) == 0 &&
             std::fwrite(edit.second.data(), 1, edit.second.size(), file) == edit.second.size();
    ok = std::fclose(file) == 0 && ok;
    std::string now;
    return ok && read_file(app_list, check) && version_edits(check, id, version, now).empty() && now == version;
}

// Undoes the update block of v02.01 and v1.00, which stopped the game from starting.
inline bool restore_version(const std::string& id) {
    std::string original, db, now;
    if (!file_exists(updates_marker(id))) return true;
    if (!read_file(updates_marker(id).c_str(), original) || !read_file(app_list, db)) return false;
    version_edits(db, id, original, now);
    // If the PS4 rebuilt its list or the game was reinstalled, there is nothing to put back.
    if (now == blocked_version && !record_version(id, original, now)) return false;
    return sceKernelUnlink(updates_marker(id).c_str()) == 0;
}

constexpr const char* loader_off = "GoldHEN's Plugins Loader is off. Close Core-PS4, turn on Enable Plugins Loader, then reopen.";

inline bool plugin_loader_on() {
    std::string config;
    return read_file(goldhen_config, config) && plugin_loader_on(config);
}

// "pak" holds our game files, "plugin" is coreps4.prx and "checkout" is the address of the checkout page's backend, or empty.
inline Result apply_patch(const std::string& pak, const std::string& plugin, const std::string& id, const std::string& checkout) {
    if (pak.empty()) return {false, "The patch could not be built. Check the host address."};
    // A redirected copy of this folder would hide the game's own paks and stop it from starting.
    if (folder_exists((redirect_folder(id) + "/fortnitegame/content/paks").c_str()))
        return {false, "Remove the old AFR fortnitegame folder first. It hides the game's files."};
    std::string plugins;
    if (!folder_exists("/data/GoldHEN")) return {false, "GoldHEN was not found. Load GoldHEN, then try again."};
    if (!file_exists(afr_plugin)) return {false, "GoldHEN's afr.prx plugin is missing. The guide shows how to add it."};
    if (!plugin_loader_on()) return {false, loader_off};
    if (!read_file(goldhen_plugins, plugins) && file_exists(goldhen_plugins))
        return {false, "GoldHEN's plugins.ini could not be read."};

    if (!restore_version(id)) return {false, "The game's version could not be put back. Restart the PS4 and try again."};
    std::string new_plugins = plugins, installed;
    set_plugin(new_plugins, afr_plugin, id, true);
    const bool afr_was_off = new_plugins != plugins;
    set_plugin(new_plugins, store_plugin, id, true);
    sceKernelMkdir("/data/GoldHEN/AFR", 0777);
    for (const char* folder : {"", "/engine", "/engine/content", "/engine/content/paks"})
        sceKernelMkdir((redirect_folder(id) + folder).c_str(), 0777);
    if (!write_file(pak_path(id).c_str(), pak)) return {false, "The patch file could not be saved."};
    if ((!read_file(store_plugin, installed) || installed != plugin) && !write_file(store_plugin, plugin))
        return {false, "Core-PS4's store plugin could not be saved."};
    // The PS4 only loads a plugin whose file is allowed to run, and new files are not. Done every time, to repair v1.02's.
    if (sceKernelChmod(store_plugin, 0777) != 0) return {false, "Core-PS4's store plugin could not be allowed to run."};
    if (checkout.empty() ? file_exists(checkout_file) && sceKernelUnlink(checkout_file) != 0 : !write_file(checkout_file, checkout))
        return {false, "The checkout page's setting could not be saved."};
    if (new_plugins != plugins && (!backup_once(goldhen_plugins, plugins) ||
        (afr_was_off && !write_file(redirector_marker(id).c_str(), "")) || !write_file(goldhen_plugins, new_plugins)))
        return {false, "GoldHEN's plugins.ini could not be updated."};
    return {true, "Applied. Open Fortnite."};
}

inline Result remove_patch(const std::string& id) {
    if (file_exists(pak_path(id)) && sceKernelUnlink(pak_path(id).c_str()) != 0)
        return {false, "The patch file could not be removed."};
    for (const char* folder : {"/engine/content/paks", "/engine/content", "/engine", ""})
        sceKernelRmdir((redirect_folder(id) + folder).c_str());  // Only removes empty folders

    if (!restore_version(id)) return {false, "The patch is gone, but the game's version could not be put back. Try again."};
    std::string plugins;
    if (!read_file(goldhen_plugins, plugins)) {
        if (file_exists(goldhen_plugins)) return {false, "The patch is gone, but plugins.ini could not be read."};
    } else {
        std::string new_plugins = plugins;
        if (file_exists(redirector_marker(id))) set_plugin(new_plugins, afr_plugin, id, false);
        remove_plugin(new_plugins, store_plugin, id);
        if (new_plugins != plugins && !write_file(goldhen_plugins, new_plugins))
            return {false, "The patch is gone, but plugins.ini could not be updated."};
        // Another patched game may still use our plugin.
        if (new_plugins.find(store_plugin) == std::string::npos) {
            sceKernelUnlink(store_plugin);
            sceKernelUnlink(checkout_file);
        }
    }
    sceKernelUnlink(redirector_marker(id).c_str());
    return {true, "Modifications purged. This game is back to vanilla."};
}

// The PS4's own function for starting a game. It gets itself ready when its library loads.
struct LaunchService {
    int32_t (*launch)(const char*, const char**, LncAppParam*) = nullptr;
    int problem = 0;

    // sceLncUtilLaunchApp does the same job, but it is in a side section of the library, and sceKernelDlsym only looks in
    // the main one. That is why v1.00 and v1.01 never found it (0x80020003).
    void find() {
        if (launch) return;
        std::vector<OrbisKernelModule> modules(256);
        size_t count = 0;
        if (sceKernelGetModuleList(modules.data(), modules.size(), &count) != 0) count = 0;
        modules.resize(std::min(count, modules.size()));
        const int loaded = sceKernelLoadStartModule("/system/common/lib/libSceSystemService.sprx", 0, nullptr, 0, nullptr, nullptr);
        problem = loaded;
        if (loaded > 0) modules.insert(modules.begin(), loaded);
        for (const OrbisKernelModule module : modules) {
            void* found = nullptr;
            const int code = sceKernelDlsym(module, "sceSystemServiceLaunchApp", &found);
            if (loaded > 0 && module == modules.front()) problem = code;
            if (code != 0 || !found) continue;
            launch = reinterpret_cast<decltype(launch)>(found);
            return;
        }
    }
};

inline std::string launch_game(const LaunchService& service, const std::string& id) {
    char message[96];
    if (!service.launch) {
        std::snprintf(message, sizeof(message), "Applied, but Core-PS4 cannot start games (0x%08X). Open Fortnite from Home.", static_cast<unsigned>(service.problem));
        return message;
    }
    int32_t user = -1;
    if (sceUserServiceGetForegroundUser(&user) != 0) return "Applied, but no user is signed in. Open Fortnite from Home.";
    LncAppParam options{};
    options.size = sizeof(options);
    options.user_id = static_cast<uint32_t>(user);
    options.LaunchAppCheck_flag = LaunchApp_SkipSystemUpdate;
    const int32_t code = service.launch(id.c_str(), nullptr, &options);
    if (code >= 0) return "Starting Fortnite...";
    if (static_cast<uint32_t>(code) == 0x80940010) return "Applied. Fortnite was not started, because you cancelled.";
    std::snprintf(message, sizeof(message), "Applied, but launch failed (0x%08X). Open Fortnite from Home.", static_cast<unsigned>(code));
    return message;
}

// The PS4's web page window for this app. Looked up by name, so the app still starts on a PS4 without it.
inline WebPageService find_web_page() {
    WebPageService service;
    sceSysmoduleLoadModule(static_cast<decltype(ORBIS_SYSMODULE_IME_DIALOG)>(web_page_module));
    std::vector<OrbisKernelModule> modules(256);
    size_t count = 0;
    if (sceKernelGetModuleList(modules.data(), modules.size(), &count) != 0) return service;
    modules.resize(std::min(count, modules.size()));
    const auto find = [&](const char* name, auto& function) {
        for (const OrbisKernelModule module : modules) {
            void* found = nullptr;
            if (sceKernelDlsym(module, name, &found) != 0 || !found) continue;
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(found);
            return;
        }
    };
    service.load = [](uint16_t) { return 0; };  // Done above
    service.start_dialogs = [] { return 0; };   // The keyboard did this
    find("sceWebBrowserDialogInitialize", service.initialize);
    find("sceWebBrowserDialogTerminate", service.terminate);
    find("sceWebBrowserDialogOpen", service.open);
    find("sceWebBrowserDialogUpdateStatus", service.update);
    find("sceWebBrowserDialogClose", service.close);
    return service;
}

// Asks the host for Core-Backend's status page on a separate thread, so the menu keeps responding.
// "pro" on a PS4 Pro ("Neo" is Sony's name for it), else "ps4".
inline std::string console_kind() { return sceKernelHasNeoMode() == 1 ? "pro" : "ps4"; }

class ConnectionTest {
public:
    void start(const Host& host) {
        if (running.exchange(true)) return;
        target = host;
        pthread_t thread;
        if (pthread_create(&thread, nullptr, run, this) == 0) {
            pthread_detach(thread);
        } else {
            text = "The connection test could not start.";
            running = false;
            finished = true;
        }
    }
    bool busy() const { return running; }
    bool take(std::string& message) {
        if (!finished.exchange(false)) return false;
        message = text;
        return true;
    }

private:
    static void* run(void* self) {
        auto& test = *static_cast<ConnectionTest*>(self);
        test.text = test.check();
        test.running = false;
        test.finished = true;
        return nullptr;
    }
    std::string check() const {
        const std::string where = target.address + ":" + std::to_string(target.port);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(static_cast<uint16_t>(target.port));
        address.sin_addr.s_addr = inet_addr(target.address.c_str());
        const int connection = socket(AF_INET, SOCK_STREAM, 0);
        if (connection < 0) return "The PS4 could not open a network connection.";
        std::string message = "No answer from " + where + ". Check the address, backend and firewall.";
        if (connect(connection, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
            const std::string request = "GET /core/api/status HTTP/1.1\r\nHost: " + where + "\r\nConnection: close\r\n\r\n";
            char reply[13] = {};
            size_t size = 0;
            ssize_t count = 0;
            if (write(connection, request.data(), request.size()) == static_cast<ssize_t>(request.size())) {
                while (size < 12 && (count = read(connection, reply + size, 12 - size)) > 0) size += count;
            }
            message = size == 12 && std::strncmp(reply, "HTTP/1.", 7) == 0
                ? "Reached " + where + " (HTTP " + std::string(reply + 9, 3) + ")."
                : where + " accepted the connection but did not answer like a web server.";
        }
        close(connection);
        return message;
    }

    Host target;
    std::string text;
    std::atomic<bool> running{false}, finished{false};
};

}  // namespace core
