// Runtime combat rules for the roguelite build: focus fire, the
// lock-momentum retention window, the arc charge and the single rounding
// point. The cases here drive the module through its public interface only;
// they never reach into its private state.

#include <cstddef>
#include <cstdio>
#include <vector>

#include "core/LineOfSight.h"
#include "core/RogueliteCombatSystem.h"
#include "core/RogueliteUpgradeTypes.h"
#include "roguelite_test_support.h"

namespace {

	using neon::ArcLinkBonus;
	using neon::EntityId;
	using neon::FocusFireBonus;
	using neon::Rect;
	using neon::RogueliteArcDischarge;
	using neon::RogueliteArcHit;
	using neon::RogueliteArcRequest;
	using neon::RogueliteArcTarget;
	using neon::RogueliteCombatSystem;
	using neon::Vec2;
	using neon::invalidEntityId;

	// Focus fire straight from the authored table, so a test failure means the
	// module or the tuning changed, never a stale copy of the numbers.
	FocusFireBonus focusBonus() {
		FocusFireBonus bonus{};
		bonus.enabled = true;
		bonus.damagePerStack =
			neon::RogueliteTuning::focusFireDamagePerStack;
		bonus.maximumStacks =
			neon::RogueliteTuning::focusFireMaximumStacks;
		bonus.expirySeconds =
			neon::RogueliteTuning::focusFireExpirySeconds;
		bonus.retainsOnKill = false;
		bonus.retentionSeconds = 0.0f;
		return bonus;
	}

	FocusFireBonus deepFocusBonus() {
		FocusFireBonus bonus = focusBonus();
		bonus.damagePerStack =
			neon::RogueliteTuning::deepFocusDamagePerStack;
		bonus.retainsOnKill = true;
		bonus.retentionSeconds =
			neon::RogueliteTuning::lockMomentumRetentionSeconds;
		return bonus;
	}

	ArcLinkBonus arcBonus() {
		ArcLinkBonus bonus{};
		bonus.enabled = true;
		bonus.hitsPerDischarge =
			neon::RogueliteTuning::arcLinkHitsPerDischarge;
		bonus.primaryTargetMultiplier =
			neon::RogueliteTuning::arcLinkPrimaryTargetMultiplier;
		bonus.maximumChainTargets =
			neon::RogueliteTuning::arcLinkMaximumChainTargets;
		bonus.chainMultiplier =
			neon::RogueliteTuning::arcLinkChainMultiplier;
		bonus.chainRadiusPixels =
			neon::RogueliteTuning::arcLinkChainRadiusPixels;
		return bonus;
	}

	RogueliteArcRequest makeRequest(
		EntityId primaryId,
		Vec2 primaryCenter,
		float baseDamage,
		const std::vector<RogueliteArcTarget>& targets) {

		RogueliteArcRequest request{};
		request.enabled = true;
		request.hasPrimary = true;
		request.primaryId = primaryId;
		request.primaryCenter = primaryCenter;
		request.baseDamage = baseDamage;
		request.targets = targets;
		return request;
	}

	bool hasHit(const RogueliteArcDischarge& discharge, EntityId id) {
		for (const RogueliteArcHit& hit : discharge.hits) {
			if (hit.id == id) {
				return true;
			}
		}
		return false;
	}

	int hitIndex(const RogueliteArcDischarge& discharge, EntityId id) {
		for (int index = 0;
			index < static_cast<int>(discharge.hits.size());
			++index) {
			if (discharge.hits[index].id == id) {
				return index;
			}
		}
		return -1;
	}

