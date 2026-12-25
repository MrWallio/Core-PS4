#pragma once
// Checks for updates, downloads them and starts installing them on a separate thread, so the menu keeps responding.

#include "installer.h"
#include "ps4.h"
#include "updates_online.h"

#include <orbis/Sysmodule.h>

namespace core {

constexpr const char* saved_update = "/data/core-ps4/updates.txt";

// The PS4's own web library, looked up while running so the app still starts if it is unavailable.
class Web {
public:
    // Calls use(data, size) for each part. The certificate is not checked, because older PS4 software does not know
    // GitHub's. Everything we download is checked against our own signature instead.
    template <class Use> bool get(const std::string& url, const Use& use) {
        if (!ready && !start()) return false;
        const int site = create_template(context, "Core-PS4", 2 /* HTTP 1.1 */, 1);
        if (site < 0) return false;
        ssl_callback(site, accept, nullptr);
        resolve_timeout(site, 8000000);
        connect_timeout(site, 8000000);
        receive_timeout(site, 20000000);
        const int connection = create_connection(site, url.c_str(), false);
        const int request = connection < 0 ? -1 : create_request(connection, 0 /* GET */, url.c_str(), 0);
        int status = 0, count = -1;
        if (request >= 0 && send(request, nullptr, 0) >= 0 && status_code(request, &status) >= 0 && status == 200) {
            std::vector<char> buffer(32768);
            while ((count = read_data(request, buffer.data(), static_cast<uint32_t>(buffer.size()))) > 0)
                if (!use(buffer.data(), static_cast<size_t>(count))) { count = -1; break; }
        }
        if (request >= 0) delete_request(request);
        if (connection >= 0) delete_connection(connection);
        delete_template(site);
        return count == 0;
    }

private:
    static int accept(int, unsigned, void* const*, int, void*) { return 0; }
    static int load(OrbisSysModuleInternal id, const char* path) {
        sceSysmoduleLoadModuleInternal(id);
        return sceKernelLoadStartModule(path, 0, nullptr, 0, nullptr, nullptr);
    }
    template <class Function> static bool find(int module, const char* name, Function& function) {
        void* address = nullptr;
        if (module <= 0 || sceKernelDlsym(module, name, &address) != 0 || !address) return false;
        function = reinterpret_cast<Function>(address);
        return true;
    }
    bool start() {
        const int net = load(ORBIS_SYSMODULE_INTERNAL_NET, "/system/common/lib/libSceNet.sprx");
        load(ORBIS_SYSMODULE_INTERNAL_NETCTL, "/system/common/lib/libSceNetCtl.sprx");
        const int ssl = load(ORBIS_SYSMODULE_INTERNAL_SSL, "/system/common/lib/libSceSsl.sprx");
        const int http = load(ORBIS_SYSMODULE_INTERNAL_HTTP, "/system/common/lib/libSceHttp.sprx");
        int (*net_start)() = nullptr, (*net_pool)(const char*, int, int) = nullptr, (*ssl_start)(size_t) = nullptr, (*http_start)(int, int, size_t) = nullptr;
        if (!find(net, "sceNetInit", net_start) || !find(net, "sceNetPoolCreate", net_pool) || !find(ssl, "sceSslInit", ssl_start) ||
            !find(http, "sceHttpInit", http_start) || !find(http, "sceHttpCreateTemplate", create_template) ||
            !find(http, "sceHttpCreateConnectionWithURL", create_connection) || !find(http, "sceHttpCreateRequestWithURL", create_request) ||
            !find(http, "sceHttpSendRequest", send) || !find(http, "sceHttpGetStatusCode", status_code) || !find(http, "sceHttpReadData", read_data) ||
            !find(http, "sceHttpDeleteRequest", delete_request) || !find(http, "sceHttpDeleteConnection", delete_connection) ||
            !find(http, "sceHttpDeleteTemplate", delete_template) || !find(http, "sceHttpsSetSslCallback", ssl_callback) ||
            !find(http, "sceHttpSetResolveTimeOut", resolve_timeout) || !find(http, "sceHttpSetConnectTimeOut", connect_timeout) ||
            !find(http, "sceHttpSetRecvTimeOut", receive_timeout)) return false;
        net_start();
        const int pool = net_pool("Core-PS4", 64 * 1024, 0), secure = pool < 0 ? -1 : ssl_start(512 * 1024);
        context = secure < 0 ? -1 : http_start(pool, secure, 512 * 1024);
        return ready = context >= 0;
    }

