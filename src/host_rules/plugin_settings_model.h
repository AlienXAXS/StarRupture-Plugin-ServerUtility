#pragma once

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

	// The loader refuses a String of 768 bytes or more; a typed value is cut here.
	constexpr size_t kMaxValueBytes = 767;

	// The first ModLoader that has the interface behind these calls (level 85).
	constexpr const char* kMinModLoader = "1.28.0";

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

	// "set" or "unset" for a secret; the model never has the value.
	const char* SecretStateText(const Setting& s);

	// True when the typed value is within the 767-byte cap.
	bool FitsCap(const std::string& value);

	// The value cut to the cap, never inside a UTF-8 character.
	std::string ClipToCap(const std::string& value);

	// A plain sentence for a loader return code (including 0 and 1). An unknown
	// code gets a generic sentence that names the number. Never holds a value.
	std::string StatusText(int code);

	// The sentence for a server whose loader has no plugin settings calls: it
	// names the minimum ModLoader version.
	std::string OlderLoaderText();
}
