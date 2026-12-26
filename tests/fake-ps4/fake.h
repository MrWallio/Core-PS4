#pragma once
// Stands in for the PS4 so the real app code can run on Windows. SIM_ROOT is a folder that plays the console's
// storage. SIM_KEYS is the button script: U D L R X O S(quare) T(riangle) P (Options) press a button, [ and ] are L1 and R1, "." waits, "!" saves the screen.
// SIM_GOLDHEN=0 means GoldHEN is not running. SIM_FIND is when the launch function can be found: before (raising permissions), after or never.
// SIM_LAUNCH is the code the fake launch service returns. SIM_NET=0 makes the host unreachable.

#define FAKE_PS4
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace fake {
inline bool elevated = false;
inline std::string setting(const char* name, const char* fallback) { const char* v = std::getenv(name); return v ? v : fallback; }
inline std::string path(const char* p) { return setting("SIM_ROOT", "") + p; }
inline bool allowed(const char* p) {
    const std::string s = p;
    if (s.rfind("/app0/", 0) == 0) return !elevated;         // Sandbox folder disappears after raising permissions
    if (s.rfind("/system_data/", 0) == 0) return elevated;
    return true;
}
inline std::string keys = setting("SIM_KEYS", "!");
inline size_t key = 0;
inline bool released = true;
}  // namespace fake

namespace std {
inline FILE* fake_open(const char* p, const char* mode) { return fake::allowed(p) ? (fopen)(fake::path(p).c_str(), mode) : nullptr; }
}
inline FILE* open_page(const std::string& p) { return fopen(p.c_str(), "rb"); }
#define fopen fake_open

inline std::vector<std::string> open_folder;
inline int sceKernelMkdir(const char* p, int) { return CreateDirectoryA(fake::path(p).c_str(), nullptr) ? 0 : -1; }
inline int sceKernelRmdir(const char* p) { return RemoveDirectoryA(fake::path(p).c_str()) ? 0 : -1; }
inline int sceKernelUnlink(const char* p) { return DeleteFileA(fake::path(p).c_str()) ? 0 : -1; }
// Windows files have no permission to run, so the tests look for this line. Like the real one, it fails if the file is missing.
inline int sceKernelChmod(const char* p, uint32_t mode) {
    std::printf("CHMOD %s %o\n", p, mode);
    return GetFileAttributesA(fake::path(p).c_str()) != INVALID_FILE_ATTRIBUTES ? 0 : -1;
}
inline int sceKernelRename(const char* a, const char* b) { return MoveFileExA(fake::path(a).c_str(), fake::path(b).c_str(), MOVEFILE_REPLACE_EXISTING) ? 0 : -1; }
inline int sceKernelOpen(const char* p, int, int) {
    if (!fake::allowed(p) || !std::filesystem::is_directory(fake::path(p))) return -1;
    open_folder = {"..", "."};
    for (const auto& entry : std::filesystem::directory_iterator(fake::path(p))) open_folder.push_back(entry.path().filename().string());
    return 3;
}
inline int sceKernelHasNeoMode() { return fake::setting("SIM_PRO", "0") == "1"; }
inline int sceKernelClose(int) { return 0; }
inline int sceKernelGetdents(int, char* out, int size) {  // Same layout as the console, a few entries per call
    int used = 0;
    while (!open_folder.empty() && used < 100 && used < size - 300) {
        const std::string name = open_folder.back();
        open_folder.pop_back();
        const uint16_t length = static_cast<uint16_t>((8 + name.size() + 4) & ~size_t(3));
        std::memset(out + used, 0, length);
        std::memcpy(out + used + 4, &length, 2);
        out[used + 7] = static_cast<char>(name.size());
        std::memcpy(out + used + 8, name.data(), name.size());
        used += length;
    }
    return used;
}

