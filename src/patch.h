#pragma once
// Turns the player's choices into the files for our pak.
// Fortnite 4.1 gets changed copies of its own files, which also unlock the console. Every other version gets a single
// FortniteGame/Config/UserEngine.ini. No version ships that file, and the game reads it after all its other settings.

#include "pak.h"

namespace core {

// The backends differ in how the game reaches their chat server (XMPP: friends, parties and chat).
enum class Backend { core, lawin, neonite };
constexpr const char* backend_names[] = {"Core", "Lawin", "Neonite"};
constexpr const char* backend_keys[] = {"core", "lawin", "neonite"};  // As saved in settings.ini

struct Host {
    std::string name;
    std::string address;  // IPv4
    int port = 5595;
    Backend backend = Backend::core;
};

struct GameFiles {
    std::string engine, input, ps4_engine;  // Vanilla configuration
    std::string widget_asset, widget_exp;   // ChatWidget that creates the console
    std::string player_asset, player_exp;   // Athena_PlayerController that lets "cheat" commands through
};

// The 41 service classes that otherwise call Epic's servers.
constexpr const char* services[] = {
    "AccountServiceMcp", "BaseServiceMcp", "CodeRedemptionServiceMcp", "CommerceServiceMcp", "GameServiceMcp",
    "OnlineAccessMcp", "OnlineAccountCreationMcp", "OnlineAccountMappingMcp", "OnlineBuildInfoMcp",
    "OnlineBuildInfoMcpV2", "OnlineCatalogServiceMcp", "OnlineChatMcp", "OnlineConnectionStatusMcp",
    "OnlineDiscoveryMcp", "OnlineEntitlementsMcp", "OnlineEulaServiceMcp", "OnlineExternalUIMcp",
    "OnlineFriendsMcp", "OnlineFulfillmentServiceMcp", "OnlineGameAccessMcp", "OnlineGiftServiceMcp",
    "OnlineGroupsMcp", "OnlineIdentityMcp", "OnlineImageServiceMcp", "OnlineMessagesMcp",
    "OnlineOrderServiceMcp", "OnlinePartyMcp", "OnlinePaymentServiceMcp", "OnlinePersonaMcp",
    "OnlinePresenceMcp", "OnlinePriceEngineServiceMcp", "OnlinePurchaseMcp", "OnlineServiceAvailabilityMcp",
    "OnlineSessionMcp", "OnlineStoreMcp", "OnlineTimeMcp", "OnlineTitleFileMcp", "OnlineTssProxyServiceMcp",
    "OnlineUserCloudMcp", "OnlineUsersMcp", "OnlineWaitingRoomMcp",
};

inline bool valid_address(const std::string& address) {
    int parts = 0, value = 0, digits = 0;
    for (size_t i = 0; i <= address.size(); ++i) {
        const char c = i < address.size() ? address[i] : '.';
        if (c == '.') {
            if (digits == 0 || value > 255) return false;
            ++parts;
            value = digits = 0;
        } else {
            if (c < '0' || c > '9' || ++digits > 3) return false;
            value = value * 10 + (c - '0');
        }
    }
    return parts == 4 && address != "0.0.0.0";
}

inline bool valid_host(const Host& host) {
    return valid_address(host.address) && host.port > 0 && host.port < 65536;
}

// Added after 4.1. Seen in 7.40.
constexpr const char* later_services[] = {
    "OnlineAffiliateServiceMcp", "OnlineEventsServiceMcp", "OnlineLinksServiceMcp", "OnlineMeshMcp",
    "OnlineSidecarServiceMcp", "OnlineStatsIngestionServiceMcp", "OnlineStatsMcp", "OnlineTournamentServiceMcp",
};

inline std::string service_ini(const char* service, const char* protocol, const Host& host) {
    std::string out;
    for (const char* suffix : {"", " Prod", " Fortnite"}) {
        out += std::string("[OnlineSubsystemMcp.") + service + suffix + "]\nProtocol=\"" + protocol + "\"\nDomain=\"" +
               host.address + ":" + std::to_string(host.port) + "\"\n!AltDomains=ClearArray\n\n";
    }
    return out;
}

inline std::string chat_ini(const Host& host) {
    std::string out;
    // Core takes a plain address. The others need ws://, and Neonite's chat server has its own port, 80.
    const std::string server = host.backend == Backend::core ? host.address : "\"ws://" + host.address + "\"";
    const std::string chat_port = host.backend == Backend::neonite ? "80" : std::to_string(host.port);
    for (const char* suffix : {"", " Prod"}) {
        out += std::string("[OnlineSubsystemMcp.Xmpp") + suffix + "]\nbUseSSL=false\nServerAddr=" + server +
               "\nServerPort=" + chat_port + "\n\n";
    }
    return out;
}

inline std::string engine_ini(const std::string& vanilla, const Host& host) {
    std::string out;
    for (char c : vanilla) if (c != '\r') out += c;
    out += "\n\n; Experimental 4.1 direct LAN gateway routing\n";
    for (const char* service : services) out += service_ini(service, "http", host);
    return out + chat_ini(host);
}

// The PS4 sometimes misses the graphics chip's "frame finished" signal, and the game then stalls for 60 ms, about once a
// second. 0 makes it check for the finished frame instead of waiting for the signal.
constexpr const char* stutter_fix = "[SystemSettings]\nr.PS4EventBasedFrameEnd=0\n";

// News and game mode pictures come from an address of their own. No version ships a UserGame.ini either.
// The PS4 does not say which version of the game is asking for them, so the address says it. Without it, Core-Backend
// answers with a page for no particular version, which 4.1 shows as blank news and has no pictures.
// The game calls a PS4 Pro just "PS4", so the address also says which it is ("pro" or "ps4") for the host's player list.
inline PakFile content_file(const Host& host, const std::string& build = "", const std::string& console = "") {
    std::string query;
    if (!build.empty()) query = "?build=" + build;
    if (!console.empty()) query += (query.empty() ? "?console=" : "&console=") + console;
    return {"FortniteGame/Config/UserGame.ini", "; Core-PS4\n[EpicContentService]\nProd=\"http://" + host.address + ":" +
            std::to_string(host.port) + "/content/api/pages/fortnite-game" + query + "\"\n!ProdAltDomains=ClearArray\n"};
}

// Makes the game write what it does with the news page to its log, which players can send with a bug report.
constexpr const char* news_log = "\n[Core.Log]\nLogEpicCMS=Verbose\nLogEpicCMSUIFramework=Verbose\nLogImageDownload=Verbose\n";

inline std::string user_engine_ini(const Host& host) {
    std::string out = "; Core-PS4\n";
    for (const char* service : services) out += service_ini(service, "http", host);
    for (const char* service : later_services) out += service_ini(service, "http", host);
    out += service_ini("StompServiceMcp", "ws", host) + chat_ini(host);  // Notifications, then chat
    out += std::string("[XMPP]\nbEnableWebsockets=true\n\n") + stutter_fix + news_log;
    return out + "\n[OnlineSubsystemPS4]\nbEnabled=false\n";  // Skips the PlayStation sign-in
}

inline std::vector<PakFile> any_version_files(const Host& host, const std::string& console = "") {
    if (!valid_host(host)) return {};
    return {{"FortniteGame/Config/UserEngine.ini", user_engine_ini(host)}, content_file(host, "", console)};
}

// Changes one setting inside a section. Returns false if it is not there.
inline bool change_setting(std::string& text, const std::string& section, const std::string& from, const std::string& to) {
    const size_t start = text.find(section);
    if (start == std::string::npos) return false;
    const size_t value = text.find(from, start);
    if (value == std::string::npos || value > text.find("\n[", start)) return false;
    text.replace(value, from.size(), to);
    return true;
}

// Returns an empty string if this is not the file we expect.
inline std::string ps4_engine_ini(std::string text) {
    // The PS4's own chat method never connects to Core. The other one takes both plain and ws:// addresses.
    if (!change_setting(text, "[XMPP]", "bEnableWebsockets=false", "bEnableWebsockets=true")) return {};
    // Skips the PlayStation sign-in, so the game goes straight to the email and password login.
    if (!change_setting(text, "[OnlineSubsystemPS4]", "bEnabled=true", "bEnabled=false")) return {};
    return text + "\n\n" + stutter_fix + news_log;
}

// The checkout page is only on Core's own backend.
inline bool uses_checkout(const Host& host, bool wanted) { return wanted && host.backend == Backend::core; }

inline std::vector<PakFile> patched_files(const GameFiles& game, const Host& host, bool checkout = false, const std::string& console = "") {
    std::string ps4_engine = ps4_engine_ini(game.ps4_engine);
    if (!valid_host(host) || game.engine.empty() || ps4_engine.empty() || game.input.empty() || game.widget_asset.empty() ||
        game.widget_exp.empty() || game.player_asset.empty() || game.player_exp.empty()) return {};
    // Fortnite waits while the checkout page is open, and crashes on purpose if it has hung for 30 seconds. 0 turns that off.
    if (uses_checkout(host, checkout) && !change_setting(ps4_engine, "[Core.System]", "\nHangDuration=30", "\nHangDuration=0")) return {};
    return {
        {"FortniteGame/Config/DefaultEngine.ini", engine_ini(game.engine, host)},
        {"FortniteGame/Config/DefaultInput.ini", game.input +
            "\r\n\r\n; PS4 console test: opening key; console object is created by the widget patch.\r\n"
            "[/Script/Engine.InputSettings]\r\n+ConsoleKeys=F8\r\n"},
        {"FortniteGame/Config/PS4/PS4Engine.ini", ps4_engine},
        content_file(host, "CL-4052178", console),
        {"FortniteGame/Content/UI/Frontend/BottomBar/ChatWidget.uasset", game.widget_asset},
        {"FortniteGame/Content/UI/Frontend/BottomBar/ChatWidget.uexp", game.widget_exp},
        {"FortniteGame/Content/Athena/Athena_PlayerController.uasset", game.player_asset},
        {"FortniteGame/Content/Athena/Athena_PlayerController.uexp", game.player_exp},
    };
}

}  // namespace core
