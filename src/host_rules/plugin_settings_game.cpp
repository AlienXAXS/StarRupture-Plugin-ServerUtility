#include "plugin_settings_game.h"
#include "../plugin_helpers.h"

#include <vector>

// The model's loader codes are the header's; a mismatch is a build error, not a wrong answer.
static_assert(PluginSettingsModel::kNotReady    == PLUGIN_CONFIG_ADMIN_NOT_READY,    "loader code");
static_assert(PluginSettingsModel::kNoPlugin    == PLUGIN_CONFIG_ADMIN_NO_PLUGIN,    "loader code");
static_assert(PluginSettingsModel::kNoSetting   == PLUGIN_CONFIG_ADMIN_NO_SETTING,   "loader code");
static_assert(PluginSettingsModel::kBadValue    == PLUGIN_CONFIG_ADMIN_BAD_VALUE,    "loader code");
static_assert(PluginSettingsModel::kRefused     == PLUGIN_CONFIG_ADMIN_REFUSED,      "loader code");
static_assert(PluginSettingsModel::kWriteFailed == PLUGIN_CONFIG_ADMIN_WRITE_FAILED, "loader code");
static_assert(PluginSettingsModel::kWrongThread == PLUGIN_CONFIG_ADMIN_WRONG_THREAD, "loader code");
static_assert(PluginSettingsModel::kBusy        == PLUGIN_CONFIG_ADMIN_BUSY,         "loader code");
// The loader refuses a String of 768 bytes or more.
static_assert(PluginSettingsModel::kMaxValueBytes + 1 == 768, "loader value cap");

namespace PluginSettingsGame
{
	namespace
	{
		IPluginConfigAdmin* Accessor()
		{
			return PluginOptConfigAdmin(GetHooks());
		}

		bool OnGameThread()
		{
			IPluginHooks* hooks = GetHooks();
			return hooks && hooks->Engine && hooks->Engine->IsGameThread();
		}
	}

	bool Available()
	{
		return Accessor() != nullptr;
	}

	PluginSettingsModel::Listing Read()
	{
		IPluginConfigAdmin* admin = Accessor();
		if (!admin || !admin->ListSettings)
			return PluginSettingsModel::Interpret(false, 0, std::string());
		if (!OnGameThread())
			return PluginSettingsModel::Interpret(true, PluginSettingsModel::kWrongThread, std::string());

		// Measure, then read into a buffer one byte longer. The list can grow between the two
		// calls (a plugin starts); one more pass covers that, and a list that keeps growing is
		// reported as an error rather than cut.
		int size = admin->ListSettings(nullptr, 0);
		for (int pass = 0; pass < 2 && size >= 0; ++pass)
		{
			std::vector<char> buf(static_cast<size_t>(size) + 1, '\0');
			int got = admin->ListSettings(buf.data(), buf.size());
			if (got < 0)
				return PluginSettingsModel::Interpret(true, got, std::string());
			if (static_cast<size_t>(got) < buf.size())
				return PluginSettingsModel::Interpret(true, 0, std::string(buf.data(), static_cast<size_t>(got)));
			size = got;
		}
		return PluginSettingsModel::Interpret(true, size < 0 ? size : PluginSettingsModel::kBusy, std::string());
	}

	int Set(const std::string& plugin, const std::string& section, const std::string& key,
		const std::string& value, bool checkOnly)
	{
		IPluginConfigAdmin* admin = Accessor();
		if (!admin || !admin->SetSetting || !GetSelf())
			return PluginSettingsModel::kNotReady;
		if (!OnGameThread())
			return PluginSettingsModel::kWrongThread;
		return admin->SetSetting(GetSelf(), plugin.c_str(), section.c_str(), key.c_str(), value.c_str(),
			checkOnly ? PLUGIN_CONFIG_SET_CHECK_ONLY : 0u);
	}
}