// Launching
enum LaunchApp_Flag { LaunchApp_None = 0, LaunchApp_SkipSystemUpdate = 2 };
struct LncAppParam { uint32_t size, user_id, app_opt; uint64_t crash_report; LaunchApp_Flag LaunchAppCheck_flag; };
inline int32_t fake_launch(const char* id, const char**, LncAppParam* p) {
    std::printf("LAUNCH %s user=%u size=%u elevated=%d\n", id, p->user_id, p->size, fake::elevated);
    return fake::elevated ? static_cast<int32_t>(std::strtoul(fake::setting("SIM_LAUNCH", "0").c_str(), nullptr, 0)) : static_cast<int32_t>(0x8094000F);
}
inline int32_t fake_initialize() { return 0; }
inline int sceKernelLoadStartModule(const char*, size_t, const void*, uint32_t, void*, void*) { return 7; }
// Web. SIM_WEB is a folder that plays the update page. Without it the PS4 is offline.
enum OrbisSysModuleInternal : uint32_t { ORBIS_SYSMODULE_INTERNAL_NETCTL = 0x80000009, ORBIS_SYSMODULE_INTERNAL_HTTP = 0x8000000A, ORBIS_SYSMODULE_INTERNAL_SSL = 0x8000000B, ORBIS_SYSMODULE_INTERNAL_NET = 0x8000001C, ORBIS_SYSMODULE_INTERNAL_BGFT = 0x8000002A };
inline uint32_t sceSysmoduleLoadModuleInternal(OrbisSysModuleInternal) { return 0; }
inline std::string fake_url;
inline FILE* fake_page = nullptr;
inline int fake_request(int, int, const char* url, uint64_t) { fake_url = url; return 1; }
inline int fake_send(int, const void*, size_t) {
    fake_page = open_page(fake::setting("SIM_WEB", "?") + fake_url.substr(fake_url.rfind('/')));
    return fake::setting("SIM_WEB", "").empty() ? -1 : 0;
}
inline int fake_status(int, int* code) { *code = fake_page ? 200 : 404; return 0; }
inline int fake_read_data(int, void* out, uint32_t size) { return static_cast<int>(std::fread(out, 1, size < 5000 ? size : 5000, fake_page)); }
inline int fake_done(int) { if (fake_page) std::fclose(fake_page); fake_page = nullptr; return 0; }

// Background installer. SIM_INSTALL is the code it returns.
typedef int OrbisBgftTaskId;
struct OrbisBgftInitParams { void* heap; size_t heapSize; };
enum { ORBIS_BGFT_TASK_OPT_FORCE_UPDATE = 8 };
struct OrbisBgftDownloadParam { int userId, entitlementType; const char *id, *contentUrl, *contentExUrl, *contentName, *iconPath, *skuId; int option; const char *playgoScenarioId, *releaseDate, *packageType, *packageSubType; uint32_t packageSize; };
struct OrbisBgftDownloadParamEx { OrbisBgftDownloadParam params; uint32_t slot; };
inline int fake_add(OrbisBgftDownloadParamEx* p, int* task) {
    std::printf("INSTALL %s %s %s %u\n", p->params.contentUrl, p->params.packageType, p->params.id, p->params.packageSize);
    *task = 5;
    return static_cast<int>(std::strtoul(fake::setting("SIM_INSTALL", "0").c_str(), nullptr, 0));
}
inline int fake_begin(int task) { std::printf("START %d\n", task); return 0; }

// Web page window. It stays open for a few frames. SIM_PAGE=0 makes it unavailable.
inline int fake_page_frames = 0;
inline int fake_page_open(const void* options) {
    const char* at = static_cast<const char*>(options);
    const char* address;
    uint32_t magic;
    std::memcpy(&address, at + 0x40, sizeof(address));
    std::memcpy(&magic, at + 0x2c, sizeof(magic));
    std::printf("PAGE %s%s\n", address, magic - static_cast<uint32_t>(reinterpret_cast<uintptr_t>(at)) == 0xC0D1A109u ? "" : " with a bad mark");
    fake_page_frames = 9;
    return 0;
}
inline int fake_page_update() { return --fake_page_frames > 0 ? 2 : 3; }

