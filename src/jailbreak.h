#pragma once
// Finds out whether GoldHEN is running. AFR asks GoldHEN which game it is in, so it cannot work without it.

#include <cstdint>
#include <orbis/libkernel.h>

namespace core {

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

}  // namespace core
