# Versus

Choose **Versus** on the title screen, press **F8**, or open **Quick settings → Versus**. You can do this during a solo session. Return through **Solo** to resume where you left off. Each match runs a separate copy of the movie with its own input, clock, random state and results. No new campaign unlocks are required or awarded. VS CPU also fixes a [Gizmo landing bug](verification.md#versus-checks) that could leave the opponent below the floor after an interrupted takeoff.

![Versus menu with local, CPU, direct and relay choices](screenshots/versus-menu.png)

## Play on one device

1. Choose **Local 2P** to share the screen or **VS CPU** to play the computer.
2. Both players can choose any fighter. Select the same fighter twice for a mirror match. Player 2 gets a different palette. On a touch screen, tap the large banner for the side you want to change.
3. Player 1 selects an arena **before locking**. Tap an arena or cycle through them with X, Tab or a controller trigger. The five choices are Downtown, Underpass, Rooftop, Moonlit Ruins and Factory.
4. Lock each side. In **VS CPU**, lock your own fighter first and use the same controls to pick the opponent.
5. Win two rounds. Both fighters start with 1,000 health and each round has a 90-second clock. After the match both players choose **Rematch** to keep their picks. If either chooses **Pick again**, both return to selection once the other player votes. **Leave room** returns to the modes.

| Action | First keyboard seat | Second keyboard seat | Controller |
| --- | --- | --- | --- |
| Move or pick | Arrows | W A S D | D-pad or left stick |
| Lock, confirm or punch | Z | F | A or X |
| Kick | X | G | B or Y |
| Jump | Up | W | Up |
| Block | Down | S | Down or a shoulder |
| Power | C | H | Either trigger |
| Local pause or leave prompt | P or Esc | P or Esc | Start or Back |

Each connected controller has a seat in **Local 2P**. A keyboard and controller can be combined. For one controller plus a keyboard, give the pad to Player 1 and use the second keyboard seat for Player 2. In online play each machine uses **the first keyboard seat** or its own controller, including the joining player.

Android shows two sets of arrows and **Z X C** buttons in **Local 2P**. Each player gets half the screen. Your device must recognize enough simultaneous touches for both players. Tablets and controllers give you more space. In a local fight tap **II** or the timer for the pause menu. On a shared keyboard some combinations may be limited by the hardware.

Both human players share a camera that follows the midpoint of the fight. At long range, the edges limit retreat and knockback so you can still see each other. VS CPU keeps the original camera's preference for the human until the other fighter approaches the edge. The solo camera is unchanged.

## Guest fighters

The ten original fighters use the game's movement and attacks. The Power button triggers the move shown under each portrait. It recharges in 90 ticks. Standard button combinations still work. Campaign assists are disabled. Gold names in the picker identify four new fighters built from supplied visual references. See the [original edition inventory](editions.md) for what was actually found in the game.

| Guest | Movement and basic attack timing | Power | Recharge at 30 ticks/s |
| --- | --- | --- | --- |
| Red X | Robin | **Cross Step** marks the starting position, crosses the target after a short windup and queues a punch. At an arena edge he may stay in front. | 105 ticks / 3.5 s |
| Blackfire | Starfire | **Dark Nova** sends a violet projectile across the arena. Block it or get out of its path. | 110 ticks / 3.67 s |
| Terra | Jinx | **Fault Line** marks where the opponent was standing. Jump or move away before the eruption on its 16th tick. | 120 ticks / 4 s |
| Slade | Cyborg | **Iron Rush** briefly raises defense, closes the gap and throws a punch. | 100 ticks / 3.33 s |

The gauge beside your portrait carries the move's name. It fills while the power recharges, flashes when it is ready and stays lit until you use it. Press Power while standing or walking when the gauge is lit. Release it between attempts. It cannot cancel a hit reaction, recovery, jump or block. The guests share the base fighters' underlying attacks, sound banks and computer behavior. Balance and AI tuning are still experimental.

The guests use the same tight face crop as the original ten fighters. Their costumes follow individual poses in the installed movie. You can see Red X's scalloped cape and gauntlets turn as he punches, Blackfire float in Starfire's stance and Terra's hair trail behind her as she runs. Slade stands taller, with longer armored legs and heavier shoulder plates. His artwork changes his silhouette. The collision masks, reach and timing still come from Cyborg.

| Slade beside Robin | Red X connecting with Robin |
| --- | --- |
| ![Two fighters standing on the same street](screenshots/versus-slade.png) | ![A hit spark between the two fighters](screenshots/versus-red-x.png) |

[Check the guest poses, portraits and lettering](verification.md#guest-art-and-lettering).

## Play a friend online

Both players need the same game data and compatible player versions. Use the same release to start. You may use different operating systems, HD settings and display sizes. Each player installs the game locally. The network exchanges game identifiers, selections, inputs, timing and state checksums. No game files are transferred.

**Play with trusted peers.** The protocol is unencrypted. The six-digit code pairs a room and does not authenticate people. Use a trusted LAN or private network. Direct hosting listens on all IPv4 interfaces for the duration of the lobby. There is no public matchmaking service, automatic router configuration or bundled public relay.

### Direct connection

1. Player 1 chooses **Host**, notes the room code and TCP port (default **27886**), then selects **Open room**.
2. Share your reachable IPv4 address or host name, port and six-digit code privately. On the same LAN, use the host's LAN address. The address `127.0.0.1` only reaches the same machine.
3. Player 2 chooses **Join** and enters the host address, code and port. Choose **Connect**. Each player selects and locks one fighter. The host sets the arena and input delay.

Tap a field to replace it or use **Tab** to advance. The built-in keypad accepts digits, letters, periods and hyphens. Enter an address without a URL prefix and keep the port in the separate field. With a controller, press **A** to use the keypad, navigate with the D-pad, then choose **Next**. **B** backs out. Codes have six digits with a nonzero first digit.

### Private relay

If neither player can host a direct connection, use a Windows or Linux machine that both can reach. The included `bb_relay` pairs two outgoing connections per code and needs no original files. Android can create or join a room there. Replace the example address with the relay machine's own address on your private network.

```sh
# Linux
./bb_relay --bind 192.168.1.20 --port 27886 --once

# Windows PowerShell
.\bb_relay.exe --bind 192.168.1.20 --port 27886 --once
```

1. Start the relay and check its printed address. To test two clients on the same PC, bind to `127.0.0.1` instead.
2. Player 1 chooses **Relay host**, enters the relay address and port and opens the room. Keep this screen open.
3. Player 2 chooses **Relay join** with the **relay's** address, port and the host's code.

The relay binds to all IPv4 interfaces if you omit `--bind`. It can accommodate up to 12 active pairs. With `--once` it exits after the paired session closes. Omit that flag to accept more pairs. Stop it with Ctrl+C when finished. No server starts when you launch the player.

### Delay and interruptions

The host chooses **1–6 ticks** of delay. Start with **3** (100 ms). Lower it for a responsive LAN or raise it if the game often waits for input. Both players run the same simulation and wait for missing input. The game has no rollback.

* **Wrong room or missing room** — check the address and port, confirm the host has opened the room and make sure both sides chose the same direct or relay mode.
* **Game files do not match** — check the installed original and release on both sides. The portrait or sound settings on their own are not the game ID.
* **Match differed at tick …** — the peers disagreed on the simulated fight. The room stops. Record the first reported tick, release, platforms, fighters, stage, delay and whether you used a relay. Keep your files and connection details private.
* **Lost connection** — an online leave prompt keeps the fight running with neutral input. Backgrounding the app or losing contact can time out the match. Start a new room to reconnect. A score already confirmed by both players remains visible after one leaves.

See [how the multiplayer tests work](verification.md#versus-checks). The original game only supplies a single-player reference for this port.
