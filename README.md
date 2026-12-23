<p align="center">
  <img src="assets/generalsx-zh_icon.png" alt="ZeroHour CrossPlay logo" width="128" height="128">
</p>

<h1 align="center">ZeroHour CrossPlay</h1>

<p align="center">
  <strong>Play Command & Conquer: Generals – Zero Hour together on Windows, macOS and Linux, with multiplayer savegames and smarter AI players.</strong>
</p>

<p align="center">
  <a href="../../releases/latest"><img src="https://img.shields.io/github/v/release/ZeroHour-CrossPlay/ZeroHour-CrossPlay?display_name=tag&style=flat&label=Release" alt="Latest release"></a>
</p>

---

**ZeroHour CrossPlay** runs Zero Hour natively on modern computers. It is made for playing with friends, with or against the AI: matches can be saved and continued another day, a lost connection doesn't end the evening, and the AI puts up a better fight.

It is a free, open-source and independent fork of [GeneralsX](https://github.com/fbraz3/GeneralsX), maintained by [Bluejanis](https://github.com/Bluejanis). You need your own copy of the original game.

## ⭐ What's Different

### Playing together
- 💾 **Multiplayer savegames**: Save a match in the quit menu and continue it later with **Load Game** in the lobby. Players who don't have the save get a copy from the host (in online lobbies only if the lobby has a password).
- 🗺️ **Custom maps are copied in the lobby**: Players who don't have the host's map get it before the match starts.
- 🔌 **Lost connections don't end the match**: The match is saved automatically. In LAN lobbies, the host's lobby then reopens with this save and the other players join again by themselves.
- 🔄 **Automatic updates**: The game downloads new releases and installs them when you quit, so everyone has the same version.
- ⌨️ **Grid hotkeys and custom key bindings**: Commands follow their position on the keyboard, and the buttons show the keys of your keyboard layout.

### Smarter AI players
- 🛡️ **They fight as an army**: Units at home defend together, and attacks are weighed against the enemy army they have seen.
- 🎯 **They react to you**: They build counters to your units, keep out of known defences and minefields, and clear garrisons with the right weapons.
- 🧨 **They use their faction**: Raptor strikes, GLA tunnel attacks, hijacked dozers, early Helix and Chinook raids.
- 🤝 **They are fair allies**: AI players don't take the supplies of their own team.
- ⚖️ **They can play without cheats** (experimental): Pick a "no cheats" entry in the player list, and that AI gets no bonus money.

### Built on GeneralsX
- 🌐 **Cross-play**: Online lobbies through **GeneralsOnline (NGMP)** and LAN lobbies, across Windows, macOS (Apple Silicon) and Linux (x86_64).
- 🌋 **Modern graphics, audio and video**, without the old 32-bit and DirectX 8 parts.
- 🎯 **The original game**: Campaigns, Generals Challenge and skirmish.

---

## 🚀 Getting Started

### Download & Play
* 📦 **[Download the latest release](../../releases/latest)** for Windows (x64), macOS (Apple Silicon) or Linux (x64, Flatpak)
* 🎮 **[Get the original game on Steam](https://store.steampowered.com/app/2732960/Command__Conquer_Generals_Zero_Hour/)**, its game files are required (The First Decade, the EA App and retail CDs work too)
* 📖 **[Installation and game data guide](https://github.com/fbraz3/GeneralsX/wiki)** in the GeneralsX wiki, the steps are the same
* 🐞 **[Report a problem](../../issues)**, with your version from the options menu

### 🤝 Play Together
**All players need the same release.** Players with another version can't join on the network. Online, the lobby names them and the match doesn't start.

**Start a match**
1. Open **Multiplayer**, then **Online** to play over the internet, or **Network** to play on the same network.
2. The host creates a game.
3. The others join. If a player doesn't have the host's map, it is copied in the lobby.

**Save a match and continue it later**
1. Save the match in the quit menu.
2. The host creates a game and chooses the save with **Load Game**. Online, the lobby needs a password, otherwise the save is not copied to the other players.
3. The same players join and the host starts the match.

**If a player loses the connection**, the match is saved automatically with a name that starts with "Connection lost".
- **Network**: The host's lobby reopens with this save and the others join it automatically.
- **Online**: The host creates a new game with a password and chooses the save with **Load Game**.

### 📂 Asset Paths & Launcher Workspaces
GeneralsX automatically resolves game assets from multiple sources, preferring complete local workspaces (e.g., [GenHub](https://github.com/community-outpost/GenHub) profiles or portable setups) over the system registry. You can also specify asset paths explicitly:
* **Command-line**: Pass `-assetPath "<path>"` (and `-generalsAssetPath "<path>"` for base Generals data in Zero Hour).
* **Environment variables**: Set `CNC_GENERALS_ZH_PATH` and `CNC_GENERALS_PATH`.
* **Options.ini override**: Add `[Paths]` with `AssetPath = .\` and `GeneralsAssetPath = .\ZH_Generals\`.

See the [Running from a Launcher or Portable Workspace Guide](https://github.com/fbraz3/GeneralsX/wiki/How-to-Install-GeneralsX#running-from-a-launcher-or-portable-workspace) for complete details.

---

## 🛠️ Building from Source

GeneralsX uses CMake with predefined presets for supported platforms:

```bash
# macOS (Apple Silicon)
cmake --preset macos-vulkan
cmake --build build/macos-vulkan --target z_generals

# Linux (x86_64)
cmake --preset linux64-deploy
cmake --build build/linux64-deploy --target z_generals
```

In Generals and Zero Hour, open **GeneralsX > Gameplay > Simulation Rate** to choose
30 or 60 Hz for new single-player games. You can switch between games without
restarting. The setting is independent of the render cap and skirmish game speed.
For normal speed, leave `TickRate` at its default of 30 in `Skirmish.ini` or
`Options.ini`. The skirmish slider controls the rendering limit. Set it to
60 FPS or higher to see the smoother movement at 60 Hz.

The default is 30 Hz. To build with a 60 Hz default and 60 Hz multiplayer,
add the following CMake option.

```sh
cmake --preset linux64-deploy -B build/linux64-60hz -DRTS_EXPERIMENTAL_60HZ_SIMULATION=ON
cmake --build build/linux64-60hz --target z_generals g_generals
```

Multiplayer always uses the build rate. Peers need matching builds, including
in private GeneralsOnline games. LAN checks the rate when joining.

Both builds load retail 30 Hz and same-edition 60 Hz saves and replays. Each file
selects its own simulation rate without changing the preference for new games.
The load menus show both rates. The game keeps 30 Hz saves and recordings in
`Save` and `Replays`, and 60 Hz files in `60HzSave` and `Replays60Hz`.
See the [replay verification instructions](Tests/Replays/README.md).

For complete prerequisites, Docker workflows, and packaging guides, check the Wiki:
- 📖 [Building on macOS Guide](https://github.com/fbraz3/GeneralsX/wiki/Building-on-macOS)
- 📖 [Building on Linux Guide](https://github.com/fbraz3/GeneralsX/wiki/Building-on-Linux)

---

## 🤖 Contributing

Contributions are welcome, **including work done by AI agents**. Much of this project is written with them. What counts is that a change does what it says and was tested, see the [AI Contribution Policy](AI_POLICY.md) and the [Contributing Guide](CONTRIBUTING.md).

---

## 📜 Project Lineage & Credits

* **[Westwood Studios & EA](https://www.ea.com/)** created the Command & Conquer: Generals universe and released the source code.
* **[TheSuperHackers](https://github.com/TheSuperHackers/GeneralsGameCode)** modernized and stabilized that code.
* **[fbraz3](https://github.com/fbraz3/GeneralsX)** created GeneralsX, the cross-platform port that this fork is based on.
* **[Fighter19](https://github.com/Fighter19) & [feliwir](https://github.com/feliwir)** did the early work on SDL3, DXVK, and OpenAL in Zero Hour.

---

## 📄 License

GPL v3 with additional terms, see the [LICENSE](./LICENSE.md) file.

*EA has not endorsed and does not support this product. Command & Conquer is a trademark of Electronic Arts Inc. ZeroHour CrossPlay is not affiliated with EA, GeneralsX or GeneralsOnline.*
