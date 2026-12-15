#pragma once

#include <cstddef>
#include <vector>

#include "core/EntityId.h"
#include "core/RogueliteUpgradeTypes.h"
#include "core/Types.h"

namespace neon {

	// One enemy the current player projectile sweep may still reach.
	struct RogueliteSweepTarget
	{
		EntityId id = invalidEntityId;
		Rect bounds{};
	};

	// Enemies that were collected for one arc discharge. The simulation fills
	// this in path order and then feeds it back to the arc rules.
	struct RogueliteArcTarget
	{
		EntityId id = invalidEntityId;
		Vec2 center{};
	};

	// Everything one arc discharge needs. `primaryCenter` is the position the
	// primary target occupied when the decisive hit landed, so a target that
	// died from that hit can still discharge from where it stood.
	struct RogueliteArcRequest
	{
		bool enabled = false;
		bool hasPrimary = false;
		EntityId primaryId = invalidEntityId;
		Vec2 primaryCenter{};
		float baseDamage = 0.0f;
		std::vector<RogueliteArcTarget> targets{};
		std::vector<Rect> obstacles{};
	};

	// One arc target the rules accepted, with the damage it must take.
	struct RogueliteArcHit
	{
		EntityId id = invalidEntityId;
		Vec2 origin{};
		Vec2 center{};
		int damage = 0;
	};

	// Result of an arc discharge. `fired` is true when the decisive hit really
	// produced a discharge, even when no secondary target survived filtering.
	struct RogueliteArcDischarge
	{
		bool fired = false;
		EntityId primaryId = invalidEntityId;
		Vec2 primaryCenter{};
		int primaryDamage = 0;
		std::vector<RogueliteArcHit> hits{};
	};

	// Runtime combat rules for a roguelite run.
	//
	// The module owns exactly two pieces of state: the focus-fire stacks and the
	// arc-link charge. It never mutates enemies, projectiles, waves or the
	// score, and it never reads a clock: time is advanced by the caller, which
	// is what keeps pause, panels and fixed-step replay deterministic.
	//
	// Damage stays floating point until `roundFinalDamage`, which is the single
	// rounding point of the run. Core multipliers are applied to the unrounded
	// base damage so no effect multiplies an already rounded value.
	class RogueliteCombatSystem {
	public:
		void reset();

		// Advances the focus-fire timers. Only called while the run is actually
		// playing, so paused time and upgrade panels never expire a stack.
		void update(float fixedDt);

		// Damage multiplier the direct hit on `targetId` must use. Pure query:
		// it does not mutate the stacks.
		float directHitMultiplier(
			EntityId targetId,
			const FocusFireBonus& bonus) const noexcept;

		// Records a direct hit on a living enemy after the damage was applied.
		// `killed` is the only signal that separates an ordinary kill from a
		// hit that merely damaged the target. A retaining kill keeps the capped
		// post-hit stack count and starts a full, independent transfer window.
		void recordDirectHit(
			EntityId targetId,
			bool killed,
			const FocusFireBonus& bonus) noexcept;

		// A non player damage source broke the chain: contact, an enemy
		// projectile, or anything that is not a player projectile direct hit.
		void recordBreak() noexcept;

		// Counterpart of recordDirectHit for damage that must not accumulate
		// focus stacks but must still break the chain, such as arc damage on a
		// target other than the primary one.
		void recordNonPlayerHit(EntityId targetId) noexcept;

		// Charge towards the next discharge. Counted on every direct hit on a
		// living enemy, whatever the target, and never reset by a miss.
		void recordArcCharge() noexcept;

		int arcCharge() const noexcept;

		// Decides one discharge: primary damage plus the ordered list of
		// targets the chain may reach. Line of sight and the radius are checked
		// here, and the charge is consumed only when a discharge really fires.
		RogueliteArcDischarge dischargeArc(
			const ArcLinkBonus& bonus,
			const RogueliteArcRequest& request) noexcept;

		// Damage of one arc hit: the unrounded base damage times the authored
		// multiplier, without touching the focus stacks.
		int arcDamage(
			const ArcLinkBonus& bonus,
			float baseDamage,
			bool primary) const noexcept;

		// The only rounding point. Positive damage never rounds down to zero,
		// and a zero base damage stays zero instead of being promoted to one.
		static int roundFinalDamage(float damage) noexcept;

		EntityId focusTarget() const noexcept;
		int focusStacks() const noexcept;
		float focusRemainingSeconds() const noexcept;
		float focusRetentionRemainingSeconds() const noexcept;

	private:
		void clearFocus() noexcept;

		EntityId focusTarget_ = invalidEntityId;
		int focusStacks_ = 0;
		// Bound-target expiry. Refreshed by a surviving direct hit; set to zero
		// while the independent post-kill transfer window owns the stacks.
		float focusRemaining_ = 0.0f;
		// Countdown of the lock-momentum transfer window. Only runs while the
		// stacks are kept but no target owns them.
		float retentionRemaining_ = 0.0f;
		bool retentionActive_ = false;

		int arcCharge_ = 0;
	};

}//namespace neon
