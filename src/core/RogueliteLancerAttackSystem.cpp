#include "core/RogueliteLancerAttackSystem.h"

#include <algorithm>
#include <cmath>

#include "core/WaveDifficulty.h"

namespace neon {

	namespace {

		bool reached(double elapsed, double duration) noexcept {
			return elapsed + LancerTuning::timeEpsilon >= duration;
		}

		double recoveryFor(bool obstructed) noexcept {
			return obstructed
				? LancerTuning::obstructedRecoverySeconds
				: LancerTuning::recoverySeconds;
		}

	}//namespace

	bool isLancerWave(int wave) noexcept {
		return wave == 6 || wave == 8 || wave == 10;
	}

	float lancerBodySize(const GameplayConfig& config) noexcept {
		return LancerTuning::bodyScale * config.enemySize;
	}

	int lancerHealth(const GameplayConfig& config, int wave) noexcept {
		return scaledEnemyHealth(
			LancerTuning::healthMultiplier * config.enemyHealth,
			wave);
	}

	int lancerDashDamage(const GameplayConfig& config, int wave) noexcept {
		return scaledEnemyDamage(
			(LancerTuning::damageNumerator * config.enemyContactDamage) /
				LancerTuning::damageDenominator,
			wave);
	}

	void RogueliteLancerAttackSystem::reset() {
		states_.clear();
	}

	void RogueliteLancerAttackSystem::forget(EntityId id) {
		states_.erase(id);
	}

	RogueliteLancerAttackSystem::State&
		RogueliteLancerAttackSystem::stateFor(EntityId id) {
		return states_[id];
	}

	const RogueliteLancerAttackSystem::State*
		RogueliteLancerAttackSystem::find(EntityId id) const {
		const auto found = states_.find(id);
		return found == states_.end() ? nullptr : &found->second;
	}

	LancerStepPlan RogueliteLancerAttackSystem::advance(
		EntityId id,
		float dt) {

		State& state = stateFor(id);
		LancerStepPlan plan{};
		plan.phase = state.phase;
		if (!(dt > 0.0f) || !std::isfinite(dt)) {
			return plan;
		}
		const double step = static_cast<double>(dt);

		switch (state.phase) {
		case LancerAttackPhase::Approach:
			plan.chase = true;
			plan.mayActivate = true;
			break;

		case LancerAttackPhase::Windup:
			state.phaseElapsed += step;
			if (reached(state.phaseElapsed, LancerTuning::windupSeconds)) {
				// The transition step itself does not move.
				state.phase = LancerAttackPhase::Dash;
				state.phaseElapsed = 0.0;
				state.dashElapsed = 0.0;
				state.travelled = 0.0;
				state.obstructed = false;
				state.attemptSpent = false;
			}
			break;

		case LancerAttackPhase::Dash: {
			const double effective = std::max(
				0.0,
				std::min(step, LancerTuning::dashDurationCap - state.dashElapsed));
			state.dashElapsed += effective;
			const double remaining = std::max(
				0.0,
				static_cast<double>(LancerTuning::dashDistance) - state.travelled);
			plan.dashMove = true;
			plan.dashRequest = static_cast<float>(std::min(
				static_cast<double>(LancerTuning::dashSpeed) * effective,
				remaining));
			break;
		}

		case LancerAttackPhase::Recover:
			state.phaseElapsed += step;
			if (reached(state.phaseElapsed, recoveryFor(state.obstructed))) {
				state.phase = LancerAttackPhase::Cooldown;
				state.phaseElapsed = 0.0;
			}
			break;

		case LancerAttackPhase::Cooldown:
			plan.chase = true;
			state.phaseElapsed += step;
			if (reached(state.phaseElapsed, LancerTuning::cooldownSeconds)) {
				state.phase = LancerAttackPhase::Approach;
				state.phaseElapsed = 0.0;
			}
			break;
		}

		plan.phase = state.phase;
		return plan;
	}

