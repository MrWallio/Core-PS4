<h1>
  <img src="https://github.com/user-attachments/assets/28d73a41-1c02-4343-8365-3a19d0771d48" width="50" height="50" align="absmiddle" />
  &nbsp;Core-PS4
</h1>

**Core-PS4** is a community made app for jailbroken PS4s that connects Fortnite to a private [Core V2](https://github.com/PongooDev/CoreV2) server. It finds the game on your console, points it at your backend and skips the PlayStation sign-in, all from the PS4 itself.

This repository does NOT include Fortnite, a backend or a gameserver. Those are separate projects: [Core V2](https://github.com/PongooDev/CoreV2), [Core-Backend](https://github.com/PongooDev/Core-Backend) and [Core-Launcher](https://github.com/PongooDev/Core-Launcher), which runs both on your PC.

## 🚧 Alpha 🚧

**Core-PS4 is in alpha. It barely functions and is changing a lot.** Expect bugs, crashes and missing features, and expect things to work differently from one version to the next. See [Known problems](#known-problems) before you install it.

> Core-PS4 is an independent community project. It is not affiliated with, endorsed by, or supported by Epic Games or Sony.

**Please refer to the [Contributing](#contributing) section before posting an issue, Thank you!**

[Join the Core Discord](https://discord.gg/auzEaKs7AS) · [Core V2](https://github.com/PongooDev/CoreV2) · [PS4 Fortnite builds](https://github.com/MrWallio/PS4-Fortnite-Builds-Archive) · [Report an issue](https://github.com/MrWallio/Core-PS4/issues/new/choose)

## 📥[Download](https://github.com/MrWallio/Core-PS4/releases)📥

![Home page](docs/home.png)

## Version support

| Status | Fortnite versions |
| --- | --- |
| Full support ✅ | None yet |
| In development 🚧 | 4.1 |
| Untested | Every other version |

- **In development** means work on the version has started, but it is not fully working yet. On 4.1, a PS4 Pro has played full matches without stutter with v1.01, and friends, chat, parties, replays, leaderboards and `cheat` commands work. With v1.02, **Play** starts Fortnite. With v1.03, V-Bucks packs show in the store and can be bought for free. It works with repackaged copies (fpkg) as well as retail ones, and a PS4 and a PC have joined the same party and played the same match.
- **Untested** means the app can patch the version, but nobody has tried it.

### Known problems

- **Do not use v1.00 or v02.01.** They stop Fortnite from starting ("The data is corrupted"). The game itself is fine: install the newest version and open it once to repair this.
- The PS4 may download Fortnite's update. Core-PS4 cannot stop this, so [block it with a DNS server](#faq).
- Fortnite crashed once on the loading screen after sign-in with v1.02, and worked on the next try. The cause is not known yet. If it keeps happening, choose **Purge modifications** in the app.
- The PS4 itself crashed once while Core-PS4 was closing to start Fortnite, and worked after a restart. The cause is not known yet.
- If you cancel when the PS4 asks to close Core-PS4, v1.02 says the launch failed. Nothing is wrong: press **Play** again.
- The lobby news is blank and game modes show a default picture if Core-Backend is older than `main-d4624bf`. Update it, and use v1.03 or newer: both then show correctly on PS4 (tested with 4.1).
- On 4.1, building can seem to pause while you hold the button. That is the game's own setting that changes material automatically, not Core-PS4. Turn it off in the game's settings if it bothers you.
- On 4.1, a supply drop balloon can show the wrong health number while its health bar is right. The game itself writes that number, so this looks like a Fortnite bug, not a Core-PS4 one.
- On the PS4's on-screen keyboard, Circle confirms and X goes back in v1.03. v1.04 fixes this.
- Do not use `Core-PS4-v1.03-update.pkg`. The PS4 refuses it. Delete the old app and install `Core-PS4-v1.03.pkg` instead.
- If limited-time modes such as Infinity Gauntlet are missing, update Core-Backend.
- Some of Core's cheats need its PC client, so they will not fully work on PS4: `togglebloom`, `togglerecoil`, `copytargetpath`, `disguiseview`, `buildwith`, `infiniteammo`, and custom speeds.
- Coming from v02.01 or older, install the newest version by hand. The app will not offer it, because version numbers restarted at v1.00. Delete the old app first.

## Contents

- [What it does](#what-it-does)
- [Getting started](#getting-started)
- [Updates](#updates)
- [FAQ](#faq)
- [How it works](#how-it-works)
- [For developers](#for-developers)
- [Contributing](#contributing)
- [Credits](#credits)
- [License](#license)

## What it does

- Finds Fortnite and its version by itself, for retail and repackaged copies. You can also pick the game yourself.
- Connects Fortnite to your backend: **Core**, **Lawin** or **Neonite**. Up to 16 hosts can be saved, renamed and deleted on the **Hosts** page .
- Skips the PlayStation sign-in, so you log in with your backend's email and password.
- Unlocks the game console on 4.1 (F8 on a USB keyboard), including `cheat` commands.
- Shows your backend's V-Bucks packs in the 4.1 store and lets you get them for free, as on PC. No real money is involved. Needs the newest Core-Backend.
- Gets game patch and app updates from this page.
- Never edits the game's files. **Purge modifications** puts everything back.

## Getting started

### Requirements
- A jailbroken PS4 running **GoldHEN**, with its `afr.prx` plugin (see [JAILBREAKS.md](JAILBREAKS.md))
- A PS4 build of Fortnite, installed on the console. Builds are available in the [PS4 Fortnite Builds Archive](https://github.com/MrWallio/PS4-Fortnite-Builds-Archive); get **4.1** (PS4 v1.59), the only version tested so far
- A PC running [Core-Launcher](https://github.com/PongooDev/Core-Launcher), or your own Core V2 server and backend, that the PS4 can reach

### Setup
1. Download the newest `Core-PS4` package from [Releases](https://github.com/MrWallio/Core-PS4/releases).
2. Install it with GoldHEN's Package Installer.
3. In GoldHEN's **Plugins** menu, turn on **Enable Plugins Loader**. Without it Fortnite runs unpatched and crashes.
4. On your PC, turn on remote access in the backend's admin panel: **Friends** → **Turn on remote access**. Until you do, Core-Backend only accepts connections from the PC itself.
5. Open Core-PS4, set your PC's address and backend port (`5595` for Core), and choose **Test connection**.
6. Press **Play**.

![Extra settings](docs/extra-settings.png)

## Updates

The app checks this page each time it opens.

- **Game patch:** new Fortnite settings. If our patch is installed, the new one replaces it at once.
- **App:** choose **Update** under Extra settings, then close Core-PS4 when it asks, so the PS4 can install it. It goes straight to the newest version, however many you skipped. Your hosts and settings are kept. If the PS4 does not install it, use GoldHEN's Package Installer: the file is in `/data/pkg`.

Updates are signed, and the app refuses any that are not from us.

## FAQ

### Fortnite keeps updating by itself. How do I stop it?

Use a DNS server that blocks Sony's update servers:

1. On the PS4, open **Settings > Network > Set Up Internet Connection**, choose Wi-Fi or LAN, then **Custom**.
2. Set DNS Settings to **Manual** and enter:

   <table>
   <tr><td>Primary DNS</td><td><code>62.210.38.117</code></td></tr>
   <tr><td>Secondary DNS</td><td>Leave it blank or <code>0.0.0.0</code></td></tr>
   </table>

3. Keep the automatic or default choice for everything else.
4. Restart the PS4 and delete any Fortnite update that is already in its Downloads list.

- This blocks updates for every game and PlayStation Network sign-in. To undo it, set DNS Settings back to **Automatic**.
- Do not enter a normal DNS server as the secondary one. The PS4 could use it and find the update.
- The server is run by the PS4 community, not by us. It can see which addresses your PS4 looks up, and it could stop working.
- From a PC, we checked that it blocks the update address and still lets Core-PS4 get its own updates. We have not tested it on a PS4 yet.

## How it works

<details>
<summary>What the app changes, step by step</summary>

1. The app finds Fortnite from the installed games' details. Any title ID works, and you can pick a game yourself.
   It reads the Fortnite version from the update list inside the installed package. Versions before 1.11 are not named there.
2. It builds a small pak. For 4.1 that is the vanilla files in `assets/stock` with your host added, the patched chat widget (opens the console) and the patched player file (lets `cheat` commands through).
   For any other version it is two files, `UserEngine.ini` and `UserGame.ini` in `FortniteGame/Config`. No version ships them, and the game reads
   them last, so it works without that version's own files. 4.1 gets `UserGame.ini` too, for the news.
3. It saves the pak in GoldHEN's redirect folder (AFR) as if it were `/app0/engine/content/paks/coreps4_9_p.pak`.
   Fortnite searches that folder, and `_9_p` makes the pak win over the original files.
4. It puts back the game's version in the PS4's app list (`app.db`) if v02.01 or v1.00 changed it.
5. It turns on AFR for that title ID, keeping a `.core-backup` copy of `plugins.ini`.
6. It installs its own small GoldHEN plugin, `coreps4.prx`, and turns it on for that title ID. When 4.1 starts, the plugin changes seven
   values in the game's memory so the store uses your backend's V-Bucks packs instead of the PlayStation Store's. It checks for 4.1 first and leaves any other version alone.
7. It checks that GoldHEN is running and that its Plugins Loader is on, and never changes that switch itself.

</details>

## For developers

<details>
<summary>Every source file</summary>

| File | Purpose |
|---|---|
| `src/pak.h` | Writes the pak file |
| `src/patch.h` | Creates the changed game settings |
| `src/games.h` | Finds Fortnite and its version, and lists the versions Core supports |
| `src/updates.h` | Finds a game's version in the PS4's app list, to undo v1.00's update block |
| `src/updates_online.h`, `src/updater.h` | Reads signed updates from GitHub and downloads them |
| `src/installer.h` | Hands an update to the PS4's own background installer |
| `src/signature.h`, `src/update_key.h` | Checks that an update was signed by us |
| `plugin/coreps4.cpp`, `src/store_patch.h` | The plugin that shows the V-Bucks packs, and the values it changes |
| `src/goldhen.h` | Edits GoldHEN's two settings files |
| `src/jailbreak.h` | Checks what the console's jailbreak is doing |
| `src/settings.h` | Saved hosts and options (`/data/core-ps4/settings.ini`) |
| `src/keyboard.h` | The PS4 on-screen keyboard |
| `src/ps4.h` | Installing, restoring, launching, connection test |
| `src/main.cpp` | Controller input and what each button does |
| `src/screen.h` | Page layout and colours, matched to Core Launcher |
| `src/canvas.h` | Rounded shapes, text and the logo |
| `tools/add_cheat_manager.py` | Makes the patched player file that lets `cheat` commands through, from Fortnite 4.1's own copy |
| `tools/UpdatePackage.ps1` | Makes the package that installs over the old app |
| `tests/tests.cpp` | Checks the logic, including a match with two known-good paks, which are not included here |
| `tests/simulate.py` | Runs the whole app against a pretend PS4 (`tests/fake-ps4`) and saves screenshots |

</details>

### Building

`assets/logo.rgba` is the Core logo as 72 x 72 raw pixels, 4 bytes each.

Needs OpenOrbis v0.5.4, LLVM 18.1.8 and [ps4-libjbc](https://github.com/bucanero/ps4-libjbc) (built with commit 835fe01).
See the top of `Build.ps1`.

### Publishing an update

1. For a new game patch, put the settings in `updates/settings.txt` and run `./Publish.ps1 -Pack <number>`.
   For a new app, build it with `-Base full`, so the update fits every full app released so far, and run `./Publish.ps1 -Update <output>/update -Full <full app file> -Version <number>`, for example `-Version 1.02`.
2. For a new app, describe the changes in `docs/releases/v<number>.md`.
3. Commit and push. GitHub then adds a new app to Releases by itself (`.github/workflows/release.yml`).

If a release turns out to be broken, start its notes file with `**Do not use`. GitHub then marks it as broken on Releases.

`src/updates_online.h` describes the format. `Publish.ps1` needs the maintainers' private key, which is not in this repository.
If you fork the project, run `./Publish.ps1 -NewKey` and change `updates_url`.

### Adding a Fortnite version

When Core Launcher supports a new version, add it to `core_versions` in `src/games.h`. That only removes the
"Core has no game server" note; the app can already patch versions that are not listed. If a new version calls an online
service that is not in `src/patch.h`, add its name to `later_services`.

PC and PS4 releases have different build numbers but share a network number, which is what matchmaking compares.
For 4.1 that is 4047718 on both, seen in a PS4 log and in Core's PC logs.

## Contributing

Contributions are welcome, whether it is code or an issue report.

### Issue reports

[Open an issue](https://github.com/MrWallio/Core-PS4/issues/new/choose) and choose **Bug report** or **Suggestion**. For a bug, the form asks for:

1. Core-PS4 version
2. Fortnite version, and whether it is a retail or repackaged copy
3. PS4 model, firmware and GoldHEN version
4. Which backend you use and its version
5. What you did and what happened
6. Photos or screenshots, including any error code

**Issues that are overly broad or provide too little information to reproduce the problem may be closed until the required details are supplied.**

### Code

1. Keep unrelated fixes in separate pull requests.
2. Keep your code clean and readable.
3. Test your code and include the Fortnite versions and PS4 you tested it on.

## Credits

- **MrWallio**: project creator and primary maintainer
- **PongooDev** and the [Core V2 contributors](https://github.com/PongooDev/CoreV2/graphs/contributors)
- [GoldHEN](https://github.com/GoldHEN/GoldHEN) and its AFR plugin, which Core-PS4 relies on
- [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) and [ps4-libjbc](https://github.com/bucanero/ps4-libjbc), used to build it
- The Gontserrat font

For more help, join the [Core Discord](https://discord.gg/auzEaKs7AS).

## License

Core-PS4 is licensed under the [GNU General Public License v3.0](LICENSE). Fortnite's own files and artwork are not covered by it: the files in `assets/stock` and `assets/patched` come from Fortnite 4.1 and belong to Epic Games.
