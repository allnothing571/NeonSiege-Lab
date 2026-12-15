#include "core/ReplayTape.h"

#include <cmath>
#include <cstddef>
#include <iomanip>
#include <istream>
#include <limits>
#include <ostream>
#include <string>
#include <utility>

#include "core/MapCatalog.h"

namespace {

	constexpr std::size_t maxReplayFrames = 1'000'000;

	bool fail(
		std::string& error,
		const char* message
	) {
		error = message;
		return false;
	}

	bool finiteCommand(
		const neon::InputCommand& command
	) {
		return
			std::isfinite(command.movement.x) &&
			std::isfinite(command.movement.y) &&
			std::isfinite(command.aimPosition.x) &&
			std::isfinite(command.aimPosition.y) &&
			command.upgradeSelection >= -1 &&
			command.upgradeSelection < 3;
	}

	bool validMapId(
		neon::MapId mapId) {
		return mapId == neon::MapId::Legacy ||
			neon::findPresetMap(mapId) != nullptr;
	}

}//namespace

namespace neon {

	bool writeReplay(
		std::ostream& output,
		const ReplayTape& tape,
		std::string& error
	) {
		error.clear();

		if (!output) {
			return fail(error, "output stream is not writable");
		}

		if (tape.version != ReplayTape::currentVersion) {
			return fail(error, "unsupported replay version");
		}

		if (!std::isfinite(tape.fixedDt) ||
			tape.fixedDt <= 0.0f) {
			return fail(error, "invalid fixed dt");
		}

		if (!validMapId(tape.mapId)) {
			return fail(error, "invalid replay map");
		}

		std::uint32_t rulesetEncoding = 0u;
		if (!neon::gameplayRulesetToEncoding(
			tape.ruleset,
			rulesetEncoding)) {

			return fail(error, "invalid replay ruleset");
		}

		if (!rogueliteContentVersionIsValid(tape.contentVersion)) {
			return fail(error, "invalid replay content version");
		}

		// A legacy run is normalized on the way in as well as on the way out,
		// so a caller that set Extended on a legacy tape can never write a
		// legacy tape that claims extended content.
		const RogueliteContentVersion contentVersion =
			effectiveRogueliteContentVersion(
				tape.ruleset,
				tape.contentVersion);

		if (tape.frames.size() > maxReplayFrames) {
			return fail(error, "too many replay frames");
		}

		std::uint64_t previousTick = 0;

		for (const ReplayFrame& frame : tape.frames) {
			if (frame.tick == 0 ||
				frame.tick <= previousTick) {
				return fail(error, "replay ticks are not increasing");
			}

			if (!finiteCommand(frame.command)) {
				return fail(error, "replay command contains non-finite data");
			}

			previousTick = frame.tick;
		}

		output
			<< "NEON_REPLAY "
			<< tape.version
			<< '\n';

		output
			<< "SEED "
			<< tape.randomSeed
			<< '\n';

		output
			<< "MAP "
			<< static_cast<std::uint32_t>(tape.mapId)
			<< '\n';

		// Version 4 writes the ruleset between MAP and FIXED_DT. A tape is
		// replayed under the ruleset it was recorded with, never under
		// whatever mode the game happens to start in.
		output
			<< "RULESET "
			<< rulesetEncoding
			<< '\n';

		// Version 5 writes the content version between RULESET and FIXED_DT.
		// The value is always an explicit 1 or 2, and legacy always writes 1.
		output
			<< "CONTENT_VERSION "
			<< rogueliteContentVersionToEncoding(contentVersion)
			<< '\n';

		output
			<< "FIXED_DT "
			<< std::defaultfloat
			<< std::setprecision(
				std::numeric_limits<float>::max_digits10
			)
			<< tape.fixedDt
			<< '\n';

		output
			<< "FRAMES "
			<< tape.frames.size()
			<< '\n';

		for (const ReplayFrame& frame : tape.frames) {
			output
				<< "FRAME "
				<< frame.tick
				<< ' '
				<< frame.command.movement.x
				<< ' '
				<< frame.command.movement.y
				<< ' '
				<< frame.command.aimPosition.x
				<< ' '
				<< frame.command.aimPosition.y
				<< ' '
				<< static_cast<int>(frame.command.fireHeld)
				<< ' '
				<< static_cast<int>(frame.command.reloadPressed)
				<< ' '
				<< static_cast<int>(frame.command.pausePressed)
				<< ' '
				<< static_cast<int>(frame.command.restartPressed)
				<< ' '
				<< frame.command.upgradeSelection
				<< '\n';
		}

		output << "END\n";

		if (!output) {
			return fail(error, "faild while writing replay");
		}

		return true;
	}

