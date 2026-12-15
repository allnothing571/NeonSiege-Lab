#include "core/RogueliteCombatSystem.h"

#include <algorithm>
#include <cmath>

#include "core/LineOfSight.h"

namespace {

	float advanceTimer(float remaining, float dt) noexcept {
		// Split float updates can leave a tiny positive residue at expiry.
		// This tolerance is one microsecond, not a gameplay tuning change.
		constexpr float expiryToleranceSeconds = 0.000001f;
		const float next = std::max(0.0f, remaining - dt);
		return next <= expiryToleranceSeconds ? 0.0f : next;
	}

	// Distance comparison is done on the squared distance so no square root is
	// needed, and ties are broken by entity id so the order never depends on
	// the container the targets arrived in.
	bool arcTargetPrecedes(
		const neon::RogueliteArcTarget& left,
		const neon::RogueliteArcTarget& right,
		const neon::Vec2& origin) noexcept {

		const float leftDx = left.center.x - origin.x;
		const float leftDy = left.center.y - origin.y;
		const float rightDx = right.center.x - origin.x;
		const float rightDy = right.center.y - origin.y;
		const float leftDistanceSquared =
			leftDx * leftDx + leftDy * leftDy;
		const float rightDistanceSquared =
			rightDx * rightDx + rightDy * rightDy;

		if (leftDistanceSquared != rightDistanceSquared) {
			return leftDistanceSquared < rightDistanceSquared;
		}
		return left.id < right.id;
	}

}//namespace

namespace neon {

	void RogueliteCombatSystem::reset() {
		clearFocus();
		arcCharge_ = 0;
	}

	void RogueliteCombatSystem::clearFocus() noexcept {
		focusTarget_ = invalidEntityId;
		focusStacks_ = 0;
		focusRemaining_ = 0.0f;
		retentionRemaining_ = 0.0f;
		retentionActive_ = false;
	}

	void RogueliteCombatSystem::update(float fixedDt) {
		const float dt = std::max(0.0f, fixedDt);
		if (dt <= 0.0f) {
			return;
		}

		// Bound-target expiry and post-kill retention are mutually exclusive.
		// The old target's nearly expired timer must not shorten a fresh window.
		if (retentionActive_ && focusStacks_ > 0 &&
			focusTarget_ == invalidEntityId) {
			retentionRemaining_ =
				advanceTimer(retentionRemaining_, dt);
			if (retentionRemaining_ <= 0.0f) {
				clearFocus();
			}
			return;
		}

		if (focusStacks_ > 0 && focusRemaining_ > 0.0f) {
			focusRemaining_ = advanceTimer(focusRemaining_, dt);
			if (focusRemaining_ <= 0.0f) {
				clearFocus();
			}
		}
	}

	float RogueliteCombatSystem::directHitMultiplier(
		EntityId targetId,
		const FocusFireBonus& bonus) const noexcept {
		if (!bonus.enabled ||
			targetId == invalidEntityId ||
			focusStacks_ <= 0) {
			return 1.0f;
		}

		// Kept stacks count when the next hit lands inside the transfer window,
		// which is exactly the case where no new target owns them yet.
		if (focusTarget_ != invalidEntityId &&
			focusTarget_ != targetId) {
			return 1.0f;
		}

		const int cappedStacks = std::min(
			focusStacks_,
			std::max(0, bonus.maximumStacks));
		return 1.0f +
			bonus.damagePerStack * static_cast<float>(cappedStacks);
	}

	void RogueliteCombatSystem::recordDirectHit(
		EntityId targetId,
		bool killed,
		const FocusFireBonus& bonus) noexcept {
		if (!bonus.enabled ||
			targetId == invalidEntityId ||
			bonus.maximumStacks <= 0 ||
			bonus.damagePerStack <= 0.0f) {
			clearFocus();
			return;
		}

		// Hitting a different living target drops the old chain first: this hit
		// uses no bonus and then starts the new chain with a single stack.
		if (focusTarget_ != invalidEntityId &&
			focusTarget_ != targetId) {
			clearFocus();
		}

		// Either the target is still the same one, or nothing owned the kept
		// stacks, so the transfer window is over and the new target takes them.
		retentionActive_ = false;
		retentionRemaining_ = 0.0f;
		// The current hit used the pre-hit bonus, then builds one stack. A
		// retaining kill passes these post-hit stacks to the next target.
		focusTarget_ = targetId;
		focusStacks_ = std::min(focusStacks_ + 1, bonus.maximumStacks);
		if (killed && bonus.retainsOnKill &&
			bonus.retentionSeconds > 0.0f) {
			focusRemaining_ = 0.0f;
			focusTarget_ = invalidEntityId;
			retentionActive_ = true;
			retentionRemaining_ = bonus.retentionSeconds;
			return;
		}

		if (killed) {
			clearFocus();
			return;
		}

		focusRemaining_ = bonus.expirySeconds;
	}

