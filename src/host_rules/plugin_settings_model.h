#pragma once

#include "../admin_wire/admin_wire.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The settings that running plugins declare in their config schema, as the mod
// loader lists them (IPluginConfigAdmin::ListSettings): the parsed rows, the
// answer texts for the loader's return codes, and the limits for a typed value.
//
// Pure C++17, no game or SDK types, so the unit tests and the server glue share
// it. It makes no loader call and holds no secret: a secret setting is only ever
// "set" or "unset" here, and its value and default are dropped while parsing.
//
// The loader checks every value itself. Nothing here re-implements its rules
// (types, ranges, choices); the model only parses its text and words its answers.
namespace PluginSettingsModel
{
	// The loader's return codes (PLUGIN_CONFIG_ADMIN_* in plugin_interface.h). The
	// glue that calls the loader asserts these match the header.
	constexpr int kOk           = 0;    // SetSetting: changed
	constexpr int kUnchanged    = 1;    // SetSetting: it already was that value
	constexpr int kNotReady     = -1;
	constexpr int kNoPlugin     = -2;
	constexpr int kNoSetting    = -3;
	constexpr int kBadValue     = -4;
	constexpr int kRefused      = -5;
	constexpr int kWriteFailed  = -6;
	constexpr int kWrongThread  = -7;
	constexpr int kBusy         = -8;

	enum class ValueType { Unknown, String, Integer, Float, Boolean, Keybind, Choice };

	struct Plugin
	{
		std::string name;
		std::string version;
	};

	struct Setting
	{
		std::string plugin, section, key;
		ValueType   type = ValueType::Unknown;

		bool secret   = false;   // the value is never kept; see hasValue
		bool restart  = false;   // a change takes effect after a restart
		bool readOnly = false;   // it cannot be set here
		bool hasValue = false;   // a secret that is not empty (only meaningful for a secret)

		bool        hasMin = false, hasMax = false;
		std::string min, max;    // the loader's text of the bound, when hasMin / hasMax

		std::string defaultValue;                // empty for a secret
		std::string value;                       // empty for a secret
		std::vector<std::string> choices;        // a Choice type's options, in the loader's order
		std::string description;
	};

	struct List
	{
		bool                 formatOk = true;   // false: a format this model does not know; settings stay empty
		std::vector<Plugin>  plugins;
		std::vector<Setting> settings;
	};

	// Parses ListSettings text. Rows are split on line feeds, fields on tabs, then
	// each field is unescaped (\\ \t \r \n). A row whose first word is not one the
	// model knows, a setting row with fewer than the 12 columns and a plugin row
	// with fewer than 3 are skipped; columns past the last known one are ignored.
	// A "format" row naming anything but 1 gives formatOk = false and no settings.
	List ParseList(const std::string& text);

	// One text field of the list: \\ \t \r \n turned back into the characters.
	// Any other backslash pair is left as written.
	std::string Unescape(const std::string& field);

	// A change notice for the list: FNV-1a 64 of its text. Two lists with the same
	// text have the same hash; it holds no secret (a secret's value is not listed).
	uint64_t HashList(const std::string& text);

	// The setting can be changed from here: not secret, not read-only, not a
	// keybind, and a type the model knows.
	bool IsEditable(const Setting& s);

	// True when the typed value is within the 767-byte cap (AdminWire::kMaxSettingValue).
	bool FitsCap(const std::string& value);

	// The sentence for a setting this tool never changes (secret, read-only, keybind, unknown type).
	std::string OwnRefusalText();

	// A plain sentence for a loader return code (including 0 and 1). An unknown
	// code gets a generic sentence that names the number. Never holds a value.
	std::string StatusText(int code);

	// The sentence for a server whose loader has no plugin settings calls: it
	// names the ModLoader version to be newer than (AdminWire::kMinModLoader).
	std::string OlderLoaderText();

	// What the server could get from the loader's list.
	enum class ListState { Ok, Old, NotReady, Format, Error };

	struct Listing
	{
		ListState state = ListState::Error;
		List      list;                  // only with state Ok
		uint64_t  hash = 0;              // HashList of the text; 0 unless state is Ok
	};

	// What the server last showed an admin, for the change poll. Record it whenever a list is
	// answered or announced, so only a change after that point sends a notice.
	struct PollBase
	{
		bool      have = false;
		ListState state = ListState::Error;
		uint64_t  hash = 0;

		void Clear() { have = false; }
		void Record(const Listing& l) { have = true; state = l.state; hash = l.hash; }
		// True when there is a baseline and the listing differs from it; the listing becomes the baseline.
		bool Observe(const Listing& l)
		{
			const bool changed = have && (l.state != state || l.hash != hash);
			Record(l);
			return changed;
		}
	};

	// The sentence for a list that cannot be used: Old, NotReady, Format and Error each
	// have their own. Ok has none (empty).
	std::string ListStateText(ListState state);

	// Turns one read of the loader into a Listing. haveAccessor false is a loader
	// without the calls (Old). Otherwise code is the loader's answer: kNotReady is
	// NotReady, any other negative code is Error, and a non-negative code means text
	// holds the list: a format the model does not know is Format, else Ok.
	Listing Interpret(bool haveAccessor, int code, const std::string& text);

	// True when the wire cannot carry the setting whole: a name over 64 bytes, a
	// bound over 32, a value or default (a non-secret's) over 128, the joined
	// choices over 128, a '|' inside a choice, or a US/RS control character in any
	// of them. Such a setting is shown read-only and is never set from here.
	bool IsLong(const Setting& s);

	// The lowercase word the wire uses for a type ("" for Unknown).
	const char* SettingTypeWord(ValueType type);

	// The wire row for a setting; its isLong follows IsLong.
	AdminWire::SettingRow ToWire(const Setting& s);

	// The wire answer for a Listing (state word, hash, rows only with state Ok).
	AdminWire::SettingsList ToWire(const Listing& l);
}
