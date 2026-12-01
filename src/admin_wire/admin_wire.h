#pragma once

// Messages between the in-game admin client and the ServerUtility server half.
//
// A message is one or more records joined by RS (0x1E); a record is fields
// joined by US (0x1F). Field 0 is the tag, field 1 the protocol number.
// Every message stays under kMaxMessage bytes. Text is stripped of US and RS and
// cut to a fixed length when encoded, so the separators never appear inside a field.
//
// Pure C++17, no game or SDK types, so both halves and the unit tests share it.

#include <cstdint>
#include <string>
#include <vector>

namespace AdminWire
{
	constexpr uint32_t    kProtocol   = 1;
	constexpr const char* kPacketTag  = "su.admin";   // the network packet type tag
	constexpr size_t      kMaxMessage = 1024;         // every message is strictly smaller
	constexpr size_t      kMaxPacket  = 4096;         // decode refuses anything larger

	constexpr char kUS = '\x1F';
	constexpr char kRS = '\x1E';

	// Splits on every `sep` and keeps empty parts: "a\t\tb" on a tab gives three.
	std::vector<std::string> Split(const std::string& s, char sep);

	// Text limits applied by the encoder (bytes, cut on a UTF-8 boundary).
	constexpr size_t kMaxName    = 64;    // plugin, version, id, key
	constexpr size_t kMaxLabel   = 96;
	constexpr size_t kMaxFlags   = 240;
	constexpr size_t kMaxMessageText = 240;

	enum class Tag
	{
		Hello, Welcome, Snap,
		SnapBegin, SnapPolicy, SnapRule, SnapMin, SnapMod, SnapPlayer, SnapEnd,
		Ops, Result, Changed,
		Challenge, Prove, Pair,
		SnapDefault,  // after Pair: the enum is append-only
		SnapAdmins,   // after SnapDefault
		SnapServer,   // after SnapAdmins
		PlayerRulesReq,  // after SnapServer: a player asks for their own rules (no admin needed)
		PlayerRules,     // after PlayerRulesReq: the answer, paged like a snapshot
		SettingsReq,     // after PlayerRules: an admin asks for the plugin settings list
		SettingsBegin,   // the answer: state, row count, list hash
		Setting,         // one row
		SettingsEnd      // closes the answer
	};

	// Welcome roles, result statuses, section names.
	constexpr const char* kRoleAdmin  = "admin";
	constexpr const char* kRoleNone   = "none";
	constexpr const char* kRolePair   = "pair";     // Admin flag but not proven: show the pairing box
	constexpr const char* kRoleUpdate = "update";   // protocol mismatch: update the admin client
	constexpr const char* kRolePaired = "paired";   // proved the secret without the Admin flag: no admin tool, the rules flags apply
	constexpr const char* kResultOk      = "ok";
	constexpr const char* kResultChanged = "changed"; // base revision stale: "Changed elsewhere"
	constexpr const char* kResultError   = "error";
	constexpr const char* kSectionAll = "all";        // also mods, players, versions
	constexpr const char* kSectionSettings = "settings"; // Changed only: the plugin settings list changed, the revision did not
	constexpr const char* kSectionMods = "mods";      // Snap: only the mods list. Changed: the catalog changed, the revision did not

	struct Rule      { std::string key, value; };            // value: allow | deny; "admins" in memory only (on the wire: deny, plus the key in snap-admins)
	struct MinEntry  { std::string plugin, version; };       // plugin empty = the loader; version may be "wire"
	struct Feature   { std::string id, label; };
	struct ModInfo   { std::string plugin, version, wire; std::vector<Feature> features; };
	struct PlayerMod { std::string name, version; };
	// One player's own result for one feature, as the server enforces it for that player.
	struct PlayerFeature { std::string id, label; bool allowed = false; };
	struct PlayerRulesMod { std::string plugin; std::vector<PlayerFeature> features; };
	// The reply to PlayerRulesReq: the host message and each feature's state for the asking player.
	// It carries no rule keys, no other players and no minimum versions.
	struct PlayerRules
	{
		std::string message;
		std::vector<PlayerRulesMod> mods;
	};
	constexpr uint32_t kMaxPlayerRulesParts = 256;   // a client drops a reply with more parts

