#pragma once

// Pure helpers behind the in-game admin window: the view of the server state with
// the staged changes applied, change detection per row, player flag text, filters.
// No ImGui, no game types.

#include "admin_wire/admin_wire.h"

#include <map>
#include <string>
#include <vector>

namespace AdminView
{
	// The player list flags text as booleans plus the section list and label.
	struct PlayerFlags
	{
		bool admin = false;
		bool exemptVersion = false;
		bool exemptRules = false;
		std::vector<std::string> sections;   // rule keys: Plugin.feature or Plugin.*
		std::string label;
	};

	PlayerFlags ParseFlags(const std::string& text);
	// Stored form, as the server lists it: set flags only ("admin sections=a;b label=x").
	std::string FormatFlags(const PlayerFlags& f);
	// player.set argument: the full wanted state, because the server applies it as a delta
	// ("-admin exemptversion -exemptrules sections=a;b"). The label is left out, so it stays.
	std::string FormatWireFlags(const PlayerFlags& f);

	// The snapshot with every op applied in order, as the server would. Ops that do not
	// change the snapshot (player.kick, catalog.push) and unknown ops are skipped.
	AdminWire::Snapshot ApplyStaged(const AdminWire::Snapshot& base, const std::vector<AdminWire::Op>& ops);

	// Value of a rule: "allow", "admins", "deny" or "" for none. Key "Plugin.feature" or "Plugin.*".
	std::string RuleValue(const AdminWire::Snapshot& s, const std::string& key);
	// True when the server denies key by a built-in default row and no rule names it.
	// The mod name matches without regard to case, the feature id exactly, as the loader does.
	bool IsDefaultDenied(const AdminWire::Snapshot& s, const std::string& key);
	// True when that default row leaves the feature to admins. Under default=deny or a
	// "<mod>.*=deny" rule an admin gets no default rows either, so the row is a plain deny.
	bool IsDefaultAdminsOnly(const AdminWire::Snapshot& s, const std::string& key);
	// Minimum version: plugin empty = the loader. "" = no minimum (Off).
	std::string MinValue(const AdminWire::Snapshot& s, const std::string& plugin);
	const AdminWire::PlayerInfo* FindPlayer(const AdminWire::Snapshot& s, const std::string& id);

	// True when both ops set the same thing (a later one replaces the earlier one).
	bool SameTarget(const AdminWire::Op& a, const AdminWire::Op& b);
	// Indices of staged ops with the same target as op, highest first (safe to Unstage in order).
	std::vector<size_t> StagedWithTarget(const std::vector<AdminWire::Op>& staged, const AdminWire::Op& op);
	// True when op would leave the base snapshot as it is.
	bool IsNoop(const AdminWire::Snapshot& base, const AdminWire::Op& op);

	// Row-changed tests, base against effective.
	bool RuleChanged(const AdminWire::Snapshot& base, const AdminWire::Snapshot& eff, const std::string& key);
	bool MinChanged(const AdminWire::Snapshot& base, const AdminWire::Snapshot& eff, const std::string& plugin);
	bool ServerChanged(const AdminWire::Snapshot& base, const AdminWire::Snapshot& eff);
	bool PlayerChanged(const AdminWire::Snapshot& base, const AdminWire::Snapshot& eff, const std::string& id);
	bool ModChanged(const AdminWire::Snapshot& base, const AdminWire::Snapshot& eff, const AdminWire::ModInfo& mod);   // whole mod or any feature rule

	// Rule keys that match no known feature (not a mod's "Plugin.*" or "Plugin.feature").
	std::vector<std::string> UnknownRuleKeys(const AdminWire::Snapshot& s);
	// Every key the Sections picker offers: "Plugin.*" then each "Plugin.feature", per mod.
	std::vector<std::string> SectionKeys(const AdminWire::Snapshot& s);
	// Players that reported a mod, counted by plugin name.
	std::map<std::string, int> PlayersPerMod(const AdminWire::Snapshot& s);

