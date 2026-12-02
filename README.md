# ServerUtility — StarRupture Server Plugin

Adds remote administration and server management features to a [StarRupture](https://store.steampowered.com/app/1631270/StarRupture/) dedicated server.

**Target:** Dedicated server only

---

## Features

### Command-Line Server Settings
Pass server configuration directly on the command line, bypassing `DSSettings.txt` entirely. The save game name is always `AutoSave0.sav`, and `StartNewGame` / `LoadSavedGame` are set automatically based on whether an existing save is found.

| Parameter | Required | Description |
|---|---|---|
| `-SessionName=<name>` | Yes, for command-line settings | Session/server name. Without it the game reads `DSSettings.txt` as usual |
| `-SaveGameInterval=<seconds>` | No | Autosave interval (default: `300`) |
| `-RconPort=<port>` | Only for RCON | TCP/UDP port for RCON and Steam Query. No default: RCON does not start without it |
| `-RconPassword=<password>` | Only for RCON | Password for RCON authentication |

**Example:**
```
StarRuptureGameSteam-Win64-Shipping.exe -SessionName="My Server" -SaveGameInterval=600 -RconPort=27015 -RconPassword=secret
```

### Source RCON
Authenticated remote command execution over TCP, compatible with any standard RCON client. RCON is disabled unless both `-RconPort=` and `-RconPassword=` are provided.

See [RCON_README.md](src/RCON_README.md) for supported commands and client compatibility.

### Steam A2S Query
UDP server browser integration exposing player counts, server name, and map info to tools that support the Steam query protocol.

### Remote Vulnerability Patch
Blocks a known exploit in the game's built-in HTTP server that allows unauthenticated remote code execution. Enabled by default.

See the [vulnerability announcement](https://wiki.starrupture-utilities.com/en/dedicated-server/Vulnerability-Announcement) for details.

### Server Admin Window
An in-game window for managing the server from inside the game. It comes from the client file (`ServerUtility-Client-*.zip`), which is installed on the admin's own PC the same way as the server file. Players who are not admins can open it too and see a read-only view (see [What players see](#what-players-see)).

#### Open it
Press `F6` to open and close the window. To change the key, edit the `ToggleKey` setting in the `[Window]` section of `ServerUtility.ini`; the new key applies the next time the mod loads. Setting `Open=1` in the same section also opens the window. F6 is also the default key of DecorationRemover; if you use both, change `ToggleKey` here.

<!-- IMAGE: su-admin-open.png | The Server Admin window open in game, on its Mods tab, as an admin sees it -->

#### Become an admin
You pair your PC with the server once. After that the window opens straight to the admin tabs.

1. The host makes sure you are on the admin list. In the server's RCON console, `player ids` shows each connected player's ID, and `admin add <id>` puts that player on the list. (A server with no admin yet can also be claimed from the prompt a joining player sees; the claim code is in the server log, and `admin code` shows it.)
2. Join the server with the client installed and open the window. It says the server needs this PC paired and shows a **Pairing code** box.
3. The host runs `admin pair <id>` in the RCON console with your player ID. The reply shows a one-time code, like `K7PQ4MXR`. It works once and for 10 minutes; running the command again gives a new code and the old one stops working.
4. The host gives you the code. Type it into the **Pairing code** box and press **Pair**.
5. The window turns into the admin view. The server remembers your PC, so next time you join you don't need a code.

<!-- IMAGE: su-admin-pair.png | The pairing screen with the Pairing code box and Pair button, as a player who is on the admin list but not yet paired sees it (use a placeholder code) -->

Good to know:
- After 5 wrong codes the window stops taking codes. Reconnect, or ask the host for a new one.
- `admin unpair <id>` makes the server forget that admin's PC. A player loses the pairing when none of Admin, Exempt rules or Sections is left.
- If the server's address changes from the one you paired on, the window asks for a new code.

#### What the admin tabs do
The tabs are **Mods**, **Players** and, when the server supports it, **Server**.

Changes on the Mods, Players and Server tabs are not sent right away. A changed row gets a `*` in front. Press **Apply** at the bottom (it shows how many changes are waiting) to send them all at once, or **Revert** to drop them and reload what the server has. If someone else changed the server in the meantime, the window says so and refreshes; make your change again.

##### Mods: which mod features players may use
This is where you choose what players can do with each mod. Each mod on the server has a heading you can open. Inside it is a table with one row per feature, plus a **Whole mod** row at the top that covers every feature of that mod. Each row has a drop-down:

- **Allow**: players can use it.
- **Deny**: players can't.
- **Admins only**: only paired admins can use it. (Shown only when the server supports it.)
- **Default**: you set no rule. The feature follows the **Whole mod** row if you set one, otherwise the choice at the top of the tab. A few features are off for players by default; they read **Admins only (default)** or **Deny (default)**.

A feature's own row wins over the **Whole mod** row. The **Players** column shows how many players on the server have that mod. The box at the top, **Filter mods and features**, narrows the list.

At the top of the tab:
- **Mods without a rule are**: **Allowed** or **Denied**. It applies to every feature with no rule.
- **Message shown to refused players**: the text a player sees when a feature is turned off for them.

Rules that name a mod or feature the server doesn't know about are listed at the bottom under **Rules that match no known feature**, each with an **Unset** button.

To turn a feature off for players: open the mod, set its row to **Deny**, press **Apply**. From then on players see that feature as turned off. To let only admins use it, choose **Admins only** instead.

Mod authors: [Add your mod's rules to ServerUtility](docs/mod-rules.md) shows how a mod's features appear here and how the mod follows these rules.

<!-- IMAGE: su-admin-mods.png | Mods tab as an admin: one mod open, the Rule drop-down on one row, one changed row marked with *, the Apply and Revert buttons at the bottom -->

##### Players
Every player on the server's list, online players first (marked `(online)`). **Filter players** narrows it by name, ID or label. To add a player by ID, type it in **Add a player by ID** and press **Add**; the new entry has nothing turned on until you tick something.

Each row has:
- **Admin**: lets that player use this window and the admin commands. The last admin can't be removed here; use the RCON console for that.
- **Exempt rules**: the player is not stopped by any of the mod rules.
- **Sections**: a button reading **Server rules** or **N chosen**. It opens a list of mod features you can tick for this player. A ticked feature is one that player may use, ahead of the server rules, even if the rules deny it for everyone else. With nothing ticked, the server rules apply to that player as usual. Sections and Exempt rules take effect once that player has paired (`admin pair <id>`).
- **Mods**: how many mods the player has. Click it to see their names and versions.
- **Actions**: **Kick** (online players only) asks for an optional reason, then removes the player from the server right away; it does not wait for **Apply**. An admin can't be kicked; take the Admin tick off first. **Remove** takes the player off the list (an online player stays listed with nothing ticked).

<!-- IMAGE: su-admin-players.png | Players tab as an admin: the player table with the Admin, Exempt rules and Sections columns and the Kick and Remove buttons -->

##### Server
Shown only when the server supports it. **Stack size** raises every stackable item's stack to the number you type. Press **Set** to use it, or **Off** (or 0) to go back to the game's own sizes. Then press **Apply**.

#### What players see
A player who is not an admin sees a short, read-only version of the Mods tab. The top says "You are not an admin on this server." If the host set a message, it shows under **Message from the host**. Below it, each mod opens to a table with its features and one word per row in a **For you** column:

- **Allowed**: you can use it on this server.
- **Turned off**: the server doesn't let you use it.

The **Filter mods and features** box works the same as for admins. There is nothing to click that changes the server.

If the window says "This server does not offer in-game admin.", the server doesn't have the admin tool on. If it says to update the ServerUtility admin client, install the newest client file.

<!-- IMAGE: su-admin-player-view.png | The window as a player who is NOT an admin sees it: not-an-admin line, message from the host, one mod open with Allowed / Turned off rows -->

### Admin API

An HTTP JSON API for remote server administration.

> **The admin panel is currently disabled in this build.** The code that starts it is commented out in `src/plugin.cpp`, so setting the keys below does nothing yet. The rest of this section describes how it is meant to work once it is switched on.

To enable it, set `Enabled=1` and `ApiKey=<your-key>` in the `[AdminPanel]` section of `ServerUtility.ini`. The key must be at least 16 characters, or the panel does not start and the log says so. `SessionExpiry` (seconds, default `3600`, between `60` and `86400`) sets how long a session token lasts. All endpoints are `POST`, all bodies are JSON, and all protected endpoints require a `session_token` obtained from `/auth/login`.

Base URL: `http://<server-ip>:<game-http-port>/ServerUtility/api`

#### Authentication

##### `POST /auth/login`

Exchange your API key for a session token. After 5 wrong keys within 60 seconds, every login is refused with `429` until the 60 seconds are up. The count is shared by everyone who calls the panel, because the request does not say where it came from.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/auth/login \
  -H "Content-Type: application/json" \
  -d '{"api_key": "your-secret-key"}'
```

Response:
```json
{"ok": true, "session_token": "abc123..."}
```

---

#### Players

##### `POST /players/list`

List all currently connected players with their index, name, ping, IP (empty in this build) and player ID. `id` is the player's ID.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/players/list \
  -H "Content-Type: application/json" \
  -d '{"session_token": "abc123..."}'
```

Response:
```json
{"ok": true, "players": [{"index": 0, "name": "Alice", "ping": 42, "ip": "", "id": "76561198000000001"}]}
```

##### `POST /players/kick`

Kick a player. Send `player_id` (the `id` from `/players/list`) to name the player by ID. Without it, send `player_index` and `player_name` from the list: the name must belong to exactly one connected player, at that index, or the request fails ("player not found", or "more than one connected player has that name, send player_id"). `/players/ban` and `/inventory/give` name the player the same way. A `player_index` without a name is refused.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/players/kick \
  -H "Content-Type: application/json" \
  -d '{"session_token": "abc123...", "player_index": 0}'
```

Response:
```json
{"ok": true}
```

##### `POST /players/ban`

Ban a player (named as for kick). Kicks them immediately and appends their player ID and name to `Plugins\ServerUtility\bans.txt` (and the IP, when it is known). **Nothing reads `bans.txt`, so a ban is only a kick plus a record: the player can rejoin.** If the record cannot be written the player is still kicked and the reply is `{"ok": false, "error": "kicked, but the ban could not be recorded"}`. There is no unban.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/players/ban \
  -H "Content-Type: application/json" \
  -d '{"session_token": "abc123...", "player_index": 0}'
```

Response:
```json
{"ok": true}
```

---

#### Wave Control

##### `POST /wave/status`

Get the current wave state.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/wave/status \
  -H "Content-Type: application/json" \
  -d '{"session_token": "abc123..."}'
```

Response:
```json
{"ok": true, "in_progress": true, "paused": false, "type": 1, "stage": 2, "progress": 0.4500}
```

##### `POST /wave/start`

Start a wave of the given type.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/wave/start \
  -H "Content-Type: application/json" \
  -d '{"session_token": "abc123...", "wave_type": 1}'
```

Response:
```json
{"ok": true}
```

##### `POST /wave/cancel`

Cancel the currently active wave.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/wave/cancel \
  -H "Content-Type: application/json" \
  -d '{"session_token": "abc123..."}'
```

Response:
```json
{"ok": true}
```

##### `POST /wave/pause`

Pause the currently active wave.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/wave/pause \
  -H "Content-Type: application/json" \
  -d '{"session_token": "abc123..."}'
```

Response:
```json
{"ok": true}
```

##### `POST /wave/resume`

Resume a paused wave.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/wave/resume \
  -H "Content-Type: application/json" \
  -d '{"session_token": "abc123..."}'
```

Response:
```json
{"ok": true}
```

---

#### Inventory

##### `POST /inventory/give`

Give an item to a player. `count` defaults to `1` if omitted.

```bash
curl -s -X POST http://localhost:7777/ServerUtility/api/inventory/give \
  -H "Content-Type: application/json" \
  -d '{"session_token": "abc123...", "player_index": 0, "asset_path": "AuItemDataBase_Rifle", "count": 1}'
```

Response:
```json
{"ok": true, "added": 1}
```

`added` is the number of items put into the player's inventory. A give that adds nothing (for example, a full inventory) returns `{"ok": false, "error": "..."}` instead.

---

#### Error responses

All endpoints return `{"ok": false, "error": "<reason>"}` on failure, with an appropriate HTTP status code (`400` for bad input, `401` for missing/invalid session token, `404` for an unknown `players` or `wave` route, `403` for a non-`POST` request, `429` after too many wrong keys).

---

## Installation

1. Download the latest release ZIP from the [Releases](../../releases) page:
   - `ServerUtility-Server-*.zip`

2. Extract into your game's `Binaries\Win64\` folder. The ZIP contains a `Plugins\` folder — it will sit alongside your existing `dwmapi.dll`.

3. After the first launch, edit `Plugins\config\ServerUtility.ini` and set `Enabled=1` in the `[General]` section.

> **Requires [StarRupture-ModLoader](https://github.com/StarRupture-ModLoader/StarRupture-ModLoader)** to be installed first.

> **Needs Mod Loader 1.27.0 or newer on the server, and 1.28.0 or newer on the client (Server Admin window and player view).** Older loaders refuse to load this build of ServerUtility and say a newer loader is needed.

ServerUtility takes its game addresses and member offsets from the mod loader's version object map (the version map), so the same DLL runs on every server build the version map covers. The plugin has no values of its own. If the version map has no row for one of the engine members behind a single feature (the player list, admin player actions, the gatherable relevancy fix, the RCON `save` command or player lookup), that feature is switched off and the log says so. If it has no row for anything else the plugin needs, the plugin is refused. After a game update, update the mod loader to get the new rows.

On a dedicated server, keep the mod loader up to date. It carries the version map rows for each server build.

---

## Troubleshooting

| Problem | Solution |
|---|---|
| RCON won't start | Both `-RconPort=` and `-RconPassword=` must be provided on the command line. |
| Server settings not applying | Ensure `-SessionName=` is present — this is what activates command-line mode. |
| Plugin not loading | Check `ModLoader.log` in `Binaries\Win64\ModLoader\Logs\` for errors. |
| A feature is off after a game update | If the loader's version map has no row for one of a feature's engine members, `ModLoader.log` has `The loader has no row for one of its engine members on this game build - <feature> is off` and only that feature is off. Update the mod loader. |
| Plugin refused after a game update | If the loader's version map has no entry for any other game address or offset the plugin needs, the plugin is refused. `ModLoader.log` then has `[HookScan] 'ServerUtility' will NOT be loaded -- PluginInit will not be called.`, with the missing entry and the reason listed above it. Update the mod loader. |
| Auto-profession patch is off | Only applies when `MaxPlayers` is set in `ServerUtility.ini`. The log has an `[AutoProfession]` line; if it says `EProfessionType::Soldier` was not found, this game build has no such entry and the patch stays off. |

---

## Building from Source

Requires Visual Studio 2022 and the [StarRupture-Plugin-SDK](https://github.com/StarRupture-ModLoader/StarRupture-Plugin-SDK).

Clone the repo, open `ServerUtility.sln`, and build the `Server Release|x64` configuration. The output DLL will be placed in `build\Server Release\Plugins\`.

Only the Server configurations build. The plain `Debug` and `Release` configurations stop with an error that names the Server ones.

---

## Disclaimer

Use at your own risk. The authors are not responsible for any damage caused by using this software.

---

## Credits

Original mod by [@AlienXAXS](https://github.com/AlienXAXS).

Maintained by [@msantoro12](https://github.com/msantoro12), creator of [StarRupture Planner](https://starrupture.goodstuff.software).