	bool readReplay(
		std::istream& input,
		ReplayTape& tape,
		std::string& error
	) {
		error.clear();

		ReplayTape candidate{};
		std::string label;
		std::string magic;

		if (!(input >> magic >> candidate.version) ||
			magic != "NEON_REPLAY") {
			return fail(error, "invalid replay header");
		}

		if (candidate.version <
				ReplayTape::minimumSupportedVersion ||
			candidate.version >
				ReplayTape::currentVersion) {
			return fail(error, "unsupported replay version");
		}

		if (!(input >> label) ||
			label != "SEED" ||
			!(input >> candidate.randomSeed)) {
			return fail(error, "invalid replay seed");
		}

		if (candidate.version >= 2u) {
			std::uint32_t mapValue = 0u;
			if (!(input >> label) ||
				label != "MAP" ||
				!(input >> mapValue)) {
				return fail(error, "invalid replay map");
			}

			candidate.mapId =
				static_cast<MapId>(mapValue);
			if (!validMapId(candidate.mapId)) {
				return fail(error, "unknown replay map");
			}
		}

		if (candidate.version >= 4u) {
			std::uint32_t rulesetValue = 0u;
			if (!(input >> label) ||
				label != "RULESET" ||
				!(input >> rulesetValue)) {
				return fail(error, "invalid replay ruleset");
			}

			// A version 4 tape must name its ruleset, and an unknown value is
			// rejected rather than downgraded to Legacy.
			if (!gameplayRulesetFromEncoding(
				rulesetValue,
				candidate.ruleset)) {

				return fail(error, "unknown replay ruleset");
			}
		}
		else {
			// Versions 1 to 3 could only have been recorded under the legacy
			// ruleset, so that is what they restore to.
			candidate.ruleset = GameplayRuleset::Legacy;
		}

		if (candidate.version >= 5u) {
			std::uint32_t contentValue = 0u;
			if (!(input >> label) ||
				label != "CONTENT_VERSION" ||
				!(input >> contentValue)) {
				return fail(error, "invalid replay content version");
			}

			// The field is mandatory and must name a known generation. An
			// unknown value is rejected rather than silently read as original.
			if (!rogueliteContentVersionFromEncoding(
				contentValue,
				candidate.contentVersion)) {

				return fail(error, "unknown replay content version");
			}
		}
		else {
			// A version 4 or older tape predates the extended content, and a
			// legacy tape can only ever be original content. Reading the same
			// label twice would fall through to the FIXED_DT check below and be
			// rejected there, which is why a duplicate cannot slip through.
			candidate.contentVersion =
				RogueliteContentVersion::Original;
		}

		// A legacy tape is normalized to original content regardless of what a
		// version 5 file claimed, so extended content can never be reached
		// through the legacy ruleset.
		candidate.contentVersion =
			effectiveRogueliteContentVersion(
				candidate.ruleset,
				candidate.contentVersion);

		if (!(input >> label) ||
			label != "FIXED_DT" ||
			!(input >> candidate.fixedDt)) {
			return fail(error, "invalid replay fixed dt");
		}

		if (!std::isfinite(candidate.fixedDt) ||
			candidate.fixedDt <= 0.0f) {
			return fail(error, "invalid replay fixed dt value");
		}

		std::uint64_t frameCount = 0;

		if (!(input >> label) ||
			label != "FRAMES" ||
			!(input >> frameCount)) {
			return fail(error, "invalid replay frame count");
		}

		if (frameCount > maxReplayFrames) {
			return fail(error, "replay frame count is too large");
		}

		candidate.frames.reserve(
			static_cast<std::size_t>(frameCount)
		);

		std::uint64_t previousTick = 0;

		for (std::uint64_t index = 0;
			index < frameCount;
			++index) {

			ReplayFrame frame{};

			int fireHeld = 0;
			int reloadPressed = 0;
			int pausePressed = 0;
			int restartPressed = 0;
			int upgradeSelection = -1;

			if (!(input >> label) ||
				label != "FRAME" ||
				!(input
					>> frame.tick
					>> frame.command.movement.x
					>> frame.command.movement.y
					>> frame.command.aimPosition.x
					>> frame.command.aimPosition.y
					>> fireHeld
					>> reloadPressed
					>> pausePressed
					>> restartPressed)) {
				return fail(error, "invalid replay frame");
			}

			if (candidate.version >= 3u &&
				!(input >> upgradeSelection)) {
				return fail(
					error,
					"invalid replay upgrade selection"
				);
			}

			if (frame.tick == 0 ||
				frame.tick <= previousTick) {
				return fail(error, "replay ticks are not increasing");
			}

			if (fireHeld < 0 || fireHeld > 1 ||
				reloadPressed < 0 || reloadPressed > 1 ||
				pausePressed < 0 || pausePressed > 1 ||
				restartPressed < 0 || restartPressed > 1 ||
				upgradeSelection < -1 ||
				upgradeSelection >= 3) {
				return fail(error, "invalid replay command flag");
			}

			frame.command.fireHeld =
				fireHeld != 0;

			frame.command.reloadPressed =
				reloadPressed != 0;

			frame.command.pausePressed =
				pausePressed != 0;

			frame.command.restartPressed =
				restartPressed != 0;

			frame.command.upgradeSelection =
				upgradeSelection;

			if (!finiteCommand(frame.command)) {
				return fail(error, "replay command contains neon-finite data");
			}

			previousTick = frame.tick;
			candidate.frames.push_back(frame);
		}

		if (!(input >> label) ||
			label != "END") {
			return fail(error, "missing replay end marker");
		}

		std::string trailingData;

		if (input >> trailingData) {
			return fail(error, "unexpected replay trailing data");
		}

		tape = std::move(candidate);
		return true;
	}

}//namespace neon