	// ---- plugin settings (append-only: an older peer drops these tags as unknown) ----

	// Limits the encoder applies to one row. Anything cut makes the row "long": read-only.
	constexpr size_t   kMaxSettingText        = 128;   // a value or a default
	constexpr size_t   kMaxSettingBound       = 32;    // a min or a max
	constexpr size_t   kMaxSettingChoices     = 128;   // the choices joined with '|'
	constexpr size_t   kMaxSettingDescription = 160;
	constexpr size_t   kMaxSettingValue       = 767;   // the value of op setting.set
	constexpr uint32_t kMaxSettingRows        = 512;   // a client drops a list with more rows

	// SettingsBegin states.
	constexpr const char* kSettingsOk       = "ok";
	constexpr const char* kSettingsOld      = "old";        // the server's mod loader has no plugin settings calls
	constexpr const char* kSettingsNotReady = "notready";   // the plugins have not started yet
	constexpr const char* kSettingsFormat   = "format";     // the loader's list is in a format the server does not know
	constexpr const char* kSettingsError    = "error";      // the loader could not list the settings
	constexpr const char* kSettingsUnsent   = "unsent";     // the list could not be encoded for the wire

	// The plugin settings calls come with a ModLoader newer than this one (the release that carries
	// them has no number yet). The one place the version is written.
	constexpr const char* kMinModLoader = "1.28.0";

	// The sentence for a SettingsBegin state that carries no rows (old, notready, format, error);
	// empty for ok and for a state this build does not know. The server and the client page both use it.
	std::string SettingsStateText(const std::string& state);

	// One plugin setting as it crosses the wire. A secret's value and default are always empty:
	// the encoder drops them, so only "set" or "unset" (hasValue) is ever sent.
	struct SettingRow
	{
		std::string plugin, section, key;
		std::string type;                // string integer float boolean keybind choice; empty when unknown
		bool secret = false, restart = false, readOnly = false;
		bool hasValue = false;           // a secret that is not empty
		bool isLong = false;             // something was cut (a name, value, default or choices): read-only
		std::string min, max;            // the loader's text of a bound; empty when there is none
		std::string defaultValue, value;
		std::vector<std::string> choices;
		std::string description;
	};

	// The answer to SettingsReq as the server builds it.
	struct SettingsList
	{
		std::string state = kSettingsOk;
		uint64_t    hash = 0;            // of the loader's list text; 0 unless state is ok
		std::vector<SettingRow> rows;    // only with state ok; past kMaxSettingRows the encoder sends the first ones and says so
	};

	struct PlayerInfo
	{
		std::string id, name, flags;   // flags: the player list flags text ("admin -exemptversion ...")
		bool online = false;
		std::vector<PlayerMod> mods;
	};

	struct Op
	{
		std::string name;                // rule.set policy.default policy.message min.loader min.mod
		std::vector<std::string> args;   // player.set player.remove player.kick catalog.push
		                                 // setting.set: plugin, section, key, value (alone in its batch; the value up to kMaxSettingValue bytes)
	};

	// Number of arguments an op takes, or -1 for an unknown op.
	int OpArgCount(const std::string& name);

	struct Snapshot
	{
		uint32_t revision = 0;
		std::string sections = kSectionAll;
		std::string defaultPolicy = "allow";   // allow | deny
		bool adminsOnlySupported = false;      // set by a client that received snap-admins: the server knows "admins only"
		std::string message;
		std::vector<Rule> rules;
		std::vector<MinEntry> mins;
		std::vector<std::string> defaults;   // "Plugin.feature" keys the server denies unless a rule names them
		std::vector<ModInfo> mods;
		std::vector<PlayerInfo> players;
		int  stackSize = -1;            // the server-wide stack size, 0 = game default; -1 = the server sent no snap-server
		bool stackAvailable = false;    // the server's game build supports it
	};

