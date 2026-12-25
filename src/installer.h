#pragma once
// Installs an update package with the PS4's own background installer, the one game updates go through.

#include "ps4.h"

#include <orbis/Bgft.h>
#include <orbis/Sysmodule.h>

#include <cstdlib>

namespace core {

class Installer {
public:
    // Hands the package over and returns at once. The PS4 does the rest, as with a game update.
    // On failure, `code` is the PS4's error.
    bool install(const std::string& path, const std::string& content_id, const std::string& name, uint32_t size, int& code) {
        if (!ready && !start(code)) return false;
        int32_t user = -1;
        if ((code = sceUserServiceGetForegroundUser(&user)) != 0) return false;
        const std::string system_path = "/user" + path;  // The installer sees /data as /user/data
        OrbisBgftDownloadParamEx package{};
        package.params.userId = user;
        package.params.entitlementType = 5;
        package.params.id = content_id.c_str();
        package.params.contentUrl = system_path.c_str();
        package.params.contentExUrl = "";
        package.params.contentName = name.c_str();
        package.params.iconPath = "";
        package.params.skuId = "";
        package.params.option = ORBIS_BGFT_TASK_OPT_FORCE_UPDATE;
        package.params.playgoScenarioId = "0";
        package.params.releaseDate = "";
        package.params.packageType = "PS4GP";
        package.params.packageSubType = "";
        package.params.packageSize = size;
        OrbisBgftTaskId task = -1;
        if ((code = add(&package, &task)) != 0) return false;
        return (code = begin(task)) == 0;
    }

private:
    static int load(OrbisSysModuleInternal id, const char* path) {
        sceSysmoduleLoadModuleInternal(id);
        return sceKernelLoadStartModule(path, 0, nullptr, 0, nullptr, nullptr);
    }
    template <class Function> static bool find(int module, const char* name, Function& function, int& code) {
        void* address = nullptr;
        code = module <= 0 ? module : sceKernelDlsym(module, name, &address);
        function = reinterpret_cast<Function>(address);
        return module > 0 && code == 0 && address;
    }
    // Looked up while running, so the app still opens if the library is missing.
    bool start(int& code) {
        const int library = load(ORBIS_SYSMODULE_INTERNAL_BGFT, "/system/common/lib/libSceBgft.sprx");
        int (*initialize)(OrbisBgftInitParams*) = nullptr;
        if (!find(library, "sceBgftServiceIntInit", initialize, code) ||
            !find(library, "sceBgftServiceIntDownloadRegisterTaskByStorageEx", add, code) ||
            !find(library, "sceBgftServiceIntDownloadStartTask", begin, code)) return false;
        OrbisBgftInitParams memory{};
        memory.heapSize = 1 << 20;
        memory.heap = std::calloc(1, memory.heapSize);  // Used until the app closes
        code = memory.heap ? initialize(&memory) : -1;
        if (code != 0 && static_cast<uint32_t>(code) != 0x80990001 /* already started */) {
            std::free(memory.heap);
            return false;
        }
        return ready = true;
    }

    bool ready = false;
    int (*add)(OrbisBgftDownloadParamEx*, OrbisBgftTaskId*) = nullptr;
    int (*begin)(OrbisBgftTaskId) = nullptr;
};

}  // namespace core
