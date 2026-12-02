# Add your mod's rules to ServerUtility

A server host can use ServerUtility to turn parts of your mod off for the players on their server. This page shows what your mod does to take part. There is no ServerUtility change and no separate rules API: your mod lists its **features**, and the host's rules switch those features off and on.

The worked example is [BetterCheats](https://github.com/StarRupture-ModLoader/StarRupture-Plugin-BetterCheats), which does this for its own sections.

## 1. Declare your features

A feature is one part of your mod that a host might want to turn off, for example "Mining laser tuning". Declare each one when the mod loads.

1. Set `PLUGIN_NEEDS_INTERFACE` to 73 or higher. `DeclareFeature` was added in interface 73.
2. In your `OnPluginLoadHooks` export, call `PluginMap::DeclareFeatures` before you resolve the keys the features list. A key that is missed before its feature is declared refuses the whole plugin instead of switching one feature off.
3. Give each feature an `id`, a `title` and the loader keys it needs (at least one):
   - `id` is short and unique inside your mod, like `build-free`. Hosts type it into rules, so never rename or reuse an id. Keep it to letters, digits and dashes: ServerUtility drops an id with a space or `=`, one that starts with `$`, `#` or `;`, or one longer than 128 bytes. Keep the plugin name to letters, digits, `_`, `-` and single spaces, up to 64 bytes.
   - `title` is plain English. Players read it.
   - `keys` are the keys the feature needs from the loader's version object map (the version map). If the game build lacks one, the feature is off for that build. List a shared key in every feature that uses it.
   - A config list (`"Section.Key"` or `"Section.*"`) is optional.

BetterCheats declares its features in `BetterCheats/map_fields.h`:

```cpp
inline PluginMap::Feature BuildFree{ "build-free", "Build without cost or stability checks", {
    "UCrBuildingComponent::GetPlacementResourceConditionResult", "ACrAPHelperActorCustom::CheckStability",
    "ACrAPHelperDynamicPillar::CheckStability"
} };

inline PluginMap::Feature WindMute{ "wind-mute", "Mute wind in the pause menu", {
    Fields::AudioComponent_Sound.key, Fields::AudioComponent_VolumeMultiplier.key
}, { "Audio.MuteWindInPauseMenu" } };

inline bool Declare(IPluginSelf* self, IPluginHookScanner* scanner)
{
    return WithAll([&](auto&... features) { return PluginMap::DeclareFeatures(scanner, self, features...); });
}
```

and calls it at the top of `OnPluginLoadHooks` (`BetterCheats/plugin.cpp`):

```cpp
BetterCheats::Features::Declare(self, scanner);
BetterCheats::AOB::ResolveAll(self, scanner);
BetterCheats::Fields::Resolve(self, scanner);
BetterCheats::Features::ResolveSlotSize(self, scanner);
BetterCheats::Features::RecordBuilt();
```

The name a host uses for a rule is the mod's plugin name (the name in `PluginInfo`), a dot, and the feature id: `BetterCheats.build-free`. A mod with a dot in its own name can't be addressed.

## 2. How the rules show up for the host

The host opens the Server Admin window and goes to the **Mods** tab. (The window itself is described in the [README](../README.md#server-admin-window).)

1. Your mod gets a heading named `<plugin> <version>`. It appears once a player with your mod has joined the server (or an admin whose game has your mod joins), and it stays listed after that.
2. Inside is a table with one row per declared feature, showing its `title`, and a **Whole mod** row at the top. A feature row sets the rule `BetterCheats.build-free`; the **Whole mod** row sets `BetterCheats.*`. A **Players** column counts how many players have the mod.
3. Each row has a **Rule** drop-down:
   - **Allow**: players may use it.
   - **Admins only**: only paired admins may.
   - **Deny**: nobody may.
   - **Default**: no rule. (ServerUtility has built-in defaults for a few known mods, so those rows can read **Admins only (default)** or **Deny (default)**.) The feature follows the **Whole mod** row if there is one, otherwise the **Mods without a rule are** choice at the top of the tab (**Allowed** or **Denied**). A feature's own row wins over the **Whole mod** row.
4. The host presses **Apply** to send the changes.

A new mod has no built-in default, so its rows read plain **Default** and are allowed unless the host chose **Denied** at the top.

Per-player exceptions are on the **Players** tab. **Sections** opens a list of mod features; a feature ticked for a player is allowed for that player ahead of the server rules, even if it is denied for everyone else. **Exempt rules** lets one player ignore all mod rules. Both take effect once that player has paired with the server.

## 3. Read the server's decision in your mod

Each declared feature has an on/off flag that the loader owns. Read it with `On()`; never write it.

1. **Check it where the feature acts.** For example in the detour, tick or key handler that does the work. Do not copy it into your own variable at load, because it changes.
2. **Thread.** The loader writes the flag on the game thread. `On()` reads it with an atomic read, so it is safe to call from any thread.
3. **No rules, no change.** With no server rules in effect (single player, a listen host, an older loader), the flag stays on unless a game build key is missing. Treat on as the normal state, and never assume the flag is the only reason a feature is off.
4. **Rules can change mid-session.** The server's rules arrive after the player joins, and an admin can press **Apply** at any time. The flag turns off, or back on, while the game runs. So when it goes off, **put back anything the feature changed** (a value you set, a widget you added, a sound you muted). When it comes back on, apply your settings again. Watch for the change on your tick: remember the last value, and act when it differs.
5. **Optional: tell a server's switch-off from a missing key.** The loader applies a server's rules after `OnPluginLoadHooks` returns, so a feature that is on at the end of that call and off later was switched off by the server, not missed by the game build (unless your mod resolves some keys later). Record which features are on at the end of `OnPluginLoadHooks` to tell the two apart. BetterCheats does this with `RecordBuilt()` and uses it to tell the player why a feature is off.

BetterCheats reads the flag through a small helper, `Usable`, whose core is `feature.On()`. Each of its sections checks it where the section acts, and its tick follows the flag with `FollowFlag` (`BetterCheats/plugin.cpp`, trimmed):

```cpp
// A host (or a version-map miss) can switch a flag off while the game
// runs: the tick notices the edge, gives back what the section wrote, and on the
// way back on applies the session's saved settings again [...]
static bool FollowFlag(bool initRan, bool now, FlagEdge& edge, void (*released)(), void (*rearm)())
{
	if (!initRan)
		return false;

	if (now != edge.was)
	{
		edge.was = now;
		if (now)
			edge.pending = true;
		else
		{
			edge.pending = false;
			if (released)
				released();
		}
	}
	// [...]
	return now;
}
```

The wind-mute feature uses it from the tick, with `ReleaseValues` as the undo (`BetterCheats/plugin.cpp`):

```cpp
if (FollowFlag(g_initRan.WindMute, BetterCheats::Features::Usable(BetterCheats::Features::WindMute), g_wasOn.WindMute,
		&BetterCheats::Panels::Wind::ReleaseValues, nullptr))
	BetterCheats::Panels::Wind::Tick(deltaSeconds);
```

`ReleaseValues` puts the game's own volume back on every sound the feature muted.

A mod that wants to say why a feature is off can ask the loader whether a server sent rules: `PluginOptHostRulesState(hooks->Network)` gives `nullptr` on a loader older than interface 81, otherwise a function that returns `1` when a server's rules are in effect. Use the optional-interface pattern from the SDK (`PLUGIN_OPTIONAL_INTERFACE` set to 81 or higher, `PLUGIN_EXPORT_HOST_INFO()`) so the mod still loads on older loaders.

## 4. What players see

A player with the ServerUtility client opens the same window. Because they are not an admin, they get a read-only view:

1. The top says "You are not an admin on this server."
2. If the host set a message, it shows under **Message from the host**. The loader also writes that message to the player's `ModLoader.log` when a feature is off.
3. Each mod opens to a table with your feature titles and a **For you** column that reads **Allowed** or **Turned off**. The **Filter mods and features** box works as it does for admins. There is no **Whole mod** row. There is nothing to click that changes the server.
4. In the game itself, what a player sees is up to your mod. BetterCheats shows "Turned off by this server's rules. Ask the server's admin." on the part that is off.

The rules themselves reach players from Mod Loader 1.27.0. The Server Admin window and the player view need Mod Loader 1.28.0 or newer on the player's PC.
