# Core-PS4

The PS4 port of [Core](https://github.com/PongooDev/CoreV2). It points your own copy of Fortnite at a private Core server, from an
app on the console.

![Home page](docs/home.png)

## What it does

- Finds Fortnite and its version by itself, for retail and repackaged copies. You can also pick the game yourself.
- Connects Fortnite to your backend: **Core**, **Lawin** or **Neonite**. Four hosts can be saved.
- Skips the PlayStation sign-in, so you log in with your backend's email and password.
- Unlocks the game console on 4.1 (F8 on a USB keyboard).
- Blocks Fortnite's own update download.
- Gets game patch and app updates from this page.
- Never edits the game's files. **Purge modifications** puts everything back.

## Status

| | |
|---|---|
| Fortnite 4.1 retail | Logging in, matchmaking and a full match worked on a PS4 Pro with v02.00 |
| New in v02.01 | Fixes for stutter, news, mode pictures and chat, the update block and online updates. **Not tested on a PS4 yet** |
| Other versions | The app can patch them, but none has been tested |

## What you need

- A jailbroken PS4 running **GoldHEN**, with its `afr.prx` plugin. See [JAILBREAKS.md](JAILBREAKS.md).
- Your own copy of Fortnite. This project does not provide one.
- A PC running a [Core](https://github.com/PongooDev/CoreV2) server that the PS4 can reach.

## Install

1. Download the newest `Core-PS4` package from the [`updates`](updates) folder.
2. Install it with GoldHEN's Package Installer.
3. In GoldHEN's **Plugins** menu, turn on **Enable Plugins Loader**. Without it Fortnite runs unpatched and crashes.
4. Open Core-PS4, set your PC's address and backend port, and choose **Test connection**.
5. Press **Play**.

![Extra settings](docs/extra-settings.png)

## Updates

The app checks this page each time it opens.

- **Game patch:** new Fortnite settings. If our patch is installed, the new one replaces it at once.
- **App:** choose Download under Extra settings. Then close the app and install the package from `/data/pkg` with GoldHEN's
  Package Installer.

Updates are signed, and the app refuses any that are not from us.

## How it works

1. The app finds Fortnite from the installed games' details. Any title ID works, and you can pick a game yourself.
   It reads the Fortnite version from the update list inside the installed package. Versions before 1.11 are not named there.
2. It builds a small pak. For 4.1 that is the vanilla files in `assets/stock` with your host added, and the patched chat widget.
   For any other version it is two files, `UserEngine.ini` and `UserGame.ini` in `FortniteGame/Config`. No version ships them, and the game reads
   them last, so it works without that version's own files. 4.1 gets `UserGame.ini` too, for the news.
3. It saves the pak in GoldHEN's redirect folder (AFR) as if it were `/app0/engine/content/paks/coreps4_9_p.pak`.
   Fortnite searches that folder, and `_9_p` makes the pak win over the original files.
4. It blocks game updates by recording version 99.99 for that title ID in the PS4's app list (`app.db`). Purge puts the real
   version back. A copy of the list is kept in `/data/core-ps4` first.
5. It turns on GoldHEN's plugin loader and AFR for that title ID, keeping `.core-backup` copies.
6. It checks whether GoldHEN and its plugin loader are really running, and says what to turn on if not.

GoldHEN is required. See [JAILBREAKS.md](JAILBREAKS.md) for setup and for other jailbreaks.

## For developers

### Files

| File | Purpose |
|---|---|
| `src/pak.h` | Writes the pak file |
| `src/patch.h` | Creates the changed game settings |
| `src/games.h` | Finds Fortnite and its version, and lists the versions Core supports |
| `src/updates.h` | Finds a game's version in the PS4's app list, to block updates |
| `src/updates_online.h`, `src/updater.h` | Reads signed updates from GitHub and downloads them |
| `src/signature.h`, `src/update_key.h` | Checks that an update was signed by us |
| `src/goldhen.h` | Edits GoldHEN's two settings files |
| `src/jailbreak.h` | Checks what the console's jailbreak is doing |
| `src/settings.h` | Saved hosts and options (`/data/core-ps4/settings.ini`) |
| `src/keyboard.h` | The PS4 on-screen keyboard |
| `src/ps4.h` | Installing, restoring, launching, connection test |
| `src/main.cpp` | Controller input and what each button does |
| `src/screen.h` | Page layout and colours, matched to Core Launcher |
| `src/canvas.h` | Rounded shapes, text and the logo |
| `tests/tests.cpp` | Checks the logic, including a match with two known-good paks, which are not included here |
| `tests/simulate.py` | Runs the whole app against a pretend PS4 (`tests/fake-ps4`) and saves screenshots |

### Building

`assets/logo.rgba` is the Core logo as 72 x 72 raw pixels, 4 bytes each.

Needs OpenOrbis v0.5.4, LLVM 18.1.8 and [ps4-libjbc](https://github.com/bucanero/ps4-libjbc) (built with commit 835fe01).
See the top of `Build.ps1`.

### Publishing an update

1. For a new game patch, put the settings in `updates/settings.txt` and run `./Publish.ps1 -Pack <number>`.
   For a new app, build it and run `./Publish.ps1 -Package <file> -Version <number>`.
2. Commit and push the `updates` folder.

`src/updates_online.h` describes the format. `Publish.ps1` needs the maintainers' private key, which is not in this repository.
If you fork the project, run `./Publish.ps1 -NewKey` and change `updates_url`.

### Adding a Fortnite version

When Core Launcher supports a new version, add it to `core_versions` in `src/games.h`. That only removes the
"Core has no game server" note; the app can already patch versions that are not listed. If a new version calls an online
service that is not in `src/patch.h`, add its name to `later_services`.

PC and PS4 releases have different build numbers but share a network number, which is what matchmaking compares.
For 4.1 that is 4047718 on both, seen in a PS4 log and in Core's PC logs.

## Credits

Made by MrWallio, with the [Core](https://github.com/PongooDev/CoreV2) team.
Built with [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) and [ps4-libjbc](https://github.com/bucanero/ps4-libjbc).
Relies on [GoldHEN](https://github.com/GoldHEN/GoldHEN) and its AFR plugin. Uses the Gontserrat font.

## Licence and notice

The code is under the [GNU GPL 3.0](LICENSE). Fortnite's own files and artwork are not covered by it: the files in `assets/stock`
and `assets/patched` come from Fortnite 4.1 and belong to Epic Games.

This is an unofficial, non-commercial fan project. It is not made, approved or supported by Epic Games or Sony.
