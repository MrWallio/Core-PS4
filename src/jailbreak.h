#pragma once
// Finds out what the console's jailbreak is doing right now, instead of guessing from its settings files.

#include <cstdint>
#include <cstring>
#include <orbis/libkernel.h>

namespace core {

struct Jailbreak {
    bool goldhen = false;        // GoldHEN answers. AFR asks it which game it is in, so AFR cannot work without it
    bool plugin_loader = false;  // Plugins load into apps, so nothing Core-PS4 changes needs a restart
};

#ifndef FAKE_PS4
extern "C" int _sigaction(int signal, const void* action, void* previous);  // libkernel's, not the C library's

// Returns the call's result, or -1 if it failed or does not exist.
inline long system_call(long number, long first, void* second) {
    long result = number;
    bool failed;
    __asm__ volatile("syscall" : "+a"(result), "=@ccc"(failed), "+S"(second) : "D"(first) : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory");
    return failed ? -1 : result;
}
#endif

// AFR's own question to GoldHEN: "which process is this?" Other jailbreaks do not know this system call.
inline bool goldhen_answers() {
    struct Action {
        uintptr_t handler;
        int32_t flags;
        uint32_t mask[4];
    };
    // The console closes an app that makes an unknown system call, unless the app ignores that signal.
    constexpr int unknown_call_signal = 12;
    constexpr uintptr_t do_nothing = 1;
    const Action ignore = {do_nothing, 0, {}};
    Action previous = {};
    if (_sigaction(unknown_call_signal, &ignore, &previous) != 0) return false;
    struct __attribute__((packed)) {
        int32_t process;
        char name[40], path[64], title_id[16], content_id[64], version[6];
        uint64_t base;
    } info = {};
    constexpr long goldhen_call = 500, process_info = 4;
    const bool answered = system_call(goldhen_call, process_info, &info) == 0;
    _sigaction(unknown_call_signal, &previous, nullptr);
    return answered;
}

// GoldHEN and PS4HEN start plugins by replacing the first bytes of _init_env, a libc function every app runs at
// start-up, with a jump to their loader. If that jump is in this app, games opened now will get it too.
inline bool plugin_loader_active() {
    OrbisKernelModule modules[256];
    size_t count = 0;
    if (sceKernelGetModuleList(modules, 256, &count) != 0) return false;
    for (size_t i = 0; i < count && i < 256; ++i) {
        OrbisKernelModuleInfo info = {};
        info.size = sizeof(info);
        constexpr int readable = 1;
        if (sceKernelGetModuleInfo(modules[i], &info) != 0 || std::strcmp(info.name, "libc.prx") != 0) continue;
        void* function = nullptr;
        if (!(info.segmentInfo[0].prot & readable) || sceKernelDlsym(modules[i], "_init_env", &function) != 0 || !function) return false;
        constexpr uint8_t jump[] = {0xFF, 0x25, 0, 0, 0, 0};
        return std::memcmp(function, jump, sizeof(jump)) == 0;
    }
    return false;
}

inline Jailbreak check_jailbreak() { return {goldhen_answers(), plugin_loader_active()}; }

}  // namespace core
