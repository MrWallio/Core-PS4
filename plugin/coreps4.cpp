// Core-PS4's GoldHEN plugin. GoldHEN loads it into Fortnite as the game starts, and it makes the changes in store_patch.h.

#include "../src/store_patch.h"

#include <orbis/libkernel.h>

#define EXPORT extern "C" __attribute__((visibility("default")))

EXPORT const char* g_pluginName = "coreps4";
EXPORT const char* g_pluginDesc = "Shows the backend's V-Bucks packs in Fortnite's store";
EXPORT const char* g_pluginAuth = "MrWallio";
EXPORT uint32_t g_pluginVersion = 0x00000100;

namespace {

// GoldHEN adds system call 500 to the PS4. Its command 5 copies memory in the current game, including read-only program code.
struct __attribute__((packed)) MemoryCopy {
    uint64_t address;
    void* data;
    uint64_t length;
    uint64_t write;
};

long goldhen(uint64_t command, void* data) {
    long result = 500;
    register void* unused __asm__("r10") = nullptr;
    __asm__ volatile("syscall" : "+a"(result), "+D"(command), "+S"(data), "+r"(unused)
                     : : "rcx", "r11", "rdx", "r8", "r9", "cc", "memory");
    return result;
}

void say(const char* text) { sceKernelDebugOutText(0, text); }

void turn_on_packs() {
    static bool done = false;
    if (done) return;
    done = true;
    OrbisKernelModule modules[128];
    size_t count = 0;
    OrbisKernelModuleInfo game;
    game.size = sizeof(game);
    // The game itself is always the first module.
    if (sceKernelGetModuleList(modules, 128, &count) != 0 || count == 0 || sceKernelGetModuleInfo(modules[0], &game) != 0 ||
        game.segmentCount == 0) {
        say("[Core-PS4] The game's program was not found, so the store was left alone.\n");
        return;
    }
    const uint64_t start = reinterpret_cast<uint64_t>(game.segmentInfo[0].address);
    const uint64_t size = game.segmentInfo[0].size;
    const auto inside = [&](uint32_t at) { return at + sizeof(uint32_t) <= size; };
    const auto read = [&](uint32_t at, uint32_t& value) {
        if (!inside(at)) return false;
        value = *reinterpret_cast<const volatile uint32_t*>(start + at);
        return true;
    };
    const auto write = [&](uint32_t at, uint32_t value) {
        MemoryCopy copy{start + at, &value, sizeof(value), 1};
        return inside(at) && (goldhen(5, &copy), true);  // patch_store reads it back to see if it worked
    };
    switch (core::patch_store(read, write)) {
        case core::StorePatch::applied: say("[Core-PS4] V-Bucks packs are on.\n"); break;
        case core::StorePatch::wrong_game: say("[Core-PS4] This is not Fortnite 4.1, so the store was left alone.\n"); break;
        case core::StorePatch::failed: say("[Core-PS4] The store could not be changed, so it was put back.\n"); break;
    }
}

}  // namespace

// GoldHEN's loader only starts the module, which runs _init. Newer loaders also call plugin_load.
EXPORT int _init(size_t, const void*) { turn_on_packs(); return 0; }
EXPORT int _fini(size_t, const void*) { return 0; }
EXPORT int plugin_load(int, const char**) { turn_on_packs(); return 0; }
EXPORT int plugin_unload(int, const char**) { return 0; }

// Every PS4 module carries this block: its size, a fixed number that marks it, and the PS4 software it was made for (4.50).
extern "C" __attribute__((used, visibility("hidden"), section(".data.sce_module_param")))
uint64_t module_param[] = {0x18, 0x13C13F4BF, 0x4508101};
