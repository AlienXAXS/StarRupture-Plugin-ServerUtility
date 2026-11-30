#pragma once

// The game side of the cheat.plant op. Server builds only. It hooks the game's depletion of a wild
// plant through the loader, by its map row, and raises the count a player who has the multiplier on
// is about to receive. Game thread.
#include "plugin_interface.h"

namespace OpPlantGame
{
	// From OnPluginLoadHooks, after ServerUtilityFields::Resolve: the depletion call, by map key.
	void Resolve(IPluginSelf* self, IPluginHookScanner* scanner);

	// From OnEngineShutdown and PluginShutdown: removes the hook. Safe twice.
	void Shutdown();

	// From the world-end callback, after CheatLedgerGame::OnWorldEnd: clears every player's
	// multiplier and removes the hook. Game thread.
	void OnWorldEnd();

	// From PluginInit, after CheatLedgerGame::Init: gives OpPlant its game side.
	void Init();
}
