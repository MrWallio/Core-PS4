#pragma once
// The PS4's own web page window, which opens over a running app. Shared by the app (the admin panel) and the plugin (Fortnite's
// checkout). Worked out from Fortnite 4.1, which contains Epic's own use of it.

#include <cstddef>
#include <cstdint>

namespace core {

constexpr uint16_t web_page_module = 0xAB;
constexpr const char* checkout_file = "/data/core-ps4/checkout.txt";  // Holds the backend's address, "http://1.2.3.4:5595"

// The PS4's functions. The app and the plugin find them in different ways.
struct WebPageService {
    int (*load)(uint16_t module) = nullptr;
    int (*start_dialogs)() = nullptr;
    int (*initialize)() = nullptr;
    int (*terminate)() = nullptr;
    int (*open)(const void* options) = nullptr;
    int (*update)() = nullptr;
    int (*close)() = nullptr;
    bool ready() const { return load && start_dialogs && initialize && terminate && open && update && close; }
};

struct WebPageOptions {
    uint64_t base_size;
    uint8_t reserved[36];
    uint32_t magic;  // Depends on where this is in memory
    uint64_t size;
    int32_t mode, user;
    const char* address;
    const void* callback;
    uint8_t rest[0x148 - 0x50];
};
static_assert(sizeof(WebPageOptions) == 0x148 && offsetof(WebPageOptions, magic) == 0x2c && offsetof(WebPageOptions, address) == 0x40, "The PS4 expects exactly this layout");

struct WebPageCallback {
    uint64_t size;
    uint32_t type, unused;
    const char* address;
    uint8_t rest[0x20];
};
static_assert(sizeof(WebPageCallback) == 0x38, "The PS4 expects exactly this layout");

class WebPage {
public:
    // The page closes by itself when it goes to `closes_at`, if given. Both texts must stay in memory until it has closed.
    bool open(const WebPageService& with, int user, const char* address, const char* closes_at = nullptr) {
        if (showing || !with.ready()) return false;
        service = with;
        service.load(web_page_module);
        service.start_dialogs();  // Fails harmlessly if the app already did this
        int code = service.initialize();
        if (static_cast<uint32_t>(code) == already_started) {
            service.terminate();
            code = service.initialize();
        }
        if (code < 0) return false;
        options = {};
        options.base_size = 0x30;
        options.magic = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&options)) + 0xC0D1A109u;
        options.size = sizeof(options);
        options.mode = 1;  // The PS4's standard window
        options.user = user;
        options.address = address;
        if (closes_at) {
            callback = {};
            callback.size = sizeof(callback);
            callback.type = 1;
            callback.address = closes_at;
            options.callback = &callback;
        }
        if (service.open(&options) < 0) {
            service.terminate();
            return false;
        }
        showing = true;
        return true;
    }

    // Call this again and again. Returns false once the page is closed.
    bool is_open() {
        if (!showing) return false;
        const int status = service.update();
        if (status >= 0 && status != finished) return true;
        service.terminate();
        return showing = false;
    }

    void close() { if (showing) service.close(); }

private:
    static constexpr uint32_t already_started = 0x80B80004;
    static constexpr int finished = 3;
    WebPageService service;
    WebPageOptions options{};
    WebPageCallback callback{};
    bool showing = false;
};

// The addresses of one checkout: the page, and where it goes when the player has pressed "Complete purchase".
struct Checkout {
    char page[400], done[80];
};

// `host` is the text of checkout_file. `store_id` is the pack's ID as the game holds it, which only Core's packs begin with "core_".
// Returns false for anything unexpected, and the pack is then bought without a page.
inline bool make_checkout(const char* host, size_t host_size, const char16_t* store_id, int length, Checkout& out) {
    while (host_size > 0 && host[host_size - 1] <= ' ') --host_size;
    constexpr char start[] = "http://";
    if (host_size < 14 || host_size > 32 || !store_id || length < 8 || length > 256) return false;
    for (size_t i = 0; i < host_size; ++i) {
        const char c = host[i];
        if (i < 7 ? c != start[i] : !((c >= '0' && c <= '9') || c == '.' || c == ':')) return false;
    }
    size_t at = 0;
    const auto add = [&](char* to, const char* text, size_t count) { for (size_t i = 0; i < count; ++i) to[at++] = text[i]; };
    constexpr char done[] = "/purchase/done", page[] = "/purchase/console?offers=", ours[] = "core_";
    add(out.done, host, host_size);
    add(out.done, done, sizeof(done));
    at = 0;
    add(out.page, host, host_size);
    add(out.page, page, sizeof(page) - 1);
    if (store_id[length - 1] == 0) --length;
    for (int i = 0; i < length; ++i) {
        const char16_t c = store_id[i];
        const bool plain = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '_' || c == '-';
        if (!plain || (i < 5 && c != static_cast<char16_t>(ours[i]))) return false;
        out.page[at++] = static_cast<char>(c);
    }
    out.page[at] = 0;
    return true;
}

}  // namespace core
