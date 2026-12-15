#pragma once

#include <functional>
#include <map>

#include "core/EntityId.h"
#include "core/GameplayConfig.h"
#include "core/Types.h"

namespace neon {

	// Extended-content Lancer elite: phases of its attack cycle.
	enum class LancerAttackPhase {
		Approach,
		Windup,
		Dash,
		Recover,
		Cooldown
	};

	// Authored starting values (untested, not balance). Distances are in
	// pixels, durations in seconds of Playing time.
	struct LancerTuning {
		static constexpr float approachSpeed = 70.0f;
		static constexpr float activationRange = 220.0f;
		static constexpr double windupSeconds = 0.65;
		static constexpr float dashSpeed = 750.0f;
		static constexpr float dashDistance = 225.0f;
		static constexpr double dashDurationCap = 0.30;
		static constexpr double recoverySeconds = 1.00;
		static constexpr double obstructedRecoverySeconds = 1.60;
		static constexpr double cooldownSeconds = 0.80;

		// Body size relative to config.enemySize (40 x 40 at defaults).
		static constexpr float bodyScale = 1.25f;
		static constexpr int healthMultiplier = 3;
		static constexpr int damageNumerator = 3;
		static constexpr int damageDenominator = 2;

		// Timers finish when elapsed + timeEpsilon >= duration, which absorbs
		// float step accumulation without shortening any phase by a step.
		static constexpr double timeEpsilon = 1e-9;
		// The dash is complete once the remaining distance is at most this.
		static constexpr double distanceEpsilon = 1e-6;
	};

	// The extended waves that plan one initial Lancer.
	bool isLancerWave(int wave) noexcept;

	// Runtime body size: bodyScale * config.enemySize.
	float lancerBodySize(const GameplayConfig& config) noexcept;

	// scaledEnemyHealth(3 * enemyHealth, wave).
	int lancerHealth(const GameplayConfig& config, int wave) noexcept;

	// scaledEnemyDamage((3 * enemyContactDamage) / 2, wave).
	int lancerDashDamage(const GameplayConfig& config, int wave) noexcept;

	// What the simulation should do with one Lancer on this step.
	struct LancerStepPlan {
		LancerAttackPhase phase = LancerAttackPhase::Approach;
		// Approach and Cooldown chase with the ordinary steering.
		bool chase = false;
		// Approach only, when no transition happened this step: the
		// simulation may call tryBeginWindup after the chase move.
		bool mayActivate = false;
		// Dash only: sweep this far along the locked direction, then report
		// the committed result with recordDashStep.
		bool dashMove = false;
		float dashRequest = 0.0f;
	};

	// One Lancer attack state machine per entity id.
	//
	// Approach -> Windup -> Dash -> Recover -> Cooldown -> Approach, with at
	// most one phase transition per step and unused time discarded at every
	// transition. The Windup-to-Dash step does not move. Recovery and
	// cooldown are timed from the step on which the dash actually ended.
	class RogueliteLancerAttackSystem {
	public:
		void reset();
		void forget(EntityId id);

		// Advances the timers of one Lancer by a Playing step and reports
		// the action for this step.
		LancerStepPlan advance(EntityId id, float dt);

		// Called after the Approach chase move. Remembers the last valid
		// direction to the player and starts the windup when the player's
		// centre is within the activation range with a clear line of sight.
		// The direction locks here; `predictDashDistance(direction)` returns
		// the obstruction-clipped committed dash distance for the warning.
		bool tryBeginWindup(
			EntityId id,
			Vec2 enemyCenter,
			Vec2 playerCenter,
			bool clearLineOfSight,
			const std::function<float(Vec2)>& predictDashDistance);

		// Spends this dash's single damage attempt. True only the first time
		// in a dash.
		bool spendDamageAttempt(EntityId id);

		// Reports the committed sweep of this step. Ends the dash on an
		// obstruction, at the full distance, or at the duration cap.
		void recordDashStep(
			EntityId id,
			float committedDistance,
			bool obstructed);

		bool tracks(EntityId id) const;
		LancerAttackPhase phaseOf(EntityId id) const;
		Vec2 lockedDirectionOf(EntityId id) const;
		float phaseProgressOf(EntityId id) const;
		bool obstructedOf(EntityId id) const;
		float predictedDistanceOf(EntityId id) const;
		Vec2 dashOriginOf(EntityId id) const;
		float travelledOf(EntityId id) const;
		bool attemptSpentOf(EntityId id) const;

	private:
		struct State {
			LancerAttackPhase phase = LancerAttackPhase::Approach;
			Vec2 lockedDirection{ 1.0f, 0.0f };
			Vec2 lastValidDirection{ 1.0f, 0.0f };
			bool hasLastValidDirection = false;
			Vec2 dashOrigin{};
			float predictedDistance = 0.0f;
			double phaseElapsed = 0.0;
			double dashElapsed = 0.0;
			double travelled = 0.0;
			bool obstructed = false;
			bool attemptSpent = false;
		};

		State& stateFor(EntityId id);
		const State* find(EntityId id) const;

		std::map<EntityId, State> states_{};
	};

}//namespace neon