	// Case-insensitive substring; empty filter matches all.
	bool MatchesFilter(const std::string& text, const std::string& filter);
	bool ModMatches(const AdminWire::ModInfo& mod, const std::string& filter);
	bool PlayerMatches(const AdminWire::PlayerInfo& p, const std::string& filter);
	// Indices of the players that match the filter: online first, then saved, each in list order.
	std::vector<size_t> PlayerOrder(const AdminWire::Snapshot& s, const std::string& filter);
	// Plugins the Versions tab lists: every catalog mod, then plugins that only have a minimum.
	std::vector<std::string> MinPlugins(const AdminWire::Snapshot& s);
	// What the read-only rules view draws from: the mods tab's own input (the mods and their features)
	// and each feature's state for this player, keyed "Plugin.feature". Built from the player's own
	// reply only: no snapshot, no rule keys, no other player.
	struct PlayerRulesInput
	{
		std::string message;                  // the host message
		std::vector<AdminWire::ModInfo> mods;
		std::map<std::string, bool> allowed;  // "Plugin.feature" -> may this player use it
	};
	PlayerRulesInput PlayerRulesInputOf(const AdminWire::PlayerRules& r);
	// "Allowed" or "Turned off" for one key; a key the reply did not carry reads "Turned off".
	const char* PlayerRuleText(const PlayerRulesInput& in, const std::string& key);

	// "1 mod", "2 mods": the noun takes an "s" unless the count is one.
	std::string CountLabel(size_t count, const char* noun);

	// ---- the "Server plugins" page ----
	// A setting's identity: plugin, section and key, joined with the unit separator the wire strips from names.
	std::string SettingId(const AdminWire::SettingRow& row);
	// A secret shows "set" or "unset" and nothing else.
	const char* SecretText(const AdminWire::SettingRow& row);
	// True when the page may offer a text box, box, choice or number for the row: not a secret, not
	// read-only, not cut on the wire (long), and a type this page knows (not a keybind).
	bool SettingEditable(const AdminWire::SettingRow& row);
	// Why the row is not editable ("Secret", "Read-only", "Long value: edit the plugin's config file",
	// "Not editable here"); empty when it is editable.
	const char* SettingLockText(const AdminWire::SettingRow& row);
	// Plugin names in the order the list gives them, each with the indices of its rows that match the
	// filter (plugin, section, key or description). Plugins with no matching row are left out.
	struct SettingGroup { std::string plugin; std::vector<size_t> rows; };
	std::vector<SettingGroup> GroupSettings(const std::vector<AdminWire::SettingRow>& rows, const std::string& filter);
	// "1 to 50", "at least 1", "at most 50"; empty without a bound.
	std::string SettingRangeText(const AdminWire::SettingRow& row);
	// Advisory only (the mod loader decides): "Outside 1 to 50" for a number that is out of the shown range.
	std::string SettingRangeNote(const AdminWire::SettingRow& row, const std::string& text);
	// true / false text as a boolean setting's checkbox reads and writes it.
	bool SettingBoolOn(const std::string& text);
	const char* SettingBoolText(bool on);

	// The page's own staged edits, keyed by SettingId: the typed text of a row that differs from the list.
	using SettingEdits = std::map<std::string, std::string>;
	// The text to show in the row's control: the edit when there is one, else the listed value.
	std::string SettingShownText(const AdminWire::SettingRow& row, const SettingEdits& edits);
	bool SettingEdited(const AdminWire::SettingRow& row, const SettingEdits& edits);
	// Stage typed text: cut to 767 bytes on a character boundary, dropped when it equals the listed value.
	void StageSettingText(SettingEdits& edits, const AdminWire::SettingRow& row, const std::string& text);
	// After a new list: drop edits of rows that are gone, no longer editable or now equal to their value.
	void PruneSettingEdits(SettingEdits& edits, const std::vector<AdminWire::SettingRow>& rows);
	// Edited, editable and sendable (no control characters, no unit or record separators).
	bool SettingApplicable(const AdminWire::SettingRow& row, const SettingEdits& edits);
}