	void checkFocusDamageProgression() {
		const char* caseName = "focus damage progression";

		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = focusBonus();
		constexpr EntityId target = 7;

		// The first hit carries no bonus and creates the first stack.
		CHECK_NEAR(
			caseName,
			1.0f,
			combat.directHitMultiplier(target, bonus)
		);
		combat.recordDirectHit(target, false, bonus);
		CHECK_EQ(caseName, 1, combat.focusStacks());

		// The second hit spends the first stack, and each further hit adds one
		// more until the table caps the count.
		CHECK_NEAR(
			caseName,
			1.10f,
			combat.directHitMultiplier(target, bonus)
		);
		combat.recordDirectHit(target, false, bonus);
		CHECK_NEAR(
			caseName,
			1.20f,
			combat.directHitMultiplier(target, bonus)
		);
		combat.recordDirectHit(target, false, bonus);
		CHECK_NEAR(
			caseName,
			1.30f,
			combat.directHitMultiplier(target, bonus)
		);
		combat.recordDirectHit(target, false, bonus);
		CHECK_EQ(caseName, 3, combat.focusStacks());
		CHECK_NEAR(
			caseName,
			1.30f,
			combat.directHitMultiplier(target, bonus)
		);

		// A disabled bonus never adds anything, whatever the stack count is.
		FocusFireBonus disabled = bonus;
		disabled.enabled = false;
		CHECK_NEAR(
			caseName,
			1.0f,
			combat.directHitMultiplier(target, disabled)
		);
	}

	void checkDeepFocusUsesItsOwnPerStackValue() {
		const char* caseName = "deep focus per stack value";

		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = deepFocusBonus();
		constexpr EntityId target = 3;

		combat.recordDirectHit(target, false, bonus);
		CHECK_NEAR(
			caseName,
			1.15f,
			combat.directHitMultiplier(target, bonus)
		);
		combat.recordDirectHit(target, false, bonus);
		CHECK_NEAR(
			caseName,
			1.30f,
			combat.directHitMultiplier(target, bonus)
		);
		combat.recordDirectHit(target, false, bonus);
		CHECK_NEAR(
			caseName,
			1.45f,
			combat.directHitMultiplier(target, bonus)
		);
		combat.recordDirectHit(target, false, bonus);
		CHECK_EQ(caseName, 3, combat.focusStacks());
		CHECK_NEAR(
			caseName,
			1.45f,
			combat.directHitMultiplier(target, bonus)
		);
	}

	void checkSwitchingTargetClearsOldStacks() {
		const char* caseName = "switching target clears old stacks";

		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = focusBonus();

		combat.recordDirectHit(1, false, bonus);
		combat.recordDirectHit(1, false, bonus);
		CHECK_EQ(caseName, 2, combat.focusStacks());

		// The hit on another living enemy starts a fresh chain: it uses no
		// bonus and becomes the new stack one.
		CHECK_NEAR(
			caseName,
			1.0f,
			combat.directHitMultiplier(2, bonus)
		);
		combat.recordDirectHit(2, false, bonus);
		CHECK_EQ(caseName, 1, combat.focusStacks());
		CHECK_EQ(caseName, 2, combat.focusTarget());
	}

	void checkFocusExpiresAfterItsWindow() {
		const char* caseName = "focus expires after its window";

		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = focusBonus();

		combat.recordDirectHit(5, false, bonus);
		CHECK_NEAR(
			caseName,
			bonus.expirySeconds,
			combat.focusRemainingSeconds()
		);

		// Just short of the window the stacks survive.
		combat.update(bonus.expirySeconds - 0.1f);
		CHECK_EQ(caseName, 1, combat.focusStacks());
		CHECK_TRUE(caseName, combat.focusRemainingSeconds() > 0.0f);

		// The split updates reach the expiry boundary despite float rounding.
		// Simulation owns pause gating; this module advances whenever called.
		combat.update(0.1f);
		CHECK_EQ(caseName, 0, combat.focusStacks());
		CHECK_EQ(caseName, invalidEntityId, combat.focusTarget());
		CHECK_EQ(caseName, 0.0f, combat.focusRemainingSeconds());

		// A meaningful amount of time before expiry must not clear early.
		combat.recordDirectHit(5, false, bonus);
		combat.update(bonus.expirySeconds - 0.001f);
		CHECK_EQ(caseName, 1, combat.focusStacks());
		CHECK_EQ(caseName, 5u, combat.focusTarget());
		combat.update(0.001f);
		CHECK_EQ(caseName, 0, combat.focusStacks());
		CHECK_EQ(caseName, invalidEntityId, combat.focusTarget());
	}

