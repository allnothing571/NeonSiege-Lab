#include "core/RogueliteMeleeAttackSystem.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float directionEpsilon = 0.0001f;
constexpr float arcCosineTolerance = 0.0001f;

float distanceBetween(neon::Vec2 first, neon::Vec2 second) {
	const float dx = first.x - second.x;
	const float dy = first.y - second.y;
	return std::sqrt(dx * dx + dy * dy);
}

}//namespace

namespace neon {

	void RogueliteMeleeAttackSystem::reset() {
		states_.clear();
	}

	void RogueliteMeleeAttackSystem::forget(EntityId id) {
		states_.erase(
			std::remove_if(
				states_.begin(),
				states_.end(),
				[id](const MeleeAttackState& state) {
					return state.id == id;
				}),
			states_.end());
	}

	void RogueliteMeleeAttackSystem::retainOnly(
		const std::vector<EntityId>& aliveIds) {

		states_.erase(
			std::remove_if(
				states_.begin(),
				states_.end(),
				[&aliveIds](const MeleeAttackState& state) {
					return std::find(
						aliveIds.begin(),
						aliveIds.end(),
						state.id) == aliveIds.end();
				}),
			states_.end());
	}

	bool RogueliteMeleeAttackSystem::isHoldingPosition(
		EntityId id) const {

		return MeleeAttackTuning::holdsPositionDuring(phaseOf(id));
	}

	bool RogueliteMeleeAttackSystem::withinStrikeRange(
		Vec2 enemyCenter,
		Vec2 playerCenter) noexcept {

		// A coincident center counts as inside the range: the degenerate case
		// is the closest possible contact, not a miss.
		return distanceBetween(enemyCenter, playerCenter) <=
			MeleeAttackTuning::triggerRange;
	}

	bool RogueliteMeleeAttackSystem::withinStrikeArc(
		Vec2 enemyCenter,
		Vec2 playerCenter,
		Vec2 lockedDirection) noexcept {

		float offsetX = playerCenter.x - enemyCenter.x;
		float offsetY = playerCenter.y - enemyCenter.y;
		const float offsetLength = std::sqrt(
			offsetX * offsetX + offsetY * offsetY);

		const float lockedLength = std::sqrt(
			lockedDirection.x * lockedDirection.x +
			lockedDirection.y * lockedDirection.y);

		if (offsetLength <= directionEpsilon ||
			lockedLength <= directionEpsilon) {

			// Coincident centers have no meaningful angle. The player is already
			// inside the range check, so the arc must not be what rejects them.
			return true;
		}

		offsetX /= offsetLength;
		offsetY /= offsetLength;

		const float lockedX = lockedDirection.x / lockedLength;
		const float lockedY = lockedDirection.y / lockedLength;

		const float dot = offsetX * lockedX + offsetY * lockedY;
		const float cosineLimit = std::cos(
			static_cast<float>(
				MeleeAttackTuning::strikeArcDegrees *
				3.14159265358979323846f / 180.0f) *
			0.5f);

		// A dot below the limit is behind the locked direction. The tolerance
		// keeps a player standing exactly on the arc edge inside the sector.
		return dot >= cosineLimit - arcCosineTolerance;
	}

