ZeroHour CrossPlay, an independent fork based on GeneralsX 1.5.1.

All players need this release, otherwise matches with AI players go out of sync.

## New in 1.6.15

- **New name: ZeroHour CrossPlay.** The project moves to https://github.com/ZeroHour-CrossPlay. This release looks for updates there by itself and falls back to the old address until something is published. Older versions update to this release first, then follow along. Your game folder, settings and saves stay as they are.
- **Network games:** players with different releases can no longer join each other. Since 1.6.4 the game let them in, and matches with AI players then went out of sync.
- **Online lobbies:** the chat names players who seem to have a different version, and the host sees who is missing when pressing Start.
- **"Update Required" opens the download page** instead of a page with raw data.

## New in 1.6.14

- **Online after a match:** both players leave the old lobby and meet again in a new one, so a second match in a row starts for both. Before, the host started alone and the guest stayed in the lobby. Tested with two matches in a row on two PCs.
- **A local preview build no longer asks for an update before going online.** It compares version numbers, so 1.6.14 is newer than 1.6.13.
- **Mines:** AIs remember the buildings whose mines went off and keep infantry and light vehicles away from them. They test suspect buildings of the same player with a few shots first. China AIs buy mines for exposed buildings. Where a minefield keeps killing their units and no enemy fights there, a dozer or worker clears it, now and then; a GLA worker may come through a tunnel near the field.
- **China Rush AI:**
  - It opens with a Helix with a bunker and Tank Hunters (the Infantry general adds a Minigunner) and hunts supply trucks and workers.
  - The Helix cannot outfly jets, so it goes for parked jets and for an Airfield that has no jets yet.
  - Against USA, two Gattling tanks wait behind the supply pile the Chinooks load at, and never retreat. The Nuke rush builds them besides its Battlemasters.
- **Nuke general:** a badly damaged Battlemaster or Overlord drives into the most valuable enemy group nearby and explodes there. The Nuke rush builds tanks only, at first.
- **Air Force Rush AI:** against USA or GLA, it opens with a Combat Chinook full of Missile Defenders that hunts workers and dozers.
- **GLA Rush AI:**
  - It may dig a tunnel hidden at the edge of the enemy base. It loads its army into the tunnel network at home while the tunnel is dug, and attacks out of it.
  - On large maps, GLA AIs dig a forward tunnel short of the enemy base, and attack waves ride through the network.
- **All AIs:**
  - Units at home defend the base together.
  - Attack waves are weighed against the whole enemy army seen, not only the target's defences.
  - Counter units follow what the AI lacks against the enemy's air, armour and infantry.
  - Artillery joins late waves.
  - Stealth Fighters with Bunker Busters and Chinook Combat Drops clear garrisons.
  - Light vehicles keep out of known defences.
- **AI without cheats:** an AI without cheats now builds its base even when an ally's unit stands on its start.
- **From Janis's Hostile Dawn and Defcon games:**
  - Garrisons are cleared by the units that can do it (flame, Microwave, toxins, flash-bangs, neutron shells), and long-range artillery shells them from out of reach.
  - Idle units at home join the nearest fight that can still be won, or wait behind their own defences.
  - A lost Command Center is rebuilt behind the base, and a Rush AI builds it again later in the match.
  - Superweapons and Strategy Centers are built behind the base.
  - An Air Force AI with a lot of money builds a War Factory and counter units. Its Raptors strike guns at a Sneak Attack exit together with the exit, and follow an ally's beacon.
  - Capturing infantry gives up when shot.
  - USA keeps at most two Sentry Drones.
  - Idle units pick up crates.
  - Technicals avoid spots where they were hit.
  - A badly damaged transport unloads its passengers.
  - A Rush AI that lost its Barracks or War Factory builds a new one.
- **Upstream:** GeneralsX changes up to 22 December 2026:
  - online lobby and chat fixes;
  - looped sound effects;
  - a 30/60 Hz setting for single-player games;
  - safer preference files;
  - and more.
- Replays from 1.6.2 and later play back unchanged (checked with eight recorded games).

## New in 1.6.13

