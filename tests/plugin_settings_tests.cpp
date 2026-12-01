// Unit tests of the plugin settings model: parsing the loader's settings list, its
// escapes, the change hash, the answer texts and the value cap.
// No project file: from a Visual Studio developer prompt, in the repo root:
//   cl /nologo /EHsc /std:c++17 /Isrc tests\plugin_settings_tests.cpp src\host_rules\plugin_settings_model.cpp src\admin_wire\admin_wire.cpp /Fe:plugin_settings_tests.exe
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
		CHECK(a.secret && a.hasValue);
		CHECK(a.value.empty() && a.defaultValue.empty());
		CHECK(!IsEditable(a));
		const Setting& e = list.settings[1];
		CHECK(e.secret && !e.hasValue);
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

	// The 767-byte cap is the wire's constant; the model never cuts a value.
	{
		CHECK(AdminWire::kMaxSettingValue == 767);
		CHECK(FitsCap(std::string(767, 'a')));
		CHECK(!FitsCap(std::string(768, 'a')));
		CHECK(FitsCap(""));
	}

	// Our own refusal has its own sentence, apart from the loader's.
	{
		CHECK(OwnRefusalText() == "This setting can't be changed from here.");
		CHECK(OwnRefusalText() != StatusText(kRefused));
	}

	// The poll baseline: a change after it is noticed once; none before it, none for the same list.
	{
		Listing a; a.state = ListState::Ok; a.hash = 11;
		Listing b = a; b.hash = 12;
		Listing bad; bad.state = ListState::NotReady;
		PollBase base;
		CHECK(!base.Observe(a));            // no baseline yet: the first look only records
		CHECK(!base.Observe(a));            // the same list: no notice
		CHECK(base.Observe(b));             // a change
		CHECK(!base.Observe(b));            // and only once
		CHECK(base.Observe(bad));           // a state change counts
		base.Clear();
		CHECK(!base.Observe(a));
		// A list answered to an admin is the baseline: a change before the first poll is noticed.
		PollBase answered;
		answered.Record(a);
		CHECK(answered.Observe(b));
		// After this tool's own set, the new list becomes the baseline: the poll sends nothing more.
		PollBase own;
		own.Record(a);
		own.Record(b);
		CHECK(!own.Observe(b));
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
		CHECK(t.find(AdminWire::kMinModLoader) != std::string::npos);
		CHECK(t.find("a ModLoader newer than ") != std::string::npos);
		CHECK(std::string(AdminWire::kMinModLoader) == "1.28.0");
		CHECK(t == "Plugin settings need a ModLoader newer than 1.28.0 on the server.");
		CHECK(t == AdminWire::SettingsStateText(AdminWire::kSettingsOld));
		CHECK(AdminWire::SettingsStateText(AdminWire::kSettingsOk).empty());
		CHECK(AdminWire::SettingsStateText("something-new").empty());
		CHECK(ListStateText(ListState::Format) == AdminWire::SettingsStateText(AdminWire::kSettingsFormat));
		CHECK(ListStateText(ListState::Error) == AdminWire::SettingsStateText(AdminWire::kSettingsError));
		CHECK(AdminWire::SettingsStateText(AdminWire::kSettingsNotReady) == "The mod loader has not started the plugins yet. Try again in a moment.");
		CHECK(AdminWire::SettingsStateText(AdminWire::kSettingsFormat) == "The mod loader sent a settings list this server does not understand.");
		CHECK(AdminWire::SettingsStateText(AdminWire::kSettingsError) == "The server could not read the plugin settings from the mod loader.");
	}

	// Interpret: one read of the loader becomes a Listing.
	{
		const std::string text = Row({ "format", "1" }) + Row({ "plugin", "Lamps", "1.2.0" }) +
			Row({ "setting", "Lamps", "Light", "Radius", "integer", "-", "1", "50", "10", "12", "-", "d" });

		const Listing none = Interpret(false, 0, text);
		CHECK(none.state == ListState::Old && none.list.settings.empty() && none.hash == 0);

		CHECK(Interpret(true, kNotReady, "").state == ListState::NotReady);
		CHECK(Interpret(true, kWrongThread, "").state == ListState::Error);
		CHECK(Interpret(true, kBusy, "").state == ListState::Error);

		const Listing ok = Interpret(true, 0, text);
		CHECK(ok.state == ListState::Ok && ok.list.settings.size() == 1);
		CHECK(ok.hash == HashList(text) && ok.hash != 0);
		CHECK(Interpret(true, static_cast<int>(text.size()), text).hash == ok.hash);

		const Listing fmt = Interpret(true, 0, Row({ "format", "2" }) + Row({ "plugin", "Lamps", "1.2.0" }));
		CHECK(fmt.state == ListState::Format && fmt.list.settings.empty() && fmt.hash == 0);

		// Changing one value changes the hash; the same text keeps it.
		std::string changed = text;
		changed.replace(changed.rfind("12"), 2, "13");
		CHECK(Interpret(true, 0, changed).hash != ok.hash);
	}

	// IsLong: what the wire cannot carry whole.
	{
		Setting s;
		s.plugin = "Lamps"; s.section = "Light"; s.key = "Radius"; s.type = ValueType::String;
		s.value = "ok"; s.defaultValue = "ok";
		CHECK(!IsLong(s));

		Setting a = s; a.value = std::string(128, 'x');
		CHECK(!IsLong(a));
		a.value = std::string(129, 'x');
		CHECK(IsLong(a));

		Setting b = s; b.defaultValue = std::string(129, 'x');
		CHECK(IsLong(b));

		Setting c = s; c.key = std::string(65, 'k');
		CHECK(IsLong(c));
		c.key = std::string(64, 'k');
		CHECK(!IsLong(c));

		Setting d = s; d.type = ValueType::Choice; d.choices = { "a", "b|c" };
		CHECK(IsLong(d));
		d.choices = { std::string(100, 'a'), std::string(100, 'b') };
		CHECK(IsLong(d));
		d.choices = { "day", "night" };
		CHECK(!IsLong(d));

		Setting e = s; e.hasMin = true; e.min = std::string(33, '1');
		CHECK(IsLong(e));

		Setting f = s; f.value = std::string("a") + AdminWire::kUS + "b";
		CHECK(IsLong(f));
		f.value = std::string("a") + AdminWire::kRS + "b";
		CHECK(IsLong(f));

		// A secret carries no value, so a long one never makes it long.
		Setting g = s; g.secret = true; g.value = std::string(500, 'x'); g.defaultValue = std::string(500, 'y');
		CHECK(!IsLong(g));
	}

	// Type words and the wire row.
	{
		CHECK(std::string(SettingTypeWord(ValueType::String)) == "string");
		CHECK(std::string(SettingTypeWord(ValueType::Integer)) == "integer");
		CHECK(std::string(SettingTypeWord(ValueType::Float)) == "float");
		CHECK(std::string(SettingTypeWord(ValueType::Boolean)) == "boolean");
		CHECK(std::string(SettingTypeWord(ValueType::Keybind)) == "keybind");
		CHECK(std::string(SettingTypeWord(ValueType::Choice)) == "choice");
		CHECK(std::string(SettingTypeWord(ValueType::Unknown)).empty());

		Setting s;
		s.plugin = "Lamps"; s.section = "Light"; s.key = "Mode"; s.type = ValueType::Choice;
		s.restart = true; s.hasMin = false; s.hasMax = true; s.max = "9";
		s.defaultValue = "day"; s.value = "night"; s.choices = { "day", "night" }; s.description = "Which mode";
		const AdminWire::SettingRow r = ToWire(s);
		CHECK(r.plugin == "Lamps" && r.section == "Light" && r.key == "Mode" && r.type == "choice");
		CHECK(r.restart && !r.secret && !r.readOnly && !r.hasValue && !r.isLong);
		CHECK(r.min.empty() && r.max == "9" && r.defaultValue == "day" && r.value == "night");
		CHECK(r.choices == std::vector<std::string>({ "day", "night" }) && r.description == "Which mode");

		// A secret keeps only "set" or "unset".
		Setting sec = s; sec.secret = true; sec.hasValue = true; sec.value = "leak"; sec.defaultValue = "leak";
		const AdminWire::SettingRow rs = ToWire(sec);
		CHECK(rs.secret && rs.hasValue && rs.value.empty() && rs.defaultValue.empty());
		Setting unset = sec; unset.hasValue = false;
		CHECK(!ToWire(unset).hasValue);
		Setting plain = s; plain.hasValue = true;
		CHECK(!ToWire(plain).hasValue);

		Setting lng = s; lng.value = std::string(200, 'x');
		CHECK(ToWire(lng).isLong);
	}

	// The wire answer of a Listing.
	{
		const std::string text = Row({ "format", "1" }) + Row({ "plugin", "Lamps", "1.2.0" }) +
			Row({ "setting", "Lamps", "Light", "Radius", "integer", "-", "1", "50", "10", "12", "-", "d" });
		const AdminWire::SettingsList ok = ToWire(Interpret(true, 0, text));
		CHECK(ok.state == AdminWire::kSettingsOk && ok.rows.size() == 1 && ok.hash == HashList(text));
		CHECK(ToWire(Interpret(false, 0, text)).state == AdminWire::kSettingsOld);
		CHECK(ToWire(Interpret(true, kNotReady, "")).state == AdminWire::kSettingsNotReady);
		CHECK(ToWire(Interpret(true, kBusy, "")).state == AdminWire::kSettingsError);
		CHECK(ToWire(Interpret(true, 0, Row({ "format", "9" }))).state == AdminWire::kSettingsFormat);
		const AdminWire::SettingsList bad = ToWire(Interpret(true, kBusy, ""));
		CHECK(bad.rows.empty() && bad.hash == 0);
	}

	// The refusal sentence for each unusable list state.
	{
		CHECK(ListStateText(ListState::Ok).empty());
		CHECK(ListStateText(ListState::Old) == OlderLoaderText());
		CHECK(ListStateText(ListState::NotReady) == StatusText(kNotReady));
		CHECK(!ListStateText(ListState::Format).empty());
		CHECK(!ListStateText(ListState::Error).empty());
		CHECK(ListStateText(ListState::Format) != ListStateText(ListState::Error));
	}

	std::printf("%d checks, %d failed\n", g_checks, g_failed);
	return g_failed ? 1 : 0;
}
