#include "core/GameplayProfile.h"

namespace neon {

	GameplayConfig makeProductionGameplayConfig(
		GameplayRuleset ruleset,
		RogueliteContentVersion contentVersion) {

		GameplayConfig config{};

		if (ruleset != GameplayRuleset::Roguelite) {
			// Legacy keeps every default, including Original content, even when
			// a caller asked for the extended content.
			return config;
		}

		config.ruleset = GameplayRuleset::Roguelite;

		// An out-of-range value can never select newer content; it stays on
		// the original content instead of carrying an invalid enumerator.
		config.rogueliteContentVersion =
			rogueliteContentVersionIsValid(contentVersion)
			? contentVersion
			: RogueliteContentVersion::Original;

		if (rogueliteContentVersionIsExtended(
			config.ruleset,
			config.rogueliteContentVersion)) {

			config.maximumEnemiesPerWave =
				ExtendedContentProductionProfile::maximumEnemiesPerWave;
		}

		return config;
	}

}//namespace neon
