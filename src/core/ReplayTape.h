#pragma once

#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

#include "core/GameplayRuleset.h"
#include "core/MapDefinition.h"
#include "core/ReplayFrame.h"
#include "core/RogueliteContentVersion.h"

namespace neon {

	struct ReplayTape
	{
		static constexpr std::uint32_t minimumSupportedVersion = 1u;
		// Version 4 adds the RULESET header field. Version 1 to 3 tapes stay
		// readable and are restored as legacy runs, because that is the only
		// ruleset they could have been recorded with.
		//
		// Version 5 adds CONTENT_VERSION between RULESET and FIXED_DT, so a
		// version 5 tape names its ruleset and its content generation
		// explicitly. A version 4 tape keeps the ruleset it recorded and is
		// restored as original content, because the extended content did not
		// exist when it could have been written.
		static constexpr std::uint32_t currentVersion = 5u;

		std::uint32_t version = currentVersion;
		std::uint32_t randomSeed = 0u;
		MapId mapId = MapId::Legacy;
		GameplayRuleset ruleset = GameplayRuleset::Legacy;
		RogueliteContentVersion contentVersion =
			RogueliteContentVersion::Original;
		float fixedDt = 0.0f;
		std::vector<ReplayFrame> frames{};
	};

	bool writeReplay(
		std::ostream& output,
		const ReplayTape& tape,
		std::string& error
	);

	bool readReplay(
		std::istream& input,
		ReplayTape& tape,
		std::string& error
	);

}//namespace neon