	bool RogueliteLancerAttackSystem::tryBeginWindup(
		EntityId id,
		Vec2 enemyCenter,
		Vec2 playerCenter,
		bool clearLineOfSight,
		const std::function<float(Vec2)>& predictDashDistance) {

		State& state = stateFor(id);
		if (state.phase != LancerAttackPhase::Approach) {
			return false;
		}

		const double dx =
			static_cast<double>(playerCenter.x) - static_cast<double>(enemyCenter.x);
		const double dy =
			static_cast<double>(playerCenter.y) - static_cast<double>(enemyCenter.y);
		const double distance = std::hypot(dx, dy);
		if (!std::isfinite(distance)) {
			return false;
		}

		// A zero vector is never normalized.
		const bool hasDirection = distance > 1e-6;
		if (hasDirection) {
			state.lastValidDirection = Vec2{
				static_cast<float>(dx / distance),
				static_cast<float>(dy / distance) };
			state.hasLastValidDirection = true;
		}

		if (!clearLineOfSight ||
			distance > static_cast<double>(LancerTuning::activationRange)) {
			return false;
		}

		state.lockedDirection = state.hasLastValidDirection
			? state.lastValidDirection
			: Vec2{ 1.0f, 0.0f };
		state.dashOrigin = enemyCenter;
		float predicted = LancerTuning::dashDistance;
		if (predictDashDistance) {
			predicted = predictDashDistance(state.lockedDirection);
		}
		state.predictedDistance = std::isfinite(predicted)
			? std::clamp(predicted, 0.0f, LancerTuning::dashDistance)
			: 0.0f;
		state.phase = LancerAttackPhase::Windup;
		state.phaseElapsed = 0.0;
		state.dashElapsed = 0.0;
		state.travelled = 0.0;
		state.obstructed = false;
		state.attemptSpent = false;
		return true;
	}

	bool RogueliteLancerAttackSystem::spendDamageAttempt(EntityId id) {
		State& state = stateFor(id);
		if (state.phase != LancerAttackPhase::Dash || state.attemptSpent) {
			return false;
		}
		state.attemptSpent = true;
		return true;
	}

	void RogueliteLancerAttackSystem::recordDashStep(
		EntityId id,
		float committedDistance,
		bool obstructed) {

		State& state = stateFor(id);
		if (state.phase != LancerAttackPhase::Dash) {
			return;
		}

		if (std::isfinite(committedDistance) && committedDistance > 0.0f) {
			state.travelled += static_cast<double>(committedDistance);
		}

		const bool complete =
			obstructed ||
			static_cast<double>(LancerTuning::dashDistance) - state.travelled <=
				LancerTuning::distanceEpsilon ||
			reached(state.dashElapsed, LancerTuning::dashDurationCap);
		if (complete) {
			state.phase = LancerAttackPhase::Recover;
			state.obstructed = obstructed;
			state.phaseElapsed = 0.0;
		}
	}

	bool RogueliteLancerAttackSystem::tracks(EntityId id) const {
		return find(id) != nullptr;
	}

	LancerAttackPhase RogueliteLancerAttackSystem::phaseOf(EntityId id) const {
		const State* state = find(id);
		return state != nullptr ? state->phase : LancerAttackPhase::Approach;
	}

	Vec2 RogueliteLancerAttackSystem::lockedDirectionOf(EntityId id) const {
		const State* state = find(id);
		return state != nullptr ? state->lockedDirection : Vec2{ 1.0f, 0.0f };
	}

	float RogueliteLancerAttackSystem::phaseProgressOf(EntityId id) const {
		const State* state = find(id);
		if (state == nullptr) {
			return 0.0f;
		}
		double progress = 0.0;
		switch (state->phase) {
		case LancerAttackPhase::Approach:
			progress = 0.0;
			break;
		case LancerAttackPhase::Windup:
			progress = state->phaseElapsed / LancerTuning::windupSeconds;
			break;
		case LancerAttackPhase::Dash:
			progress = state->travelled /
				static_cast<double>(LancerTuning::dashDistance);
			break;
		case LancerAttackPhase::Recover:
			progress = state->phaseElapsed / recoveryFor(state->obstructed);
			break;
		case LancerAttackPhase::Cooldown:
			progress = state->phaseElapsed / LancerTuning::cooldownSeconds;
			break;
		}
		return static_cast<float>(std::clamp(progress, 0.0, 1.0));
	}

	bool RogueliteLancerAttackSystem::obstructedOf(EntityId id) const {
		const State* state = find(id);
		return state != nullptr && state->obstructed;
	}

	float RogueliteLancerAttackSystem::predictedDistanceOf(EntityId id) const {
		const State* state = find(id);
		return state != nullptr ? state->predictedDistance : 0.0f;
	}

	Vec2 RogueliteLancerAttackSystem::dashOriginOf(EntityId id) const {
		const State* state = find(id);
		return state != nullptr ? state->dashOrigin : Vec2{};
	}

	float RogueliteLancerAttackSystem::travelledOf(EntityId id) const {
		const State* state = find(id);
		return state != nullptr ? static_cast<float>(state->travelled) : 0.0f;
	}

	bool RogueliteLancerAttackSystem::attemptSpentOf(EntityId id) const {
		const State* state = find(id);
		return state != nullptr && state->attemptSpent;
	}

}//namespace neon
