#pragma once

#include <cstdint>

namespace neon {

	// Which upgrade and combat rule set a run uses.
	//
	// Legacy keeps the original upgrade selection and the original combat
	// resolution untouched, so existing replays, regression tests and the
	// original balance stay valid.
	//
	// Roguelite enables the standalone core and strengthening build, the
	// roguelite combat modules and the sweep based player projectile collision.
	//
	// The two rule sets never share upgrade state: a roguelite run does not
	// stack the legacy upgrade effects, and the legacy system keeps its own
	// numbering.
	enum class GameplayRuleset {
		Legacy = 0,
		Roguelite = 1,
		Count
	};

	constexpr std::uint32_t gameplayRulesetLegacyEncoding = 0u;
	constexpr std::uint32_t gameplayRulesetRogueliteEncoding = 1u;

	// Total lookup: the sentinel and any out-of-range value are not valid.
	inline bool gameplayRulesetIsValid(
		GameplayRuleset ruleset) noexcept {
		return ruleset == GameplayRuleset::Legacy ||
			ruleset == GameplayRuleset::Roguelite;
	}

	inline bool gameplayRulesetIsRoguelite(
		GameplayRuleset ruleset) noexcept {
		return ruleset == GameplayRuleset::Roguelite;
	}

	// Serialized form used by the replay tape. Returns false for a ruleset the
	// format cannot represent instead of writing a sentinel.
	inline bool gameplayRulesetToEncoding(
		GameplayRuleset ruleset,
		std::uint32_t& encoding) noexcept {
		switch (ruleset) {
		case GameplayRuleset::Legacy:
			encoding = gameplayRulesetLegacyEncoding;
			return true;
		case GameplayRuleset::Roguelite:
			encoding = gameplayRulesetRogueliteEncoding;
			return true;
		default:
			return false;
		}
	}

	// Parses a serialized ruleset. An unknown value is rejected instead of
	// silently falling back to Legacy, so a malformed tape cannot change how a
	// replay is simulated.
	inline bool gameplayRulesetFromEncoding(
		std::uint32_t encoding,
		GameplayRuleset& ruleset) noexcept {
		switch (encoding) {
		case gameplayRulesetLegacyEncoding:
			ruleset = GameplayRuleset::Legacy;
			return true;
		case gameplayRulesetRogueliteEncoding:
			ruleset = GameplayRuleset::Roguelite;
			return true;
		default:
			return false;
		}
	}

	// Language independent label used by tests and diagnostics.
	inline const char* gameplayRulesetName(
		GameplayRuleset ruleset) noexcept {
		switch (ruleset) {
		case GameplayRuleset::Legacy:
			return "Legacy";
		case GameplayRuleset::Roguelite:
			return "Roguelite";
		default:
			return "Unknown";
		}
	}

}//namespace neon
