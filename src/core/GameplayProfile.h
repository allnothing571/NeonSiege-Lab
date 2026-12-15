#pragma once

#include "core/GameplayConfig.h"
#include "core/GameplayRuleset.h"
#include "core/RogueliteContentVersion.h"

namespace neon {

	// Authored production values that belong to the extended content itself.
	// They live here, in one place, so the shipped game and any code that
	// rebuilds a production run from a replay tape construct exactly the same
	// configuration from the ruleset and content version the tape records.
	struct ExtendedContentProductionProfile {
		// Maximum enemies actually spawned in one wave, reinforcements
		// included. Sixteen is the largest authored wave total of the
		// reinforcement table, so the production run plays the table unclipped.
		static constexpr int maximumEnemiesPerWave = 16;
	};

	// The canonical production configuration for a ruleset and a content
	// version.
	//
	// - Legacy returns the GameplayConfig defaults untouched. A request for
	//   extended content under Legacy is normalized to Original, exactly like
	//   effectiveRogueliteContentVersion does for snapshots and tapes.
	// - Roguelite with Original content returns the defaults with only the
	//   ruleset switched, which is byte for byte what the game built before
	//   this factory existed.
	// - Roguelite with Extended content additionally applies the extended
	//   production values above.
	//
	// The factory never inspects or "repairs" a configuration a caller built
	// by hand. A caller that wants custom limits sets them explicitly, and an
	// explicit value of 12 is honoured as 12; it is never treated as an
	// unspecified default. GameplayConfig's own defaults are unchanged.
	GameplayConfig makeProductionGameplayConfig(
		GameplayRuleset ruleset,
		RogueliteContentVersion contentVersion);

}//namespace neon