- **New, experimental: AI without cheats.** The player list in skirmish, LAN and online lobbies offers "Maverick Army (no cheats)" and "Rush AI (no cheats)", chosen per AI player. Such an AI gets no bonus money from its skirmish scripts and may not build where units stand, like a human. In test games it had about a quarter of the army of a normal AI. The usual entries keep cheating as before.
- Infantry with the capture upgrade takes oil derricks and other tech buildings instead of shooting them, and captures valuable enemy buildings (Command Centers, Supply Centers, War Factories and more) where its side is clearly stronger.
- Builders: an AI that lost all its builders buys a new one first. With $8,000 or more it keeps two builders, from $20,000 three, and from $15,000 a second Barracks, so bonus money no longer sits in the bank. When all builders are busy and every factory is training, another builder comes.
- Income: the AI watches how much money is left in its supply piles and, below $10,000, invests in lasting income first (oil derricks, Black Markets, hackers, Supply Drop Zones) while it keeps training units. Every army captures oil derricks with several soldiers at once. Chinese hackers fill the Internet Center first, the others spread out behind the base.
- Power: the AI keeps a spare power plant whenever it can pay one; the USA buys Control Rods and China uses Overcharge while power is short.
- GLA Hijackers follow moving Dozers, take the real range of stealth detectors into account and scout again before they strike: in 24 test games 16 Dozers were stolen instead of 3. A stolen Dozer drives home out of gun range and right away puts down a power plant there (with plenty of money also a Command Center); the AI's own workers finish them. Demolition Technicals no longer get caught in their own blast.
- A Rush AI that sold its Command Center builds it again once it has bought a general's power that is fired from there.
- Replays from 1.6.2 and later play back unchanged (checked with five recorded games). All players need this release for matches with AI players.

## New in 1.6.12

- Air Force AI, tunnel strikes: the Stealth Fighter and two Raptors gather at a safe point first, then the Raptors follow the Bunker Buster about 1.3 and 2.4 seconds later, so their missiles land on the units leaving the tunnel. In 90 controlled strikes every tunnel group and all 420 ejected units were hit.
- Air Force AI: Raptors go for repairs at 30 % health instead of 87 %, so more of them are ready; partly armed jets only take targets they can finish; no more chasing planes across the map; an enemy Sneak Attack exit near the home airfields gets top priority; strikes avoid overlapping anti-air; spare Chinooks shield airfields and defences with their lasers.
- GLA opening raids: the Technical leaves at about 2:00 instead of about 5:00, takes a safe route around known defences, picks another economic target if the first is guarded, drops its crew only where the car can get away again, and drives home afterwards. The Stealth General sends a Hijacker on foot after a close enemy's dozer or supply truck, and a full car on longer distances.
- Hijackers are kept for vehicles worth stealing; demolition crews hold their fire until everyone is out, then harass the enemy economy.
- Battle Buses fill up faster (crews trained in parallel), attack moving targets, and are taken back and refilled when their driver is sniped.
- Superweapon generals plan enough power and keep a spare plant; infantry captures neutral buildings and garrisons empty ones; Lotus stops a capture when ordered away; superweapons and other powers aim at what is worth most; late Terrorists only go with a Technical to a reachable, unguarded target; Avengers are bought according to the enemy's air force; a unit left alone keeps fighting only where it is stronger, otherwise it falls back.
- Replays from 1.6.2 and later play back unchanged (checked with four recorded 1.6.11 games). All players need this release for matches with AI players.

## New in 1.6.11

- The Air Force AI's Raptors strike War Factories with enough jets to destroy them (three at full health). All of them leave together, so they fire at about the same moment, and with six gathered they hit two War Factories at once. While such a strike waits for its jets, the wing holds them back; only enemies at its own base come first. In four test matches on Hostile Dawn it destroyed more buildings (295 instead of 280) and twelve times took out two War Factories at once.
- Enemies at an ally's base or beside the team's units count as close for the Raptors, like enemies at their own base.
- The Air Force AI now buys Laser Guided Missiles for its Raptors. Its shopping list had the upgrade under a wrong name.
- Raptors no longer fly at a Chinook hovering over its base again and again without hitting it; only Chinooks on their way are targets.
- Replays from 1.6.2 and later play back unchanged.

## New in 1.6.10