inline int sceKernelDlsym(int, const char* name, void** out) {
    if (!std::strncmp(name, "sceWebBrowserDialog", 19) && fake::setting("SIM_PAGE", "1") == "0") return static_cast<int>(0x80020003);
    const struct { const char* name; void* function; } web[] = {
        {"sceWebBrowserDialogOpen", reinterpret_cast<void*>(fake_page_open)}, {"sceWebBrowserDialogUpdateStatus", reinterpret_cast<void*>(fake_page_update)},
        {"sceHttpCreateRequestWithURL", reinterpret_cast<void*>(fake_request)}, {"sceHttpSendRequest", reinterpret_cast<void*>(fake_send)},
        {"sceHttpGetStatusCode", reinterpret_cast<void*>(fake_status)}, {"sceHttpReadData", reinterpret_cast<void*>(fake_read_data)},
        {"sceBgftServiceIntDownloadRegisterTaskByStorageEx", reinterpret_cast<void*>(fake_add)}, {"sceBgftServiceIntDownloadStartTask", reinterpret_cast<void*>(fake_begin)},
        {"sceHttpDeleteRequest", reinterpret_cast<void*>(fake_done)}};
    for (const auto& entry : web) if (!std::strcmp(name, entry.name)) { *out = entry.function; return 0; }
    if (!std::strncmp(name, "sceLncUtil", 10)) return static_cast<int>(0x80020003);  // In a side section, as on a real PS4
    if (!std::strcmp(name, "sceSystemServiceLaunchApp") && fake::setting("SIM_FIND", "before") != (fake::elevated ? "after" : "before")) return static_cast<int>(0x80020003);
    *out = !std::strcmp(name, "sceSystemServiceLaunchApp") ? reinterpret_cast<void*>(fake_launch) : reinterpret_cast<void*>(fake_initialize);
    return 0;
}

// Jailbreak
typedef uint32_t OrbisKernelModule;
inline int sceKernelGetModuleList(OrbisKernelModule* list, size_t, size_t* count) { list[0] = 1; list[1] = 2; *count = 2; return 0; }
inline int _sigaction(int, const void*, void*) { return 0; }
inline long system_call(long, long, void*) { return fake::setting("SIM_GOLDHEN", "1") == "1" ? 0 : -1; }

// User and controller
constexpr int ORBIS_KERNEL_PRIO_FIFO_LOWEST = 0;
struct OrbisUserServiceInitializeParams { int priority; };
inline int sceUserServiceInitialize(void*) { return 0; }
inline int sceUserServiceGetInitialUser(int* u) { *u = 1; return 0; }
inline int sceUserServiceGetForegroundUser(int32_t* u) { *u = 1; return 0; }
enum { ORBIS_PAD_BUTTON_UP = 0x10, ORBIS_PAD_BUTTON_RIGHT = 0x20, ORBIS_PAD_BUTTON_DOWN = 0x40, ORBIS_PAD_BUTTON_LEFT = 0x80, ORBIS_PAD_BUTTON_L1 = 0x400, ORBIS_PAD_BUTTON_R1 = 0x800,
       ORBIS_PAD_BUTTON_CIRCLE = 0x2000, ORBIS_PAD_BUTTON_CROSS = 0x4000, ORBIS_PAD_BUTTON_OPTIONS = 0x8, ORBIS_PAD_BUTTON_TRIANGLE = 0x1000, ORBIS_PAD_BUTTON_SQUARE = 0x8000 };
struct OrbisPadData { unsigned int buttons; int connected; };
inline int scePadInit() { return 0; }
inline int scePadOpen(int, int, int, void*) { return 1; }
inline int scePadReadState(int, OrbisPadData* d) {
    d->connected = 1;
    d->buttons = 0;
    fake::released = !fake::released;
    if (fake::released || fake::key >= fake::keys.size()) return 0;
    switch (fake::keys[fake::key]) {
        case 'U': d->buttons = ORBIS_PAD_BUTTON_UP; break;
        case 'D': d->buttons = ORBIS_PAD_BUTTON_DOWN; break;
        case 'L': d->buttons = ORBIS_PAD_BUTTON_LEFT; break;
        case 'R': d->buttons = ORBIS_PAD_BUTTON_RIGHT; break;
        case '[': d->buttons = ORBIS_PAD_BUTTON_L1; break;
        case ']': d->buttons = ORBIS_PAD_BUTTON_R1; break;
        case 'X': d->buttons = ORBIS_PAD_BUTTON_CROSS; break;
        case 'S': d->buttons = ORBIS_PAD_BUTTON_SQUARE; break;
        case 'T': d->buttons = ORBIS_PAD_BUTTON_TRIANGLE; break;
        case 'P': d->buttons = ORBIS_PAD_BUTTON_OPTIONS; break;
        case 'O': d->buttons = ORBIS_PAD_BUTTON_CIRCLE; break;
    }
    return 0;
}