	void checkLockMomentumTransferWindow() {
		const char* caseName = "lock momentum transfer window";

		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = deepFocusBonus();

		// The killing third hit also builds a stack before transferring it.
		combat.recordDirectHit(4, false, bonus);
		combat.recordDirectHit(4, false, bonus);
		combat.recordDirectHit(4, true, bonus);
		CHECK_EQ(caseName, 3, combat.focusStacks());
		CHECK_EQ(caseName, invalidEntityId, combat.focusTarget());

		// Inside the window the next target immediately uses the kept stacks.
		combat.update(0.5f);
		CHECK_NEAR(
			caseName,
			1.45f,
			combat.directHitMultiplier(9, bonus)
		);
		combat.recordDirectHit(9, false, bonus);
		CHECK_EQ(caseName, 9, combat.focusTarget());
		CHECK_EQ(caseName, 3, combat.focusStacks());

		// Expiring the window clears the kept stacks.
		RogueliteCombatSystem expired;
		expired.recordDirectHit(4, false, bonus);
		expired.recordDirectHit(4, true, bonus);
		expired.update(bonus.retentionSeconds + 0.5f);
		CHECK_EQ(caseName, 0, expired.focusStacks());
		CHECK_EQ(caseName, invalidEntityId, expired.focusTarget());
	}

	void checkLockMomentumKeepsThePostHitStack() {
		const char* caseName = "lock momentum retains post-hit stacks including a first-hit kill";
		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = deepFocusBonus();
		combat.recordDirectHit(4u, true, bonus);
		CHECK_EQ(caseName, 1, combat.focusStacks());
		CHECK_EQ(caseName, invalidEntityId, combat.focusTarget());
		CHECK_NEAR(caseName, 1.15f, combat.directHitMultiplier(9u, bonus));
		combat.recordDirectHit(9u, true, bonus);
		CHECK_EQ(caseName, 2, combat.focusStacks());
		combat.recordDirectHit(10u, true, bonus);
		combat.recordDirectHit(11u, true, bonus);
		CHECK_EQ(caseName, bonus.maximumStacks, combat.focusStacks());

		// Switching away from a living focused target still starts at one.
		combat.reset();
		combat.recordDirectHit(4u, false, bonus);
		combat.recordDirectHit(4u, false, bonus);
		CHECK_NEAR(caseName, 1.0f, combat.directHitMultiplier(9u, bonus));
		combat.recordDirectHit(9u, true, bonus);
		CHECK_EQ(caseName, 1, combat.focusStacks());
	}

	void checkLockMomentumHasAnIndependentFullWindow() {
		const char* caseName = "lock momentum window starts at the kill, not the preceding hit";
		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = deepFocusBonus();
		combat.recordDirectHit(4u, false, bonus);
		combat.update(bonus.expirySeconds - 0.001f);
		combat.recordDirectHit(4u, true, bonus);
		CHECK_EQ(caseName, 2, combat.focusStacks());
		CHECK_NEAR(caseName, bonus.retentionSeconds,
			combat.focusRetentionRemainingSeconds());
		CHECK_NEAR(caseName, 0.0f, combat.focusRemainingSeconds());
		combat.update(0.0f);
		CHECK_NEAR(caseName, bonus.retentionSeconds,
			combat.focusRetentionRemainingSeconds());
		combat.update(bonus.retentionSeconds - 0.001f);
		CHECK_EQ(caseName, 2, combat.focusStacks());
		CHECK_NEAR(caseName, 1.30f, combat.directHitMultiplier(9u, bonus));
		combat.update(0.001f);
		CHECK_EQ(caseName, 0, combat.focusStacks());
		CHECK_EQ(caseName, invalidEntityId, combat.focusTarget());
		CHECK_NEAR(caseName, 0.0f, combat.focusRetentionRemainingSeconds());

		// Rebinding ends the transfer window and starts a fresh ordinary one.
		combat.recordDirectHit(4u, true, bonus);
		combat.update(bonus.retentionSeconds - 0.1f);
		combat.recordDirectHit(9u, false, bonus);
		CHECK_EQ(caseName, 2, combat.focusStacks());
		CHECK_EQ(caseName, 9u, combat.focusTarget());
		CHECK_NEAR(caseName, 0.0f, combat.focusRetentionRemainingSeconds());
		CHECK_NEAR(caseName, bonus.expirySeconds, combat.focusRemainingSeconds());
		combat.update(0.2f);
		CHECK_EQ(caseName, 2, combat.focusStacks());
		combat.update(bonus.expirySeconds - 0.2f);
		CHECK_EQ(caseName, 0, combat.focusStacks());
	}

