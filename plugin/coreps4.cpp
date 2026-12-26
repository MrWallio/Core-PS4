// Core-PS4's GoldHEN plugin. GoldHEN loads it into Fortnite as the game starts, and it makes the changes in store_patch.h.

#include "../src/browser.h"
#include "../src/store_patch.h"

#include <orbis/libkernel.h>

#define EXPORT extern "C" __attribute__((visibility("default")))

EXPORT const char* g_pluginName = "coreps4";
EXPORT const char* g_pluginDesc = "Shows the backend's V-Bucks packs and checkout in Fortnite's store";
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

int first_user(uint64_t start) {
    int user = -1;
    reinterpret_cast<int (*)(int*)>(start + core::game_functions.first_user)(&user);
    return user;
}

uint64_t game_start = 0;

}  // namespace

extern "C" {

// The compiler calls this to clear memory, and the kernel library has none.
__attribute__((visibility("hidden"))) void* memset(void* to, int value, size_t count) {
    void* at = to;
    __asm__ volatile("rep stosb" : "+D"(at), "+c"(count) : "a"(value) : "memory");
    return to;
}

__attribute__((visibility("hidden"))) uint64_t coreps4_continue = 0;

// Runs on the game's own thread, which waits here until the page is closed. Whether the pack was bought is the backend's to say:
// the game asks it for the pack afterwards either way, and it refuses if the player closed the page.
__attribute__((visibility("hidden"), used)) void coreps4_checkout(const uint8_t* offer) {
    static core::Checkout checkout;
    static core::WebPage page;
    char host[64];
    const int file = sceKernelOpen(core::checkout_file, 0, 0);
    if (file < 0) return;  // Turned off in the app
    const long size = sceKernelRead(file, host, sizeof(host));
    sceKernelClose(file);
    if (size <= 0 || !offer) return;
    // Where 4.1 keeps the offer's ID for Epic's store: a text and its length
    const auto* id = *reinterpret_cast<const char16_t* const*>(offer + 0x108);
    if (!core::make_checkout(host, static_cast<size_t>(size), id, *reinterpret_cast<const int*>(offer + 0x110), checkout)) return;

    const auto& f = core::game_functions;
    core::WebPageService service;
    const auto find = [](auto& function, uint32_t at) { function = reinterpret_cast<__remove_reference_t(decltype(function))>(game_start + at); };
    find(service.load, f.load);
    find(service.start_dialogs, f.start_dialogs);
    find(service.initialize, f.initialize);
    find(service.terminate, f.terminate);
    find(service.open, f.open);
    find(service.update, f.update);
    find(service.close, f.close);
    if (!page.open(service, first_user(game_start), checkout.page, checkout.done)) {
        say("[Core-PS4] The checkout page could not be opened, so the pack is bought without it.\n");
        return;
    }
    say("[Core-PS4] The checkout page is open.\n");
    constexpr int step = 20000, most = 180 * 50, extra = 10 * 50;  // Microseconds, then steps: 3 minutes, and 10 seconds to close
    for (int i = 0; page.is_open() && i < most + extra; ++i) {
        if (i == most) page.close();
        sceKernelUsleep(step);
    }
    say("[Core-PS4] The checkout page is closed.\n");
}

// The game jumps here instead of calling, so this puts back the two values it needs (rax and cl) and jumps on.
__attribute__((visibility("hidden"))) void coreps4_buying();
__asm__(R"(
    .text
    .hidden coreps4_buying
    .globl coreps4_buying
coreps4_buying:
    movq (%r15), %rax
    movq 0x30(%rax), %rdi
    vzeroupper
    callq coreps4_checkout
    movq (%r15), %rax
    movb 0x38(%rax), %cl
    jmpq *coreps4_continue(%rip)
)");

}  // extern "C"

namespace {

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
        case core::StorePatch::applied:
            say("[Core-PS4] V-Bucks packs are on.\n");
            game_start = start;
            coreps4_continue = start + core::buying_continues;
            if (core::patch_checkout(read, write, reinterpret_cast<uint64_t>(&coreps4_buying)) != core::StorePatch::applied)
                say("[Core-PS4] The checkout page could not be added. Packs are bought without it.\n");
            break;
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
