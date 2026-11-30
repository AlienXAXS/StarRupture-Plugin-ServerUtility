#pragma once

#include "ingame_admin_model.h"

#include <cstdint>
#include <string>

// The server half of the in-game admin tool, on the game: it takes the tool's
// plugin packets, reads each sender's player ID itself and hands both to
// InGameAdminModel. A connection is known by a number plus a weak reference to its
// player controller; no controller pointer is kept past a call. Game thread,
// except IssueCode and Unpair.
namespace InGameAdmin
{
	// Register the packet handler and the listeners. From PluginInit, after HostRules::Init.
	void Init();
	void Shutdown();

	// RCON `admin pair <id>` and `admin unpair <id>`.
	bool IssueCode(const std::string& playerId, std::string& code, std::string& error);
	bool Unpair(const std::string& playerId);

	// True when this controller proved the pairing secret this session, as the ID the server
	// reads for it now. A [Players] flag that gives something or loosens a rule asks this first:
	// an ID alone is not proof.
	bool IsProven(void* playerController, const std::string& playerId);

	// True when this ID paired before, so a client with the admin tool can prove by itself.
	bool HasSecret(const std::string& playerId);

	// The player just completed the admin claim on this controller: that connection
	// alone may pair without a code.
	void OnClaimed(void* playerController, const std::string& playerId);

	// Game thread, every tick: announce a catalog change that was held back to keep the pushes
	// to the admins at one per second.
	void Tick(uint64_t nowMs);

	// Game thread: this player's own rules or flags were just applied (or their loader's report
	// arrived). A connection that asked for its rules is sent a fresh reply on the next Tick if it differs.
	void NoteRulesChanged(void* playerController);

	// A player leaves: forget their connection.
	void PlayerLeft(void* playerController);

	// [Policy] InGameAdmin (default on).
	bool Enabled();
}
