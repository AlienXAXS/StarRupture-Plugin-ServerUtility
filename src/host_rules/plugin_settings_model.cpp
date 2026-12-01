#include "plugin_settings_model.h"

#include <utility>

namespace PluginSettingsModel
{
	namespace
	{
		constexpr size_t kSettingColumns = 12;
		constexpr size_t kPluginColumns  = 3;

		std::vector<std::string> Split(const std::string& text, char sep)
		{
			std::vector<std::string> out;
			size_t start = 0;
			for (;;)
			{
				size_t end = text.find(sep, start);
				if (end == std::string::npos)
				{
					out.push_back(text.substr(start));
					return out;
				}
				out.push_back(text.substr(start, end - start));
				start = end + 1;
			}
		}

		ValueType TypeOf(const std::string& word)
		{
			if (word == "string")  return ValueType::String;
			if (word == "integer") return ValueType::Integer;
			if (word == "float")   return ValueType::Float;
			if (word == "boolean") return ValueType::Boolean;
			if (word == "keybind") return ValueType::Keybind;
			if (word == "choice")  return ValueType::Choice;
			return ValueType::Unknown;
		}

		void ReadFlags(const std::string& flags, Setting& s)
		{
			for (const std::string& f : Split(flags, ','))
			{
				if (f == "secret")        s.secret   = true;
				else if (f == "restart")  s.restart  = true;
				else if (f == "readonly") s.readOnly = true;
				else if (f == "hasvalue") s.hasValue = true;
			}
		}

		bool ReadSetting(const std::vector<std::string>& f, Setting& s)
		{
			if (f.size() < kSettingColumns) return false;
			s.plugin  = Unescape(f[1]);
			s.section = Unescape(f[2]);
			s.key     = Unescape(f[3]);
			s.type    = TypeOf(Unescape(f[4]));
			ReadFlags(Unescape(f[5]), s);

			const std::string mn = Unescape(f[6]);
			const std::string mx = Unescape(f[7]);
			s.hasMin = (mn != "-");
			s.hasMax = (mx != "-");
			if (s.hasMin) s.min = mn;
			if (s.hasMax) s.max = mx;

			const std::string choices = Unescape(f[10]);
			if (choices != "-" && !choices.empty())
				s.choices = Split(choices, '|');
			s.description = Unescape(f[11]);

			// A secret's value and default are never kept, whatever the text holds.
			if (!s.secret)
			{
				s.defaultValue = Unescape(f[8]);
				s.value        = Unescape(f[9]);
			}
			return true;
		}
	}

	std::string Unescape(const std::string& field)
	{
		std::string out;
		out.reserve(field.size());
		for (size_t i = 0; i < field.size(); ++i)
		{
			const char c = field[i];
			if (c != '\\' || i + 1 >= field.size())
			{
				out.push_back(c);
				continue;
			}
			switch (field[i + 1])
			{
			case '\\': out.push_back('\\'); ++i; break;
			case 't':  out.push_back('\t'); ++i; break;
			case 'r':  out.push_back('\r'); ++i; break;
			case 'n':  out.push_back('\n'); ++i; break;
			default:   out.push_back(c);         break;
			}
		}
		return out;
	}

	List ParseList(const std::string& text)
	{
		List list;
		for (const std::string& line : Split(text, '\n'))
		{
			if (line.empty()) continue;
			const std::vector<std::string> f = Split(line, '\t');
			const std::string word = Unescape(f[0]);

			if (word == "format")
			{
				if (f.size() < 2 || Unescape(f[1]) != "1")
				{
					list.formatOk = false;
					list.plugins.clear();
					list.settings.clear();
					return list;
				}
			}
			else if (word == "plugin")
			{
				if (f.size() < kPluginColumns) continue;
				list.plugins.push_back({ Unescape(f[1]), Unescape(f[2]) });
			}
			else if (word == "setting")
			{
				Setting s;
				if (ReadSetting(f, s)) list.settings.push_back(std::move(s));
			}
			// "kind" and any word this model does not know: ignored.
		}
		return list;
	}

	uint64_t HashList(const std::string& text)
	{
		uint64_t h = 14695981039346656037ull;
		for (unsigned char c : text)
		{
			h ^= c;
			h *= 1099511628211ull;
		}
		return h;
	}

	bool IsEditable(const Setting& s)
	{
		return !s.secret && !s.readOnly && s.type != ValueType::Keybind && s.type != ValueType::Unknown;
	}

	const char* SecretStateText(const Setting& s)
	{
		return s.hasValue ? "set" : "unset";
	}

	bool FitsCap(const std::string& value)
	{
		return value.size() <= kMaxValueBytes;
	}

	std::string ClipToCap(const std::string& value)
	{
		if (value.size() <= kMaxValueBytes) return value;
		size_t n = kMaxValueBytes;
		// Back up over continuation bytes (10xxxxxx) so a character is not split.
		while (n > 0 && (static_cast<unsigned char>(value[n]) & 0xC0) == 0x80) --n;
		return value.substr(0, n);
	}