	void RogueliteCombatSystem::recordBreak() noexcept {
		clearFocus();
		// The chain and the charge towards the discharge are the same
		// streak, so a break drops the charge with the stacks.
		arcCharge_ = 0;
	}

	void RogueliteCombatSystem::recordNonPlayerHit(
		EntityId targetId) noexcept {
		if (focusTarget_ != invalidEntityId &&
			targetId == focusTarget_) {
			clearFocus();
		}
	}

	void RogueliteCombatSystem::recordArcCharge() noexcept {
		++arcCharge_;
	}

	int RogueliteCombatSystem::arcCharge() const noexcept {
		return arcCharge_;
	}

	RogueliteArcDischarge RogueliteCombatSystem::dischargeArc(
		const ArcLinkBonus& bonus,
		const RogueliteArcRequest& request) noexcept {
		RogueliteArcDischarge result{};

		if (!bonus.enabled ||
			!request.hasPrimary ||
			request.primaryId == invalidEntityId ||
			bonus.hitsPerDischarge <= 0 ||
			arcCharge_ < bonus.hitsPerDischarge) {
			return result;
		}

		result.fired = true;
		result.primaryId = request.primaryId;
		result.primaryCenter = request.primaryCenter;
		result.primaryDamage = arcDamage(
			bonus,
			request.baseDamage,
			true
		);

		if (bonus.maximumChainTargets <= 0 ||
			bonus.chainMultiplier <= 0.0f ||
			bonus.chainRadiusPixels <= 0.0f) {
			arcCharge_ = 0;
			return result;
		}

		const float radiusSquared =
			bonus.chainRadiusPixels * bonus.chainRadiusPixels;

		std::vector<RogueliteArcTarget> eligible{};
		eligible.reserve(request.targets.size());

		for (const RogueliteArcTarget& target : request.targets) {
			if (target.id == invalidEntityId ||
				target.id == request.primaryId) {
				continue;
			}

			const float dx = target.center.x - request.primaryCenter.x;
			const float dy = target.center.y - request.primaryCenter.y;
			if (dx * dx + dy * dy > radiusSquared) {
				continue;
			}

			// The chain starts at the primary target, so the wall check uses
			// its centre as the observer. A chain never crosses an obstacle.
			// The request carries rectangles, so the segment test is applied
			// to each one directly instead of widening the sight helper.
			if (std::any_of(
				request.obstacles.begin(),
				request.obstacles.end(),
				[&request, &target](const Rect& bounds) {
					return segmentIntersectsRect(
						request.primaryCenter,
						target.center,
						bounds);
				})) {
				continue;
			}

			bool duplicate = false;
			for (const RogueliteArcTarget& kept : eligible) {
				if (kept.id == target.id) {
					duplicate = true;
					break;
				}
			}
			if (!duplicate) {
				eligible.push_back(target);
			}
		}

		std::sort(
			eligible.begin(),
			eligible.end(),
			[&request](
				const RogueliteArcTarget& left,
				const RogueliteArcTarget& right) {
				return arcTargetPrecedes(
					left,
					right,
					request.primaryCenter
				);
			}
		);

		const std::size_t limit = static_cast<std::size_t>(
			std::min(
				bonus.maximumChainTargets,
				static_cast<int>(eligible.size())
			)
		);

		for (std::size_t index = 0; index < limit; ++index) {
			RogueliteArcHit hit{};
			hit.id = eligible[index].id;
			hit.origin = request.primaryCenter;
			hit.center = eligible[index].center;
			hit.damage = arcDamage(
				bonus,
				request.baseDamage,
				false
			);
			result.hits.push_back(hit);
		}

		arcCharge_ = 0;
		return result;
	}

	int RogueliteCombatSystem::arcDamage(
		const ArcLinkBonus& bonus,
		float baseDamage,
		bool primary) const noexcept {
		const float multiplier = primary
			? bonus.primaryTargetMultiplier
			: bonus.chainMultiplier;
		return roundFinalDamage(baseDamage * multiplier);
	}

	int RogueliteCombatSystem::roundFinalDamage(float damage) noexcept {
		if (damage <= 0.0f) {
			return 0;
		}
		const long rounded = std::lround(damage);
		return rounded < 1 ? 1 : static_cast<int>(rounded);
	}

	EntityId RogueliteCombatSystem::focusTarget() const noexcept {
		return focusTarget_;
	}

	int RogueliteCombatSystem::focusStacks() const noexcept {
		return focusStacks_;
	}

	float RogueliteCombatSystem::focusRemainingSeconds() const noexcept {
		return focusRemaining_;
	}

	float RogueliteCombatSystem::
		focusRetentionRemainingSeconds() const noexcept {
		return retentionActive_ ? retentionRemaining_ : 0.0f;
	}

}//namespace neon