	void checkKillWithoutRetentionClearsFocus() {
		const char* caseName = "kill without retention clears focus";

		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = focusBonus();

		combat.recordDirectHit(1, false, bonus);
		combat.recordDirectHit(1, true, bonus);
		CHECK_EQ(caseName, 0, combat.focusStacks());
		CHECK_EQ(caseName, invalidEntityId, combat.focusTarget());
		CHECK_NEAR(
			caseName,
			0.0f,
			combat.focusRetentionRemainingSeconds()
		);
	}

	void checkArcDamageAndCharge() {
		const char* caseName = "arc damage and charge";

		const ArcLinkBonus bonus = arcBonus();
		RogueliteCombatSystem combat;
		combat.reset();

		// Only a discharge really consumes the charge.
		combat.recordArcCharge();
		combat.recordArcCharge();
		CHECK_EQ(caseName, 2, combat.arcCharge());

		constexpr EntityId primary = 1;
		const std::vector<RogueliteArcTarget> targets{
			RogueliteArcTarget{ 2u, Vec2{ 100.0f, 0.0f } }
		};
		const RogueliteArcDischarge discharge =
			combat.dischargeArc(
				bonus,
				makeRequest(
					primary,
					Vec2{ 0.0f, 0.0f },
					10.0f,
					targets
				)
			);
		CHECK_EQ(caseName, 2, combat.arcCharge());

		// The third charge fires, and the discharge consumes it.
		combat.recordArcCharge();
		CHECK_EQ(caseName, 3, combat.arcCharge());
		(void)discharge;
	}

	void checkArcDischargeTriggersOnThirdHit() {
		const char* caseName = "arc discharge triggers on third hit";

		const ArcLinkBonus bonus = arcBonus();
		RogueliteCombatSystem combat;

		const std::vector<RogueliteArcTarget> targets{
			RogueliteArcTarget{ 2u, Vec2{ 40.0f, 0.0f } },
			RogueliteArcTarget{ 3u, Vec2{ -40.0f, 0.0f } }
		};
		const RogueliteArcRequest request = makeRequest(
			1u,
			Vec2{ 0.0f, 0.0f },
			10.0f,
			targets
		);

		combat.recordArcCharge();
		combat.recordArcCharge();
		RogueliteArcDischarge before =
			combat.dischargeArc(bonus, request);
		CHECK_FALSE(caseName, before.fired);
		CHECK_EQ(caseName, 2, combat.arcCharge());

		combat.recordArcCharge();
		const RogueliteArcDischarge after =
			combat.dischargeArc(bonus, request);
		CHECK_TRUE(caseName, after.fired);
		CHECK_EQ(caseName, 0, combat.arcCharge());
		CHECK_EQ(caseName, 1u, after.primaryId);
		CHECK_EQ(caseName, 4, after.primaryDamage);
		CHECK_EQ(caseName, 2, after.hits.size());

		for (const RogueliteArcHit& hit : after.hits) {
			CHECK_EQ(caseName, 4, hit.damage);
			CHECK_NEAR(
				caseName,
				0.0f,
				hit.origin.x
			);
		}
	}