- **Rush AI can be chosen in online lobbies again.** The slot flipped back to what it was before. The online server only knows the usual AI types, so the lobby now reports a Rush slot as Maverick there and keeps it as Rush in the game. All players need this release.
- GLA AI opens some games with a Technical raid instead of its usual start, different from game to game: two Hijackers and three rocket soldiers, five rocket soldiers (against China too), or Terrorists (five for a War Factory, two for a power plant). The Technical looks at the supply piles of the enemy base, goes for supply trucks it has spotted (nearest first) and the main pile when it has seen none, and drops the raiders there. They stay in the enemy base and ride on to the next pile, and only the Technical drives home.
- GLA AI fills Battle Buses with rocket soldiers, and its vehicles pick up the crates that destroyed enemy vehicles leave behind.
- Hijackers defend their own ground first, for example against the first unit from an enemy War Factory, and walk behind their army. The Stealth General's Hijackers hunt hidden only early in the match and away from stealth detectors. Jarmen Kell goes for dozers, Overlords and Emperors first and snipes other units on the way.
- Fixes from a playtest on Twilight Flame:
  - AIs use Sneak Attack only after they have unlocked it with a promotion.
  - The USA AI no longer runs Hold the Line before Search and Destroy.
  - AI base defenses go to the real entrance, no longer to a cliff edge that has no way through.
  - Units sent somewhere they cannot reach go to the nearest reachable place instead of waiting forever.
  - The Air Force AI no longer builds defenses at the supply piles inside its base.
  - No more Technicals after minute 7.
  - At most two Avengers, plus one for every three enemy aircraft seen. Idle anti-air units go along with attack waves.
  - A vehicle that AI infantry crews joins the next attack wave instead of driving off alone.
- The Air Force AI's King Raptors ignore missile anti-air (Stinger Sites, rocket soldiers, Patriots, Missile Defenders), which their laser shoots down. They attack War Factories, power plants, Palaces, Strategy and Propaganda Centers, airfields and supply Chinooks, with as many jets as the target needs. In three test matches the Air Force players destroyed about 40% more buildings.
- Replays from 1.6.2 and later play back unchanged.

## New in 1.6.9

- **A desync in network games is fixed.** Tanks and other tracked vehicles that were about to arrive could steer by a leftover number in memory, which differs between computers, so a match went out of sync now and then. This bug is in the original game and in upstream GeneralsX too. All players need this release.
- GLA AI trains a Hijacker in the barracks once it has seen an enemy dozer, and steals an unguarded dozer, then an unguarded Overlord or Emperor, then any vehicle in reach. A stolen dozer lets it build that army's base. In a 1v1 against America or China, which start with dozers, the Hijacker comes early and waits outside the enemy base; in tests the Stealth General, who needs no Palace for it, lost far fewer Command Centers. In team games the early Hijacker did not pay off, so there it still waits for a dozer to show up.
- Damaged AI units heading home, Black Lotus on her way out and Rocket Buggies stepping back go around the enemy guns they know of instead of straight past them. Black Lotus also goes around stealth detectors to reach her target.
- Every Strategy Center an AI owns, its own or a captured one, runs Search and Destroy. In tests it beat Bombardment, Hold the Line and switching plans by situation. The USA AI used to pick no plan at all.
- Replays from 1.6.2 and later play back unchanged.

## New in 1.6.8

- **Online works again.** Since GeneralsX 1.5.1 came out, the game refused to go online with "A newer version of GeneralsX (1.5.1) is available". The check now compares with this fork's own releases: an upstream release no longer locks you out, and a newer fork release, which the game downloads by itself, still has to be installed first, so friends stay on the same version.
- Based on GeneralsX 1.5.1, with its fixes: a message when QuickMatch cannot start, VSync on by default, smoother frame timing on Mac and Linux. Also from upstream: chat between Mac and Windows players arrives intact, and UTF-8 names show correctly in the online menus.
- The No Rush box in the network lobby no longer covers the army list of the last player slot when it opens.
- Replays from 1.6.2 and later play back unchanged.

## New in 1.6.7

- A captured enemy worker only puts building sites down and moves on: first that army's Command Center, then its power plant, then the Supply Center, War Factory and Strategy Center as soon as each one is allowed. Two sites at most at a time. The AI's own workers at home finish them, so the captured worker is busy only for a moment.
- Its power plant comes first even when the AI has power enough, because it opens that army's Supply Center. Barracks and base defenses (Patriot, Firebase) wait until money is plentiful.
- Replays from 1.6.2 and later play back unchanged.

## New in 1.6.6

