#include "op_plant_game.h"
#include "op_plant.h"
#include "cheat_ledger_game.h"
#include "host_rules/ingame_admin.h"
#include "host_rules/player_ids.h"
#include "host_rules/player_list.h"
#include "plugin_helpers.h"
#include "game_access.h"
#include "SDK/Engine_classes.hpp"
#include "SDK/Chimera_classes.hpp"
#include "plugin_map.h"
#include "server_utility_fields.h"

#include <Windows.h>
#include <cstdint>
#include <string>
#include <variant>

namespace OpPlantGame
{
	namespace
	{
		using GameAccess::OnGameThread;
		using GameAccess::World;

		// ACrGatherableBaseActor::DepleteResource(iface, ret, location, player): what a wild plant
		// gives when a player picks it. `iface` is the actor's gatherable interface, `ret` the caller's
		// FCrMinedResource (the count it is about to add to the player's inventory), `player` the
		// picking pawn (null when it is not a player character). It returns `ret`.
		using DepleteFn = void*(__fastcall*)(void* iface, void* ret, const void* location, void* player);

		uintptr_t  g_addr = 0;
		DepleteFn  g_orig = nullptr;
		HookHandle g_hook = nullptr;

		bool InWorld() { return World() != nullptr; }

		bool HookApiPresent()
		{
			IPluginHooks* hooks = GetHooks();
			return hooks && hooks->Hooks && hooks->Hooks->Install && hooks->Hooks->Remove;
		}

		// The hook needs its rows, the loader's hook calls, the player lookup (the ID of the player
		// behind the pawn) and a returned struct of the size it was compiled against.
		bool Available()
		{
			return ServerUtilityFields::CheatPlant.On() && g_addr != 0 && HookApiPresent()
				&& ServerUtilityFields::PlayerLookup.On()
				&& ServerUtilityFields::MinedResourceSize.resolvedSize == sizeof(SDK::FCrMinedResource);
		}

		// ---- The hook. No C++ objects needing unwinding in the SEH frames below.

		// The count the game is about to add. False when the member did not resolve or on a fault.
		bool ReadCount_SEH(void* mined, int32_t* out)
		{
			__try
			{
				const int32_t* at = ServerUtilityFields::MinedResourceCount.In(static_cast<const void*>(mined));
				if (!at)
					return false;
				*out = *at;
				return true;
			}
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
				return false;
			}
		}

