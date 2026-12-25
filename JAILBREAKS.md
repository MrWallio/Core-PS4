# Core-PS4 on different jailbreaks

Checked on 24 December 2026 from each project's source and release notes. Only GoldHEN has been used with Core-PS4 on a
real PS4 so far, and the patch itself is still being tested there.

**Short version: use GoldHEN.** It covers the most firmwares, and the plugin Core-PS4 relies on (AFR) only works while
GoldHEN is running. Never update your PS4's firmware just to use this app.

## Which jailbreak do I have?

Look in `/data` with an FTP app. A folder can be left over from an older jailbreak, so the one you load after turning the
PS4 on is what counts.

| Jailbreak | Folder | Firmware | Maintained? | Core-PS4 |
|---|---|---|---|---|
| **GoldHEN** | `/data/GoldHEN` | 5.05 to 14.04 in 2.4b19; 2.4b19.2 adds 14.05 | Yes, December 2026 | **Supported** |
| **nexHEN** | `/data/nexHEN` | 4.74 to 14.04 | Yes, December 2026. New project | Only when loaded over GoldHEN. Untested |
| **PS4HEN** ("HEN", "HEN-VTX") | `/data/hen` | Lists 5.05 to 12.02; its source has 4.74 to 14.05 | Yes, December 2026. Plugins last updated August 2025 | Not yet. Load GoldHEN instead |
| **MaxHEN** | `/data/MaxHEN` | 5.05 to 13.00 | Yes, but only weeks old | Not checked. Use GoldHEN |
| **1404hen** | `/data/hen` | 14.04 only | Yes. It is PS4HEN with a one-button loader | Same as PS4HEN |
| **Mira** | `/data/mira` | 5.05 and 6.72 releases | No, last change in 2023 | Not supported. Use GoldHEN |

GoldHEN's GitHub page stops at 2.4b18 (October 2024). Newer versions are on the author's Ko-fi page and are included in many
jailbreak hosts. There is no public jailbreak for 14.05, and GoldHEN's author advises against updating to it.

## GoldHEN

1. Load GoldHEN as usual.
2. Check that `/data/GoldHEN/plugins/afr.prx` exists. If not, download the plugins from
   [GoldHEN's plugin releases](https://github.com/GoldHEN/GoldHEN_Plugins_Repository/releases) and copy `afr.prx` there.
3. Open the PS4's Settings, find GoldHEN's **Plugins** menu and turn on **Enable Plugins Loader**. In some versions it is
   under Debug Settings.
4. Open Core-PS4, choose your host and press **Play**.

You only need step 3 once. After that, changing host, applying and purging should not need a restart, because GoldHEN reads its
plugin list every time a game starts. Close Fortnite before changing anything.

If the status still says **Plugins Loader is off**, close and reopen Core-PS4. If that does not help, restart the PS4 and
load GoldHEN again.

## nexHEN

nexHEN pauses a game before it starts and loads plugins then, but it does not answer the question AFR asks GoldHEN.
Loaded over GoldHEN, it keeps GoldHEN's own changes in place, so this should work:

1. Restart the PS4 and load GoldHEN.
2. Follow the GoldHEN steps above.
3. Load nexHEN afterwards if you want its extra features. Do not also autoload `afr.prx` from nexHEN, or it could load twice.

## PS4HEN and 1404hen

These have their own plugin system (`/data/hen/plugins.ini`), but AFR cannot run there. **Do not add `afr.prx` to it**: AFR
makes a system call only GoldHEN has, which could crash the game.

1. Restart the PS4.
2. Load GoldHEN instead of HEN, from a host that supports your firmware.
3. Follow the GoldHEN steps above.

Installed games, saves and fake packages stay as they are. You can go back to HEN after any restart; Fortnite then simply runs
without the patch.

## What Core-PS4's status means

| Status | What to do |
|---|---|
| Ready to patch | Press Play or Apply |
| Ready to play | Nothing. Changes work without a restart |
| Settings changed | Press Play or Apply to use your new choices |
| Plugins Loader is off | Close Core-PS4, do step 3 of the GoldHEN section, then reopen it. Without it Fortnite runs unpatched, contacts Epic and crashes with CE-34878-0 |
| GoldHEN is not running | Load GoldHEN. Another jailbreak may be active |

## For developers: what differs

| | GoldHEN | PS4HEN | nexHEN |
|---|---|---|---|
| Plugin list | `/data/GoldHEN/plugins.ini` | `/data/hen/plugins.ini` | `/data/nexHEN/plugins.ini` |
| Per-game section | `[CUSA07022]` | `[CUSA07022]`, but see below | `[CUSA07022]` |
| Turning a plugin on | `path=true` | `path=true` | `path?autoload` |
| When plugins load | libc's `_init_env`, before the game's own code | Same | Before the game's first instruction |
| Calls `plugin_load` | Yes | Yes | Yes |
| GoldHEN system call 500 | Yes | No | No, unless loaded over GoldHEN |

- Core-PS4 checks two things: system call 500 (`src/jailbreak.h`), and `PluginLoader_Enabled` in GoldHEN's `config.ini` (`src/goldhen.h`).
- One redirect plugin could support all three. It must not use system call 500, and it must find the game's ID itself.
- In PS4HEN's current plugin loader, a section for a different game appears to loop forever
  (`plugin_loader/source/lib.cpp`, `loadPlugins`). A plugin for PS4HEN should go in `[all]` and check the game itself.

## Sources

[GoldHEN](https://github.com/GoldHEN/GoldHEN) ·
[GoldHEN plugins](https://github.com/GoldHEN/GoldHEN_Plugins_Repository) ·
[GoldHEN 2.4b19.2](https://ko-fi.com/s/547f448f40) ·
[PS4HEN](https://github.com/Scene-Collective/ps4-hen) ·
[PS4HEN plugins](https://github.com/Scene-Collective/ps4-hen-plugins) ·
[nexHEN](https://github.com/ItsJokerZz/nexHEN) ·
[MaxHEN](https://github.com/EzioRamesha/MaxHEN) ·
[1404hen](https://github.com/saudid0s/1404hen) ·
[Mira](https://github.com/OpenOrbis/mira-project) ·
[Using plugins (ConsoleMods Wiki)](https://consolemods.org/wiki/PS4:Using_Cheats_Patches_and_Plugins)
