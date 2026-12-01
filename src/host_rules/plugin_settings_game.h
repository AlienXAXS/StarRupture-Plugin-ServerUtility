#pragma once

#include "plugin_settings_model.h"

#include <string>

// The server's one door to the mod loader's plugin settings calls (IPluginConfigAdmin).
// Nothing else in ServerUtility calls them. Every function runs on the game thread only and
// answers kWrongThread anywhere else. It never asks the loader for a setting's value: the
// list is all it reads, and a secret's value is not in the list.
namespace PluginSettingsGame
{
	// True when this server's mod loader has the calls (interface 85). False is the
	// older-loader state; Read() then answers state Old and Set() does nothing.
	bool Available();

	// The loader's current list, parsed. State Old without the calls, NotReady before the
	// plugins have started, Error for any other loader error.
	PluginSettingsModel::Listing Read();

	// Asks the loader to set one value; checkOnly asks it to judge the value and change
	// nothing. Returns the loader's code (PluginSettingsModel::kOk, kUnchanged or an error);
	// kNotReady without the calls.
	int Set(const std::string& plugin, const std::string& section, const std::string& key,
		const std::string& value, bool checkOnly);
}