		void WriteCount_SEH(void* mined, int32_t count)
		{
			__try
			{
				if (int32_t* at = ServerUtilityFields::MinedResourceCount.In(mined))
					*at = count;
			}
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
			}
		}

		// The player controller of a pawn, null for any other kind of controller.
		void* ControllerOf_SEH(void* pawn)
		{
			__try
			{
				SDK::AController** at = ServerUtilityFields::PawnController.In(pawn);
				SDK::AController* controller = at ? *at : nullptr;
				return controller && controller->IsA(SDK::APlayerController::StaticClass()) ? controller : nullptr;
			}
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
				return nullptr;
			}
		}

		// Raises the count the caller is about to add, for a player who has the multiplier on. Needs
		// the ledger entry as well as the multiplier: a world end drops the entries without telling
		// OpPlant, and the entry is the truth. Game thread; nothing is kept past the call.
		void Scale(void* mined, void* pawn)
		{
			int32_t count = 0;
			if (!ReadCount_SEH(mined, &count) || count <= 0)
				return;
			void* controller = ControllerOf_SEH(pawn);
			if (!controller)
				return;
			const std::string id = PlayerIds::OfController(controller);
			if (id.empty())
				return;
			const int mult = OpPlant::MultiplierFor(id);
			if (mult <= 1 || !CheatLedgerGame::Get().Has(CheatLedger::Kind::Toggle, id, OpPlant::kFeature, OpPlant::kSlot))
				return;
			WriteCount_SEH(mined, PlantMath::Scaled(count, mult));
		}

		void* __fastcall Detour(void* iface, void* ret, const void* location, void* player)
		{
			void* result = g_orig(iface, ret, location, player);
			if (ret && player && OnGameThread())
				Scale(ret, player);
			return result;
		}

		// Idempotent.
		bool InstallHook()
		{
			if (g_hook)
				return true;
			if (!Available())
				return false;
			g_hook = GetHooks()->Hooks->Install(g_addr, reinterpret_cast<void*>(&Detour), reinterpret_cast<void**>(&g_orig));
			if (!g_hook)
				LOG_ERROR("[cheat.plant] The pickup hook could not be installed");
			return g_hook != nullptr;
		}

		void RemoveHook()
		{
			if (!g_hook)
				return;
			if (HookApiPresent())
				GetHooks()->Hooks->Remove(g_hook);
			g_hook = nullptr;
		}

		// ---- The multiplier's ledger slot. The entry has no game object: its value is OpPlant's own
		// multiplier for the player, which the hook reads, so the read and the write go to OpPlant.

		CheatLedger::Value ReadSlot(SDK::UObject*, const CheatLedger::Entry& e)
		{
			return CheatLedger::Value(std::in_place_type<int32_t>, static_cast<int32_t>(OpPlant::MultiplierFor(e.playerId)));
		}

		bool WriteSlot(SDK::UObject*, const CheatLedger::Entry& e, const CheatLedger::Value& value)
		{
			const auto* mult = std::get_if<int32_t>(&value);
			if (!mult || !OnGameThread())
				return false;
			OpPlant::SetMultiplier(e.playerId, static_cast<int>(*mult));
			return true;
		}

		// The caller's multiplier set through the ledger (1 puts it back). Game thread.
		bool Apply(const CheatDispatch::Context& ctx, uint32_t reqId, int mult)
		{
			if (!OnGameThread() || !Available() || !World())
				return false;

			const std::string id = ctx.playerId ? *ctx.playerId : std::string();
			CheatLedger::Ledger& ledger = CheatLedgerGame::Get();
			if (mult <= 1)
			{
				ledger.Release(CheatLedger::Kind::Toggle, id, OpPlant::kFeature, OpPlant::kSlot);
				return true;
			}

			// A world end drops entries without a write: clear a stale multiplier so the prior captured is 1.
			if (!ledger.Has(CheatLedger::Kind::Toggle, id, OpPlant::kFeature, OpPlant::kSlot))
				OpPlant::SetMultiplier(id, 1);

			PlayerList::Entry who;
			PlayerList::Find(id, who);

			CheatLedger::Request req;
			req.playerId    = id;
			req.playerName  = who.label;
			req.conn        = CheatLedgerGame::MakeWeak(static_cast<SDK::UObject*>(ctx.controller));
			req.feature     = OpPlant::kFeature;
			req.slot        = OpPlant::kSlot;
			req.kind        = CheatLedger::Kind::Toggle;
			req.follow      = false;
			req.pin         = false;
			req.reqId       = reqId;
			req.ownerProven = InGameAdmin::IsProven(ctx.controller, id);
			req.value       = CheatLedger::Value(std::in_place_type<int32_t>, static_cast<int32_t>(mult));
			if (!ledger.Apply(req))
				return false;

			// The multiplier does nothing without the hook: put it back and report the failure.
			if (!g_hook)
			{
				ledger.Release(CheatLedger::Kind::Toggle, id, OpPlant::kFeature, OpPlant::kSlot);
				return false;
			}
			return true;
		}
	}

	void Resolve(IPluginSelf* self, IPluginHookScanner* scanner)
	{
		g_addr = PluginMap::Function(scanner, self, ServerUtilityFields::DepleteResource,
			nullptr, PLUGIN_SCAN_FUNCTION_START, PLUGIN_SCAN_FLAG_OPTIONAL);
	}

	void Shutdown()
	{
		RemoveHook();
	}

	void OnWorldEnd()
	{
		OpPlant::Reset();
	}

	void Init()
	{
		CheatLedgerGame::RegisterAccessor(OpPlant::kFeature, OpPlant::kSlot, { &ReadSlot, &WriteSlot });

		OpPlant::Env env;
		env.available   = &Available;
		env.inWorld     = &InWorld;
		env.apply       = &Apply;
		env.installHook = &InstallHook;
		env.removeHook  = &RemoveHook;
		env.log         = [](const std::string& line) { LOG_INFO("[cheat.plant] %s", line.c_str()); };
		OpPlant::SetEnv(std::move(env));
	}
}
