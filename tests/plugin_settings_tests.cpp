// Unit tests of the plugin settings model: parsing the loader's settings list, its
// escapes, the change hash, the answer texts and the value cap.
// No project file: from a Visual Studio developer prompt, in the repo root:
//   cl /nologo /EHsc /std:c++17 /Isrc tests\plugin_settings_tests.cpp src\host_rules\plugin_settings_model.cpp /Fe:plugin_settings_tests.exe
//   plugin_settings_tests.exe
#include "host_rules/plugin_settings_model.h"

#include <cstdio>
#include <string>
#include <vector>

static int g_checks = 0, g_failed = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; std::printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

using namespace PluginSettingsModel;

static std::string Row(const std::vector<std::string>& fields)
{
	std::string out;
	for (size_t i = 0; i < fields.size(); ++i)
	{
		if (i) out += '\t';
		out += fields[i];
	}
	return out + "\n";
}

// setting<TAB>plugin section key type flags min max default value choices description
static std::string SettingRow(const std::string& type, const std::string& flags, const std::string& mn,
                              const std::string& mx, const std::string& def, const std::string& value,
                              const std::string& choices, const std::string& desc)
{
	return Row({ "setting", "Lamps", "Light", "Radius", type, flags, mn, mx, def, value, choices, desc });
}

