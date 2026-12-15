#pragma once

#include <cstdint>

#include "core/GameplayRuleset.h"

namespace neon {

	// Which content generation a roguelite run plays.
	//
	// This is deliberately not a balance knob and not a full GameplayConfig
	// serialization. It only selects between authored content branches that
	// were added after the first shipped roguelite release, so a run recorded
	// before those branches existed can still be replayed exactly.
	//
	// Original is the content that shipped first and stays byte compatible with
	// the previous replay format. Extended enables the newer encounter content,
	// which is still under development. It currently differs from Original in
	// the ordinary chaser's active melee, the ordinary shooter's harmless body
	// and longer warning, bounded mid-wave reinforcements from wave 4
	// (RogueliteReinforcementSystem), and one planned Lancer elite in waves 6,
	// 8 and 10 (RogueliteLancerAttackSystem). Bosses and other elite types are
	// not implemented.
	//
	// Extended production values (for example its per-wave enemy maximum) are
	// part of what this version means and come from
	// makeProductionGameplayConfig. While Extended is still a development
	// version, changing them can make an older version-2 tape replay
	// differently; once the content is released, such a change needs a new
	// content version instead.
	enum class RogueliteContentVersion {
		Original = 1,
		Extended = 2
	};

	constexpr std::uint32_t rogueliteContentVersionOriginalEncoding = 1u;
	constexpr std::uint32_t rogueliteContentVersionExtendedEncoding = 2u;

	// Total lookup: the sentinel and any out-of-range value are not valid.
	constexpr bool rogueliteContentVersionIsValid(
		RogueliteContentVersion version) noexcept {

		return version == RogueliteContentVersion::Original ||
			version == RogueliteContentVersion::Extended;
	}

	// The single gate every new content branch must pass. The Legacy ruleset
	// never reaches Extended content even when a caller asks for it, so a
	// legacy run keeps exactly the behaviour it had before this enum existed.
	constexpr bool rogueliteContentVersionIsExtended(
		GameplayRuleset ruleset,
		RogueliteContentVersion version) noexcept {

		return ruleset == GameplayRuleset::Roguelite &&
			version == RogueliteContentVersion::Extended;
	}

	// What a snapshot and a replay tape report. Legacy is normalized to
	// Original so no downstream reader has to special-case the ruleset again.
	constexpr RogueliteContentVersion effectiveRogueliteContentVersion(
		GameplayRuleset ruleset,
		RogueliteContentVersion version) noexcept {

		return ruleset == GameplayRuleset::Roguelite
			? version
			: RogueliteContentVersion::Original;
	}

	constexpr std::uint32_t rogueliteContentVersionToEncoding(
		RogueliteContentVersion version) noexcept {

		return version == RogueliteContentVersion::Extended
			? rogueliteContentVersionExtendedEncoding
			: rogueliteContentVersionOriginalEncoding;
	}

	// An unknown or missing value is rejected instead of silently becoming
	// Original, so a malformed tape cannot quietly downgrade a run.
	constexpr bool rogueliteContentVersionFromEncoding(
		std::uint32_t encoding,
		RogueliteContentVersion& version) noexcept {

		if (encoding == rogueliteContentVersionOriginalEncoding) {
			version = RogueliteContentVersion::Original;
			return true;
		}

		if (encoding == rogueliteContentVersionExtendedEncoding) {
			version = RogueliteContentVersion::Extended;
			return true;
		}

		return false;
	}

	constexpr const char* rogueliteContentVersionName(
		RogueliteContentVersion version) noexcept {

		switch (version) {
			case RogueliteContentVersion::Original:
				return "Original";
			case RogueliteContentVersion::Extended:
				return "Extended";
			default:
				return "Unknown";
		}
	}

}//namespace neon