	MeleeAttackStep RogueliteMeleeAttackSystem::step(
		EntityId id,
		Vec2 enemyCenter,
		Vec2 playerCenter,
		bool hasLineOfSight,
		bool /*inStrikeRange*/,
		bool /*inStrikeArc*/,
		float dt) {

		MeleeAttackStep result{};

		auto entry = std::find_if(
			states_.begin(),
			states_.end(),
			[id](const MeleeAttackState& state) {
				return state.id == id;
			});

		if (entry == states_.end()) {
			MeleeAttackState fresh{};
			fresh.id = id;
			states_.push_back(fresh);
			entry = states_.begin() + (states_.size() - 1);
		}

		MeleeAttackState& state = *entry;

		// Remember the last genuine heading while the enemy is free to move.
		// This is what a coincident center falls back to, so the strike never
		// normalizes a zero vector.
		const float offsetX = playerCenter.x - enemyCenter.x;
		const float offsetY = playerCenter.y - enemyCenter.y;
		const float offsetLength = std::sqrt(
			offsetX * offsetX + offsetY * offsetY);

		if (offsetLength > directionEpsilon) {
			state.lastValidDirection = Vec2{
				offsetX / offsetLength,
				offsetY / offsetLength};
		}

		if (state.phase == MeleeAttackPhase::Pursuing) {
			// A windup only begins from a genuine close, unblocked approach.
			// Note the range test here is the same tolerance-free distance the
			// strike uses, and a coincident center satisfies it.
			const bool canBegin =
				hasLineOfSight &&
				offsetLength <= MeleeAttackTuning::triggerRange;

			if (!canBegin) {
				result.phase = MeleeAttackPhase::Pursuing;
				result.phaseProgress = 0.0f;
				return result;
			}

			state.phase = MeleeAttackPhase::Windup;
			state.phaseRemaining = MeleeAttackTuning::windupDuration;
			state.strikeSpent = false;

			// Lock the direction now, from the same vector the pursuit was
			// following. It is never recomputed for the rest of the attack.
			state.lockedDirection =
				offsetLength > directionEpsilon
				? Vec2{ offsetX / offsetLength, offsetY / offsetLength }
				: state.lastValidDirection;

			const float lockedLength = std::sqrt(
				state.lockedDirection.x * state.lockedDirection.x +
				state.lockedDirection.y * state.lockedDirection.y);

			// With no valid heading ever seen, fall back to a fixed direction
			// instead of leaving a zero vector in place.
			state.lockedDirection =
				lockedLength > directionEpsilon
				? Vec2{
					state.lockedDirection.x / lockedLength,
					state.lockedDirection.y / lockedLength }
				: Vec2{ 1.0f, 0.0f };

			result.phase = MeleeAttackPhase::Windup;
			result.holdsPosition = true;
			result.phaseProgress = 0.0f;
			return result;
		}

		// Every remaining phase is committed: the enemy stands still and only
		// the timer moves. Losing line of sight does not cancel an attack that
		// already started, because the strike re-checks the geometry itself.
		const float elapsed = dt > 0.0f ? dt : 0.0f;
		state.phaseRemaining -= elapsed;

		if (state.phase == MeleeAttackPhase::Windup) {
			if (state.phaseRemaining > 0.0f) {
				result.phase = MeleeAttackPhase::Windup;
				result.holdsPosition = true;
				result.phaseProgress =
					1.0f - state.phaseRemaining /
						MeleeAttackTuning::windupDuration;

				if (result.phaseProgress < 0.0f) {
					result.phaseProgress = 0.0f;
				}

				return result;
			}

			// The windup completed on this frame. This is the one and only
			// moment the strike is resolved.
			state.phase = MeleeAttackPhase::Strike;
			state.phaseRemaining = MeleeAttackTuning::strikeDuration;

			result.phase = MeleeAttackPhase::Strike;
			result.holdsPosition = true;
			result.strikeResolved = !state.strikeSpent;
			result.phaseProgress = 0.0f;

			// The attempt is spent whatever the outcome was: a connect, a miss
			// behind the player, a blocked arc, an obstacle in the way, or an
			// i-frame rejection. None of them may be retried on a later frame.
			state.strikeSpent = true;
			return result;
		}

		if (state.phase == MeleeAttackPhase::Strike) {
			if (state.phaseRemaining > 0.0f) {
				result.phase = MeleeAttackPhase::Strike;
				result.holdsPosition = true;
				result.phaseProgress =
					1.0f - state.phaseRemaining /
						MeleeAttackTuning::strikeDuration;

				if (result.phaseProgress < 0.0f) {
					result.phaseProgress = 0.0f;
				}

				return result;
			}

			state.phase = MeleeAttackPhase::Recover;
			state.phaseRemaining = MeleeAttackTuning::recoverDuration;
		}

		if (state.phase == MeleeAttackPhase::Recover) {
			if (state.phaseRemaining > 0.0f) {
				result.phase = MeleeAttackPhase::Recover;
				result.holdsPosition = true;
				result.phaseProgress =
					1.0f - state.phaseRemaining /
						MeleeAttackTuning::recoverDuration;

				if (result.phaseProgress < 0.0f) {
					result.phaseProgress = 0.0f;
				}

				return result;
			}

			state.phase = MeleeAttackPhase::Pursuing;
			state.phaseRemaining = 0.0f;
			state.strikeSpent = false;

			result.phase = MeleeAttackPhase::Pursuing;
			result.holdsPosition = false;
			result.phaseProgress = 0.0f;
			return result;
		}

		result.phase = state.phase;
		result.holdsPosition =
			MeleeAttackTuning::holdsPositionDuring(state.phase);
		result.phaseProgress = 0.0f;
		return result;
	}

	MeleeAttackPhase RogueliteMeleeAttackSystem::phaseOf(
		EntityId id) const {

		for (const MeleeAttackState& state : states_) {
			if (state.id == id) {
				return state.phase;
			}
		}

		return MeleeAttackPhase::Pursuing;
	}

	Vec2 RogueliteMeleeAttackSystem::lockedDirectionOf(
		EntityId id) const {

		for (const MeleeAttackState& state : states_) {
			if (state.id == id) {
				return state.lockedDirection;
			}
		}

		return Vec2{ 1.0f, 0.0f };
	}

	float RogueliteMeleeAttackSystem::phaseProgressOf(
		EntityId id) const {

		for (const MeleeAttackState& state : states_) {
			if (state.id == id) {
				const float duration =
					MeleeAttackTuning::phaseDuration(state.phase);

				if (duration <= 0.0f) {
					return 0.0f;
				}

				const float progress =
					1.0f - state.phaseRemaining / duration;

				if (progress < 0.0f) {
					return 0.0f;
				}

				return progress > 1.0f ? 1.0f : progress;
			}
		}

		return 0.0f;
	}

	bool RogueliteMeleeAttackSystem::isTelegraphing(
		EntityId id) const {

		return phaseOf(id) == MeleeAttackPhase::Windup;
	}

	bool RogueliteMeleeAttackSystem::isStrikeFlash(
		EntityId id) const {

		return phaseOf(id) == MeleeAttackPhase::Strike;
	}

}//namespace neon