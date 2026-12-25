// Runs on Windows, from the project folder, compiled with -include tests/test_key.h. Usage: tests <assets> <lawin reference pak> <core reference pak> <output folder>
#include "../src/games.h"
#include "../src/goldhen.h"
#include "../src/settings.h"
#include "../src/store_patch.h"
#include "../src/updates.h"
#include "../src/updates_online.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <map>

using namespace core;
static int failures = 0;
static void check(bool ok, const char* what) { std::cout << (ok ? "pass  " : "FAIL  ") << what << "\n"; failures += !ok; }
static std::string load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

int main(int argc, char** argv) {
    if (argc != 5) return 2;
    const std::string a = argv[1];
    const GameFiles game{load(a + "/stock/DefaultEngine.ini"), load(a + "/stock/DefaultInput.ini"),
                         load(a + "/stock/PS4Engine.ini"), load(a + "/patched/ChatWidget.uasset"),
                         load(a + "/patched/ChatWidget.uexp"), load(a + "/patched/Athena_PlayerController.uasset"),
                         load(a + "/patched/Athena_PlayerController.uexp")};
    std::string hex;
    for (unsigned char c : sha1("abc")) { char b[3]; std::snprintf(b, 3, "%02x", c); hex += b; }
    check(hex == "a9993e364706816aba3e25717850c26c9cd0d89d", "SHA-1 matches the published test value");

    // The reference paks predate the stutter, chat, news and command fixes, so those are taken out before comparing.
    const auto without_fixes = [&](const Host& target) {
        std::vector<PakFile> kept;
        for (PakFile file : patched_files(game, target, {})) {
            if (file.path == "FortniteGame/Config/UserGame.ini" || file.path.find("/Athena/") != std::string::npos) continue;
            if (file.path == "FortniteGame/Config/PS4/PS4Engine.ini") {
                file.data = game.ps4_engine;
                change_setting(file.data, "[OnlineSubsystemPS4]", "bEnabled=true", "bEnabled=false");
            }
            kept.push_back(file);
        }
        return build_pak(kept);
    };
    const std::string lawin = without_fixes({"", "192.168.77.1", 3550, Backend::lawin});
    const std::string kimi = without_fixes({"", "192.168.77.1", 5595, Backend::core});
    check(!lawin.empty() && lawin == load(argv[2]), "Vanilla + Lawin host is byte-identical to the original Lawin pak");
    check(!kimi.empty() && kimi == load(argv[3]), "Vanilla + Core host is byte-identical to the Kimi Core pak");

    const std::string neonite = engine_ini("", {"", "10.0.0.2", 5595, Backend::neonite});
    check(neonite.find("Domain=\"10.0.0.2:5595\"") != std::string::npos && neonite.find("Xmpp]\nbUseSSL=false\nServerAddr=\"ws://10.0.0.2\"\nServerPort=80\n") != std::string::npos, "Neonite uses 5595 for login and port 80 for chat");

    const Host host{"", "10.0.0.2", 80};
    check(patched_files(game, host, {false, false}).size() == 3, "Both options off leaves only the redirect and fixes");
    check(patched_files(game, host, {true, false}).size() == 8, "Console only");
    check(patched_files(game, host, {false, true}).size() == 3, "PSN option only");
    const std::string ps4 = ps4_engine_ini(game.ps4_engine, {true, true}), online = ps4_engine_ini(game.ps4_engine, {true, false});
    check(ps4.find("bEnableWebsockets=true") != std::string::npos && ps4.find("bEnableWebsockets=false") == std::string::npos &&
          ps4.find("[SystemSettings]\nr.PS4EventBasedFrameEnd=0") != std::string::npos, "Chat and stutter fixes are in the PS4 settings");
    check(ps4.find("[Core.Log]\nLogEpicCMS=Verbose") != std::string::npos, "The news page is written to the game's log");
    check(ps4.size() == online.size() + 1, "Only the sign-in setting depends on its option");
    check(ps4_engine_ini("[XMPP]\nx=1\n[Other]\nbEnableWebsockets=false\n", {}).empty(), "An unexpected settings file is refused");
    check(content_file(host).data.find("Prod=\"http://10.0.0.2:80/content/api/pages/fortnite-game\"") != std::string::npos, "News comes from the host");
    check(content_file(host, "CL-1").data.find("/fortnite-game?build=CL-1\"\n") != std::string::npos, "The news address names the game's version");
    {
        const auto files = patched_files(game, host, {});
        check(std::any_of(files.begin(), files.end(), [](const PakFile& f) { return f.data.find("fortnite-game?build=CL-4052178\"") != std::string::npos; }), "4.1's news address says 4.1");
    }
    check(patched_files(game, {"", "10.0.0.256", 80}, {}).empty(), "Bad address builds nothing");
    GameFiles missing = game; missing.widget_exp.clear();
    check(patched_files(missing, host, {}).empty(), "Missing game file builds nothing");
    missing = game; missing.player_asset.clear();
    check(patched_files(missing, host, {}).empty(), "Missing player file builds nothing");
    check(shown_version("01.00") == "v1.00" && shown_version("12.34") == "v12.34", "Version numbers as players see them");
    std::ofstream(std::string(argv[4]) + "/redirect-only.pak", std::ios::binary) << build_pak(patched_files(game, host, {false, false}));

    for (const char* bad : {"", "1.2.3", "1.2.3.4.5", "1..2.3", "a.b.c.d", "1.2.3.4 ", "0.0.0.0", "1.2.3.1000"})
        check(!valid_address(bad), (std::string("Rejects address '") + bad + "'").c_str());

    Settings settings, read;
    settings.selected = 2; settings.options.console = false; settings.hosts[2] = {"Alex", "10.1.2.3", 3550, Backend::lawin};
    check(read_settings(write_settings(settings), read) && write_settings(read) == write_settings(settings), "Settings survive save and load");
    for (const char* bad : {"", "junk", "[CorePS4]\nselected=9\n[Host]\nname=A\naddress=1.2.3.4\nport=1\n",
                            "[Host]\nname=A\naddress=1.2.3.4\nport=70000\n", "[Host]\nname=\naddress=1.2.3.4\nport=1\n"}) {
        Settings kept; kept.selected = 3;
        check(!read_settings(bad, kept) && kept.selected == 3, "Rejects unusable settings and keeps the old ones");
    }
    check(read_settings("[CorePS4]\r\nselected=1\r\n[Host]\r\nname=PC\r\naddress=1.2.3.4\r\nport=5595\r\n", read) && read.hosts[0].name == "PC", "Reads Windows line endings");

    check(read_settings("[Host]\nname=A\naddress=1.2.3.4\nport=1\nxmpp=lawin\n", read) && read.hosts[0].backend == Backend::lawin, "Reads settings saved by v02.00");
    check(!read_settings("[Host]\nname=A\naddress=1.2.3.4\nport=1\nbackend=other\n", read), "Rejects an unknown backend");

    Host edit{"", "192.168.1.50", 5595};
    check(edit_text(edit) == "192.168.001.050:05595", "Address row text");
    check(finish_edit("010.000.000.009:00080", edit) && edit.address == "10.0.0.9" && edit.port == 80, "Address row saves without octal mistakes");
    check(!finish_edit("300.000.000.009:00080", edit) && !finish_edit("010.000.000.009:99999", edit) && edit.port == 80, "Address row rejects bad values");

    Host typed{"", "1.2.3.4", 5595};
    check(read_address(" 192.168.001.050:3550 ", typed) && typed.address == "192.168.1.50" && typed.port == 3550, "Typed address and port");
    check(read_address("10.0.0.9", typed) && typed.address == "10.0.0.9" && typed.port == 3550, "Typed address without a port keeps the port");
    for (const char* bad : {"", " ", ":5595", "1.2.3.4:", "1.2.3.4:0", "1.2.3.4:65536", "1.2.3.4:55x", "1.2.3.4:1:2", "http://1.2.3.4", "1.2.3:80", "1.2.3.999:80"})
        check(!read_address(bad, typed) && typed.address == "10.0.0.9", (std::string("Rejects typed '") + bad + "'").c_str());

    check(plugin_loader_on("[A]\r\nx = 1\r\n[PluginLoader]\r\nPluginLoader_Enabled = 1\r\nGame = 0\r\n") && plugin_loader_on("PluginLoader_Enabled=1"), "Plugin loader is seen as on");
    for (const char* off : {"", "[A]\r\n", "PluginLoader_Enabled = 0\r\nGame = 1\r\n", "PluginLoader_Enabled = \r\n", "Other_PluginLoader_Enabled = 1\n"})
        check(!plugin_loader_on(off), "Plugin loader is seen as off");
    const std::string line = std::string(afr_plugin) + "=";
    std::string p = "[CUSA07022]\r\n" + line + "false\r\n";
    set_plugin(p, afr_plugin, "CUSA07022", true); check(p == "[CUSA07022]\r\n" + line + "true\r\n", "Redirector turns on in a real GoldHEN file");
    set_plugin(p, afr_plugin, "CUSA07022", false); check(p == "[CUSA07022]\r\n" + line + "false\r\n", "Redirector turns off again");
    p = ""; set_plugin(p, afr_plugin, "CUSA07022", true); check(p == "[CUSA07022]\r\n" + line + "true\r\n", "Empty plugins file gets a section");
    p = "[default]\n/a.prx=true\n[CUSA07022]\n/b.prx=true\n[CUSA1]\n" + line + "false";
    set_plugin(p, afr_plugin, "CUSA07022", true);
    check(p == "[default]\n/a.prx=true\n[CUSA07022]\n" + line + "true\n/b.prx=true\n[CUSA1]\n" + line + "false", "Other games and plugins are untouched");
    const std::string without = p, ours = std::string(store_plugin) + "=";
    set_plugin(p, store_plugin, "CUSA07022", true); check(p.find("[CUSA07022]\n" + ours + "true\n") != std::string::npos, "Store plugin is added beside the redirector");
    remove_plugin(p, store_plugin, "CUSA1"); check(p != without, "Another game keeps the store plugin");
    remove_plugin(p, store_plugin, "CUSA07022"); check(p == without, "Purge takes the store plugin's line out again");
    p = "[CUSA1]\r\n" + ours + "true"; remove_plugin(p, store_plugin, "CUSA1"); check(p == "[CUSA1]\r\n", "The last line can be removed");

    {
    // A pretend game holding only the values the store patch looks at.
    std::map<uint32_t, uint32_t> game;
    int writes = 0, allowed = 100;
    const auto read = [&](uint32_t at, uint32_t& value) { return game.count(at) && (value = game[at], true); };
    const auto write = [&](uint32_t at, uint32_t value) { if (++writes == allowed) return false; game[at] = value; return true; };
    for (const auto& edit : store_edits) game[edit.at] = edit.from;
    const auto vanilla = game;
    allowed = 4; check(patch_store(read, write) == StorePatch::failed && game == vanilla, "A failed store patch is undone");
    allowed = 100; check(patch_store(read, write) == StorePatch::applied, "Store patch applies to 4.1");
    for (const auto& edit : store_edits) check(game[edit.at] == edit.to, "Store value is changed");
    game = vanilla; ++game[store_edits[8].at]; writes = 0; const auto other = game;
    check(patch_store(read, write) == StorePatch::wrong_game && writes == 0 && game == other, "Any other version of the game is not touched");
    }
    const auto pick = [](std::vector<Game> games, const std::string& saved) {
        sort_games(games);
        const int chosen = choose_game(games, saved);
        return chosen < 0 ? std::string("ask") : games[chosen].id;
    };
    const Game other{"CUSA00744", "Minecraft", "01.67", ""}, newer{"CUSA07022", "Fortnite", "02.02", "7.40"}, renamed{"FORT00041", "FORTNITE 4.1", "01.59", "4.1"};
    check(pick({other, newer}, "") == "CUSA07022", "Finds Fortnite by title ID");
    check(pick({newer, other, renamed}, "") == "FORT00041", "Prefers 4.1 when several versions are installed");
    check(pick({newer, renamed}, "CUSA07022") == "CUSA07022", "Keeps the player's own choice");
    check(pick({renamed, other}, "CUSA99999") == "FORT00041", "Ignores a saved game that was uninstalled");
    check(pick({other}, "") == "ask" && pick({}, "") == "ask", "Asks when Fortnite is missing");

    // Text as Epic wrote it in the 01.59 and 02.19 packages, and as it appears in a community repackage of 7.40.2
    const auto update = [](const std::string& number, const std::string& text) {
        return "  <changes app_ver=\"" + number + "\">\n    <![CDATA[\n      " + text + "\n    ]]>\n  </changes>\n";
    };
    const std::string fixes = " Release - Stability fixes to improve Fortnite.", old = update("01.32", "Stability fixes to improve Fortnite.");
    const std::string list = "<changeinfo>\n" + update("02.04", "7.40.2" + fixes) + update("01.94", "7.00 Release - Battle Royale Season 7") +
        update("01.62", "4.4.0" + fixes) + update("01.59", "4.1.0" + fixes) + update("01.33", "EA1.11 Release - Winter Event") + old + "</changeinfo>";
    const char* expected[][2] = {{"02.04", "7.40.2"}, {"01.94", "7.00"}, {"01.62", "4.4"}, {"01.59", "4.1"}, {"01.33", "1.11"}, {"01.32", ""}, {"09.99", "7.40.2"}};
    for (const auto& pair : expected) check(fortnite_version(list, pair[0]) == pair[1], (std::string("Package ") + pair[0] + " is Fortnite '" + pair[1] + "'").c_str());
    check(fortnite_version(update("02.04", "EZFN Season 7.40.2 - You Better Watch Out") + list, "02.04") == "7.40.2", "Reads a repackage with its own note on top");
    for (const char* bad : {"", "<changes app_ver=\"", "<changes app_ver=\"01.59\">Release", "<changes app_ver=\"01.59\"> . Release", "<changes app_ver=\"01.59\"> Release"})
        check(fortnite_version(bad, "01.59").empty(), "Damaged update list gives no version");
    const auto in_core = [](const char* version) { return Game{"", "", "", version}.in_core(); };
    check(in_core("4.1") && in_core("7.40.2") && in_core("1.10") && in_core("13.40") && !in_core("4.3") && !in_core("14.00") && !in_core(""), "Knows which versions Core supports");

    const auto universal = any_version_files(host, {true, true});
    check(universal.size() == 2 && universal[0].path == "FortniteGame/Config/UserEngine.ini" && universal[1].path == "FortniteGame/Config/UserGame.ini", "Other versions get two settings files");
    const std::string& ini = universal[0].data;
    check(ini.find("StompServiceMcp Prod]\nProtocol=\"ws\"\nDomain=\"10.0.0.2:80\"") != std::string::npos && ini.find("[OnlineSubsystemPS4]\nbEnabled=false") != std::string::npos &&
          ini.find("OnlineStatsMcp Fortnite]") != std::string::npos && ini.find("epicgames") == std::string::npos, "It covers the later services, chat and sign-in");
    check(any_version_files(host, {true, false})[0].data.find("OnlineSubsystemPS4") == std::string::npos, "The sign-in option still applies");
    check(build_pak(any_version_files({"", "1.2.3", 80, Backend::core}, {})).empty(), "Bad address builds no patch");
    std::string before;
    check(version_edits("", "CUSA07022", blocked_version, before).empty() && before.empty(), "An empty app list is left alone");
    std::string junk = std::string("SQLite format 3\0\x02\0\1\1", 20) + std::string(80, '\0') + "\x05" + std::string(4000, '\xFF');
    check(version_edits(junk, "CUSA07022", blocked_version, before).empty(), "A damaged app list is left alone");
    Sha256 hash;
    hash.add("abc", 3);
    check(to_hex(hash.finish()) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 matches the published test value");
    Update latest;
    const std::string signed_text = load("tests/signed-update.txt");
    check(read_update(signed_text, latest) && latest.app == "09.99" && latest.pack == 7 && latest.settings.size() == 3, "Reads a signed update");
    std::string altered = signed_text;
    altered[altered.find("09.99")] = '1';
    Update kept;
    check(!read_update(altered, kept) && kept.pack == 0, "Refuses an update that was changed after signing");
    check(!read_update(signed_text.substr(signed_text.find('\n') + 1), kept) && !read_update("", kept) && !read_update("signature=\napp=09.99\n", kept), "Refuses an unsigned update");
    std::vector<PakFile> files = patched_files(game, host, {});
    const size_t before_pack = files.size();
    add_settings(files, latest, "4.1", host);
    check(files.size() == before_pack + 1 && files.back().path == "FortniteGame/Config/UserEngine.ini" && files.back().data == "[SystemSettings]\nr.Everyone=1\n", "A fix pack adds its settings file");
    check(std::any_of(files.begin(), files.end(), [](const PakFile& f) { return f.path == "FortniteGame/Config/UserGame.ini" && f.data.find("Address=http://10.0.0.2:80/x") != std::string::npos && f.data.find("EpicContentService") != std::string::npos; }), "It fills in the host and keeps our own settings");
    std::vector<PakFile> newest = any_version_files(host, {});
    add_settings(newest, latest, "7.40", host);
    check(newest[0].data.find("r.Only740=1") != std::string::npos && newest[1].data.find("Address=") == std::string::npos, "Settings for one version stay with that version");
    std::cout << (failures ? "FAILED\n" : "All passed\n");
    return failures != 0;
}