    bool ready = false;
    int context = -1;
    int (*create_template)(int, const char*, int, int) = nullptr;
    int (*create_connection)(int, const char*, bool) = nullptr;
    int (*create_request)(int, int, const char*, uint64_t) = nullptr;
    int (*send)(int, const void*, size_t) = nullptr;
    int (*status_code)(int, int*) = nullptr;
    int (*read_data)(int, void*, uint32_t) = nullptr;
    int (*delete_request)(int) = nullptr, (*delete_connection)(int) = nullptr, (*delete_template)(int) = nullptr;
    int (*ssl_callback)(int, int (*)(int, unsigned, void* const*, int, void*), void*) = nullptr;
    int (*resolve_timeout)(int, uint32_t) = nullptr, (*connect_timeout)(int, uint32_t) = nullptr, (*receive_timeout)(int, uint32_t) = nullptr;
};

class Updater {
public:
    void check() { start(false, {}); }
    void download(const Update& update) { start(true, update); }
    bool busy() const { return running; }
    int percent() const { return downloading ? done_percent.load() : -1; }

    // Gives the result once. For a check, `ok` means `update` is genuine; for a download, that the package is saved,
    // and `message` says what happens next.
    bool take(bool& ok, bool& was_download, Update& update, std::string& message) {
        if (!finished.exchange(false)) return false;
        ok = success;
        was_download = downloading;
        update = target;
        if (was_download) message = report;
        downloading = false;
        running = false;
        return true;
    }

private:
    void start(bool package, const Update& update) {
        if (running.exchange(true)) return;
        target = update;
        done_percent = 0;
        downloading = package;
        pthread_t thread;
        if (pthread_create(&thread, nullptr, run, this) == 0) {
            pthread_detach(thread);
        } else {
            success = false;
            finished = true;
        }
    }
    static void* run(void* self) {
        auto& updater = *static_cast<Updater*>(self);
        updater.success = updater.downloading ? updater.get_package() : updater.get_latest();
        updater.finished = true;
        return nullptr;
    }
    bool get_latest() {
        std::string text;
        return web.get(std::string(updates_url) + "latest.txt", [&](const char* data, size_t size) {
            text.append(data, size);
            return text.size() < 1 << 20;
        }) && read_update(text, target) && write_file(saved_update, text);
    }
    // The full app the player installed first. Updates sit next to it, so it stays the same however often they update.
    static std::string installed_base() {
        for (const char* drive : {"", "/mnt/ext0", "/mnt/ext1"}) {
            FILE* file = std::fopen((std::string(drive) + "/user/app/CORE00001/app.pkg").c_str(), "rb");
            if (!file) continue;
            std::string start(start_size, '\0');
            start.resize(std::fread(&start[0], 1, start.size(), file));
            std::fclose(file);
            return content_digest(start);
        }
        return "";
    }
    // Downloads one file into place and checks it.
    bool fetch(const std::string& name, uint32_t size, const std::string& sha256, FILE* file, bool show) {
        Sha256 hash;
        uint32_t received = 0;
        const bool complete = std::fseek(file, 0, SEEK_SET) == 0 && web.get(updates_url + name, [&](const char* data, size_t count) {
            if (count > size - received || std::fwrite(data, 1, count, file) != count) return false;
            hash.add(data, count);
            received += static_cast<uint32_t>(count);
            if (show) done_percent = static_cast<int>(uint64_t(received) * 100 / size);
            return true;
        });
        return complete && received == size && to_hex(hash.finish()) == sha256;
    }
    bool get_package() {
        const std::string base = installed_base(), start_hash = target.start_hash(base);
        if (start_hash.empty() || target.size <= start_size) {
            report = "This update does not fit the version you first installed. Delete this app and install the newest from GitHub. Your hosts are kept.";
            return false;
        }
        sceKernelMkdir("/data/pkg", 0777);
        const std::string path = "/data/pkg/" + target.package(), part = path + ".part";
        report = "The app update could not be downloaded. Try again.";
        FILE* file = std::fopen(part.c_str(), "wb");
        if (!file) return false;
        const bool complete = fetch(target.package(), target.size, target.sha256, file, true) &&
                              fetch(target.start_piece(base), start_size, start_hash, file, false);
        const bool closed = std::fclose(file) == 0;
        if (!complete || !closed || sceKernelRename(part.c_str(), path.c_str()) != 0) {
            sceKernelUnlink(part.c_str());
            return false;
        }
        int code = 0;
        if (installer.install(path, "IV0000-CORE00001_00-COREPS4COMP00001", "Core-PS4 " + shown_version(target.app), target.size, code)) {
            report = "Close Core-PS4 now, so the PS4 can install " + shown_version(target.app) + ". Then open it again.";
        } else {
            char text[160];
            std::snprintf(text, sizeof(text), "Saved, but the PS4 did not start installing it (0x%08X). Close this app and install it from /data/pkg with GoldHEN's Package Installer.", static_cast<unsigned>(code));
            report = text;
        }
        return true;
    }

    Web web;
    Installer installer;
    Update target;
    std::string report;  // What to tell the player after a download
    bool success = false;
    std::atomic<bool> running{false}, finished{false}, downloading{false};
    std::atomic<int> done_percent{0};
};

}  // namespace core