	std::string StatusText(int code)
	{
		switch (code)
		{
		case kOk:          return "Saved.";
		case kUnchanged:   return "That is already the value.";
		case kNotReady:    return "The mod loader has not started the plugins yet. Try again in a moment.";
		case kNoPlugin:    return "That plugin is not running on the server.";
		case kNoSetting:   return "The plugin has no such setting.";
		case kBadValue:    return "The mod loader does not accept that value for this setting.";
		case kRefused:     return "The mod loader does not allow this setting to be changed here.";
		case kWriteFailed: return "The server could not write the plugin's config file.";
		case kWrongThread: return "The server was not ready for the change. Try again.";
		case kBusy:        return "The plugin is busy changing a setting. Try again.";
		default:           return "The mod loader gave an answer this tool does not know (code " + std::to_string(code) + ").";
		}
	}

	std::string OlderLoaderText()
	{
		return std::string("Plugin settings need ModLoader ") + kMinModLoader + " or newer on the server.";
	}

	std::string ListStateText(ListState state)
	{
		switch (state)
		{
		case ListState::Old:      return OlderLoaderText();
		case ListState::NotReady: return StatusText(kNotReady);
		case ListState::Format:   return "The mod loader sent a settings list this server does not understand.";
		case ListState::Error:    return "The server could not read the plugin settings from the mod loader.";
		default:                  return std::string();
		}
	}

	Listing Interpret(bool haveAccessor, int code, const std::string& text)
	{
		Listing l;
		if (!haveAccessor)
		{
			l.state = ListState::Old;
			return l;
		}
		if (code == kNotReady)
		{
			l.state = ListState::NotReady;
			return l;
		}
		if (code < 0)
		{
			l.state = ListState::Error;
			return l;
		}
		List parsed = ParseList(text);
		if (!parsed.formatOk)
		{
			l.state = ListState::Format;
			return l;
		}
		l.state = ListState::Ok;
		l.list = std::move(parsed);
		l.hash = HashList(text);
		return l;
	}

	namespace
	{
		bool HasControl(const std::string& s)
		{
			return s.find(AdminWire::kUS) != std::string::npos || s.find(AdminWire::kRS) != std::string::npos;
		}

		std::string JoinChoices(const std::vector<std::string>& choices)
		{
			std::string r;
			for (size_t i = 0; i < choices.size(); ++i)
			{
				if (i) r += '|';
				r += choices[i];
			}
			return r;
		}
	}

	bool IsLong(const Setting& s)
	{
		using namespace AdminWire;
		if (s.plugin.size() > kMaxName || s.section.size() > kMaxName || s.key.size() > kMaxName) return true;
		if (s.min.size() > kMaxSettingBound || s.max.size() > kMaxSettingBound) return true;
		if (!s.secret && (s.defaultValue.size() > kMaxSettingText || s.value.size() > kMaxSettingText)) return true;
		for (const std::string& c : s.choices)
			if (c.find('|') != std::string::npos) return true;
		if (JoinChoices(s.choices).size() > kMaxSettingChoices) return true;

		if (HasControl(s.plugin) || HasControl(s.section) || HasControl(s.key) || HasControl(s.min) || HasControl(s.max)) return true;
		if (!s.secret && (HasControl(s.defaultValue) || HasControl(s.value))) return true;
		for (const std::string& c : s.choices)
			if (HasControl(c)) return true;
		return false;
	}

	const char* SettingTypeWord(ValueType type)
	{
		switch (type)
		{
		case ValueType::String:  return "string";
		case ValueType::Integer: return "integer";
		case ValueType::Float:   return "float";
		case ValueType::Boolean: return "boolean";
		case ValueType::Keybind: return "keybind";
		case ValueType::Choice:  return "choice";
		default:                 return "";
		}
	}

	AdminWire::SettingRow ToWire(const Setting& s)
	{
		AdminWire::SettingRow r;
		r.plugin = s.plugin;
		r.section = s.section;
		r.key = s.key;
		r.type = SettingTypeWord(s.type);
		r.secret = s.secret;
		r.restart = s.restart;
		r.readOnly = s.readOnly;
		r.hasValue = s.secret && s.hasValue;
		r.isLong = IsLong(s);
		r.min = s.hasMin ? s.min : std::string();
		r.max = s.hasMax ? s.max : std::string();
		if (!s.secret)
		{
			r.defaultValue = s.defaultValue;
			r.value = s.value;
		}
		r.choices = s.choices;
		r.description = s.description;
		return r;
	}

	AdminWire::SettingsList ToWire(const Listing& l)
	{
		AdminWire::SettingsList w;
		switch (l.state)
		{
		case ListState::Ok:       w.state = AdminWire::kSettingsOk; break;
		case ListState::Old:      w.state = AdminWire::kSettingsOld; break;
		case ListState::NotReady: w.state = AdminWire::kSettingsNotReady; break;
		case ListState::Format:   w.state = AdminWire::kSettingsFormat; break;
		default:                  w.state = AdminWire::kSettingsError; break;
		}
		if (l.state != ListState::Ok) return w;
		w.hash = l.hash;
		w.rows.reserve(l.list.settings.size());
		for (const Setting& s : l.list.settings)
			w.rows.push_back(ToWire(s));
		return w;
	}
}