- Rocket Buggies fire their volley and pull back out of the enemy's reach while they reload, and strike units they outrange. In tests they destroyed about half again as many units per lost Buggy.
- GLA AI takes the Scud Launcher promotion and keeps two or three Scuds, which no longer leave through the tunnels to defend. Where its team's army holds the ground within Scud range of an enemy base, a worker walks there and digs a Tunnel Network for the Scuds to fire from and reload in, preferably behind a cliff the enemy has to drive around. The Stealth General has no Scuds and skips this.
- China AI sends Black Lotus alone to unguarded buildings, around stealth detectors: she steals money from supply buildings and captures Command Centers, Supply Stashes, airfields with aircraft, war factories and power plants. Once spotted near armed enemies she breaks off and comes home, and looks for a quieter target. She no longer joins attack waves.
- A captured enemy Command Center or Supply Stash trains a worker of that army. It builds that army's power plant first, then its higher technology: Supply Center, War Factory, Strategy Center or Propaganda Center, airfield. Barracks and base defenses follow only when money is plentiful. Captured production buildings train their best units, and a Strategy Center uses Search and Destroy. GLA without power trains everything at half speed, so the power plant alone doubles its production.
- Jarmen Kell prefers dozers and workers, and AI infantry climb into empty vehicles nearby.
- GLA AI digs a Tunnel Network in a human teammate's base after six minutes and sends help through it when that base is attacked.
- AI teammates join an attack only when the target is not much farther from them than from the attacker. On Hostile Dawn their help used to arrive after the fight.
- Replays from 1.6.2 and later play back unchanged.

## New in 1.6.5

- **The game updates itself.** At start it looks for a newer release of this fork and downloads it in the background while you are in the menus (slowly during a match), checked against GitHub's checksum. It installs when you quit; the button at the bottom right shows the download and then *Update … ready - click to restart*. Windows replaces the files in the game folder and keeps your own files there (Options.ini, hotkeys), Mac swaps GeneralsXZH.app, the Linux Flatpak reinstalls its bundle. A folder the game cannot write to (Program Files, or a Mac app started from Downloads) gets a button to the release page instead. Install this release by hand once; later ones arrive by themselves.
- Air Force AI attacks with its Raptor wing only where it has seen the whole route. Elsewhere the wing covers its allies. On Hostile Dawn the pocket now loses about half as many aircraft.
- Air Force AI takes the Spy Drone with its first promotion and the Carpet Bomb with its second, and uses both. Where the enemy starts close, as on Defcon 6, its Raptor wing stops at eight Raptors, so more money goes to the ground army. Where it starts far, as on Twilight Flame, the wing grows to twenty Raptors once the money is there, and to twenty-four when the AI is rich.
- AI units use their own abilities: Comanches fire rocket pods into groups of enemies (the AI now buys the upgrade), Jarmen Kell shoots the crews out of expensive vehicles, Missile Defenders fire their laser-guided missiles and Black Lotus shuts down enemy vehicles. Rockets are not fired where they would hit your own units.
- AI teammates join your attacks. When six or more of your units fight at an enemy base, your AI allies send their free army there, at most every 45 seconds. Allied AIs already attacked together; now they also follow a human teammate.
- AI players place a new Supply Center only where no own one already serves the pile, and also use a supply in their own base that they have not seen yet. On Tournament Desert the rush AI built 12 to 17 Supply Centers before, several of them side by side; now it builds 4 to 6.
- AI attacks go for supply buildings, then the Propaganda or Strategy Center, war factories and airfields, then power plants and barracks. The Command Center comes last. Power plants rank higher when they power base defenses.
- AI artillery that outranges a base defense shells it, while shorter-ranged units wait outside its reach. The range check reads a Patriot Battery's own range, not the longer range it borrows from a neighbouring Patriot.
- Away from Hostile Dawn the Raptor wing guards the side of the base the enemies come from, and Raptors remember where hidden anti-air shot at them.
- Stinger Site soldiers stay at their site. Before, the AI sent them on raids, where they died and the site replaced them for free.
- The AI trace (`-aiTrace`) also logs captured oil derricks, money from scripts and crates, construction sites and the AI's attack targets.
- Replays from 1.6.2 and later play back unchanged.

## New in 1.6.4