	// The largest stack size snap-server carries.
	constexpr int kMaxStackSize = 9999;

	// One decoded message. Which members are set depends on tag:
	//   Welcome: role, revision      Snap: sections          Changed: revision, sections
	//   SnapBegin: revision, sections   SnapPolicy: defaultPolicy, text
	//   SnapRule: rules   SnapMin: mins   SnapDefault: keys   SnapAdmins: keys   SnapMod: mod, cont   SnapPlayer: player, cont
	//   SnapServer: stackSize, stackAvailable
	//   PlayerRules: part, parts, text (the host message, part 0 only), rulesMod, cont
	//   SettingsReq: nothing   SettingsBegin: settingsState, settingsCount, settingsHash, settingsCut
	//   Setting: setting   SettingsEnd: settingsCount
	//   SnapEnd: revision, counts      Ops: requestId, baseRevision, ops
	//   Result: requestId, status, text, revision
	//   Challenge: serverId, nonce (hex)   Prove: proof (64 hex, or empty)   Pair: code (empty or 8 chars), secret (64 hex)
	struct Message
	{
		Tag tag = Tag::Hello;
		uint32_t revision = 0, requestId = 0, baseRevision = 0;
		std::string role, sections, status, text, defaultPolicy;
		std::string serverId, nonce, proof, code, secret;
		std::vector<Rule> rules;
		std::vector<MinEntry> mins;
		std::vector<std::string> keys;   // SnapDefault
		ModInfo mod;
		PlayerInfo player;
		bool cont = false;   // SnapMod / SnapPlayer: continues the previous message of the same mod or player
		uint32_t ruleCount = 0, minCount = 0, modCount = 0, playerCount = 0;
		std::vector<Op> ops;
		uint32_t stackSize = 0;          // SnapServer
		bool stackAvailable = false;     // SnapServer
		uint32_t part = 0, parts = 0;    // PlayerRules: this message's index and the message count
		PlayerRulesMod rulesMod;         // PlayerRules: one mod's features (or the rest of them, when cont)
		std::string settingsState;       // SettingsBegin
		uint32_t settingsCount = 0;      // SettingsBegin, SettingsEnd
		uint64_t settingsHash = 0;       // SettingsBegin
		bool settingsCut = false;        // SettingsBegin: the list had more than kMaxSettingRows rows; only the first are sent
		SettingRow setting;              // Setting
	};

	enum class Decoded { Ok, Garbage, WrongProtocol };

	// Encode one message. Returns false when the result would not fit kMaxMessage
	// or an op is unknown. Snapshot messages come from EncodeSnapshot, which pages.
	bool Encode(const Message& m, std::string& out);

	// Encode a snapshot as snap-begin, snap-policy, snap-rule*, snap-min*, snap-default*, snap-mod*,
	// snap-player*, snap-end. Every message is under kMaxMessage. snap-server (when
	// Snapshot::stackSize >= 0) follows snap-admins and is left out of a mods-only snapshot.
	std::vector<std::string> EncodeSnapshot(const Snapshot& s);

	// Encode a PlayerRules reply as part 0 (the host message) followed by each mod's
	// features, paged so every message is under kMaxMessage. A mod that does not fit one
	// message continues in the next with cont set. Every message carries its index and the total.
	std::vector<std::string> EncodePlayerRules(const PlayerRules& r);

	// Encode a settings answer as settings-begin, setting*, settings-end. The rows are cut to
	// kMaxSettingRows (settings-begin says so) and only sent with state ok. Every message is under
	// kMaxMessage. Empty when a message could not be encoded; the caller then answers state unsent.
	std::vector<std::string> EncodeSettings(const SettingsList& list);

	// Decode. On anything but Ok the output is left empty (WrongProtocol sets only the tag
	// when the tag is known). Never throws, never reads out of range.
	Decoded Decode(const uint8_t* data, size_t size, Message& out);
	Decoded Decode(const std::string& data, Message& out);

	// Strip US and RS (to a space), cut to max bytes on a UTF-8 boundary.
	std::string CleanText(const std::string& s, size_t max);
}