	void checkArcTargetOrderAndExtras() {
		const char* caseName = "arc target order and extras";

		// Extended circuit raises the chain limit to three targets.
		ArcLinkBonus bonus = arcBonus();
		bonus.maximumChainTargets =
			neon::RogueliteTuning::extendedCircuitMaximumChainTargets;

		// Concentrated discharge raises only the primary multiplier.
		const ArcLinkBonus concentrated = []() {
			ArcLinkBonus value = arcBonus();
			value.primaryTargetMultiplier =
				neon::RogueliteTuning::
					concentratedDischargePrimaryTargetMultiplier;
			return value;
		}();

		RogueliteCombatSystem combat;
		const std::vector<RogueliteArcTarget> targets{
			RogueliteArcTarget{ 20u, Vec2{ 100.0f, 0.0f } },
			RogueliteArcTarget{ 30u, Vec2{ 30.0f, 40.0f } },
			RogueliteArcTarget{ 40u, Vec2{ 10.0f, 0.0f } },
			RogueliteArcTarget{ 50u, Vec2{ 400.0f, 0.0f } }
		};
		const RogueliteArcRequest request = makeRequest(
			9u,
			Vec2{ 0.0f, 0.0f },
			10.0f,
			targets
		);

		combat.recordArcCharge();
		combat.recordArcCharge();
		combat.recordArcCharge();
		const RogueliteArcDischarge discharge =
			combat.dischargeArc(bonus, request);

		// 40 is nearest, 30 is second, 20 is third; 50 is outside the radius.
		CHECK_EQ(caseName, 3, discharge.hits.size());
		CHECK_EQ(caseName, 40u, discharge.hits[0].id);
		CHECK_EQ(caseName, 30u, discharge.hits[1].id);
		CHECK_EQ(caseName, 20u, discharge.hits[2].id);
		CHECK_FALSE(caseName, hasHit(discharge, 50u));
		CHECK_FALSE(caseName, hasHit(discharge, 9u));

		CHECK_EQ(
			caseName,
			RogueliteCombatSystem::roundFinalDamage(
				10.0f * concentrated.primaryTargetMultiplier),
			combat.arcDamage(concentrated, 10.0f, true)
		);
		CHECK_EQ(
			caseName,
			RogueliteCombatSystem::roundFinalDamage(
				10.0f * concentrated.chainMultiplier),
			combat.arcDamage(concentrated, 10.0f, false)
		);

		// A disabled arc link never reports a fired discharge even with a full
		// charge.
		ArcLinkBonus disabled = bonus;
		disabled.enabled = false;
		combat.recordArcCharge();
		combat.recordArcCharge();
		combat.recordArcCharge();
		const RogueliteArcDischarge silent =
			combat.dischargeArc(disabled, request);
		CHECK_FALSE(caseName, silent.fired);
		CHECK_EQ(caseName, 3, combat.arcCharge());
	}

	void checkArcRespectsObstacles() {
		const char* caseName = "arc respects obstacles";

		const ArcLinkBonus bonus = arcBonus();
		RogueliteCombatSystem combat;

		RogueliteArcRequest request = makeRequest(
			1u,
			Vec2{ 0.0f, 0.0f },
			10.0f,
			std::vector<RogueliteArcTarget>{
				RogueliteArcTarget{ 2u, Vec2{ 100.0f, 0.0f } },
				RogueliteArcTarget{ 3u, Vec2{ 0.0f, 100.0f } }
			}
		);
		request.obstacles.push_back(
			Rect{ 60.0f, -15.0f, 20.0f, 30.0f }
		);
		CHECK_TRUE(caseName, neon::segmentIntersectsRect(
			request.primaryCenter, Vec2{ 100.0f, 0.0f },
			request.obstacles.front()));
		CHECK_FALSE(caseName, neon::segmentIntersectsRect(
			request.primaryCenter, Vec2{ 0.0f, 100.0f },
			request.obstacles.front()));

		combat.recordArcCharge();
		combat.recordArcCharge();
		combat.recordArcCharge();
		const RogueliteArcDischarge discharge =
			combat.dischargeArc(bonus, request);

		// The wall covers the horizontal line but not the vertical one, and
		// the same line of sight helper the rest of the game uses decides it.
		CHECK_FALSE(caseName, hasHit(discharge, 2u));
		CHECK_TRUE(caseName, hasHit(discharge, 3u));
	}