- Press **Pause/Break** or use **Pause** and **Resume** in the in-game menu. In multiplayer only the host pauses, and play resumes after two minutes. A pause no longer opens the disconnect window.
- The online host keeps Rush and Maverick army, color, start and team selections when returning to the same lobby. A lobby refresh no longer switches the host back to an older map.
- AI superweapons aim at the largest group of enemy units and buildings, across all opponents.
- GLA AI fills its tunnels with its strongest units and a worker, then launches the Sneak Attack. They come out together at the new tunnel, and the worker digs another Tunnel Network there. While that tunnel stands and the fight goes well, more units follow through it. The raiders split up and go for aircraft on the ground and working supply units first.
- GLA AI sends Rebels to the oil derricks on its side early and builds a Tunnel Network beside each derrick it holds. It starts the capture research as soon as it sees a free derrick and trains missing Rebels sooner.
- GLA AI uses its tunnels as one network: when an outlying tunnel comes under attack, idle units at home travel through the network and the healthy ones come out there. Units healing inside stay. Stealth GLA AI prefers Quad Cannons.
- Air Force AI builds ten Raptors before any Stealth Fighter, and Stealth Fighters only after seeing enemy units use tunnels. Against Stealth GLA it holds its Spy Satellite only while a Stealth Fighter with Bunker Busters is ready.
- Saved games keep the AI's plans, such as a running Sneak Attack raid or Raptor strike.
- On Hostile Dawn, King Raptors gather before strikes and fly around known anti-air. With four or more ready, pairs hit several Quad Cannons or Gattling Tanks at the same moment. Two Raptors attack an Emperor or Overlord, one an ordinary tank. The pocket skips barracks.
- On other maps with at least three players per team, the Air Force AI adds the same Raptor wing from minute 10, once its base stands: up to twelve Raptors next to its ground army, with paired strikes on anti-air. Starting it earlier left the base open on Defcon 6.
- Flanks keep mobile anti-air near the pocket entrance and spread the rest across the oil approaches. Surplus vehicles advance, and Tank Hunters can occupy nearby bunkers.
- After a desync the game writes a report of about 66 MB to the Debug folder. Only the newest five are kept now.
- Replays from 1.6.2 and later play back unchanged. Replays from 1.6.1 and older go out of sync.

## New in 1.6.3

- On Hostile Dawn, place an Air Force General in the corner between two allies on a three-player team. Maverick and Rush automatically coordinate the pocket and flanks. You can play any of the three roles yourself.
- The pocket builds King Raptors, patrols friendly airspace and attacks in pairs. Against GLA, Stealth Fighters use Bunker Busters and the Raptors target the same tunnel to catch the evacuation. Air Force reserves Spy Satellite to maintain detection on Stealth tunnel approaches.
- Flanks contest oil derricks, provide anti-air cover, intercept capture infantry near held oil and support Raptor strikes. The AI can share a flank supply once its owner has a second source and enough cash.
- Air Force prioritizes targets already engaged by allies, checks the approach before raiding exposed airfields and keeps a reserve. Raptors turn back if they spot new anti-air defenses on approach.
- GLA limits Radar Vans on every map. It counts queued ones and builds Quads instead of duplicates. Fixed defenses cover the approaches. Infantry can finish capture orders without being reassigned to scouting.
- Online AI slots keep army, color, start and team selections across refreshes and AI changes. The host checks that guests received the same settings.

## New in 1.6.2

### Team play and replays

- LAN and Generals Online check the simulation profile and tick rate, also with No Rush off.
- Random starts favor nearby teammates and keep manually selected positions.
- Maverick and Rush allies share targets, assemble for timed attacks, help threatened allies and divide supplies. They adjust production to scouted threats and send damaged units for repairs. Rush can switch to rebuilding after costly raids.
- During No Rush, AI players start mobilizing in the last 30% of the countdown, up to three minutes. Base defenses wait until the final minute.
- Keep Last Replay and save an extra copy with the date, map, version, No Rush duration and armies grouped by team. Set AutoNameReplays to no in Options.ini to disable automatic naming.
- Hold Alt during replay playback with the player list enabled to see spending, estimated army value and the latest AI decision alongside income.

### No Rush

- Hosts choose No Rush in the Skirmish and LAN lobbies, and when creating a Generals Online game. The choices are Off, 5m, 10m, 15m, and 20m.
- While the countdown runs, hostile attacks and captures against a player's units and buildings in their starting base are blocked. You can scout enemy bases and fight in neutral territory. Scouts inside an enemy base can be attacked by that base's defenders.
- AI armies prioritize supplies and renewable income, then prepare defenses in the final minute based on their scouting. They keep their Command Centers for the whole match.
- Online guests confirm the host's rule before the match can start. Use matching versions on both sides of a LAN match.

