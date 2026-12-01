#pragma once

// State model of the in-game admin tool, client half. No game or SDK types: the
// send function and the clock are injected, so the unit tests run without the game.
//
// Threads: OnPacket / OnServerReady / OnWorldEnd run on the network and game
// callbacks, the window reads and acts on the render thread. One mutex covers all
// state; the render thread reads a copy with GetView(). Nothing is sent from the
// render thread: outgoing messages queue, and Flush() (the game-thread tick)
// sends them.

#include "admin_wire/admin_wire.h"

#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace AdminClient
{
	enum class Status
	{
		Waiting,          // no server answer yet (or between worlds)
		NoInGameAdmin,    // hello sent, no answer in 5 s: the server lacks the in-game admin
		NotAdmin,         // welcome none
		UpdateClient,     // protocol mismatch: update the admin client
		PairNeeded,       // Admin flag on the server, no matching secret: show the pairing box
		Ready
	};

	constexpr double kHelloTimeoutSeconds = 5.0;
	constexpr double kSnapshotTimeoutSeconds = 5.0;   // from snap-begin to snap-end
	constexpr size_t kMaxSnapshotParts = 512;         // messages between snap-begin and snap-end
	constexpr size_t kMaxSnapshotBytes = 1u << 20;
	constexpr const char* kRefreshing = "Refreshing...";
	constexpr int kMaxWrongCodes = 5;                 // the server refuses further codes after this many
	constexpr double kPairTimeoutSeconds = 10.0;      // no answer to a pair message
	constexpr const char* kUnknownAddress = "unknown";

	// The "Server plugins" page. It asks for the list when it opens, and again on a Changed "settings"
	// while it stays open. A server that drops the request (one without plugin settings) never answers.
	constexpr double kSettingsTimeoutSeconds = 5.0;     // from the request to settings-begin, and settings-begin to settings-end
	constexpr double kSettingsPageIdleSeconds = 2.0;    // the page counts as closed after this long without a frame
	constexpr double kSettingTimeoutSeconds = 10.0;     // no answer to a setting.set
	enum class SettingsPhase
	{
		Idle,        // the page has not asked
		Loading,     // asked, no answer yet
		NoAnswer,    // asked, nothing came back: an older server
		Ready        // a list is held (it may carry a state sentence instead of rows)
	};

	// Rows of a catalog.push, from the mod loader's declared-features text. One row per
	// feature: "<plugin>\t<version>\t<id>\t<on|off>\t<title>". The header rows (format,
	// kind, game_cl, loader) and plugin rows are read, not sent; titles are cut to 80 bytes.
	// A message holds what fits kMaxMessage (about ten rows) and at most kCatalogRowsPerMessage
	// (under the 64 a server reads from one). A server drops requests over a budget of one
	// per row (100, refilling 20 a second), so the rows go out against a smaller budget of
	// our own: kCatalogBurstRows at once, then kCatalogRowsPerSecond.
	constexpr size_t kMaxCatalogRows = 256;
	constexpr size_t kCatalogRowsPerMessage = 48;
	constexpr double kCatalogBurstRows = 64;
	constexpr double kCatalogRowsPerSecond = 16;
	std::vector<std::string> ParseDeclaredFeatures(const std::string& text);

	struct Env
	{
		std::function<void(const std::string&)> send;   // sends one encoded message to the server
		std::function<double()> now;                    // seconds, monotonic
		std::string storePath;                          // client secret store file
		// Loader text calls (loader interface 80), game thread only. Same convention as the
		// loader: the full length, or -1 when there is nothing to give; null buf and size 0 measure.
		std::function<int(char*, size_t)> readAddress;          // IPluginNetworkChannel::GetServerAddress
		std::function<int(char*, size_t)> readDeclaredFeatures; // IPluginRegistry::GetDeclaredFeatures
	};

	// Everything the render callback needs, copied out under the lock.
	struct View
	{
		Status status = Status::Waiting;
		bool haveSnapshot = false;           // a complete snapshot has been swapped in
		AdminWire::Snapshot snapshot;
		std::vector<AdminWire::Op> staged;   // staged.size() is the count
		std::string lastResult;              // text of the last result from the server, or a local note
		bool lastResultIsError = false;      // error or "Changed elsewhere"
		bool applyPending = false;           // a batch was sent and its result is awaited
		bool pairPending = false;            // a pair message was sent and its answer is awaited
		bool havePlayerRules = false;        // the server answered this player's rules request (NotAdmin only)
		AdminWire::PlayerRules playerRules;  // this player's own result per feature, plus the host message
		uint32_t playerRulesVersion = 0;     // climbs each time playerRules is replaced
		// Plugin settings page. The rows are not here: GetSettingRows copies them when settingsVersion moves.
		SettingsPhase settingsPhase = SettingsPhase::Idle;
		std::string settingsState;           // the wire state of the list held: ok, old, notready, format, error, unsent
		uint32_t settingsVersion = 0;        // climbs each time a list with other content is swapped in
		bool settingsCut = false;            // the server had more settings than it sent (an old server never says so)
		bool settingPending = false;         // a setting.set was sent and its result is awaited
		std::string settingResult;           // the server's verdict or refusal text for the last setting.set
		bool settingResultIsError = false;
	};

	class Client
	{
	public:
		explicit Client(const Env& env);

		// Network and game callbacks.
		void OnServerReady();                              // sends hello
		void OnPacket(const uint8_t* data, size_t size);
		void OnWorldEnd();                                 // back to waiting, drops snapshot and staged ops
		void Flush();                                      // game-thread tick: sends the queued messages
		// Game-thread tick, before Flush: reads the server address once the server is ready
		// (until the loader gives one), and pushes the declared features once the connection is proven.
		void Tick();

		// Render thread.
		void GetView(View& out);                           // also applies the hello timeout
		bool Stage(const AdminWire::Op& op);               // false when the batch would not fit one message or the op is unknown
		void Unstage(size_t index);
		// One edit under one lock: drops every staged op with the same target as op, then stages op
		// unless it changes nothing on the server. False when op does not fit (the old ones are still dropped).
		bool Replace(const AdminWire::Op& op);
		bool Apply();                                      // one batch, base = snapshot revision; false when nothing to send
		void Revert();                                     // drops staged ops and asks for a fresh snapshot
		bool Kick(const std::string& playerId, const std::string& reason);   // sent at once
		// Plugin settings page (render thread). Call every frame the page is drawn: the first call after
		// an idle spell asks the server for the list. Nothing is sent from here; Flush sends.
		void SettingsPageOpen();
		// Copies the held rows when `haveVersion` is not the current settingsVersion; returns true when it did.
		bool GetSettingRows(uint32_t haveVersion, std::vector<AdminWire::SettingRow>& out);
		// One setting.set, alone in its batch, sent at once. False when not ready, one is pending, or the
		// value does not fit (over 767 bytes, or it holds a unit or record separator).
		bool SetSetting(const std::string& plugin, const std::string& section, const std::string& key, const std::string& value);
		bool Pair(const std::string& code);                // code empty = claim shortcut

	private:
		void Send(const AdminWire::Message& m);
		void SendSnapReq(const char* sections = AdminWire::kSectionAll);
		void CheckTimeout();
		void HandleWelcome(const AdminWire::Message& m);
		void HandleChallenge(const AdminWire::Message& m);
		void HandleSnapshotPart(const AdminWire::Message& m, size_t bytes);
		void AbortSnapshot();
		void HandleResult(const AdminWire::Message& m);
		void RequestPlayerRules();
		void HandlePlayerRules(const AdminWire::Message& m);
		void AbortPlayerRules();
		void HandleSettings(const AdminWire::Message& m);
		void AbortSettings();
		bool SettingsPageIsOpen();
		void RequestSettings();
		void ResetSession();
		bool EncodeBatch(const std::vector<AdminWire::Op>& ops, uint32_t reqId, uint32_t base, std::string& out) const;
		bool SaveSecret(const std::string& serverId, const std::string& address, const std::string& secretHex);
		bool AddressKnown() const { return !address_.empty() && address_ != kUnknownAddress; }
		void LoadSecrets();

		Env env_;
		std::mutex mu_;
		struct Pin
		{
			std::string address;                        // the connection address the secret was paired on
			std::string secretHex;
		};
		std::map<std::string, Pin> secrets_;           // server id -> pin (loaded once)
		AdminWire::Message heldChallenge_;             // a challenge that came before the address was read
		bool haveHeldChallenge_ = false;
		double heldAt_ = 0;
		bool addressRead_ = false;                     // the loader gave an address on this connection
		bool catalogSent_ = false;                     // catalog.push went out on this connection
		std::set<uint32_t> catalogReqIds_;             // their results are not shown
		struct CatalogMessage { std::string wire; size_t rows = 0; };
		std::deque<CatalogMessage> catalogPending_;    // encoded catalog messages not yet sent, in order
		double catalogRowBudget_ = 0;                  // rows that may go now
		double catalogBudgetAt_ = 0;                   // the clock when the budget was last topped up
		void QueueCatalog(const std::vector<std::string>& rows);
		void PumpCatalog();
		std::string address_ = kUnknownAddress;        // current connection address, read in Tick through Env::readAddress

		Status status_ = Status::Waiting;
		bool helloSent_ = false;
		double helloAt_ = 0;
		std::vector<std::string> outbox_;              // encoded messages waiting for Flush()
		std::string serverId_;
		std::string pendingSecret_;                    // generated by Pair, saved on welcome admin
		std::string pendingAddress_;                   // the address current when Pair was pressed
		double pairAt_ = 0;

		bool assembling_ = false;
		double assemblyAt_ = 0;
		size_t assemblyParts_ = 0;
		size_t assemblyBytes_ = 0;
		bool snapshotRetried_ = false;                 // one automatic re-request per failed snapshot
		AdminWire::Snapshot building_;
		bool haveSnapshot_ = false;
		AdminWire::Snapshot snapshot_;

		// A connection the server told "none" or "paired" asks once for its own rules. A server without
		// the request never answers: nothing waits on it and nothing is sent again.
		bool rulesRequested_ = false;
		bool rulesAssembling_ = false;
		uint32_t rulesNext_ = 0, rulesParts_ = 0;      // the next expected part index and the total
		AdminWire::PlayerRules rulesBuilding_;
		bool havePlayerRules_ = false;
		AdminWire::PlayerRules playerRules_;           // the list on show; replaced only by a complete reply
		uint32_t playerRulesVersion_ = 0;

		// Plugin settings, kept apart from the building snapshot.
		bool settingsPageOpen_ = false;
		double settingsSeenAt_ = 0;                    // the last frame the page drew
		bool settingsAwait_ = false;                   // a request went out and settings-begin has not come
		double settingsAskedAt_ = 0;
		bool settingsNoAnswer_ = false;
		bool settingsAssembling_ = false;
		double settingsAssemblyAt_ = 0;
		AdminWire::Message settingsHead_;              // the settings-begin of the answer being built
		std::vector<AdminWire::SettingRow> settingsBuilding_;
		bool haveSettings_ = false;
		std::string settingsState_;
		bool settingsCut_ = false;
		uint64_t settingsHash_ = 0;
		std::vector<AdminWire::SettingRow> settings_;
		uint32_t settingsVersion_ = 0;
		uint32_t settingReqId_ = 0;                    // 0 = none pending
		double settingSentAt_ = 0;
		std::string settingResult_;
		bool settingResultIsError_ = false;

		std::vector<AdminWire::Op> staged_;
		uint32_t stagedBase_ = 0;                      // revision the staged ops were made on
		bool rebaseOnSnapshot_ = false;                // the next snapshot is the answer to our own Apply
		size_t applyCount_ = 0;                        // leading staged ops that went out with the pending Apply
		int wrongCodes_ = 0;
		uint32_t nextReqId_ = 1;
		uint32_t applyReqId_ = 0;                      // 0 = none pending
		std::string lastResult_;
		bool lastResultIsError_ = false;
	};
}
