#pragma once

#include <cstddef>
#include <vector>

#include "core/EntityId.h"
#include "core/Types.h"

namespace neon {

	// The melee attack phases of an ordinary chaser under the extended
	// roguelite content version.
	//
	// The enum order is also the presentation contract: the renderer only ever
	// draws the red telegraph while the phase is Windup, so a phase value that
	// was never meant to be drawn cannot leak into the warning state.
	enum class MeleeAttackPhase {
		// Moving toward the player. No telegraph, no damage.
		Pursuing = 0,
		// Standing still for the full windup with the direction already locked.
		// This is the only phase that draws the red sector.
		Windup,
		// The single damage attempt. Resolution happens exactly once, on the
		// frame the windup ends.
		Strike,
		// Standing still while the enemy cannot attack again. Deliberately
		// draws no telegraph: the danger has already passed.
		Recover
	};

	// Authored tuning for one ordinary melee attack. Kept as named constants so
	// the numbers a test asserts are not read back out of the function under
	// test.
	struct MeleeAttackTuning {
		// Center-to-center distance at which a chaser may start a windup, and
		// the same distance the strike re-checks against.
		static constexpr float triggerRange = 72.0f;

		// Total sweep of the strike sector, centred on the locked direction.
		static constexpr float strikeArcDegrees = 120.0f;

		// Phase durations in seconds.
		static constexpr float windupDuration = 0.35f;
		static constexpr float strikeDuration = 0.10f;
		static constexpr float recoverDuration = 0.70f;

		// A chaser never moves during windup, strike or recover.
		static constexpr bool holdsPositionDuring(
			MeleeAttackPhase phase) noexcept {

			return phase == MeleeAttackPhase::Windup ||
				phase == MeleeAttackPhase::Strike ||
				phase == MeleeAttackPhase::Recover;
		}

		static constexpr float phaseDuration(
			MeleeAttackPhase phase) noexcept {

			switch (phase) {
				case MeleeAttackPhase::Windup:
					return windupDuration;
				case MeleeAttackPhase::Strike:
					return strikeDuration;
				case MeleeAttackPhase::Recover:
					return recoverDuration;
				case MeleeAttackPhase::Pursuing:
				default:
					return 0.0f;
			}
		}
	};

	// One chaser's live attack state. Stored per entity so two chasers never
	// share a phase timer or a locked direction.
	struct MeleeAttackState {
		EntityId id = invalidEntityId;
		MeleeAttackPhase phase = MeleeAttackPhase::Pursuing;
		float phaseRemaining = 0.0f;

		// Locked once when the windup starts and never rotated afterwards, so
		// walking around the enemy during the windup is a valid escape.
		Vec2 lockedDirection{ 1.0f, 0.0f };

		// The last direction that was a genuine non-zero vector. Used when the
		// centers coincide exactly, so a degenerate direction never reaches a
		// normalization.
		Vec2 lastValidDirection{ 1.0f, 0.0f };

		// True once the single strike attempt has been spent. A strike that was
		// blocked by i-frames still spends it, which is what stops a chaser from
		// re-attacking every frame while the player is briefly invulnerable.
		bool strikeSpent = false;
	};

	// What the simulation should do about one chaser this frame.
	struct MeleeAttackStep {
		MeleeAttackPhase phase = MeleeAttackPhase::Pursuing;

		// True when the chaser must not be moved by its own steering this
		// frame because it is committed to an attack phase.
		bool holdsPosition = false;

		// True only on the single frame the windup ends and the strike is
		// resolved. The simulation applies damage on exactly this frame.
		bool strikeResolved = false;

		// Progress inside the current phase, 0..1. Drives the telegraph fill
		// and the strike feedback.
		float phaseProgress = 0.0f;
	};

	// The extended-content melee state machine.
	//
	// It owns nothing but the per-entity phase, the locked direction and the
	// one-shot strike flag. It never moves an enemy, never applies damage and
	// never reads a clock: the caller advances it with the fixed step, which is
	// what keeps pausing and replaying a run deterministic.
	class RogueliteMeleeAttackSystem {
	public:
		void reset();

		// Forgets one enemy. Called when it dies, so a respawned id can never
		// inherit a phase or a spent strike.
		void forget(EntityId id);

		// Drops every state whose entity is not in the list. Called on wave
		// completion and on reset.
		void retainOnly(const std::vector<EntityId>& aliveIds);

		// Advances one chaser by a fixed step and reports what the simulation
		// has to do. `hasLineOfSight` gates both entering and staying in a
		// windup, so breaking line of sight is a legal escape.
		//
		// `inStrikeRange` and `inStrikeArc` are the strike resolution inputs.
		// They are passed in rather than recomputed here because the strike
		// re-checks range and the locked fan at the moment the windup ends,
		// which may differ from the values that started the windup.
		MeleeAttackStep step(
			EntityId id,
			Vec2 enemyCenter,
			Vec2 playerCenter,
			bool hasLineOfSight,
			bool inStrikeRange,
			bool inStrikeArc,
			float dt);

		MeleeAttackPhase phaseOf(EntityId id) const;

		Vec2 lockedDirectionOf(EntityId id) const;

		float phaseProgressOf(EntityId id) const;

		bool isTelegraphing(EntityId id) const;

		bool isStrikeFlash(EntityId id) const;

		// True when this enemy currently holds a committed phase and must not
		// be moved by its own steering.
		bool isHoldingPosition(EntityId id) const;

		// Shared geometry helpers. Exposed so the simulation resolves a strike
		// against exactly the numbers the state machine was tuned with, and so
		// a test can assert the geometry independently of the timer.
		static bool withinStrikeRange(
			Vec2 enemyCenter,
			Vec2 playerCenter) noexcept;

		static bool withinStrikeArc(
			Vec2 enemyCenter,
			Vec2 playerCenter,
			Vec2 lockedDirection) noexcept;

	private:
		std::vector<MeleeAttackState> states_{};
	};

}//namespace neon