### Rush AI

- Added Rush AI as a selectable opponent. Its openings use both armies when the opponent faction is known.
- Rush AI fields Humvees with Missile Defenders, uses Chinese Helix or War Factory openings by matchup, and pressures early with GLA Technicals.
- Outside No Rush, Rush AI sells its Command Center once it has enough builders and a supply site. Loaded Humvees use passenger weapon range and a clear withdrawal path to kite.

### AI openings and economy

- AI players build defenses where the closest enemies enter their base, for example at the side ramps on Defcon 6. Before, these defenses followed path markers that many maps do not have.
- AI players keep their buildings and defenses on the level of their base, if there is space. In small bases, such as the top and bottom of Defcon 6, they built many of them down in the open.
- GLA AI starts with a Supply Stash. USA and China AI start with power, send the second dozer to build the barracks, and use the first dozer for the first Supply Center when power is ready. A safe second supply inside the base can support another early Supply Center.
- AI construction safety ignores harmless effects such as Spy Satellite markers. One of these markers prevented a China ally from building in its own base on Defcon 6.
- Maverick armies invest in renewable income as the match progresses, using hackers, Supply Drop Zones, or Black Markets according to faction.
- Starting a new skirmish or an online match with one human player refreshes the random seed.

## New in 1.6.1

- AI players share the supplies of a map better with their allies. They no longer build at supplies that an ally uses or that are in the base of an ally. Supplies outside of the bases are free for everyone. If an ally has no worker left and no building that can produce one, the AI may use the unused supplies in that base.
- AI players no longer build supply centers next to enemy bases. They only use supplies that are not much closer to an enemy than to their own team.
- A Maverick Army AI that runs out of supplies saves its money for the next supply center, instead of spending it on units and defenses first.
- AI players always find a place for the supply center in their own base. In a crowded base they could end up without one for the whole match, which also blocked all their other buildings.
- Replays of online matches contain the AI players, so they can be watched. Online replays with AI players from older versions stay unusable.
- What a Maverick Army AI knows about enemy buildings no longer depends on the settings and the frame rate of each PC. This made replays go out of sync and could do the same to online matches.

## New in 1.6.0

- "Load Game" also works in online lobbies that record statistics.
- The player list in the lobby shows all AI players, including Maverick Army, without scrolling.
- After a lost connection in an online match, all players return to the lobby list and are told that the match was saved and how to continue it.
- Linux download (Flatpak).
- Multiplayer savegames: save a match in the quit menu, then continue it with "Load Game" in a lobby. The save is copied to every player who needs it. In the online lobby this only happens in lobbies with a password.
- Custom maps are copied to the other players in the lobby, before the host starts the match. If a player has a different version of the map, that version is moved to the `MapBackups` folder in the user data of the game.
- If the connection to a player is lost, the match is saved automatically. After the score screen, the host's LAN lobby reopens with this save and the other players join it again.

Multiplayer savegames are tested on Windows, over LAN and in the online lobby, and between Windows and Linux. They are not tested on macOS yet.

## Fork features

- Grid hotkeys and keyboard-layout-aware labels are enabled by default. Set `GridHotkeys = No` and `KeyboardOverlay = No` in `Options.ini` to turn them off.
- Customizable default keys include Select Same Type, Select All, Stop, Return to Base, Idle Worker, Beacon, and Generals Promotions. Use `KeyBindings = Retail` for the original bindings.
- Logs map transfers to `MapTransfer.log` in the options directory.
- For multiplayer, use the same release and mod versions across players.

## Downloads

- Windows x64 — extract `windows-x64-GeneralsXZH.zip` into an existing licensed Zero Hour installation. Keep the executable and bundled DLLs together.
- macOS Apple Silicon — extract `macos-arm64-GeneralsXZH.zip` and move `GeneralsXZH.app` to Applications.
- Linux x64 — run `flatpak install --user linux-x86_64-GeneralsXZH.flatpak` and put the Zero Hour game data into `~/GeneralsX/GeneralsZH`. It replaces an installed Flatpak of the original GeneralsX.

All builds require original Zero Hour game data. Follow the [GeneralsX installation guide](https://github.com/fbraz3/GeneralsX/wiki/How-to-Install-GeneralsX).