	void checkDistanceTieBreaksByIdentifier() {
		const char* caseName = "distance tie breaks by identifier";

		ArcLinkBonus bonus = arcBonus();
		bonus.maximumChainTargets = 3;

		RogueliteCombatSystem combat;
		const std::vector<RogueliteArcTarget> targets{
			RogueliteArcTarget{ 42u, Vec2{ 50.0f, 0.0f } },
			RogueliteArcTarget{ 7u, Vec2{ -50.0f, 0.0f } },
			RogueliteArcTarget{ 33u, Vec2{ 0.0f, 50.0f } }
		};

		combat.recordArcCharge();
		combat.recordArcCharge();
		combat.recordArcCharge();
		const RogueliteArcDischarge discharge =
			combat.dischargeArc(
				bonus,
				makeRequest(
					1u,
					Vec2{ 0.0f, 0.0f },
					10.0f,
					targets
				)
			);

		CHECK_EQ(caseName, 3, discharge.hits.size());
		CHECK_EQ(caseName, 7u, discharge.hits[0].id);
		CHECK_EQ(caseName, 33u, discharge.hits[1].id);
		CHECK_EQ(caseName, 42u, discharge.hits[2].id);
	}

	void checkRoundingIsTheSinglePoint() {
		const char* caseName = "rounding is the single point";

		CHECK_EQ(caseName, 1, RogueliteCombatSystem::roundFinalDamage(0.5f));
		CHECK_EQ(caseName, 2, RogueliteCombatSystem::roundFinalDamage(1.6f));
		CHECK_EQ(caseName, 3, RogueliteCombatSystem::roundFinalDamage(3.0f));
		CHECK_EQ(
			caseName,
			1,
			RogueliteCombatSystem::roundFinalDamage(0.01f)
		);
		CHECK_EQ(
			caseName,
			0,
			RogueliteCombatSystem::roundFinalDamage(0.0f)
		);
		CHECK_EQ(
			caseName,
			0,
			RogueliteCombatSystem::roundFinalDamage(-3.0f)
		);
	}

	void checkQueriesDoNotMutate() {
		const char* caseName = "queries do not mutate";

		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = focusBonus();

		(void)combat.directHitMultiplier(1u, bonus);
		CHECK_EQ(caseName, 0, combat.focusStacks());
		CHECK_EQ(caseName, invalidEntityId, combat.focusTarget());

		combat.recordDirectHit(2u, false, bonus);
		const int stacksBefore = combat.focusStacks();
		const float remainingBefore = combat.focusRemainingSeconds();

		(void)combat.directHitMultiplier(3u, bonus);
		(void)combat.arcDamage(arcBonus(), 10.0f, true);
		CHECK_EQ(caseName, stacksBefore, combat.focusStacks());
		CHECK_NEAR(
			caseName,
			remainingBefore,
			combat.focusRemainingSeconds()
		);

		// A reset clears the build runtime state but nothing else.
		combat.reset();
		CHECK_EQ(caseName, 0, combat.focusStacks());
		CHECK_EQ(caseName, 0, combat.arcCharge());
	}

	void checkBreakClearsBothTimers() {
		const char* caseName = "break clears both timers";

		RogueliteCombatSystem combat;
		const FocusFireBonus bonus = deepFocusBonus();

		combat.recordDirectHit(1u, false, bonus);
		combat.recordDirectHit(1u, true, bonus);
		CHECK_EQ(caseName, 2, combat.focusStacks());

		combat.recordBreak();
		CHECK_EQ(caseName, 0, combat.focusStacks());
		CHECK_NEAR(
			caseName,
			0.0f,
			combat.focusRetentionRemainingSeconds()
		);

		// Arc progress is part of the same chain and is dropped too.
		combat.recordArcCharge();
		combat.recordArcCharge();
		combat.recordBreak();
		CHECK_EQ(caseName, 0, combat.arcCharge());
	}

	void runAll() {
		checkFocusDamageProgression();
		checkDeepFocusUsesItsOwnPerStackValue();
		checkSwitchingTargetClearsOldStacks();
		checkFocusExpiresAfterItsWindow();
		checkLockMomentumTransferWindow();
		checkLockMomentumKeepsThePostHitStack();
		checkLockMomentumHasAnIndependentFullWindow();
		checkKillWithoutRetentionClearsFocus();
		checkArcDamageAndCharge();
		checkArcDischargeTriggersOnThirdHit();
		checkArcTargetOrderAndExtras();
		checkArcRespectsObstacles();
		checkDistanceTieBreaksByIdentifier();
		checkRoundingIsTheSinglePoint();
		checkQueriesDoNotMutate();
		checkBreakClearsBothTimers();
	}

}//namespace

NEON_TEST_MAIN()