// On-screen keyboard. SIM_TEXT is what the player types; without it they cancel. SIM_KEYBOARD=0 makes it unavailable.
enum { ORBIS_SYSMODULE_IME_DIALOG = 0x96 };
enum OrbisImeType { ORBIS_TYPE_BASIC_LATIN = 1, ORBIS_TYPE_TYPE_URL = 2 };
enum OrbisAlign { ORBIS_H_CENTER = 1, ORBIS_V_CENTER = 1 };
enum { ORBIS_DIALOG_OK = 0, ORBIS_DIALOG_CANCEL = 1, ORBIS_DIALOG_STATUS_RUNNING = 1, ORBIS_DIALOG_STATUS_STOPPED = 2 };
struct OrbisDialogResult { int endstatus; char reserved[12]; };
struct OrbisImeDialogSetting { uint32_t userId; OrbisImeType type; uint32_t maxTextLength; wchar_t* inputTextBuffer; const wchar_t* title; float posx, posy; OrbisAlign horizontalAlignment, verticalAlignment; };
inline uint16_t* fake_typed = nullptr;
inline int fake_frames = 0;
inline int sceSysmoduleLoadModule(int) { return 0; }
inline int sceCommonDialogInitialize() { return 0; }
inline int sceImeDialogInit(const OrbisImeDialogSetting* s, void*) {
    if (fake::setting("SIM_KEYBOARD", "1") == "0") return -1;
    fake_typed = reinterpret_cast<uint16_t*>(s->inputTextBuffer);
    fake_frames = 9;
    std::string shown;
    for (int i = 0; fake_typed[i]; ++i) shown += static_cast<char>(fake_typed[i]);
    std::printf("KEYBOARD %s\n", shown.c_str());
    return 0;
}
inline int sceImeDialogGetStatus() { return --fake_frames > 0 ? ORBIS_DIALOG_STATUS_RUNNING : ORBIS_DIALOG_STATUS_STOPPED; }
inline int sceImeDialogGetResult(OrbisDialogResult* r) {
    const char* text = std::getenv("SIM_TEXT");
    r->endstatus = text ? ORBIS_DIALOG_OK : ORBIS_DIALOG_CANCEL;
    if (text) for (int i = 0; (fake_typed[i] = static_cast<uint16_t>(text[i])) != 0; ++i) {}
    return 0;
}
inline int sceImeDialogTerm() { return 0; }

// Permissions
struct jbc_cred { int unused; };
inline int jbc_get_cred(jbc_cred*) { return 0; }
inline int jbc_jailbreak_cred(jbc_cred*) { return 0; }
inline int jbc_set_cred(const jbc_cred*) { fake::elevated = true; return 0; }

// Network
typedef long long fake_ssize;
#define ssize_t fake_ssize
#undef s_addr
struct fake_in_addr { uint32_t s_addr; };
struct fake_sockaddr_in { uint16_t sin_family, sin_port; fake_in_addr sin_addr; };
struct fake_sockaddr {};
#define sockaddr_in fake_sockaddr_in
#define sockaddr fake_sockaddr
enum { AF_INET = 2, SOCK_STREAM = 1 };
inline uint16_t htons(uint16_t v) { return static_cast<uint16_t>(v << 8 | v >> 8); }
inline uint32_t inet_addr(const char*) { return 1; }
inline int fake_socket(int, int, int) { return 5; }
inline int fake_connect(int, const fake_sockaddr*, size_t) { return fake::setting("SIM_NET", "1") == "1" ? 0 : -1; }
inline fake_ssize fake_write(int, const void*, size_t n) { return static_cast<fake_ssize>(n); }
inline fake_ssize fake_read(int, void* out, size_t n) {  // Delivers the reply in small pieces, as networks do
    static size_t at = 0;
    const char* reply = "HTTP/1.1 200 OK\r\n";
    const size_t count = n < 5 ? n : 5;
    std::memcpy(out, reply + at, count);
    at = (at + count) % 12;
    return static_cast<fake_ssize>(count);
}
inline int fake_close(int) { return 0; }
#define socket fake_socket
#define connect fake_connect
#define write fake_write
#define read fake_read
#define close fake_close