int main()
{
	// A full list: header rows, a plugin row, one setting of each kind.
	{
		std::string text = Row({ "format", "1" }) + Row({ "kind", "config-settings" }) + Row({ "plugin", "Lamps", "1.2.0" });
		text += Row({ "setting", "Lamps", "Light", "Radius", "integer", "-", "1", "50", "10", "12", "-", "How far a lamp shines" });
		text += Row({ "setting", "Lamps", "Light", "Mode", "choice", "restart", "-", "-", "day", "night", "day|night|dusk", "Which mode" });
		text += Row({ "setting", "Lamps", "Light", "Scale", "float", "-", "0.5", "-", "1", "1.5", "-", "A scale" });
		text += Row({ "setting", "Lamps", "Light", "On", "boolean", "readonly", "-", "-", "true", "false", "-", "" });
		text += Row({ "setting", "Lamps", "Keys", "Toggle", "keybind", "-", "-", "-", "F5", "F6", "-", "A key" });

		const List list = ParseList(text);
		CHECK(list.formatOk);
		CHECK(list.plugins.size() == 1 && list.plugins[0].name == "Lamps" && list.plugins[0].version == "1.2.0");
		CHECK(list.settings.size() == 5);

		const Setting& r = list.settings[0];
		CHECK(r.plugin == "Lamps" && r.section == "Light" && r.key == "Radius");
		CHECK(r.type == ValueType::Integer && !r.secret && !r.restart && !r.readOnly);
		CHECK(r.hasMin && r.min == "1" && r.hasMax && r.max == "50");
		CHECK(r.defaultValue == "10" && r.value == "12" && r.choices.empty());
		CHECK(r.description == "How far a lamp shines");
		CHECK(IsEditable(r));

		// '-' means no bound; choices split on '|'; flags are read.
		const Setting& m = list.settings[1];
		CHECK(m.type == ValueType::Choice && m.restart && !m.hasMin && !m.hasMax && m.min.empty() && m.max.empty());
		CHECK(m.choices == std::vector<std::string>({ "day", "night", "dusk" }));
		CHECK(IsEditable(m));

		// One bound only.
		const Setting& s = list.settings[2];
		CHECK(s.type == ValueType::Float && s.hasMin && s.min == "0.5" && !s.hasMax);

		// readonly and keybind are listed but not editable.
		const Setting& b = list.settings[3];
		CHECK(b.type == ValueType::Boolean && b.readOnly && b.description.empty() && !IsEditable(b));
		const Setting& k = list.settings[4];
		CHECK(k.type == ValueType::Keybind && !IsEditable(k));
	}

	// Escapes: \\ \t \r \n in a field; real tabs and line feeds were already split on.
	{
		CHECK(Unescape("a\\\\b") == "a\\b");
		CHECK(Unescape("a\\tb") == "a\tb");
		CHECK(Unescape("a\\rb") == "a\rb");
		CHECK(Unescape("a\\nb") == "a\nb");
		CHECK(Unescape("\\\\n") == "\\n");                 // an escaped backslash then a plain n
		CHECK(Unescape("a\\xb") == "a\\xb");               // unknown pair stays as written
		CHECK(Unescape("end\\") == "end\\");               // a lone trailing backslash stays
		CHECK(Unescape("") == "");

		const std::string text = SettingRow("string", "-", "-", "-", "a\\tb", "line1\\nline2\\\\", "-", "two\\nlines");
		const List list = ParseList(text);
		CHECK(list.settings.size() == 1);
		CHECK(list.settings[0].defaultValue == "a\tb");
		CHECK(list.settings[0].value == "line1\nline2\\");
		CHECK(list.settings[0].description == "two\nlines");
		// An escaped tab or line feed does not split the row.
		CHECK(list.settings[0].key == "Radius");
	}

	// Unknown first words, extra columns, short rows, empty lines, no trailing line feed.
	{
		std::string text = Row({ "futurething", "x", "y" });
		text += "\n";
		text += Row({ "setting", "P", "S", "K", "string", "-", "-", "-", "d", "v", "-", "desc", "extra", "more" });
		text += Row({ "setting", "P", "S", "short" });                            // too few columns
		text += Row({ "plugin", "OnlyName" });                                    // too few columns
		text += Row({ "settings", "P", "S", "K", "string", "-", "-", "-", "d", "v", "-", "desc" });   // not the known word
		text += Row({ "setting", "P", "S", "K2", "string", "-", "-", "-", "d", "v2", "-", "desc" });
		text.pop_back();                                                          // the last row has no line feed

		const List list = ParseList(text);
		CHECK(list.formatOk);
		CHECK(list.plugins.empty());
		CHECK(list.settings.size() == 2);
		CHECK(list.settings[0].key == "K" && list.settings[0].value == "v" && list.settings[0].description == "desc");
		CHECK(list.settings[1].key == "K2" && list.settings[1].value == "v2");

		CHECK(ParseList("").settings.empty() && ParseList("").formatOk);
		CHECK(ParseList("\n\n").settings.empty());
	}

	// An unknown type is kept, but not editable. Empty value and description stay empty.
	{
		const List list = ParseList(SettingRow("matrix", "-", "-", "-", "", "", "-", ""));
		CHECK(list.settings.size() == 1 && list.settings[0].type == ValueType::Unknown);
		CHECK(!IsEditable(list.settings[0]));
		CHECK(list.settings[0].value.empty() && list.settings[0].defaultValue.empty());
	}

	// A format this model does not know gives nothing.
	{
		const std::string text = Row({ "format", "2" }) + Row({ "plugin", "P", "1" }) + SettingRow("string", "-", "-", "-", "d", "v", "-", "x");
		const List list = ParseList(text);
		CHECK(!list.formatOk && list.plugins.empty() && list.settings.empty());
		CHECK(!ParseList(Row({ "format" })).formatOk);
	}

	// Secrets: only set / unset; the value and default are dropped, even if the text holds them.
	{
		const std::string marker = "not-a-real-secret";
		std::string text = SettingRow("string", "secret,hasvalue", "-", "-", marker + "-d", marker + "-v", "-", "A key");
		text += Row({ "setting", "P", "S", "Empty", "string", "secret", "-", "-", "", "", "-", "Another" });
		const List list = ParseList(text);
		CHECK(list.settings.size() == 2);

		const Setting& a = list.settings[0];
		CHECK(a.secret && a.hasValue && std::string(SecretStateText(a)) == "set");
		CHECK(a.value.empty() && a.defaultValue.empty());
		CHECK(!IsEditable(a));
		const Setting& e = list.settings[1];
		CHECK(e.secret && !e.hasValue && std::string(SecretStateText(e)) == "unset");
		CHECK(!IsEditable(e));

		// Nothing of the marker is left anywhere in the parsed secret.
		for (const Setting& s : list.settings)
			CHECK((s.value + s.defaultValue + s.description + s.key).find(marker) == std::string::npos);
	}

	// The list hash: same text, same hash; any change differs.
	{
		const std::string a = SettingRow("integer", "-", "1", "9", "5", "5", "-", "d");
		const std::string b = SettingRow("integer", "-", "1", "9", "5", "6", "-", "d");
		CHECK(HashList(a) == HashList(a));
		CHECK(HashList(a) != HashList(b));
		CHECK(HashList("") == 14695981039346656037ull);   // FNV-1a 64 offset basis
		CHECK(HashList("a") == 0xaf63dc4c8601ec8cull);    // FNV-1a 64 of "a"
		// A secret that goes from unset to set changes the list (the flag), not its value.
		const std::string u = SettingRow("string", "secret", "-", "-", "", "", "-", "d");
		const std::string v = SettingRow("string", "secret,hasvalue", "-", "-", "", "", "-", "d");
		CHECK(HashList(u) != HashList(v));
	}

	// The 767-byte cap.
	{
		CHECK(kMaxValueBytes == 767);
		CHECK(FitsCap(std::string(767, 'a')));
		CHECK(!FitsCap(std::string(768, 'a')));
		CHECK(FitsCap(""));
		CHECK(ClipToCap(std::string(767, 'a')).size() == 767);
		CHECK(ClipToCap(std::string(900, 'a')).size() == 767);
		CHECK(ClipToCap("short") == "short");

		// Cut inside a two-byte character: the character goes whole, not half.
		std::string t(766, 'a');
		t += "\xC3\xA9";           // bytes 766 and 767: the cut at 767 would split it
		t += "tail";
		const std::string clipped = ClipToCap(t);
		CHECK(clipped.size() == 766 && FitsCap(clipped));
		// One that ends exactly on the cap keeps its character.
		std::string u(765, 'a');
		u += "\xC3\xA9";
		u += "tail";
		CHECK(ClipToCap(u).size() == 767);
	}

	// Answer texts: every loader code has its own sentence; none holds a value.
	{
		const int codes[] = { kOk, kUnchanged, kNotReady, kNoPlugin, kNoSetting, kBadValue, kRefused, kWriteFailed, kWrongThread, kBusy };
		for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i)
		{
			CHECK(!StatusText(codes[i]).empty());
			for (size_t j = i + 1; j < sizeof(codes) / sizeof(codes[0]); ++j)
				CHECK(StatusText(codes[i]) != StatusText(codes[j]));
		}
		// The numbers are the loader's.
		CHECK(kNotReady == -1 && kNoPlugin == -2 && kNoSetting == -3 && kBadValue == -4);
		CHECK(kRefused == -5 && kWriteFailed == -6 && kWrongThread == -7 && kBusy == -8);
		CHECK(StatusText(-7).find("Try again") != std::string::npos);
		CHECK(StatusText(-8).find("busy") != std::string::npos);
		CHECK(StatusText(-99).find("-99") != std::string::npos);
		CHECK(StatusText(7).find("7") != std::string::npos);
	}

	// A loader without the calls: the text names the minimum ModLoader version.
	{
		const std::string t = OlderLoaderText();
		CHECK(t.find(kMinModLoader) != std::string::npos);
		CHECK(t.find("ModLoader") != std::string::npos);
		CHECK(std::string(kMinModLoader) == "1.28.0");
	}

	std::printf("%d checks, %d failed\n", g_checks, g_failed);
	return g_failed ? 1 : 0;
}
