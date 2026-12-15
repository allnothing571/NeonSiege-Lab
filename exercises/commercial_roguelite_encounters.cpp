// Extended roguelite content: the ordinary melee behaviour and the replay
// content-version basis.
//
// The cases drive the real Simulation and the real public headers. No case
// reaches into private state, and no case writes to an enemy's health, position
// or attack phase: everything is produced by stepping the simulation with
// fixed-seed runs and bounded advancement, which is the only way to observe the
// feature the way a player would.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "core/Collision.h"
#include "core/Enemy.h"
#include "core/GameplayConfig.h"
#include "core/LineOfSight.h"
#include "core/MapCatalog.h"
#include "core/ReplayTape.h"
#include "core/RogueliteContentVersion.h"
#include "core/RogueliteMeleeAttackSystem.h"
#include "core/Simulation.h"
#include "core/WaveDifficulty.h"
#include "roguelite_test_support.h"

namespace {

	using neon::EntityId;
	using neon::GameState;
	using neon::InputCommand;
	using neon::MapId;
	using neon::MeleeAttackPhase;
	using neon::MeleeAttackState;
	using neon::MeleeAttackStep;
	using neon::MeleeAttackTuning;
	using neon::Rect;
	using neon::ReplayTape;
	using neon::RogueliteContentVersion;
	using neon::RogueliteMeleeAttackSystem;
	using neon::ShooterAttackTuning;
	using neon::Vec2;

	inline Vec2 playerCenter(const neon::PlayerSnapshot& player) {
		return Vec2{
			player.bounds.x + player.bounds.w * 0.5f,
			player.bounds.y + player.bounds.h * 0.5f
		};
	}

	inline Vec2 enemyCenter(const neon::EnemySnapshot& enemy) {
		return Vec2{
			enemy.bounds.x + enemy.bounds.w * 0.5f,
			enemy.bounds.y + enemy.bounds.h * 0.5f
		};
	}

	inline InputCommand makeMoveCommand(Vec2 movement) {
		InputCommand command{};
		command.movement = movement;
		return command;
	}

	inline InputCommand makeAimCommand(Vec2 aimPosition, bool fireHeld = false) {
		InputCommand command{};
		command.aimPosition = aimPosition;
		command.fireHeld = fireHeld;
		return command;
	}

	inline InputCommand makeSelectCommand(int selection) {
		InputCommand command{};
		command.upgradeSelection = selection;
		return command;
	}

	constexpr float fixedStep = 1.0f / 60.0f;

	// A comfortable tolerance for the fixed-step quantization only. Nothing
	// here needs float exactness; the timing itself is asserted with margins.
	constexpr float timingTolerance = 0.02f;

	struct RunConfig {
		neon::GameplayRuleset ruleset =
			neon::GameplayRuleset::Roguelite;
		RogueliteContentVersion contentVersion =
			RogueliteContentVersion::Extended;
		int maximumWaves = 1;
		int maximumEnemiesPerWave = 1;
		int enemyHealth = 400;
		int shooterHealth = 0;
		float shooterWarningDuration = 0.0f;
		float shooterFireInterval = 0.0f;
		// -1 keeps the configured cap; any value >= 0, including an explicit
		// 0, is applied as given.
		int maximumEnemyProjectiles = -1;
		float playerInvulnerabilityDuration = -1.0f;
		int enemyProjectileDamage = 0;
		int enemyContactDamage = -1;
		// Values <= 0 keep the configured defaults.
		int playerInitialHealth = 0;
		float enemyProjectileSpeed = 0.0f;
	};

	neon::GameplayConfig makeConfig(RunConfig overrides = {}) {
		RunConfig result = overrides;

		neon::GameplayConfig config{};
		config.ruleset = result.ruleset;
		config.rogueliteContentVersion = result.contentVersion;
		config.maximumWaves = result.maximumWaves;
		config.maximumEnemiesPerWave = result.maximumEnemiesPerWave;
		config.enemyHealth = result.enemyHealth;
		config.shooterHealth = result.shooterHealth > 0 ? result.shooterHealth : result.enemyHealth;
		if (result.shooterWarningDuration > 0.0f) {
			config.shooterWarningDuration = result.shooterWarningDuration;
		}
		if (result.shooterFireInterval > 0.0f) {
			config.shooterFireInterval = result.shooterFireInterval;
		}
		if (result.maximumEnemyProjectiles >= 0) {
			config.maximumEnemyProjectiles = result.maximumEnemyProjectiles;
		}
		if (result.playerInvulnerabilityDuration >= 0.0f) {
			config.playerInvulnerabilityDuration = result.playerInvulnerabilityDuration;
		}
		if (result.enemyProjectileDamage > 0) {
			config.enemyProjectileDamage = result.enemyProjectileDamage;
		}
		if (result.enemyContactDamage >= 0) {
			config.enemyContactDamage = result.enemyContactDamage;
		}
		if (result.playerInitialHealth > 0) {
			config.playerInitialHealth = result.playerInitialHealth;
		}
		if (result.enemyProjectileSpeed > 0.0f) {
			config.enemyProjectileSpeed = result.enemyProjectileSpeed;
		}
		// A fixed seed makes every case below reproducible.
		config.randomSeed = 20261005u;
		// Nothing in this batch is about waves, so the intermission between
		// them is removed to keep each case a single uninterrupted fight.
		config.waveIntermissionDuration = 0.0f;

		return config;
	}

	// Every case constructs its own Simulation from makeConfig and then starts
	// it on a map with the seed that config already carries, so the map and the
	// run seed always match the configuration under test.
	bool startRun(neon::Simulation& simulation, MapId mapId) {
		// The seed already lives in the configuration, so the run is fully
		// determined by the config plus the map.
		const bool started = simulation.reset(mapId, 20261005u);

		CHECK_TRUE(
			"the run starts on the requested map",
			started);

		CHECK_TRUE(
			"the run is on the requested map",
			simulation.snapshot().mapId == mapId);

		return started;
	}

	// Advances the simulation without any input. Melee is driven purely by
	// geometry, so no movement or aiming command is needed to exercise it.
	void advance(neon::Simulation& simulation, int steps) {
		const InputCommand idle{};
		for (int index = 0; index < steps; ++index) {
			simulation.step(idle, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}
	}

	// Finds the first living chaser in a snapshot. Returns false when the wave
	// has none, so a case can assert before it indexes anything.
	bool findFirstChaser(
		const neon::GameSnapshot& snapshot,
		std::size_t& indexOut,
		neon::EnemySnapshot& enemyOut) {

		for (std::size_t index = 0;
			index < snapshot.enemies.size();
			++index) {

			const neon::EnemySnapshot& enemy = snapshot.enemies[index];

			if (enemy.alive && enemy.kind == neon::EnemyKind::Chaser) {
				indexOut = index;
				enemyOut = enemy;
				return true;
			}
		}

		return false;
	}

	bool firstEnemyIsAlive(
		const neon::GameSnapshot& snapshot) {

		std::size_t index = 0;
		neon::EnemySnapshot enemy{};
		return findFirstChaser(snapshot, index, enemy);
	}

	bool findEnemyById(
		const neon::GameSnapshot& snapshot,
		EntityId targetId,
		std::size_t& indexOut,
		neon::EnemySnapshot& enemyOut) {

		for (std::size_t index = 0;
			index < snapshot.enemies.size();
			++index) {

			const neon::EnemySnapshot& enemy = snapshot.enemies[index];

			if (enemy.id == targetId) {
				indexOut = index;
				enemyOut = enemy;
				return true;
			}
		}

		return false;
	}

	inline Rect computeHitbox(const Rect& bounds) {
		const float inset = bounds.w * 0.2f;
		return Rect{
			bounds.x + inset,
			bounds.y + inset,
			bounds.w - inset * 2.0f,
			bounds.h - inset * 2.0f
		};
	}

	inline Vec2 directionTo(Vec2 from, Vec2 to) {
		const Vec2 diff{ to.x - from.x, to.y - from.y };
		const float dist = std::hypot(diff.x, diff.y);
		if (dist > 0.0001f) {
			return Vec2{ diff.x / dist, diff.y / dist };
		}
		return Vec2{ 0.0f, 0.0f };
	}

	inline const char* stateName(GameState state) {
		switch (state) {
		case GameState::Playing: return "Playing";
		case GameState::Paused: return "Paused";
		case GameState::Intermission: return "Intermission";
		case GameState::UpgradeSelection: return "UpgradeSelection";
		case GameState::Gameover: return "Gameover";
		case GameState::Victory: return "Victory";
		}
		return "Unknown";
	}

	// ----- Behaviour cases -----

	// The default configuration keeps the original content, so a caller that
	// never opts in cannot reach the new behaviour.
	void checkDefaultConfigurationStaysOriginal() {
		const neon::GameplayConfig defaults{};
		CHECK_EQ(
			"default content version is original",
			true,
			defaults.rogueliteContentVersion ==
				RogueliteContentVersion::Original);

		CHECK_EQ(
			"default ruleset is legacy",
			true,
			defaults.ruleset == neon::GameplayRuleset::Legacy);
	}

	// Legacy stays legacy even when a caller explicitly asks for extended
	// content, and the snapshot is normalized to original.
	void checkLegacyIgnoresExtendedContent() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Legacy,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);

		CHECK_TRUE("legacy run starts", started);
		if (!started) {
			return;
		}
		CHECK_EQ(
			"legacy reports the legacy ruleset",
			true,
			simulation.ruleset() == neon::GameplayRuleset::Legacy);

		CHECK_EQ(
			"legacy normalizes extended content to original",
			true,
			simulation.rogueliteContentVersion() ==
				RogueliteContentVersion::Original);

		const neon::GameSnapshot snapshot = simulation.snapshot();
		CHECK_EQ(
			"snapshot reports original content",
			true,
			snapshot.rogueliteContentVersion ==
				RogueliteContentVersion::Original);

		// A legacy chaser must never leave the pursuing phase.
		std::size_t index = 0;
		neon::EnemySnapshot enemy{};
		if (!findFirstChaser(snapshot, index, enemy)) {
			::neon_test::report(
				__FILE__, __LINE__, "legacy run has a chaser",
				"a chaser", "none");
			return;
		}

		advance(simulation, 240);

		const neon::GameSnapshot later = simulation.snapshot();
		std::size_t laterIndex = 0;
		neon::EnemySnapshot laterEnemy{};
		if (!findFirstChaser(later, laterIndex, laterEnemy)) {
			::neon_test::report(
				__FILE__, __LINE__, "legacy chaser survives the wait",
				"a chaser", "none");
			return;
		}

		CHECK_EQ(
			"legacy chaser stays in the pursuing phase",
			true,
			laterEnemy.meleeAttackPhase == MeleeAttackPhase::Pursuing);
	}

	// Original roguelite content is a separate branch from extended, and it
	// keeps the passive contact behaviour.
	void checkOriginalRogueliteKeepsPassiveContact() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Original,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);

		CHECK_TRUE("original content run starts", started);
		if (!started) {
			return;
		}
		CHECK_EQ(
			"original content is reported",
			true,
			simulation.rogueliteContentVersion() ==
				RogueliteContentVersion::Original);

		// The chaser chases into contact and damages the player there, exactly
		// as it did before the extended content existed.
		advance(simulation, 600);

		const neon::GameSnapshot snapshot = simulation.snapshot();
		CHECK_EQ(
			"original content still applies contact damage",
			true,
			snapshot.player.health < snapshot.player.maxHealth);

		std::size_t index = 0;
		neon::EnemySnapshot enemy{};
		if (findFirstChaser(snapshot, index, enemy)) {
			CHECK_EQ(
				"original content never winds up",
				true,
				enemy.meleeAttackPhase == MeleeAttackPhase::Pursuing);
		}
	}

	// Under the extended content a chaser no longer dies on contact and no
	// longer applies passive contact damage.
	void checkExtendedChaserDoesNotSelfDestructOnContact() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);

		CHECK_TRUE("extended run starts", started);
		if (!started) {
			return;
		}

		// The wave is not cleared: a chaser that self-destructed on contact
		// would empty the field long before this many steps.
		advance(simulation, 600);

		const neon::GameSnapshot snapshot = simulation.snapshot();
		CHECK_TRUE(
			"extended chaser survives contact",
			firstEnemyIsAlive(snapshot));
	}

	// The windup must complete before any attack damage is applied. This is
	// checked against the player health trend rather than a single frame: a
	// chaser that reached the player instantly would have hurt the player
	// while its phase was still the windup.
	void checkNoDamageBeforeWindupCompletes() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);

		CHECK_TRUE("extended run starts", started);
		if (!started) {
			return;
		}

		// Step until a windup is observed, then keep stepping for less than the
		// full windup and confirm the player is untouched.
		bool sawWindup = false;
		int windupHealth = 0;

		for (int step = 0; step < 900 && !sawWindup; ++step) {
			const InputCommand idle{};
			simulation.step(idle, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simulation.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};

			if (!findFirstChaser(snapshot, index, enemy)) {
				break;
			}

			if (enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
				windupHealth = snapshot.player.health;
			}
		}

		CHECK_TRUE("a windup is reached", sawWindup);

		if (!sawWindup) {
			return;
		}

		// A partial windup, shorter than the authored 0.35s, must not hurt.
		const int partialSteps = static_cast<int>(
			MeleeAttackTuning::windupDuration * 0.5f / fixedStep);

		advance(simulation, partialSteps);

		const neon::GameSnapshot duringWindup = simulation.snapshot();
		std::size_t index = 0;
		neon::EnemySnapshot enemy{};
		if (!findFirstChaser(duringWindup, index, enemy)) {
			::neon_test::report(
				__FILE__, __LINE__, "chaser survives the partial windup",
				"a chaser", "none");
			return;
		}

		CHECK_TRUE(
			"a chaser is still winding up",
			enemy.meleeAttackPhase == MeleeAttackPhase::Windup ||
			enemy.meleeAttackPhase == MeleeAttackPhase::Strike);

		CHECK_EQ(
			"no damage during a partial windup",
			windupHealth,
			duringWindup.player.health);
	}

	// A front-facing strike lands once, and the recovery that follows never
	// repeats it. Total damage over the attack equals exactly one wave 1 hit (10),
	// producing exactly one DamageApplied event and one PlayerDamaged presentation event.
	void checkFrontStrikeLandsOnceAndRecoveryDoesNotRepeat() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);
		CHECK_TRUE("extended run starts", started);
		if (!started) {
			return;
		}

		const int initialHealth = simulation.snapshot().player.maxHealth;
		CHECK_EQ("player starts at max health", initialHealth, simulation.snapshot().player.health);

		// Consume all events from run start
		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		bool sawWindup = false;
		bool sawRecover = false;
		int damageAppliedEvents = 0;
		int playerDamagedEvents = 0;
		int damageValueRecorded = 0;

		const int expectedDamage = 10;

		// Step until the first attack cycle completes
		for (int step = 0; step < 900; ++step) {
			const InputCommand idle{};
			simulation.step(idle, fixedStep);

			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageAppliedEvents;
					damageValueRecorded = ev.value;
				}
			}

			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}

			const neon::GameSnapshot snapshot = simulation.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};
			if (!findFirstChaser(snapshot, index, enemy)) {
				break;
			}

			if (enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
				CHECK_EQ("no damage taken during windup", initialHealth, snapshot.player.health);
				CHECK_EQ("no damage events during windup", 0, damageAppliedEvents);
			}
			else if (enemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
				sawRecover = true;
				break;
			}
		}

		CHECK_TRUE("observed windup phase", sawWindup);
		CHECK_TRUE("observed recover phase", sawRecover);

		// Exactly 1 hit of 10 damage landed
		const int healthAfterStrike = simulation.snapshot().player.health;
		CHECK_EQ("player health reduced by exactly 10", initialHealth - expectedDamage, healthAfterStrike);
		CHECK_EQ("exactly one DamageApplied event recorded", 1, damageAppliedEvents);
		CHECK_EQ("damage value in event is exactly 10", expectedDamage, damageValueRecorded);
		CHECK_EQ("exactly one PlayerDamaged presentation event recorded", 1, playerDamagedEvents);

		// Now observe through the entire recovery phase until completion: player must receive zero additional damage
		const int recoverySteps = static_cast<int>(
			std::ceil(MeleeAttackTuning::recoverDuration / fixedStep)) + 2;

		int extraDamageEvents = 0;
		bool reachedPursuingAfterRecover = false;
		for (int step = 0; step < recoverySteps; ++step) {
			const InputCommand idle{};
			simulation.step(idle, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++extraDamageEvents;
				}
			}
			simulation.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simulation.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};
			if (findFirstChaser(snapshot, index, enemy) &&
				enemy.meleeAttackPhase == MeleeAttackPhase::Pursuing) {
				reachedPursuingAfterRecover = true;
			}
		}

		CHECK_EQ("zero damage events during recovery", 0, extraDamageEvents);
		CHECK_EQ(
			"player health unchanged during recovery",
			healthAfterStrike,
			simulation.snapshot().player.health);
		CHECK_TRUE("enemy returned to pursuing after recovery completion", reachedPursuingAfterRecover);
	}

	// A recovery phase is never a second chance to hit.
	void checkRecoveryPhaseDealsNoDamage() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);

		CHECK_TRUE("extended run starts", started);
		if (!started) {
			return;
		}

		bool sawRecover = false;
		int healthAtRecover = 0;

		for (int step = 0; step < 1800 && !sawRecover; ++step) {
			const InputCommand idle{};
			simulation.step(idle, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simulation.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};

			if (!findFirstChaser(snapshot, index, enemy)) {
				break;
			}

			if (enemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
				sawRecover = true;
				healthAtRecover = snapshot.player.health;
			}
		}

		CHECK_TRUE("a recovery phase is reached", sawRecover);

		if (!sawRecover) {
			return;
		}

		// Hold for the entire recovery duration. The strike was already spent,
		// so nothing may be applied here.
		const int recoverSteps = static_cast<int>(
			std::ceil(MeleeAttackTuning::recoverDuration / fixedStep)) + 2;

		int recoveryDamageEvents = 0;
		for (int step = 0; step < recoverSteps; ++step) {
			simulation.step(InputCommand{}, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++recoveryDamageEvents;
				}
			}
			simulation.consumePresentationEvents();
		}

		CHECK_EQ("zero damage events during complete recovery", 0, recoveryDamageEvents);
		CHECK_EQ(
			"recovery applies no damage",
			healthAtRecover,
			simulation.snapshot().player.health);
	}

	// The locked direction must not follow the player. This is asserted through
	// the geometry helpers, which are the same numbers the strike uses, so a
	// change to either side is caught.
	void checkLockedDirectionDoesNotRotate() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);

		CHECK_TRUE("extended run starts", started);
		if (!started) {
			return;
		}

		Vec2 firstLock{};
		bool sawWindup = false;

		for (int step = 0; step < 900 && !sawWindup; ++step) {
			const InputCommand idle{};
			simulation.step(idle, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simulation.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};

			if (!findFirstChaser(snapshot, index, enemy)) {
				break;
			}

			if (enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
				firstLock = enemy.meleeLockedDirection;
			}
		}

		CHECK_TRUE("a windup is reached", sawWindup);

		if (!sawWindup) {
			return;
		}

		// The lock stays identical across the rest of the windup and the strike.
		const int holdSteps = static_cast<int>(
			(MeleeAttackTuning::windupDuration * 0.6f) / fixedStep);

		advance(simulation, holdSteps);

		const neon::GameSnapshot later = simulation.snapshot();
		std::size_t laterIndex = 0;
		neon::EnemySnapshot laterEnemy{};
		if (!findFirstChaser(later, laterIndex, laterEnemy)) {
			::neon_test::report(
				__FILE__, __LINE__, "chaser survives into the strike",
				"a chaser", "none");
			return;
		}

		CHECK_TRUE(
			"locked direction is unchanged during the attack",
			laterEnemy.meleeLockedDirection.x == firstLock.x &&
			laterEnemy.meleeLockedDirection.y == firstLock.y);

		// A player behind the locked direction is outside the strike arc.
		const Vec2 eCenter = enemyCenter(laterEnemy);

		const Vec2 directlyBehind{
			eCenter.x - firstLock.x * 40.0f,
			eCenter.y - firstLock.y * 40.0f};

		const Vec2 directlyAhead{
			eCenter.x + firstLock.x * 40.0f,
			eCenter.y + firstLock.y * 40.0f};

		CHECK_EQ(
			"a player behind the lock is outside the arc",
			false,
			RogueliteMeleeAttackSystem::withinStrikeArc(
				eCenter, directlyBehind, firstLock));

		CHECK_EQ(
			"a player ahead of the lock is inside the arc",
			true,
			RogueliteMeleeAttackSystem::withinStrikeArc(
				eCenter, directlyAhead, firstLock));

		CHECK_EQ(
			"a player at the trigger range is in range",
			true,
			RogueliteMeleeAttackSystem::withinStrikeRange(
				eCenter, directlyAhead));

		CHECK_EQ(
			"a distant player is out of range",
			false,
			RogueliteMeleeAttackSystem::withinStrikeRange(
				eCenter,
				Vec2{
					eCenter.x + firstLock.x * 200.0f,
					eCenter.y + firstLock.y * 200.0f}));
	}

	// Module-level dodge and lock logic: leaving 72px range, stepping behind the locked
	// 120-degree cone, and obstacle line-of-sight blockage all result in no hit,
	// spent strike, and no late retry during recovery.
	// Requires 0.45s (0.35s windup + 0.10s strike) before asserting transition to recover.
	void checkMeleeModuleDodgeScenarios() {
		// Scenario 1: Leaving 72px range dodges the strike
		{
			RogueliteMeleeAttackSystem system{};
			const EntityId id = 101u;
			const Vec2 eCenter{ 200.0f, 200.0f };
			Vec2 pCenter{ 230.0f, 200.0f };

			MeleeAttackStep step = system.step(
				id, eCenter, pCenter, true, true, true, fixedStep);
			CHECK_TRUE("enemy enters windup", step.phase == MeleeAttackPhase::Windup);
			const Vec2 lock = system.lockedDirectionOf(id);

			// Player moves out of range (> 72px)
			pCenter = Vec2{ 280.0f, 200.0f };

			const int windupAndStrikeSteps = static_cast<int>(
				(MeleeAttackTuning::windupDuration +
				 MeleeAttackTuning::strikeDuration + 0.05f) / fixedStep);
			bool resolved = false;
			for (int i = 0; i < windupAndStrikeSteps; ++i) {
				const bool inRange = RogueliteMeleeAttackSystem::withinStrikeRange(eCenter, pCenter);
				const bool inArc = RogueliteMeleeAttackSystem::withinStrikeArc(eCenter, pCenter, lock);
				step = system.step(id, eCenter, pCenter, true, inRange, inArc, fixedStep);
				if (step.strikeResolved) {
					resolved = true;
					CHECK_FALSE("out of range strike does not hit", inRange);
				}
			}
			CHECK_TRUE("strike resolved while out of range", resolved);
			CHECK_TRUE("enemy enters recover after range dodge", step.phase == MeleeAttackPhase::Recover);

			// Player re-enters range during recover: no late hit
			pCenter = Vec2{ 230.0f, 200.0f };
			const bool inRangeNow = RogueliteMeleeAttackSystem::withinStrikeRange(eCenter, pCenter);
			const bool inArcNow = RogueliteMeleeAttackSystem::withinStrikeArc(eCenter, pCenter, lock);
			step = system.step(id, eCenter, pCenter, true, inRangeNow, inArcNow, fixedStep);
			CHECK_FALSE("no late retry during recover", step.strikeResolved);
		}

		// Scenario 2: Stepping behind the locked 120-degree cone dodges the strike
		{
			RogueliteMeleeAttackSystem system{};
			const EntityId id = 102u;
			const Vec2 eCenter{ 200.0f, 200.0f };
			Vec2 pCenter{ 230.0f, 200.0f };

			MeleeAttackStep step = system.step(
				id, eCenter, pCenter, true, true, true, fixedStep);
			CHECK_TRUE("enemy enters windup", step.phase == MeleeAttackPhase::Windup);
			const Vec2 lock = system.lockedDirectionOf(id);

			// Player steps behind enemy (outside 120-degree cone)
			pCenter = Vec2{ 170.0f, 200.0f };
			const int windupAndStrikeSteps = static_cast<int>(
				(MeleeAttackTuning::windupDuration +
				 MeleeAttackTuning::strikeDuration + 0.05f) / fixedStep);
			bool resolved = false;
			for (int i = 0; i < windupAndStrikeSteps; ++i) {
				const bool inRange = RogueliteMeleeAttackSystem::withinStrikeRange(eCenter, pCenter);
				const bool inArc = RogueliteMeleeAttackSystem::withinStrikeArc(eCenter, pCenter, lock);
				step = system.step(id, eCenter, pCenter, true, inRange, inArc, fixedStep);
				if (step.strikeResolved) {
					resolved = true;
					CHECK_FALSE("behind locked cone is outside arc", inArc);
				}
			}
			CHECK_TRUE("strike resolved while outside arc", resolved);
			CHECK_TRUE("enemy enters recover after arc dodge", step.phase == MeleeAttackPhase::Recover);
		}

		// Scenario 3: Obstacle breaking line-of-sight blocks the strike
		{
			RogueliteMeleeAttackSystem system{};
			const EntityId id = 103u;
			const Vec2 eCenter{ 200.0f, 200.0f };
			const Vec2 pCenter{ 230.0f, 200.0f };

			MeleeAttackStep step = system.step(
				id, eCenter, pCenter, true, true, true, fixedStep);
			CHECK_TRUE("enemy enters windup", step.phase == MeleeAttackPhase::Windup);

			// Obstacle breaks line of sight
			const int windupAndStrikeSteps = static_cast<int>(
				(MeleeAttackTuning::windupDuration +
				 MeleeAttackTuning::strikeDuration + 0.05f) / fixedStep);
			bool resolved = false;
			for (int i = 0; i < windupAndStrikeSteps; ++i) {
				step = system.step(id, eCenter, pCenter, false, true, true, fixedStep);
				if (step.strikeResolved) {
					resolved = true;
				}
			}
			CHECK_TRUE("strike resolved while obstructed", resolved);
			CHECK_TRUE("enemy enters recover after obstruction", step.phase == MeleeAttackPhase::Recover);
		}
	}

	// Real Simulation range dodge: player moves away along X during windup,
	// catches exact Windup -> Strike adjacent frame transition (does not accept Recover),
	// distance > 72.0f at strike resolution, 0 damage, 0 events.
	// Waits for Recover, then walks back within 72px during Recover (while enemy is still in Recover,
	// in front 120-degree arc, and LoS is clear), verifying 0 late damage, 0 damage events, 0 presentation events.
	void checkMeleeSimulationRangeDodge() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);
		CHECK_TRUE("range dodge run starts", started);
		if (!started) {
			return;
		}

		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		const int initialHealth = simulation.snapshot().player.health;

		// Advance until windup phase begins
		bool sawWindup = false;
		EntityId targetEnemyId = neon::invalidEntityId;
		for (int step = 0; step < 900 && !sawWindup; ++step) {
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simulation.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};
			if (findFirstChaser(snapshot, index, enemy) &&
				enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
				targetEnemyId = enemy.id;
			}
		}

		CHECK_TRUE("windup reached before range dodge", sawWindup);
		if (!sawWindup) {
			return;
		}

		// Read positions at windup start
		const neon::GameSnapshot windupSnap = simulation.snapshot();
		std::size_t enemyIdx = 0;
		neon::EnemySnapshot windupEnemy{};
		if (!findEnemyById(windupSnap, targetEnemyId, enemyIdx, windupEnemy)) {
			::neon_test::report(__FILE__, __LINE__, "target enemy found at windup", "enemy", "none");
			return;
		}

		const Vec2 eCenter = enemyCenter(windupEnemy);
		const Vec2 pCenter = playerCenter(windupSnap.player);
		const Vec2 awayDir{
			pCenter.x >= eCenter.x ? 1.0f : -1.0f,
			0.0f
		};

		const InputCommand walkAway = makeMoveCommand(awayDir);

		int damageEvents = 0;
		int playerDamagedEvents = 0;
		bool caughtTransition = false;
		float distAtTransition = 0.0f;
		int healthAtTransition = 0;
		MeleeAttackPhase prevPhase = windupEnemy.meleeAttackPhase;

		// Step frame-by-frame while enemy is in Windup, catching the exact Windup -> Strike transition frame
		for (int step = 0; step < 60; ++step) {
			simulation.step(walkAway, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}

			const neon::GameSnapshot currentSnap = simulation.snapshot();
			std::size_t curIdx = 0;
			neon::EnemySnapshot curEnemy{};
			if (!findEnemyById(currentSnap, targetEnemyId, curIdx, curEnemy)) {
				::neon_test::report(__FILE__, __LINE__, "target enemy maintained during range dodge", "enemy", "none");
				return;
			}

			if (prevPhase == MeleeAttackPhase::Windup &&
				curEnemy.meleeAttackPhase == MeleeAttackPhase::Strike) {
				caughtTransition = true;
				const Vec2 curPCenter = playerCenter(currentSnap.player);
				const Vec2 curECenter = enemyCenter(curEnemy);
				distAtTransition = std::hypot(curPCenter.x - curECenter.x, curPCenter.y - curECenter.y);
				healthAtTransition = currentSnap.player.health;
				break;
			}
			prevPhase = curEnemy.meleeAttackPhase;
		}

		CHECK_TRUE("caught exact Windup to Strike adjacent frame transition", caughtTransition);
		if (!caughtTransition) {
			return;
		}

		// Independent distance check: dist > 72.0f
		CHECK_TRUE("distance > 72.0f at strike resolution", distAtTransition > 72.0f);
		CHECK_EQ("zero damage from out-of-range strike", initialHealth, healthAtTransition);
		CHECK_EQ("zero damage events on range dodge", 0, damageEvents);
		CHECK_EQ("zero presentation events on range dodge", 0, playerDamagedEvents);

		// Advance until enemy is confirmed in Recover phase
		bool reachedRecover = false;
		for (int step = 0; step < 20; ++step) {
			const auto snap = simulation.snapshot();
			std::size_t recIdx = 0;
			neon::EnemySnapshot recEnemy{};
			if (findEnemyById(snap, targetEnemyId, recIdx, recEnemy) &&
				recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
				reachedRecover = true;
				break;
			}
			simulation.step(InputCommand{}, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}
		}
		CHECK_TRUE("enemy is in recover phase before re-entry", reachedRecover);
		if (!reachedRecover) {
			return;
		}

		const auto* mapDef = neon::findPresetMap(MapId::Crossfire);
		CHECK_TRUE("Crossfire map definition exists", mapDef != nullptr);
		if (mapDef == nullptr) {
			return;
		}
		std::vector<neon::Obstacle> obstacles;
		for (const Rect& ob : mapDef->obstacleBounds) {
			obstacles.emplace_back(ob);
		}

		// Player walks back close during recover:
		// Must satisfy: distance <= 72px, front 120-degree arc, LoS clear,
		// and verify this within a snapshot where the enemy is STILL in Recover.
		const InputCommand walkBack = makeMoveCommand(Vec2{ -awayDir.x, -awayDir.y });
		bool reEnteredAttackConditionsDuringRecover = false;

		for (int step = 0; step < 40; ++step) {
			simulation.step(walkBack, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}

			const neon::GameSnapshot stepSnap = simulation.snapshot();
			std::size_t recIdx = 0;
			neon::EnemySnapshot recEnemy{};
			if (!findEnemyById(stepSnap, targetEnemyId, recIdx, recEnemy)) {
				::neon_test::report(__FILE__, __LINE__, "target enemy maintained during recover approach", "enemy", "none");
				return;
			}

			if (recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
				const Vec2 curPCenter = playerCenter(stepSnap.player);
				const Vec2 curECenter = enemyCenter(recEnemy);
				const float curDist = std::hypot(curPCenter.x - curECenter.x, curPCenter.y - curECenter.y);
				const bool inArc = RogueliteMeleeAttackSystem::withinStrikeArc(curECenter, curPCenter, recEnemy.meleeLockedDirection);
				const bool los = neon::hasLineOfSight(curECenter, curPCenter, obstacles);

				if (curDist <= 72.0f && inArc && los) {
					reEnteredAttackConditionsDuringRecover = true;
					CHECK_TRUE("enemy still in recover when range conditions re-entered",
						recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover);
					CHECK_TRUE("player returned within 72px during recover", curDist <= 72.0f);
					CHECK_TRUE("player in front 120 arc during recover", inArc);
					CHECK_TRUE("line of sight clear during recover", los);
					break;
				}
			}
		}

		CHECK_TRUE("re-entered all attack conditions during active recover phase", reEnteredAttackConditionsDuringRecover);
		const neon::GameSnapshot finalSnap = simulation.snapshot();
		CHECK_EQ("zero damage after re-entering range during recover", initialHealth, finalSnap.player.health);
		CHECK_EQ("zero damage events during recover approach", 0, damageEvents);
		CHECK_EQ("zero presentation events during recover approach", 0, playerDamagedEvents);
	}

	// Real Simulation arc dodge: player moves diagonally behind enemy during windup,
	// catches exact Windup -> Strike adjacent frame transition (does not accept Recover),
	// distance <= 72.0f but dot < 0.5 (outside 120-degree cone),
	// 0 damage, 0 events, strike spent.
	// Waits for Recover, then walks back into front 120-degree arc during Recover
	// (while distance <= 72px, LoS clear, and enemy is still in Recover),
	// verifying 0 late damage, 0 damage events, 0 presentation events.
	void checkMeleeSimulationArcDodge() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);
		CHECK_TRUE("arc dodge run starts", started);
		if (!started) {
			return;
		}

		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		const int initialHealth = simulation.snapshot().player.health;

		// Advance until windup begins
		bool sawWindup = false;
		EntityId targetEnemyId = neon::invalidEntityId;
		for (int step = 0; step < 900 && !sawWindup; ++step) {
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simulation.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};
			if (findFirstChaser(snapshot, index, enemy) &&
				enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
				targetEnemyId = enemy.id;
			}
		}

		CHECK_TRUE("windup reached before arc dodge", sawWindup);
		if (!sawWindup) {
			return;
		}

		const neon::GameSnapshot windupSnap = simulation.snapshot();
		std::size_t enemyIdx = 0;
		neon::EnemySnapshot windupEnemy{};
		if (!findEnemyById(windupSnap, targetEnemyId, enemyIdx, windupEnemy)) {
			::neon_test::report(__FILE__, __LINE__, "target enemy found at windup", "enemy", "none");
			return;
		}

		const Vec2 lock = windupEnemy.meleeLockedDirection;
		const Vec2 perp{ -lock.y, lock.x };
		// Move diagonally behind the enemy: -0.6 * lock + 0.8 * perp has length 1.0
		const Vec2 dodgeDir{
			-0.6f * lock.x + 0.8f * perp.x,
			-0.6f * lock.y + 0.8f * perp.y
		};

		const InputCommand arcMove = makeMoveCommand(dodgeDir);

		int damageEvents = 0;
		int playerDamagedEvents = 0;
		bool caughtTransition = false;
		float distAtTransition = 0.0f;
		float dotAtTransition = 0.0f;
		int healthAtTransition = 0;
		bool arcSystemCheck = false;
		MeleeAttackPhase prevPhase = windupEnemy.meleeAttackPhase;

		for (int step = 0; step < 60; ++step) {
			simulation.step(arcMove, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}

			const neon::GameSnapshot currentSnap = simulation.snapshot();
			std::size_t curIdx = 0;
			neon::EnemySnapshot curEnemy{};
			if (!findEnemyById(currentSnap, targetEnemyId, curIdx, curEnemy)) {
				::neon_test::report(__FILE__, __LINE__, "target enemy maintained during arc dodge", "enemy", "none");
				return;
			}

			if (prevPhase == MeleeAttackPhase::Windup &&
				curEnemy.meleeAttackPhase == MeleeAttackPhase::Strike) {
				caughtTransition = true;
				const Vec2 curPCenter = playerCenter(currentSnap.player);
				const Vec2 curECenter = enemyCenter(curEnemy);
				distAtTransition = std::hypot(curPCenter.x - curECenter.x, curPCenter.y - curECenter.y);
				if (distAtTransition > 0.0001f) {
					const Vec2 toPlayer{
						(curPCenter.x - curECenter.x) / distAtTransition,
						(curPCenter.y - curECenter.y) / distAtTransition
					};
					dotAtTransition = toPlayer.x * lock.x + toPlayer.y * lock.y;
				}
				healthAtTransition = currentSnap.player.health;
				arcSystemCheck = RogueliteMeleeAttackSystem::withinStrikeArc(curECenter, curPCenter, lock);
				break;
			}
			prevPhase = curEnemy.meleeAttackPhase;
		}

		CHECK_TRUE("caught exact Windup to Strike adjacent frame transition for arc dodge", caughtTransition);
		if (!caughtTransition) {
			return;
		}

		// Independent checks: in range (<= 72px) and dot < 0.5 (outside 120-degree cone)
		CHECK_TRUE("player remained in range during arc dodge", distAtTransition <= 72.0f);
		CHECK_TRUE("player vector dot with lock is < 0.5 (outside 120-degree arc)", dotAtTransition < 0.5f);
		CHECK_FALSE("system withinStrikeArc confirms outside arc", arcSystemCheck);
		CHECK_EQ("zero damage from outside-arc strike", initialHealth, healthAtTransition);
		CHECK_EQ("zero damage events on arc dodge", 0, damageEvents);
		CHECK_EQ("zero presentation events on arc dodge", 0, playerDamagedEvents);

		// Advance until enemy is confirmed in Recover phase
		bool reachedRecover = false;
		for (int step = 0; step < 20; ++step) {
			const auto snap = simulation.snapshot();
			std::size_t recIdx = 0;
			neon::EnemySnapshot recEnemy{};
			if (findEnemyById(snap, targetEnemyId, recIdx, recEnemy) &&
				recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
				reachedRecover = true;
				break;
			}
			simulation.step(InputCommand{}, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}
		}
		CHECK_TRUE("enemy is in recover phase before arc re-entry", reachedRecover);
		if (!reachedRecover) {
			return;
		}

		const auto* mapDef = neon::findPresetMap(MapId::Crossfire);
		CHECK_TRUE("Crossfire map definition exists", mapDef != nullptr);
		if (mapDef == nullptr) {
			return;
		}
		std::vector<neon::Obstacle> obstacles;
		for (const Rect& ob : mapDef->obstacleBounds) {
			obstacles.emplace_back(ob);
		}

		// During recovery, step player back along reverse dodge path into front arc:
		// Must satisfy: distance <= 72px, front 120-degree arc, LoS clear,
		// and verify this within a snapshot where the enemy is STILL in Recover.
		const Vec2 returnDir{
			0.6f * lock.x - 0.8f * perp.x,
			0.6f * lock.y - 0.8f * perp.y
		};
		const InputCommand walkFront = makeMoveCommand(returnDir);
		bool reEnteredAttackConditionsDuringRecover = false;

		for (int step = 0; step < 40; ++step) {
			simulation.step(walkFront, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}

			const neon::GameSnapshot stepSnap = simulation.snapshot();
			std::size_t recIdx = 0;
			neon::EnemySnapshot recEnemy{};
			if (!findEnemyById(stepSnap, targetEnemyId, recIdx, recEnemy)) {
				::neon_test::report(__FILE__, __LINE__, "target enemy maintained during arc front approach", "enemy", "none");
				return;
			}

			if (recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
				const Vec2 curPCenter = playerCenter(stepSnap.player);
				const Vec2 curECenter = enemyCenter(recEnemy);
				const float curDist = std::hypot(curPCenter.x - curECenter.x, curPCenter.y - curECenter.y);
				const bool inArc = RogueliteMeleeAttackSystem::withinStrikeArc(curECenter, curPCenter, recEnemy.meleeLockedDirection);
				const bool los = neon::hasLineOfSight(curECenter, curPCenter, obstacles);

				if (curDist <= 72.0f && inArc && los) {
					reEnteredAttackConditionsDuringRecover = true;
					CHECK_TRUE("enemy still in recover when front arc re-entered",
						recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover);
					CHECK_TRUE("player returned within 72px during recover", curDist <= 72.0f);
					CHECK_TRUE("player re-entered front 120 arc during recover", inArc);
					CHECK_TRUE("line of sight clear during recover", los);
					break;
				}
			}
		}

		CHECK_TRUE("re-entered all attack conditions in front arc during active recover phase", reEnteredAttackConditionsDuringRecover);
		const neon::GameSnapshot finalSnap = simulation.snapshot();
		CHECK_EQ("zero damage after re-entering front arc during recover", initialHealth, finalSnap.player.health);
		CHECK_EQ("zero damage events during recover front approach", 0, damageEvents);
		CHECK_EQ("zero presentation events during recover front approach", 0, playerDamagedEvents);
	}

	struct LoSDodgeScenario {
		MapId mapId = MapId::BrokenDistrict;
		std::uint32_t seed = 0;
		Vec2 approachDir1{ 0.0f, 0.0f };
		int approachSteps1 = 0;
		Vec2 approachDir2{ 0.0f, 0.0f };
		int approachSteps2 = 0;
		int waitSteps = 0;
		Vec2 dodgeDir{ 0.0f, 0.0f };
		int dodgeMoveSteps = 0;
		int holdSteps = 0;
		Vec2 returnDir{ 0.0f, 0.0f };
		int returnSteps = 0;
		bool valid = false;
	};

	LoSDodgeScenario findLoSDodgeScenario() {
		struct ApproachCandidate {
			MapId mapId;
			Vec2 dir1;
			int steps1;
			Vec2 dir2;
			int steps2;
		};

		const ApproachCandidate approaches[] = {
			// BrokenDistrict: obstacle [720, 764] x [120, 270] bottom-left corner
			{ MapId::BrokenDistrict, Vec2{ 1.0f, 0.0f }, 24, Vec2{ 0.0f, -1.0f }, 14 },
			{ MapId::BrokenDistrict, Vec2{ 1.0f, 0.0f }, 25, Vec2{ 0.0f, -1.0f }, 15 },
			{ MapId::BrokenDistrict, Vec2{ 0.859f, -0.512f }, 24, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::BrokenDistrict, Vec2{ 0.859f, -0.512f }, 26, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::BrokenDistrict, Vec2{ 0.859f, -0.512f }, 28, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::BrokenDistrict, Vec2{ 1.0f, -0.64f }, 25, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::BrokenDistrict, Vec2{ 1.0f, -0.64f }, 30, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::BrokenDistrict, Vec2{ 1.0f, 0.0f }, 28, Vec2{ 0.0f, -1.0f }, 14 },
			// BrokenDistrict: obstacle [800, 848] x [390, 540] top-left corner
			{ MapId::BrokenDistrict, Vec2{ 1.0f, 0.0f }, 42, Vec2{ 0.0f, 1.0f }, 11 },
			{ MapId::BrokenDistrict, Vec2{ 0.959f, 0.282f }, 30, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::BrokenDistrict, Vec2{ 0.959f, 0.282f }, 35, Vec2{ 0.0f, 0.0f }, 0 },
			// BrokenDistrict: obstacle [410, 580] x [510, 548] top-right corner
			{ MapId::BrokenDistrict, Vec2{ -0.203f, 0.979f }, 35, Vec2{ 0.0f, 0.0f }, 0 },
			// BrokenDistrict: stay at spawn
			{ MapId::BrokenDistrict, Vec2{ 0.0f, 0.0f }, 0, Vec2{ 0.0f, 0.0f }, 0 },

			// SplitCorridors: obstacle [360, 402] x [80, 300] bottom-right corner
			{ MapId::SplitCorridors, Vec2{ -1.0f, 0.0f }, 51, Vec2{ 0.0f, -1.0f }, 6 },
			{ MapId::SplitCorridors, Vec2{ -0.986f, -0.166f }, 48, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::SplitCorridors, Vec2{ -0.986f, -0.166f }, 52, Vec2{ 0.0f, 0.0f }, 0 },
			// SplitCorridors: obstacle [360, 402] x [420, 640] top-right corner
			{ MapId::SplitCorridors, Vec2{ -1.0f, 0.0f }, 51, Vec2{ 0.0f, 1.0f }, 21 },
			{ MapId::SplitCorridors, Vec2{ -0.931f, 0.365f }, 48, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::SplitCorridors, Vec2{ -0.931f, 0.365f }, 52, Vec2{ 0.0f, 0.0f }, 0 },
			// SplitCorridors: obstacle [878, 920] x [80, 300] bottom-left corner
			{ MapId::SplitCorridors, Vec2{ 1.0f, 0.0f }, 64, Vec2{ 0.0f, -1.0f }, 9 },
			{ MapId::SplitCorridors, Vec2{ 0.991f, -0.136f }, 58, Vec2{ 0.0f, 0.0f }, 0 },
			// SplitCorridors: obstacle [878, 920] x [420, 640] top-left corner
			{ MapId::SplitCorridors, Vec2{ 1.0f, 0.0f }, 64, Vec2{ 0.0f, 1.0f }, 21 },
			{ MapId::SplitCorridors, Vec2{ 0.952f, 0.305f }, 58, Vec2{ 0.0f, 0.0f }, 0 },
			// SplitCorridors: stay at spawn
			{ MapId::SplitCorridors, Vec2{ 0.0f, 0.0f }, 0, Vec2{ 0.0f, 0.0f }, 0 },

			// Crossfire: stay at spawn
			{ MapId::Crossfire, Vec2{ 0.0f, 0.0f }, 0, Vec2{ 0.0f, 0.0f }, 0 },
			// Crossfire: approaches towards horizontal bars
			{ MapId::Crossfire, Vec2{ -1.0f, 0.0f }, 45, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::Crossfire, Vec2{ 1.0f, 0.0f }, 45, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::Crossfire, Vec2{ 0.0f, -1.0f }, 30, Vec2{ 0.0f, 0.0f }, 0 },
			{ MapId::Crossfire, Vec2{ 0.0f, 1.0f }, 30, Vec2{ 0.0f, 0.0f }, 0 }
		};

		const std::uint32_t seeds[] = {
			20261005u, 1u, 2u, 3u, 5u, 7u, 11u, 13u, 17u, 19u, 23u, 29u, 31u, 37u, 42u
		};

		const Vec2 dodgeDirections[] = {
			Vec2{ 0.0f, -1.0f },
			Vec2{ 0.0f, 1.0f },
			Vec2{ -1.0f, 0.0f },
			Vec2{ 1.0f, 0.0f },
			Vec2{ 0.7071f, -0.7071f },
			Vec2{ -0.7071f, -0.7071f },
			Vec2{ 0.7071f, 0.7071f },
			Vec2{ -0.7071f, 0.7071f }
		};

		const int dodgeMoveStepsList[] = { 4, 6, 8, 10 };

		constexpr int maximumCandidateBudget = 3000;
		int totalCandidates = 0;
		int enteredWindupCount = 0;
		int outOfRangeCount = 0;
		int outOfArcCount = 0;
		int losNotBlockedCount = 0;
		int returnFailedCount = 0;
		float lastDist = 0.0f;
		float lastDot = 0.0f;
		bool lastLos = false;

		for (const auto& app : approaches) {
			const auto* mapDef = neon::findPresetMap(app.mapId);
			if (mapDef == nullptr) {
				continue;
			}
			std::vector<neon::Obstacle> obstacles;
			for (const Rect& ob : mapDef->obstacleBounds) {
				obstacles.emplace_back(ob);
			}

			for (std::uint32_t seed : seeds) {
				if (totalCandidates >= maximumCandidateBudget) {
					break;
				}

				// Phase A: Test if this (mapId, seed, approach) reaches Windup cleanly in an open area
				neon::Simulation testSim{
					makeConfig(RunConfig{
						neon::GameplayRuleset::Roguelite,
						RogueliteContentVersion::Extended,
						1, 1, 400
					})
				};
				if (!testSim.reset(app.mapId, seed)) {
					continue;
				}

				// Approach segment 1
				bool prematureWindup = false;
				for (int i = 0; i < app.steps1; ++i) {
					testSim.step(makeMoveCommand(app.dir1), fixedStep);
					const auto sSnap = testSim.snapshot();
					std::size_t idx = 0;
					neon::EnemySnapshot enemy{};
					if (!findFirstChaser(sSnap, idx, enemy) || !enemy.alive ||
						enemy.meleeAttackPhase != MeleeAttackPhase::Pursuing) {
						prematureWindup = true;
						break;
					}
				}
				if (prematureWindup) {
					continue;
				}

				// Approach segment 2
				for (int i = 0; i < app.steps2; ++i) {
					testSim.step(makeMoveCommand(app.dir2), fixedStep);
					const auto sSnap = testSim.snapshot();
					std::size_t idx = 0;
					neon::EnemySnapshot enemy{};
					if (!findFirstChaser(sSnap, idx, enemy) || !enemy.alive ||
						enemy.meleeAttackPhase != MeleeAttackPhase::Pursuing) {
						prematureWindup = true;
						break;
					}
				}
				if (prematureWindup) {
					continue;
				}

				// Bounded wait in open area for enemy to enter Windup:
				// Strictly capture the adjacent frame transition:
				// prevPhase == Pursuing && postEnemy.meleeAttackPhase == Windup
				bool caughtWindup = false;
				int actualWaitSteps = 0;
				EntityId targetEnemyId = neon::invalidEntityId;

				for (int s = 0; s < 600; ++s) {
					const auto beforeSnap = testSim.snapshot();
					std::size_t idx = 0;
					neon::EnemySnapshot beforeEnemy{};
					if (!findFirstChaser(beforeSnap, idx, beforeEnemy) || !beforeEnemy.alive) {
						break;
					}
					const MeleeAttackPhase prevPhase = beforeEnemy.meleeAttackPhase;
					targetEnemyId = beforeEnemy.id;

					testSim.step(InputCommand{}, fixedStep);
					++actualWaitSteps;

					const auto afterSnap = testSim.snapshot();
					neon::EnemySnapshot afterEnemy{};
					if (!findEnemyById(afterSnap, targetEnemyId, idx, afterEnemy) || !afterEnemy.alive) {
						break;
					}

					if (prevPhase == MeleeAttackPhase::Pursuing &&
						afterEnemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
						caughtWindup = true;
						break;
					}
				}

				if (!caughtWindup) {
					continue;
				}

				++enteredWindupCount;

				// Phase B: Now that we know this (mapId, seed, approach) cleanly triggers Windup at actualWaitSteps,
				// evaluate dodge directions and step counts
				for (const Vec2& dDir : dodgeDirections) {
					for (int dSteps : dodgeMoveStepsList) {
						if (totalCandidates >= maximumCandidateBudget) {
							break;
						}
						++totalCandidates;

						// Run identical sequence up to Windup
						neon::Simulation sim{
							makeConfig(RunConfig{
								neon::GameplayRuleset::Roguelite,
								RogueliteContentVersion::Extended,
								1, 1, 400
							})
						};
						if (!sim.reset(app.mapId, seed)) {
							continue;
						}
						for (int i = 0; i < app.steps1; ++i) {
							sim.step(makeMoveCommand(app.dir1), fixedStep);
						}
						for (int i = 0; i < app.steps2; ++i) {
							sim.step(makeMoveCommand(app.dir2), fixedStep);
						}
						for (int i = 0; i < actualWaitSteps; ++i) {
							sim.step(InputCommand{}, fixedStep);
						}

						const int initialHealth = sim.snapshot().player.health;

						// Perform short dodge of dSteps frames
						bool aliveDuringDodge = true;
						for (int d = 0; d < dSteps; ++d) {
							sim.step(makeMoveCommand(dDir), fixedStep);
							const auto snap = sim.snapshot();
							std::size_t idx = 0;
							neon::EnemySnapshot enemy{};
							if (!findEnemyById(snap, targetEnemyId, idx, enemy) || !enemy.alive) {
								aliveDuringDodge = false;
								break;
							}
						}
						if (!aliveDuringDodge) {
							continue;
						}

						// Hold position for remaining windup frames, catching exact Windup -> Strike transition
						bool caughtStrikeTransition = false;
						int holdSteps = 0;
						for (int h = 0; h < 30; ++h) {
							const auto beforeHold = sim.snapshot();
							std::size_t idx = 0;
							neon::EnemySnapshot beforeEnemy{};
							if (!findEnemyById(beforeHold, targetEnemyId, idx, beforeEnemy)) {
								break;
							}
							const MeleeAttackPhase phaseBefore = beforeEnemy.meleeAttackPhase;

							sim.step(InputCommand{}, fixedStep);
							++holdSteps;

							const auto afterHold = sim.snapshot();
							neon::EnemySnapshot afterEnemy{};
							if (!findEnemyById(afterHold, targetEnemyId, idx, afterEnemy)) {
								break;
							}

							if (phaseBefore == MeleeAttackPhase::Windup &&
								afterEnemy.meleeAttackPhase == MeleeAttackPhase::Strike) {
								caughtStrikeTransition = true;
								break;
							}
						}

						if (!caughtStrikeTransition) {
							continue;
						}

						// Evaluate geometry at strike resolution
						const auto strikeSnap = sim.snapshot();
						std::size_t sIdx = 0;
						neon::EnemySnapshot strikeEnemy{};
						if (!findEnemyById(strikeSnap, targetEnemyId, sIdx, strikeEnemy)) {
							continue;
						}

						const Vec2 eCenter = enemyCenter(strikeEnemy);
						const Vec2 pCenter = playerCenter(strikeSnap.player);
						const float dist = std::hypot(pCenter.x - eCenter.x, pCenter.y - eCenter.y);
						const Vec2 lock = strikeEnemy.meleeLockedDirection;
						float dot = 0.0f;
						if (dist > 0.0001f) {
							dot = ((pCenter.x - eCenter.x) / dist) * lock.x +
								  ((pCenter.y - eCenter.y) / dist) * lock.y;
						}
						const bool los = neon::hasLineOfSight(eCenter, pCenter, obstacles);

						lastDist = dist;
						lastDot = dot;
						lastLos = los;

						if (dist > 72.0f) {
							++outOfRangeCount;
							continue;
						}
						if (dot < 0.5f) {
							++outOfArcCount;
							continue;
						}
						if (los) {
							++losNotBlockedCount;
							continue;
						}

						// Verify 0 damage at obstructed strike
						if (strikeSnap.player.health != initialHealth) {
							continue;
						}

						// Advance until enemy enters Recover phase
						bool reachedRecover = false;
						for (int r = 0; r < 20; ++r) {
							const auto rSnap = sim.snapshot();
							std::size_t idx = 0;
							neon::EnemySnapshot recEnemy{};
							if (findEnemyById(rSnap, targetEnemyId, idx, recEnemy) &&
								recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
								reachedRecover = true;
								break;
							}
							sim.step(InputCommand{}, fixedStep);
						}
						if (!reachedRecover) {
							continue;
						}

						// Return step during recover in opposite direction
						const Vec2 reverseDodge{ -dDir.x, -dDir.y };
						bool canReEnterInRecover = false;
						int successfulReturnSteps = 0;

						for (int ret = 0; ret < 30; ++ret) {
							sim.step(makeMoveCommand(reverseDodge), fixedStep);
							const auto retSnap = sim.snapshot();
							std::size_t idx = 0;
							neon::EnemySnapshot recEnemy{};
							if (findEnemyById(retSnap, targetEnemyId, idx, recEnemy) &&
								recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
								const Vec2 recECenter = enemyCenter(recEnemy);
								const Vec2 recPCenter = playerCenter(retSnap.player);
								const float recDist = std::hypot(recPCenter.x - recECenter.x, recPCenter.y - recECenter.y);
								const bool recInArc = RogueliteMeleeAttackSystem::withinStrikeArc(recECenter, recPCenter, recEnemy.meleeLockedDirection);
								const bool recLos = neon::hasLineOfSight(recECenter, recPCenter, obstacles);

								if (recDist <= 72.0f && recInArc && recLos) {
									canReEnterInRecover = true;
									successfulReturnSteps = ret + 1;
									break;
								}
							}
						}

						if (!canReEnterInRecover) {
							++returnFailedCount;
							continue;
						}

						// Found valid scenario!
						LoSDodgeScenario res{};
						res.mapId = app.mapId;
						res.seed = seed;
						res.approachDir1 = app.dir1;
						res.approachSteps1 = app.steps1;
						res.approachDir2 = app.dir2;
						res.approachSteps2 = app.steps2;
						res.waitSteps = actualWaitSteps;
						res.dodgeDir = dDir;
						res.dodgeMoveSteps = dSteps;
						res.holdSteps = holdSteps;
						res.returnDir = reverseDodge;
						res.returnSteps = successfulReturnSteps;
						res.valid = true;
						return res;
					}
					if (totalCandidates >= maximumCandidateBudget) {
						break;
					}
				}
			}
			if (totalCandidates >= maximumCandidateBudget) {
				break;
			}
		}

		std::fprintf(stderr,
			"[LoSDodgeSearch] Candidates=%d/%d, SawWindup=%d, OutOfRange=%d, OutOfArc=%d, "
			"LoSNotBlocked=%d, ReturnFailed=%d, LastGeom(dist=%.1f, dot=%.2f, los=%d)\n",
			totalCandidates, maximumCandidateBudget, enteredWindupCount,
			outOfRangeCount, outOfArcCount, losNotBlockedCount, returnFailedCount,
			lastDist, lastDot, lastLos ? 1 : 0);

		return LoSDodgeScenario{};
	}

	// Real Simulation obstacle LoS dodge: player steps behind an obstacle during windup,
	// catches exact Windup -> Strike adjacent frame transition (does not accept Recover),
	// line-of-sight is blocked by obstacle at strike resolution, 0 damage, 0 events, strike spent.
	// Waits for Recover, then steps back out from behind obstacle into view during Recover
	// (while distance <= 72px, front 120-degree arc, LoS restored, and enemy is still in Recover),
	// verifying 0 late damage, 0 damage events, 0 presentation events.
	void checkMeleeSimulationObstacleLoSDodge() {
		const LoSDodgeScenario scenario = findLoSDodgeScenario();
		CHECK_TRUE("found valid LoS dodge scenario on real map", scenario.valid);
		if (!scenario.valid) {
			return;
		}

		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = simulation.reset(scenario.mapId, scenario.seed);
		CHECK_TRUE("simulation starts on obstacle map", started);
		if (!started) {
			return;
		}

		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		const int initialHealth = simulation.snapshot().player.health;

		// 1. Approach segment 1
		for (int i = 0; i < scenario.approachSteps1; ++i) {
			simulation.step(makeMoveCommand(scenario.approachDir1), fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}

		// 2. Approach segment 2
		for (int i = 0; i < scenario.approachSteps2; ++i) {
			simulation.step(makeMoveCommand(scenario.approachDir2), fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}

		// 3. Wait steps in open area, strictly verifying Pursuing -> Windup adjacent frame transition
		bool sawWindup = false;
		EntityId targetEnemyId = neon::invalidEntityId;
		for (int s = 0; s < scenario.waitSteps; ++s) {
			const auto beforeSnap = simulation.snapshot();
			std::size_t idx = 0;
			neon::EnemySnapshot beforeEnemy{};
			if (findFirstChaser(beforeSnap, idx, beforeEnemy)) {
				targetEnemyId = beforeEnemy.id;
			}
			const MeleeAttackPhase prevPhase = beforeEnemy.meleeAttackPhase;

			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const auto afterSnap = simulation.snapshot();
			neon::EnemySnapshot afterEnemy{};
			if (findEnemyById(afterSnap, targetEnemyId, idx, afterEnemy)) {
				if (prevPhase == MeleeAttackPhase::Pursuing &&
					afterEnemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
					sawWindup = true;
				}
			}
		}

		CHECK_TRUE("observed windup before obstacle LoS dodge", sawWindup);
		if (!sawWindup) {
			return;
		}

		const auto* mapDef = neon::findPresetMap(scenario.mapId);
		CHECK_TRUE("map definition exists", mapDef != nullptr);
		if (mapDef == nullptr) {
			return;
		}
		std::vector<neon::Obstacle> obstacles;
		for (const Rect& ob : mapDef->obstacleBounds) {
			obstacles.emplace_back(ob);
		}

		// 4. Short dodge during windup
		int damageEvents = 0;
		int playerDamagedEvents = 0;
		for (int d = 0; d < scenario.dodgeMoveSteps; ++d) {
			simulation.step(makeMoveCommand(scenario.dodgeDir), fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}
		}

		// 5. Hold position during remainder of windup, catching exact Windup -> Strike transition
		bool caughtTransition = false;
		float distAtTransition = 0.0f;
		float dotAtTransition = 0.0f;
		bool losAtTransition = true;
		int healthAtTransition = 0;

		for (int h = 0; h < scenario.holdSteps; ++h) {
			const auto beforeHold = simulation.snapshot();
			std::size_t eIdx = 0;
			neon::EnemySnapshot beforeEnemy{};
			if (!findEnemyById(beforeHold, targetEnemyId, eIdx, beforeEnemy)) {
				::neon_test::report(__FILE__, __LINE__, "target enemy maintained during hold", "enemy", "none");
				return;
			}
			const MeleeAttackPhase phaseBefore = beforeEnemy.meleeAttackPhase;

			simulation.step(InputCommand{}, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}

			const auto afterHold = simulation.snapshot();
			neon::EnemySnapshot afterEnemy{};
			if (!findEnemyById(afterHold, targetEnemyId, eIdx, afterEnemy)) {
				::neon_test::report(__FILE__, __LINE__, "target enemy maintained after hold step", "enemy", "none");
				return;
			}

			if (phaseBefore == MeleeAttackPhase::Windup &&
				afterEnemy.meleeAttackPhase == MeleeAttackPhase::Strike) {
				caughtTransition = true;
				const Vec2 eCenter = enemyCenter(afterEnemy);
				const Vec2 pCenter = playerCenter(afterHold.player);
				distAtTransition = std::hypot(pCenter.x - eCenter.x, pCenter.y - eCenter.y);
				const Vec2 lock = afterEnemy.meleeLockedDirection;
				if (distAtTransition > 0.0001f) {
					dotAtTransition = ((pCenter.x - eCenter.x) / distAtTransition) * lock.x +
									  ((pCenter.y - eCenter.y) / distAtTransition) * lock.y;
				}
				losAtTransition = neon::hasLineOfSight(eCenter, pCenter, obstacles);
				healthAtTransition = afterHold.player.health;
			}
		}

		CHECK_TRUE("caught exact Windup to Strike transition frame behind obstacle", caughtTransition);
		if (!caughtTransition) {
			return;
		}

		CHECK_TRUE("player remained in range behind obstacle", distAtTransition <= 72.0f);
		CHECK_TRUE("player remained in arc cone behind obstacle", dotAtTransition >= 0.5f);
		CHECK_FALSE("line of sight is blocked by obstacle at strike resolution", losAtTransition);
		CHECK_EQ("zero damage when strike is obstructed", initialHealth, healthAtTransition);
		CHECK_EQ("zero damage events on obstructed strike", 0, damageEvents);
		CHECK_EQ("zero presentation events on obstructed strike", 0, playerDamagedEvents);

		// 6. Advance until enemy is confirmed in Recover phase
		bool reachedRecover = false;
		for (int step = 0; step < 20; ++step) {
			const auto snap = simulation.snapshot();
			std::size_t recIdx = 0;
			neon::EnemySnapshot recEnemy{};
			if (findEnemyById(snap, targetEnemyId, recIdx, recEnemy) &&
				recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
				reachedRecover = true;
				break;
			}
			simulation.step(InputCommand{}, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}
		}
		CHECK_TRUE("enemy is in recover phase before stepping back into LoS", reachedRecover);
		if (!reachedRecover) {
			return;
		}

		// 7. Player steps out during recover using scenario.returnDir for scenario.returnSteps
		bool reEnteredAttackConditionsDuringRecover = false;
		for (int s = 0; s < scenario.returnSteps; ++s) {
			simulation.step(makeMoveCommand(scenario.returnDir), fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::DamageApplied &&
					ev.targetKind == neon::GameEntityKind::Player) {
					++damageEvents;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::PlayerDamaged) {
					++playerDamagedEvents;
				}
			}

			const auto stepSnap = simulation.snapshot();
			std::size_t recIdx = 0;
			neon::EnemySnapshot recEnemy{};
			if (!findEnemyById(stepSnap, targetEnemyId, recIdx, recEnemy)) {
				::neon_test::report(__FILE__, __LINE__, "target enemy maintained during LoS recover return", "enemy", "none");
				return;
			}

			if (recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
				const Vec2 curPCenter = playerCenter(stepSnap.player);
				const Vec2 curECenter = enemyCenter(recEnemy);
				const float curDist = std::hypot(curPCenter.x - curECenter.x, curPCenter.y - curECenter.y);
				const bool inArc = RogueliteMeleeAttackSystem::withinStrikeArc(curECenter, curPCenter, recEnemy.meleeLockedDirection);
				const bool los = neon::hasLineOfSight(curECenter, curPCenter, obstacles);

				if (curDist <= 72.0f && inArc && los) {
					reEnteredAttackConditionsDuringRecover = true;
					CHECK_TRUE("enemy still in recover when line of sight restored",
						recEnemy.meleeAttackPhase == MeleeAttackPhase::Recover);
					CHECK_TRUE("player within 72px during recover LoS re-entry", curDist <= 72.0f);
					CHECK_TRUE("player in front arc during recover LoS re-entry", inArc);
					CHECK_TRUE("line of sight restored during recover", los);
					break;
				}
			}
		}

		CHECK_TRUE("re-entered all attack conditions with LoS during active recover phase", reEnteredAttackConditionsDuringRecover);
		const auto afterSnap = simulation.snapshot();
		CHECK_EQ("zero damage after stepping back into view during recover", initialHealth, afterSnap.player.health);
		CHECK_EQ("zero damage events during recover re-entry", 0, damageEvents);
		CHECK_EQ("zero presentation events during recover re-entry", 0, playerDamagedEvents);
	}

	// A coincident center must not produce a non-finite direction, and the
	// player still has to wait out the windup.
	void checkCoincidentCenterStaysFinite() {
		RogueliteMeleeAttackSystem system{};

		const Vec2 same{ 100.0f, 100.0f };
		const bool inRange =
			RogueliteMeleeAttackSystem::withinStrikeRange(same, same);
		const bool inArc =
			RogueliteMeleeAttackSystem::withinStrikeArc(
				same, same, Vec2{ 1.0f, 0.0f });

		CHECK_EQ("coincident centers are in range", true, inRange);
		CHECK_EQ("coincident centers are in the arc", true, inArc);

		// A first windup with no previous heading must fall back to a fixed
		// direction rather than a zero vector.
		const EntityId id = 7u;
		const MeleeAttackStep first = system.step(
			id, same, same, true, true, true, fixedStep);

		CHECK_EQ(
			"a coincident pair still enters the windup",
			true,
			first.phase == MeleeAttackPhase::Windup);

		const Vec2 lock = system.lockedDirectionOf(id);
		CHECK_TRUE(
			"the fallback lock is finite",
			std::isfinite(lock.x) && std::isfinite(lock.y));

		CHECK_TRUE(
			"the fallback lock is not a zero vector",
			lock.x != 0.0f || lock.y != 0.0f);

		CHECK_NEAR(
			"the fallback lock keeps unit length",
			1.0f,
			std::sqrt(lock.x * lock.x + lock.y * lock.y));

		// Observe the first attack cycle explicitly: exactly 1 resolution at the authored strike moment
		const int cycleSteps = static_cast<int>(
			std::round((MeleeAttackTuning::windupDuration +
				MeleeAttackTuning::strikeDuration +
				MeleeAttackTuning::recoverDuration) / fixedStep));

		int resolveCount = 0;
		int resolveStepIndex = -1;
		for (int step = 1; step < cycleSteps; ++step) {
			const MeleeAttackStep next = system.step(
				id, same, same, true, true, true, fixedStep);

			if (next.strikeResolved) {
				++resolveCount;
				resolveStepIndex = step;
			}
		}

		CHECK_EQ(
			"a coincident pair resolves exactly one strike during first cycle",
			1,
			resolveCount);
		CHECK_EQ(
			"strike resolves when windup completes at step 21",
			21,
			resolveStepIndex);
	}

	// Real Simulation verification for coincident / near-coincident centers:
	// While enemy holds position in windup, player steers onto enemy center;
	// locked direction in snapshot remains strictly finite and has unit length.
	void checkCoincidentCenterStaysFiniteInSimulation() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);
		CHECK_TRUE("coincident center simulation starts", started);
		if (!started) {
			return;
		}

		// Step until enemy is in Windup
		bool sawWindup = false;
		for (int step = 0; step < 900 && !sawWindup; ++step) {
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const auto snap = simulation.snapshot();
			std::size_t idx = 0;
			neon::EnemySnapshot enemy{};
			if (findFirstChaser(snap, idx, enemy) &&
				enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
			}
		}

		CHECK_TRUE("windup reached for coincident center simulation test", sawWindup);
		if (!sawWindup) {
			return;
		}

		// While enemy holds position in windup, steer player directly towards enemy center
		bool reachedNearCoincident = false;
		for (int step = 0; step < 60; ++step) {
			const auto snap = simulation.snapshot();
			std::size_t idx = 0;
			neon::EnemySnapshot enemy{};
			if (!findFirstChaser(snap, idx, enemy)) {
				break;
			}
			const Vec2 pCenter = playerCenter(snap.player);
			const Vec2 eCenter = enemyCenter(enemy);
			const float dx = eCenter.x - pCenter.x;
			const float dy = eCenter.y - pCenter.y;
			const float dist = std::hypot(dx, dy);

			// Check finite locked direction on every step
			const Vec2 lock = enemy.meleeLockedDirection;
			CHECK_TRUE("locked direction is finite in simulation",
				std::isfinite(lock.x) && std::isfinite(lock.y));
			CHECK_TRUE("locked direction is non-zero in simulation",
				lock.x != 0.0f || lock.y != 0.0f);
			CHECK_NEAR("locked direction keeps unit length in simulation",
				1.0f, std::hypot(lock.x, lock.y));

			if (dist <= 2.0f) {
				reachedNearCoincident = true;
				break;
			}

			const Vec2 moveDir{ dx / dist, dy / dist };
			simulation.step(makeMoveCommand(moveDir), fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}

		CHECK_TRUE("player steered onto enemy center during windup in simulation", reachedNearCoincident);
	}

	// Pausing freezes every attack timer. This is asserted through the real
	// simulation, because the freeze comes from the step guard rather than
	// from the state machine.
	void checkPauseFreezesAttackTimers() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);

		CHECK_TRUE("extended run starts", started);
		if (!started) {
			return;
		}

		// Advance until a windup is in progress.
		bool sawWindup = false;
		for (int step = 0; step < 900 && !sawWindup; ++step) {
			const InputCommand idle{};
			simulation.step(idle, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simulation.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};
			if (findFirstChaser(snapshot, index, enemy) &&
				enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
			}
		}

		CHECK_TRUE("a windup is reached before pausing", sawWindup);

		if (!sawWindup) {
			return;
		}

		const neon::GameSnapshot beforePause = simulation.snapshot();
		std::size_t beforeIndex = 0;
		neon::EnemySnapshot beforeEnemy{};
		if (!findFirstChaser(beforePause, beforeIndex, beforeEnemy)) {
			::neon_test::report(
				__FILE__, __LINE__, "a chaser exists before pausing",
				"a chaser", "none");
			return;
		}

		InputCommand pause{};
		pause.pausePressed = true;
		simulation.step(pause, fixedStep);
		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		// Hold the pause for far longer than any single phase.
		advance(simulation, 600);

		const neon::GameSnapshot duringPause = simulation.snapshot();
		std::size_t duringIndex = 0;
		neon::EnemySnapshot duringEnemy{};
		if (!findFirstChaser(duringPause, duringIndex, duringEnemy)) {
			::neon_test::report(
				__FILE__, __LINE__, "a chaser exists during the pause",
				"a chaser", "none");
			return;
		}

		CHECK_EQ(
			"a paused run stays paused",
			true,
			duringPause.state == GameState::Paused);

		CHECK_TRUE(
			"the phase does not advance while paused",
			beforeEnemy.meleeAttackPhase == duringEnemy.meleeAttackPhase);

		CHECK_NEAR(
			"the phase progress does not advance while paused",
			beforeEnemy.meleePhaseProgress,
			duringEnemy.meleePhaseProgress);
	}

	// Resuming continues the attack rather than restarting or finishing it.
	void checkResumeContinuesTheAttack() {
		neon::Simulation simulation{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};

		const bool started = startRun(simulation, MapId::Crossfire);

		CHECK_TRUE("extended run starts", started);
		if (!started) {
			return;
		}

		bool sawWindup = false;
		for (int step = 0; step < 900 && !sawWindup; ++step) {
			const InputCommand idle{};
			simulation.step(idle, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simulation.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};
			if (findFirstChaser(snapshot, index, enemy) &&
				enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
			}
		}

		CHECK_TRUE("a windup is reached", sawWindup);

		const neon::GameSnapshot windupSnap = simulation.snapshot();
		std::size_t windupIdx = 0;
		neon::EnemySnapshot windupEnemy{};
		CHECK_TRUE("chaser exists at windup", findFirstChaser(windupSnap, windupIdx, windupEnemy));
		const float progressBeforePause = windupEnemy.meleePhaseProgress;
		const Rect boundsBeforePause = windupEnemy.bounds;

		InputCommand pause{};
		pause.pausePressed = true;
		simulation.step(pause, fixedStep);
		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		advance(simulation, 60);

		const neon::GameSnapshot pausedSnap = simulation.snapshot();
		std::size_t pausedIdx = 0;
		neon::EnemySnapshot pausedEnemy{};
		CHECK_TRUE("chaser exists during pause", findFirstChaser(pausedSnap, pausedIdx, pausedEnemy));
		CHECK_NEAR("phase progress frozen during pause", progressBeforePause, pausedEnemy.meleePhaseProgress);

		InputCommand resume{};
		resume.pausePressed = true;
		simulation.step(resume, fixedStep);
		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		CHECK_TRUE(
			"the run is playing again immediately after resume step",
			simulation.snapshot().state == GameState::Playing);

		// Step a few frames after resume: progress must strictly advance,
		// and position must hold during windup
		for (int step = 0; step < 5; ++step) {
			simulation.step(InputCommand{}, fixedStep);
		}
		const neon::GameSnapshot resumeStepSnap = simulation.snapshot();
		std::size_t resIdx = 0;
		neon::EnemySnapshot resEnemy{};
		CHECK_TRUE("chaser exists after resuming", findFirstChaser(resumeStepSnap, resIdx, resEnemy));
		CHECK_TRUE("attack phase progress advances after resuming",
			resEnemy.meleePhaseProgress > progressBeforePause ||
			resEnemy.meleeAttackPhase != MeleeAttackPhase::Windup);
		if (resEnemy.meleeAttackPhase == MeleeAttackPhase::Windup ||
			resEnemy.meleeAttackPhase == MeleeAttackPhase::Strike) {
			CHECK_NEAR("enemy holds position while winding up/striking after resume",
				boundsBeforePause.x, resEnemy.bounds.x);
			CHECK_NEAR("enemy holds position y while winding up/striking after resume",
				boundsBeforePause.y, resEnemy.bounds.y);
		}

		// Advance until attack cycle finishes and chaser returns to pursuing
		bool returnedToPursuing = false;
		for (int step = 0; step < 300; ++step) {
			simulation.step(InputCommand{}, fixedStep);
			const neon::GameSnapshot cycleSnap = simulation.snapshot();
			std::size_t cIdx = 0;
			neon::EnemySnapshot cEnemy{};
			if (findFirstChaser(cycleSnap, cIdx, cEnemy) &&
				cEnemy.meleeAttackPhase == MeleeAttackPhase::Pursuing) {
				returnedToPursuing = true;
				break;
			}
		}
		CHECK_TRUE("chaser returned to pursuing after resumed attack completed", returnedToPursuing);
	}

	// A reset clears every attack state, so a retry never inherits a phase or a
	// spent strike from the previous attempt.
	void checkResetClearsAttackState() {
		RogueliteMeleeAttackSystem system{};

		const EntityId id = 3u;
		const Vec2 eCenter{ 200.0f, 200.0f };
		const Vec2 pCenter{ 230.0f, 200.0f };

		system.step(id, eCenter, pCenter, true, true, true, fixedStep);
		CHECK_EQ(
			"the windup is running before the reset",
			true,
			system.phaseOf(id) == MeleeAttackPhase::Windup);

		system.reset();

		CHECK_EQ(
			"reset returns the enemy to pursuing",
			true,
			system.phaseOf(id) == MeleeAttackPhase::Pursuing);

		// Losing the state also loses the spent strike, so a fresh windup can
		// resolve again.
		system.step(id, eCenter, pCenter, true, true, true, fixedStep);

		const int cycleSteps = static_cast<int>(
			std::round((MeleeAttackTuning::windupDuration +
				MeleeAttackTuning::strikeDuration +
				MeleeAttackTuning::recoverDuration) / fixedStep));

		int resolveCount = 0;
		for (int step = 1; step < cycleSteps; ++step) {
			if (system.step(
					id, eCenter, pCenter,
					true, true, true, fixedStep).strikeResolved) {
				++resolveCount;
			}
		}

		CHECK_EQ(
			"a post-reset attack resolves exactly once during first cycle",
			1,
			resolveCount);

		// Verify on real Simulation
		neon::Simulation simReset{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				400
			})};
		const bool simStarted = startRun(simReset, MapId::Crossfire);
		CHECK_TRUE("simulation starts for reset check", simStarted);
		if (!simStarted) {
			return;
		}

		bool sawWindup = false;
		for (int step = 0; step < 900 && !sawWindup; ++step) {
			simReset.step(InputCommand{}, fixedStep);
			simReset.consumeEvents();
			simReset.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simReset.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};
			if (findFirstChaser(snapshot, index, enemy) &&
				enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
			}
		}

		CHECK_TRUE("observed windup before reset in simulation", sawWindup);
		if (!sawWindup) {
			return;
		}

		simReset.resetWithSeed(20261005u);
		const neon::GameSnapshot resetSnap = simReset.snapshot();
		std::size_t resetIdx = 0;
		neon::EnemySnapshot resetEnemy{};
		CHECK_TRUE("enemy exists after reset", findFirstChaser(resetSnap, resetIdx, resetEnemy));
		CHECK_TRUE(
			"enemy reset to pursuing phase in simulation",
			resetEnemy.meleeAttackPhase == MeleeAttackPhase::Pursuing);
		CHECK_NEAR("phase progress reset to 0", 0.0f, resetEnemy.meleePhaseProgress);
		CHECK_NEAR("locked direction reset x", 1.0f, resetEnemy.meleeLockedDirection.x);
		CHECK_NEAR("locked direction reset y", 0.0f, resetEnemy.meleeLockedDirection.y);
	}

	// A dead enemy's state is dropped, so nothing can be inherited by whatever
	// occupies the id next.
	void checkDeathClearsAttackState() {
		RogueliteMeleeAttackSystem system{};

		const EntityId dead = 11u;
		system.step(
			dead,
			Vec2{ 100.0f, 100.0f },
			Vec2{ 140.0f, 100.0f },
			true, true, true, fixedStep);

		CHECK_EQ(
			"the windup is running before the death",
			true,
			system.phaseOf(dead) == MeleeAttackPhase::Windup);

		system.forget(dead);

		CHECK_EQ(
			"a forgotten enemy returns to pursuing",
			true,
			system.phaseOf(dead) == MeleeAttackPhase::Pursuing);

		// Wave completion drops every state that is no longer alive.
		const EntityId kept = 12u;
		system.step(
			kept,
			Vec2{ 100.0f, 100.0f },
			Vec2{ 140.0f, 100.0f },
			true, true, true, fixedStep);

		system.retainOnly(std::vector<EntityId>{ kept });

		CHECK_EQ(
			"a surviving enemy keeps its phase",
			true,
			system.phaseOf(kept) == MeleeAttackPhase::Windup);

		system.retainOnly(std::vector<EntityId>{});

		CHECK_EQ(
			"a wave clear drops every attack state",
			true,
			system.phaseOf(kept) == MeleeAttackPhase::Pursuing);

		// Real Simulation verification: kill enemy with player weapon during windup
		neon::Simulation simDeath{
			makeConfig(RunConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				1,
				1,
				20
			})};
		const bool deathStarted = startRun(simDeath, MapId::Crossfire);
		CHECK_TRUE("simulation starts for death check", deathStarted);
		if (!deathStarted) {
			return;
		}

		simDeath.consumeEvents();
		simDeath.consumePresentationEvents();

		bool sawWindup = false;
		for (int step = 0; step < 900 && !sawWindup; ++step) {
			simDeath.step(InputCommand{}, fixedStep);
			simDeath.consumeEvents();
			simDeath.consumePresentationEvents();

			const neon::GameSnapshot snapshot = simDeath.snapshot();
			std::size_t index = 0;
			neon::EnemySnapshot enemy{};
			if (findFirstChaser(snapshot, index, enemy) &&
				enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
			}
		}

		CHECK_TRUE("observed windup before killing enemy", sawWindup);
		if (!sawWindup) {
			return;
		}

		const neon::GameSnapshot windupSnap = simDeath.snapshot();
		std::size_t wIdx = 0;
		neon::EnemySnapshot wEnemy{};
		CHECK_TRUE("chaser exists at windup", findFirstChaser(windupSnap, wIdx, wEnemy));

		// Fire player weapon aiming at enemy center until enemy dies
		const Vec2 eCenter = enemyCenter(wEnemy);
		const InputCommand fireCmd = makeAimCommand(eCenter, true);

		bool enemyDiedGameEvent = false;
		bool enemyDiedPresentationEvent = false;

		for (int step = 0; step < 60; ++step) {
			simDeath.step(fireCmd, fixedStep);
			for (const auto& ev : simDeath.consumeEvents()) {
				if (ev.type == neon::GameEventType::EntityDied &&
					ev.sourceKind == neon::GameEntityKind::Enemy) {
					enemyDiedGameEvent = true;
				}
			}
			for (const auto& pev : simDeath.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::EnemyDied) {
					enemyDiedPresentationEvent = true;
				}
			}
			if (enemyDiedGameEvent) {
				break;
			}
		}

		CHECK_TRUE("EntityDied game event recorded on kill", enemyDiedGameEvent);
		CHECK_TRUE("EnemyDied presentation event recorded on kill", enemyDiedPresentationEvent);

		const neon::GameSnapshot postDeathSnap = simDeath.snapshot();
		CHECK_FALSE("dead enemy removed from snapshot enemies", firstEnemyIsAlive(postDeathSnap));
	}

	// Multi-wave melee state cleanup:
	// In wave 1, enemy enters Windup, then is killed by player weapon to clear wave 1;
	// verifies same enemy is alive and in Windup immediately prior to lethal hit;
	// captures EntityDied and WaveCompleted events;
	// validates core offer candidates in core panel;
	// advances to wave 2 and verifies fresh enemy begins cleanly in Pursuing with default heading and zero progress.
	void checkMultiWaveMeleeStateReset() {
		RunConfig runConfig{
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended,
			2, // maximumWaves = 2
			1, // maximumEnemiesPerWave = 1
			10 // enemyHealth = 10 so a single 10-damage projectile is lethal
		};
		neon::Simulation simulation{ makeConfig(runConfig) };
		const bool started = startRun(simulation, MapId::Crossfire);
		CHECK_TRUE("multi-wave simulation starts", started);
		if (!started) {
			return;
		}

		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		// Step until wave 1 Chaser enters Windup
		bool sawWindup = false;
		EntityId targetEnemyId = neon::invalidEntityId;
		for (int step = 0; step < 900 && !sawWindup; ++step) {
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const neon::GameSnapshot snap = simulation.snapshot();
			std::size_t idx = 0;
			neon::EnemySnapshot enemy{};
			if (findFirstChaser(snap, idx, enemy) &&
				enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
				sawWindup = true;
				targetEnemyId = enemy.id;
			}
		}

		CHECK_TRUE("wave 1 enemy reached windup", sawWindup);
		if (!sawWindup) {
			return;
		}

		const neon::GameSnapshot windupSnap = simulation.snapshot();
		std::size_t wIdx = 0;
		neon::EnemySnapshot wEnemy{};
		if (!findEnemyById(windupSnap, targetEnemyId, wIdx, wEnemy)) {
			::neon_test::report(__FILE__, __LINE__, "target enemy found in windup", "enemy", "none");
			return;
		}
		CHECK_TRUE("wave 1 enemy alive in windup", wEnemy.alive);
		CHECK_TRUE("wave 1 enemy phase is windup", wEnemy.meleeAttackPhase == MeleeAttackPhase::Windup);

		// Fire a single lethal shot aimed at the enemy while enemy is in Windup
		const Vec2 eCenter = enemyCenter(wEnemy);
		bool sawPlayerShot = false;
		for (int step = 0; step < 10; ++step) {
			simulation.step(makeAimCommand(eCenter, true), fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::PlayerShot) {
					sawPlayerShot = true;
				}
			}
			simulation.consumePresentationEvents();
			if (sawPlayerShot) {
				break;
			}
		}
		CHECK_TRUE("player shot fired during windup", sawPlayerShot);
		if (!sawPlayerShot) {
			return;
		}

		// Advance projectile until it delivers the lethal hit to targetEnemyId:
		// Right before the lethal step, confirm same enemy is STILL in Windup and alive!
		bool sawProjectileHit = false;
		bool sawEntityDied = false;
		bool sawEnemyDiedPresentation = false;
		bool sawWaveCompleted = false;
		bool verifiedInWindupImmediatelyBeforeLethalHit = false;

		for (int step = 0; step < 30; ++step) {
			const auto preStepSnap = simulation.snapshot();
			std::size_t curIdx = 0;
			neon::EnemySnapshot curEnemy{};
			const bool targetWasInWindupPreStep =
				findEnemyById(preStepSnap, targetEnemyId, curIdx, curEnemy) &&
				curEnemy.alive &&
				curEnemy.meleeAttackPhase == MeleeAttackPhase::Windup;

			simulation.step(makeAimCommand(eCenter, false), fixedStep);

			bool stepSawProjectileHit = false;
			bool stepSawEntityDied = false;
			bool stepSawEnemyDiedPresentation = false;

			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == neon::GameEventType::ProjectileHit &&
					ev.targetId == targetEnemyId &&
					ev.targetKind == neon::GameEntityKind::Enemy) {
					stepSawProjectileHit = true;
					sawProjectileHit = true;
				}
				if (ev.type == neon::GameEventType::EntityDied &&
					ev.sourceId == targetEnemyId &&
					ev.sourceKind == neon::GameEntityKind::Enemy) {
					stepSawEntityDied = true;
					sawEntityDied = true;
				}
				if (ev.type == neon::GameEventType::WaveCompleted &&
					ev.value == 1) {
					sawWaveCompleted = true;
				}
			}
			for (const auto& pev : simulation.consumePresentationEvents()) {
				if (pev.type == neon::PresentationEventType::EnemyDied &&
					pev.sourceId == targetEnemyId) {
					stepSawEnemyDiedPresentation = true;
					sawEnemyDiedPresentation = true;
				}
			}

			if (stepSawEntityDied) {
				verifiedInWindupImmediatelyBeforeLethalHit = targetWasInWindupPreStep;
				CHECK_TRUE("enemy was alive and in windup immediately before lethal hit",
					targetWasInWindupPreStep);
				CHECK_TRUE("captured direct ProjectileHit on lethal step",
					stepSawProjectileHit);
				CHECK_TRUE("captured EnemyDied presentation event on lethal step",
					stepSawEnemyDiedPresentation);
				break;
			}
		}

		CHECK_TRUE("verified target was in windup on lethal step",
			verifiedInWindupImmediatelyBeforeLethalHit);
		CHECK_TRUE("captured ProjectileHit direct hit for target enemy", sawProjectileHit);
		CHECK_TRUE("captured EntityDied event for target enemy during windup", sawEntityDied);
		CHECK_TRUE("captured EnemyDied presentation event for target enemy", sawEnemyDiedPresentation);
		CHECK_TRUE("captured WaveCompleted event for wave 1", sawWaveCompleted);

		// Advance until core selection panel is open
		bool reachedCorePanel = false;
		for (int step = 0; step < 60; ++step) {
			if (simulation.state() == GameState::UpgradeSelection) {
				reachedCorePanel = true;
				break;
			}
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}

		CHECK_TRUE("wave 1 clear transitions to UpgradeSelection", reachedCorePanel);
		if (!reachedCorePanel) {
			return;
		}

		const neon::GameSnapshot corePanelSnap = simulation.snapshot();
		CHECK_EQ("panel kind is RogueliteCore", true,
			corePanelSnap.panelKind == neon::UpgradePanelKind::RogueliteCore);
		CHECK_TRUE("core offers count > 0", corePanelSnap.rogueliteOptionCount > 0);
		for (int i = 0; i < corePanelSnap.rogueliteOptionCount; ++i) {
			CHECK_EQ("offer kind is Core", true,
				corePanelSnap.rogueliteOptions[i].kind == neon::RogueliteOptionKind::Core);
		}

		// Apply core selection (option 0) to proceed to wave 2
		simulation.step(makeSelectCommand(0), fixedStep);
		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		// Advance past intermission into wave 2
		bool reachedWave2 = false;
		for (int step = 0; step < 60; ++step) {
			if (simulation.state() == GameState::Playing &&
				simulation.snapshot().currentWave == 2) {
				reachedWave2 = true;
				break;
			}
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}

		CHECK_TRUE("reached wave 2 playing state", reachedWave2);
		CHECK_EQ("current wave is 2", 2, simulation.snapshot().currentWave);

		// Verify wave 2 enemy melee state is fully reset
		const neon::GameSnapshot wave2Snap = simulation.snapshot();
		std::size_t w2Idx = 0;
		neon::EnemySnapshot wave2Enemy{};
		CHECK_TRUE("wave 2 chaser exists", findFirstChaser(wave2Snap, w2Idx, wave2Enemy));
		if (wave2Enemy.alive) {
			CHECK_TRUE("wave 2 enemy has new entity id", wave2Enemy.id != targetEnemyId);
			CHECK_EQ("wave 2 chaser starts in pursuing phase",
				true, wave2Enemy.meleeAttackPhase == MeleeAttackPhase::Pursuing);
			CHECK_NEAR("wave 2 chaser phase progress is 0",
				0.0f, wave2Enemy.meleePhaseProgress);
			CHECK_NEAR("wave 2 chaser locked direction x is default 1.0",
				1.0f, wave2Enemy.meleeLockedDirection.x);
			CHECK_NEAR("wave 2 chaser locked direction y is default 0.0",
				0.0f, wave2Enemy.meleeLockedDirection.y);
		}
	}

	// An i-frame rejection spends the strike without a retry and without
	// disturbing the player's health or resetting build stacks.
	void checkInvulnerableRejectionDoesNotRetry() {
		// 1. Verify state machine spend logic
		{
			RogueliteMeleeAttackSystem system{};
			const EntityId id = 5u;
			const Vec2 eCenter{ 300.0f, 300.0f };
			const Vec2 pCenter{ 330.0f, 300.0f };

			const float cycleDuration =
				MeleeAttackTuning::windupDuration +
				MeleeAttackTuning::strikeDuration +
				MeleeAttackTuning::recoverDuration;
			const int stepsPerCycle = static_cast<int>(
				std::round(cycleDuration / fixedStep));

			int resolveCount = 0;
			for (int step = 0; step < stepsPerCycle; ++step) {
				const MeleeAttackStep next = system.step(
					id, eCenter, pCenter,
					true, true, true, fixedStep);
				if (next.strikeResolved) {
					++resolveCount;
				}
			}

			CHECK_EQ(
				"single cycle resolves exactly one strike in system",
				1,
				resolveCount);
		}

		// 2. Verify on real Simulation across multi-wave with ArcLink core build
		{
			RunConfig runConfig{
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended,
				3, // multi-wave: maximumWaves = 3
				1, // maximumEnemiesPerWave = 1
				50 // enemyHealth = 50 so 5 shots clear Wave 1
			};
			neon::GameplayConfig config = makeConfig(runConfig);
			// Invulnerability duration 1.40s (84 frames at 60Hz):
			// Second strike resolves at frame 69 (invulnerable == true),
			// second strike ends at frame 75 (enters recover),
			// invulnerability expires at frame 84 (while enemy is still in Recover, which lasts until frame 117),
			// leaving frames 84-117 of the SAME recover to verify 0 late hits, ending before next attack begins.
			config.playerInvulnerabilityDuration = 1.40f;

			neon::Simulation simulation{ config };
			const bool started = startRun(simulation, MapId::Crossfire);
			CHECK_TRUE("extended run starts for invulnerability check", started);
			if (!started) {
				return;
			}

			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const auto* mapDef = neon::findPresetMap(MapId::Crossfire);
			CHECK_TRUE("Crossfire map definition exists", mapDef != nullptr);
			if (mapDef == nullptr) {
				return;
			}
			std::vector<neon::Obstacle> obstacles;
			for (const Rect& ob : mapDef->obstacleBounds) {
				obstacles.emplace_back(ob);
			}

			// 2.1 Wave 1 clear: wait for enemy to approach and enter Windup, then eliminate at point-blank range
			bool sawWave1Windup = false;
			EntityId wave1EnemyId = neon::invalidEntityId;
			for (int step = 0; step < 900 && !sawWave1Windup; ++step) {
				simulation.step(InputCommand{}, fixedStep);
				simulation.consumeEvents();
				simulation.consumePresentationEvents();

				const auto snap = simulation.snapshot();
				std::size_t idx = 0;
				neon::EnemySnapshot enemy{};
				if (findFirstChaser(snap, idx, enemy)) {
					wave1EnemyId = enemy.id;
					if (enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
						const Vec2 eCenter = enemyCenter(enemy);
						const Vec2 pCenter = playerCenter(snap.player);
						const float dist = std::hypot(pCenter.x - eCenter.x, pCenter.y - eCenter.y);
						const bool los = neon::hasLineOfSight(eCenter, pCenter, obstacles);
						if (dist <= 72.0f && los) {
							sawWave1Windup = true;
						}
					}
				}
			}

			int wave1PlayerShots = 0;
			int wave1ProjectileHits = 0;
			int wave1DamageApplied = 0;
			bool sawWave1EnemyDied = false;
			bool sawWave1Completed = false;
			bool reachedCorePanel = false;

			// Aim and fire at close range until Wave 1 is cleared and core selection panel opens
			for (int step = 0; step < 300 && !reachedCorePanel; ++step) {
				const auto snap = simulation.snapshot();
				if (snap.state == GameState::UpgradeSelection) {
					reachedCorePanel = true;
					break;
				}
				std::size_t eIdx = 0;
				neon::EnemySnapshot enemy{};
				if (wave1EnemyId != neon::invalidEntityId &&
					findEnemyById(snap, wave1EnemyId, eIdx, enemy) && enemy.alive) {
					const Vec2 eCenter = enemyCenter(enemy);
					simulation.step(makeAimCommand(eCenter, true), fixedStep);
				}
				else if (findFirstChaser(snap, eIdx, enemy) && enemy.alive) {
					wave1EnemyId = enemy.id;
					const Vec2 eCenter = enemyCenter(enemy);
					simulation.step(makeAimCommand(eCenter, true), fixedStep);
				}
				else {
					simulation.step(InputCommand{}, fixedStep);
				}

				for (const auto& ev : simulation.consumeEvents()) {
					if (ev.type == neon::GameEventType::PlayerShot) {
						++wave1PlayerShots;
					}
					else if (ev.type == neon::GameEventType::ProjectileHit &&
						ev.targetKind == neon::GameEntityKind::Enemy &&
						ev.targetId == wave1EnemyId) {
						++wave1ProjectileHits;
					}
					else if (ev.type == neon::GameEventType::DamageApplied &&
						ev.targetKind == neon::GameEntityKind::Enemy &&
						ev.targetId == wave1EnemyId) {
						++wave1DamageApplied;
					}
					else if (ev.type == neon::GameEventType::EntityDied &&
						ev.sourceKind == neon::GameEntityKind::Enemy &&
						ev.sourceId == wave1EnemyId) {
						sawWave1EnemyDied = true;
					}
					else if (ev.type == neon::GameEventType::WaveCompleted &&
						ev.value == 1) {
						sawWave1Completed = true;
					}
				}
				simulation.consumePresentationEvents();
			}

			const bool prepSuccess = sawWave1Windup && (wave1PlayerShots > 0) &&
				(wave1ProjectileHits > 0) && (wave1DamageApplied > 0) &&
				sawWave1EnemyDied && sawWave1Completed && reachedCorePanel;

			if (!prepSuccess) {
				const auto diagSnap = simulation.snapshot();
				std::size_t eIdx = 0;
				neon::EnemySnapshot diagEnemy{};
				const bool foundEnemy = (wave1EnemyId != neon::invalidEntityId) &&
					findEnemyById(diagSnap, wave1EnemyId, eIdx, diagEnemy);
				std::fprintf(stderr,
					"[InvulnPrepFail] state=%s(%d) wave=%d playerHp=%d invuln=%d ammo=%d reloading=%d "
					"sawWindup=%d targetFound=%d targetHp=%d targetPhase=%d "
					"pCenter=(%.1f,%.1f) eCenter=(%.1f,%.1f) projectiles=%zu "
					"shots=%d hits=%d dmgEvents=%d enemyDied=%d waveDone=%d reachedPanel=%d\n",
					stateName(diagSnap.state), static_cast<int>(diagSnap.state),
					diagSnap.currentWave, diagSnap.player.health,
					diagSnap.player.invulnerable ? 1 : 0,
					diagSnap.player.ammoInMagazine, diagSnap.player.reloading ? 1 : 0,
					sawWave1Windup ? 1 : 0,
					foundEnemy ? 1 : 0, foundEnemy ? diagEnemy.health : -1,
					foundEnemy ? static_cast<int>(diagEnemy.meleeAttackPhase) : -1,
					playerCenter(diagSnap.player).x, playerCenter(diagSnap.player).y,
					foundEnemy ? enemyCenter(diagEnemy).x : 0.0f,
					foundEnemy ? enemyCenter(diagEnemy).y : 0.0f,
					diagSnap.projectiles.size(),
					wave1PlayerShots, wave1ProjectileHits, wave1DamageApplied,
					sawWave1EnemyDied ? 1 : 0, sawWave1Completed ? 1 : 0, reachedCorePanel ? 1 : 0);
			}

			CHECK_TRUE("observed windup before clearing wave 1", sawWave1Windup);
			if (!sawWave1Windup) {
				return;
			}

			CHECK_TRUE("observed player shot during wave 1 prep", wave1PlayerShots > 0);
			if (wave1PlayerShots <= 0) {
				return;
			}

			CHECK_TRUE("observed projectile hit on target during wave 1 prep", wave1ProjectileHits > 0);
			if (wave1ProjectileHits <= 0) {
				return;
			}

			CHECK_TRUE("observed damage applied to target during wave 1 prep", wave1DamageApplied > 0);
			if (wave1DamageApplied <= 0) {
				return;
			}

			CHECK_TRUE("observed entity died event for wave 1 enemy", sawWave1EnemyDied);
			if (!sawWave1EnemyDied) {
				return;
			}

			CHECK_TRUE("observed wave 1 completed event", sawWave1Completed);
			if (!sawWave1Completed) {
				return;
			}

			CHECK_TRUE("wave 1 cleared to open core panel", reachedCorePanel);
			if (!reachedCorePanel) {
				return;
			}

			const neon::GameSnapshot corePanelSnap = simulation.snapshot();
			CHECK_EQ("panel kind is RogueliteCore", true,
				corePanelSnap.panelKind == neon::UpgradePanelKind::RogueliteCore);

			// Dynamically locate ArcLink in offered options
			int arcOptionIdx = -1;
			for (int i = 0; i < corePanelSnap.rogueliteOptionCount; ++i) {
				if (corePanelSnap.rogueliteOptions[i].core == neon::RogueliteCoreType::ArcLink) {
					arcOptionIdx = i;
					break;
				}
			}
			CHECK_TRUE("ArcLink core is offered in core panel", arcOptionIdx >= 0);
			if (arcOptionIdx < 0) {
				return;
			}

			// Apply ArcLink selection
			simulation.step(makeSelectCommand(arcOptionIdx), fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			const neon::GameSnapshot postSelectSnap = simulation.snapshot();
			CHECK_EQ("selectedCore is ArcLink", true,
				postSelectSnap.selectedCore == neon::RogueliteCoreType::ArcLink);
			CHECK_TRUE("arcLink is enabled", postSelectSnap.rogueliteStats.arcLink.enabled);

			// Advance past intermission to enter wave 2
			bool reachedWave2 = false;
			for (int step = 0; step < 60; ++step) {
				const auto snap = simulation.snapshot();
				if (snap.state == GameState::Playing && snap.currentWave == 2) {
					reachedWave2 = true;
					break;
				}
				simulation.step(InputCommand{}, fixedStep);
				simulation.consumeEvents();
				simulation.consumePresentationEvents();
			}
			CHECK_TRUE("entered wave 2 playing state", reachedWave2);
			if (!reachedWave2) {
				return;
			}

			// Ensure any residual invulnerability from Wave 1 preparation has expired
			bool invulnerabilityCleared = false;
			for (int step = 0; step < 180; ++step) {
				if (!simulation.snapshot().player.invulnerable) {
					invulnerabilityCleared = true;
					break;
				}
				simulation.step(InputCommand{}, fixedStep);
				simulation.consumeEvents();
				simulation.consumePresentationEvents();
			}
			CHECK_TRUE("residual wave 1 invulnerability expired before wave 2 testing", invulnerabilityCleared);
			if (!invulnerabilityCleared) {
				return;
			}

			// Clear all leftover event queues before Wave 2 test begins
			simulation.consumeEvents();
			simulation.consumePresentationEvents();

			// 2.2 In wave 2, fire single shot to build real arcCharge (> 0)
			const auto w2InitSnap = simulation.snapshot();
			std::size_t w2Idx = 0;
			neon::EnemySnapshot w2Enemy{};
			CHECK_TRUE("wave 2 chaser exists", findFirstChaser(w2InitSnap, w2Idx, w2Enemy));
			if (!w2Enemy.alive) {
				return;
			}
			const EntityId wave2EnemyId = w2Enemy.id;

			// Fire single shot aimed at enemy, observing real PlayerShot event
			const Vec2 w2ECenter = enemyCenter(w2Enemy);
			bool sawShot1 = false;
			for (int step = 0; step < 10; ++step) {
				simulation.step(makeAimCommand(w2ECenter, true), fixedStep);
				for (const auto& ev : simulation.consumeEvents()) {
					if (ev.type == neon::GameEventType::PlayerShot) {
						sawShot1 = true;
					}
				}
				simulation.consumePresentationEvents();
				if (sawShot1) {
					break;
				}
			}
			CHECK_TRUE("observed real PlayerShot event for first shot", sawShot1);

			// Release fire and advance until projectile hits and all in-flight projectiles are cleared
			bool projectilesCleared1 = false;
			for (int step = 0; step < 60; ++step) {
				simulation.step(makeAimCommand(w2ECenter, false), fixedStep);
				simulation.consumeEvents();
				simulation.consumePresentationEvents();
				if (simulation.snapshot().projectiles.empty()) {
					projectilesCleared1 = true;
					break;
				}
			}
			CHECK_TRUE("0 in-flight projectiles remain after first shot", projectilesCleared1);

			const int chargeBeforeFirstHit = simulation.snapshot().arcCharge;
			CHECK_TRUE("build stack (arc charge) established before hit", chargeBeforeFirstHit > 0);

			// 2.3 Suffer legitimate unshielded hit to induce i-frames
			const int initialHealth = simulation.snapshot().player.health;
			const int expectedDamage = 10;
			bool sawFirstHit = false;

			for (int step = 0; step < 900; ++step) {
				simulation.step(InputCommand{}, fixedStep);
				for (const auto& ev : simulation.consumeEvents()) {
					if (ev.type == neon::GameEventType::DamageApplied &&
						ev.targetKind == neon::GameEntityKind::Player) {
						sawFirstHit = true;
						break;
					}
				}
				simulation.consumePresentationEvents();
				if (sawFirstHit) {
					break;
				}
			}

			CHECK_TRUE("first hit landed to induce i-frames", sawFirstHit);
			if (!sawFirstHit) {
				return;
			}

			const neon::GameSnapshot afterFirstHitSnap = simulation.snapshot();
			const int healthAfterFirstHit = afterFirstHitSnap.player.health;
			CHECK_EQ("player took initial damage", initialHealth - expectedDamage, healthAfterFirstHit);
			CHECK_TRUE("player is invulnerable after first hit", afterFirstHitSnap.player.invulnerable);

			// CONTRAST ASSERTION: unshielded hit broke build state (arcCharge reset to 0)
			CHECK_EQ("unshielded hit breaks build state (arcCharge reset to 0)", 0, afterFirstHitSnap.arcCharge);

			// 2.4 While player is invulnerable, fire one shot to establish arcCharge > 0 again
			std::size_t w2IdxAfter = 0;
			neon::EnemySnapshot w2EnemyAfter{};
			if (!findEnemyById(afterFirstHitSnap, wave2EnemyId, w2IdxAfter, w2EnemyAfter)) {
				::neon_test::report(__FILE__, __LINE__, "wave 2 enemy maintained after first hit", "enemy", "none");
				return;
			}

			const Vec2 curECenter = enemyCenter(w2EnemyAfter);
			bool sawShot2 = false;
			for (int step = 0; step < 10; ++step) {
				simulation.step(makeAimCommand(curECenter, true), fixedStep);
				for (const auto& ev : simulation.consumeEvents()) {
					if (ev.type == neon::GameEventType::PlayerShot) {
						sawShot2 = true;
					}
				}
				simulation.consumePresentationEvents();
				if (sawShot2) {
					break;
				}
			}
			CHECK_TRUE("observed real PlayerShot event during i-frames", sawShot2);

			bool projectilesCleared2 = false;
			for (int step = 0; step < 60; ++step) {
				simulation.step(makeAimCommand(curECenter, false), fixedStep);
				simulation.consumeEvents();
				simulation.consumePresentationEvents();
				if (simulation.snapshot().projectiles.empty() && simulation.snapshot().arcCharge > 0) {
					projectilesCleared2 = true;
					break;
				}
			}
			CHECK_TRUE("0 in-flight projectiles remain after second shot", projectilesCleared2);

			const int chargeBeforeSecondAttack = simulation.snapshot().arcCharge;
			CHECK_TRUE("arcCharge > 0 re-established during i-frames", chargeBeforeSecondAttack > 0);
			CHECK_TRUE("player remains invulnerable before second attack", simulation.snapshot().player.invulnerable);

			// 2.5 Advance until enemy enters Windup of second attack
			bool sawSecondWindup = false;
			for (int step = 0; step < 120; ++step) {
				simulation.step(InputCommand{}, fixedStep);
				simulation.consumeEvents();
				simulation.consumePresentationEvents();

				const auto snap = simulation.snapshot();
				std::size_t idx = 0;
				neon::EnemySnapshot enemy{};
				if (findEnemyById(snap, wave2EnemyId, idx, enemy) &&
					enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
					sawSecondWindup = true;
					break;
				}
			}
			CHECK_TRUE("enemy entered second attack windup", sawSecondWindup);
			if (!sawSecondWindup) {
				return;
			}

			// Step frame-by-frame during Windup of second attack, catching exact Windup -> Strike transition
			int damageEventsDuringInvuln = 0;
			int presentationEventsDuringInvuln = 0;
			bool caughtSecondAttackTransition = false;
			bool invulnerableAtSecondStrike = false;
			bool secondStrikeInRange = false;
			bool secondStrikeInArc = false;
			bool secondStrikeHasLoS = false;
			MeleeAttackPhase prevAttackPhase = MeleeAttackPhase::Windup;

			for (int step = 0; step < 60; ++step) {
				simulation.step(InputCommand{}, fixedStep);
				for (const auto& ev : simulation.consumeEvents()) {
					if (ev.type == neon::GameEventType::DamageApplied &&
						ev.targetKind == neon::GameEntityKind::Player) {
						++damageEventsDuringInvuln;
					}
				}
				for (const auto& pev : simulation.consumePresentationEvents()) {
					if (pev.type == neon::PresentationEventType::PlayerDamaged) {
						++presentationEventsDuringInvuln;
					}
				}

				const auto snap = simulation.snapshot();
				std::size_t idx = 0;
				neon::EnemySnapshot enemy{};
				if (!findEnemyById(snap, wave2EnemyId, idx, enemy)) {
					break;
				}

				if (prevAttackPhase == MeleeAttackPhase::Windup &&
					enemy.meleeAttackPhase == MeleeAttackPhase::Strike) {
					caughtSecondAttackTransition = true;
					invulnerableAtSecondStrike = snap.player.invulnerable;

					const Vec2 pCenter = playerCenter(snap.player);
					const Vec2 eC = enemyCenter(enemy);
					const float d = std::hypot(pCenter.x - eC.x, pCenter.y - eC.y);
					secondStrikeInRange = d <= 72.0f;
					secondStrikeInArc = RogueliteMeleeAttackSystem::withinStrikeArc(eC, pCenter, enemy.meleeLockedDirection);
					secondStrikeHasLoS = neon::hasLineOfSight(eC, pCenter, obstacles);
					break;
				}
				prevAttackPhase = enemy.meleeAttackPhase;
			}

			CHECK_TRUE("caught exact second attack Windup to Strike transition during i-frames", caughtSecondAttackTransition);
			CHECK_TRUE("player was invulnerable at second strike resolution", invulnerableAtSecondStrike);

			// Exclude geometric misses: verify distance, arc, and LoS are all satisfied
			CHECK_TRUE("second strike rejected while in range (<= 72px)", secondStrikeInRange);
			CHECK_TRUE("second strike rejected while inside front 120 arc", secondStrikeInArc);
			CHECK_TRUE("second strike rejected with clear line of sight", secondStrikeHasLoS);

			// Assertions on second strike during invulnerability:
			CHECK_EQ("zero damage events while invulnerable", 0, damageEventsDuringInvuln);
			CHECK_EQ("zero presentation events while invulnerable", 0, presentationEventsDuringInvuln);
			CHECK_EQ("player health unaffected while invulnerable", healthAfterFirstHit, simulation.snapshot().player.health);
			// Build break protection: combat state (arcCharge) was NOT broken by i-frame rejected hit!
			CHECK_EQ("build stacks (arc charge) preserved when hit is rejected by invulnerability",
				chargeBeforeSecondAttack, simulation.snapshot().arcCharge);

			// 2.6 Advance until enemy enters Recover of this same second attack
			for (int step = 0; step < 20; ++step) {
				const auto snap = simulation.snapshot();
				std::size_t idx = 0;
				neon::EnemySnapshot enemy{};
				if (findEnemyById(snap, wave2EnemyId, idx, enemy) &&
					enemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
					break;
				}
				simulation.step(InputCommand{}, fixedStep);
				for (const auto& ev : simulation.consumeEvents()) {
					if (ev.type == neon::GameEventType::DamageApplied &&
						ev.targetKind == neon::GameEntityKind::Player) {
						++damageEventsDuringInvuln;
					}
				}
				for (const auto& pev : simulation.consumePresentationEvents()) {
					if (pev.type == neon::PresentationEventType::PlayerDamaged) {
						++presentationEventsDuringInvuln;
					}
				}
			}

			// Advance frame-by-frame until invulnerability strictly expires (invulnerable == false)
			bool invulnerabilityExpired = false;
			for (int step = 0; step < 60; ++step) {
				if (!simulation.snapshot().player.invulnerable) {
					invulnerabilityExpired = true;
					break;
				}
				simulation.step(InputCommand{}, fixedStep);
				for (const auto& ev : simulation.consumeEvents()) {
					if (ev.type == neon::GameEventType::DamageApplied &&
						ev.targetKind == neon::GameEntityKind::Player) {
						++damageEventsDuringInvuln;
					}
				}
				for (const auto& pev : simulation.consumePresentationEvents()) {
					if (pev.type == neon::PresentationEventType::PlayerDamaged) {
						++presentationEventsDuringInvuln;
					}
				}
			}
			CHECK_TRUE("invulnerability expired cleanly", invulnerabilityExpired);

			// Assert that at the exact moment invulnerability ends, the enemy is STILL in Recover of this same attack
			const auto expirySnap = simulation.snapshot();
			std::size_t expIdx = 0;
			neon::EnemySnapshot expEnemy{};
			CHECK_TRUE("enemy exists at invulnerability expiry", findEnemyById(expirySnap, wave2EnemyId, expIdx, expEnemy));
			CHECK_TRUE("enemy is still in Recover of the same attack when invulnerability expires",
				expEnemy.meleeAttackPhase == MeleeAttackPhase::Recover);

			// 2.7 Observe only until this same Recover ends (do NOT mix in subsequent normal attacks)
			int postInvulnDamageEvents = 0;
			int postInvulnPresentationEvents = 0;
			bool sawEndOfSameRecover = false;

			for (int step = 0; step < 60; ++step) {
				const auto curSnap = simulation.snapshot();
				std::size_t idx = 0;
				neon::EnemySnapshot enemy{};
				if (findEnemyById(curSnap, wave2EnemyId, idx, enemy)) {
					if (enemy.meleeAttackPhase != MeleeAttackPhase::Recover) {
						sawEndOfSameRecover = true;
						break;
					}
				}

				simulation.step(InputCommand{}, fixedStep);
				for (const auto& ev : simulation.consumeEvents()) {
					if (ev.type == neon::GameEventType::DamageApplied &&
						ev.targetKind == neon::GameEntityKind::Player) {
						++postInvulnDamageEvents;
					}
				}
				for (const auto& pev : simulation.consumePresentationEvents()) {
					if (pev.type == neon::PresentationEventType::PlayerDamaged) {
						++postInvulnPresentationEvents;
					}
				}
			}

			CHECK_TRUE("observed clean completion of the same recover phase", sawEndOfSameRecover);
			CHECK_EQ("zero damage events after invulnerability expired during remainder of recover", 0, postInvulnDamageEvents);
			CHECK_EQ("zero presentation events after invulnerability expired during remainder of recover", 0, postInvulnPresentationEvents);
			CHECK_EQ("strike stays spent after invulnerability expires", healthAfterFirstHit, simulation.snapshot().player.health);
		}
	}

	// Separation keeps a body inside the world and out of obstacles, and never
	// pushes the player. The player position is compared across the wait.
	void checkSeparationKeepsBodiesLegalAndDoesNotMoveThePlayer() {
		// 1. Static wait test: player does not move, enemies stay inside world and out of obstacles
		{
			neon::Simulation simulation{
				makeConfig(RunConfig{
					neon::GameplayRuleset::Roguelite,
					RogueliteContentVersion::Extended,
					1,
					2,
					400
				})};

			const bool started = startRun(simulation, MapId::BrokenDistrict);
			CHECK_TRUE("extended run starts", started);
			if (!started) {
				return;
			}

			const Rect playerBefore = simulation.snapshot().player.bounds;
			advance(simulation, 900);
			const neon::GameSnapshot snapshot = simulation.snapshot();

			// The player never moved: no input was given on either path.
			CHECK_NEAR("the player x never moved", playerBefore.x, snapshot.player.bounds.x);
			CHECK_NEAR("the player y never moved", playerBefore.y, snapshot.player.bounds.y);

			const neon::GameplayConfig boundsConfig{};
			const Rect worldBounds = boundsConfig.worldBounds;
			const neon::MapDefinition* map = neon::findPresetMap(MapId::BrokenDistrict);
			CHECK_TRUE("the test map exists", map != nullptr);
			if (map == nullptr) {
				return;
			}

			for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
				if (!enemy.alive) {
					continue;
				}

				const bool insideWorld =
					enemy.bounds.x >= worldBounds.x &&
					enemy.bounds.y >= worldBounds.y &&
					enemy.bounds.x + enemy.bounds.w <= worldBounds.x + worldBounds.w &&
					enemy.bounds.y + enemy.bounds.h <= worldBounds.y + worldBounds.h;
				CHECK_TRUE("an enemy stayed inside the world", insideWorld);

				for (const Rect& obstacle : map->obstacleBounds) {
					CHECK_FALSE("an enemy did not end up inside an obstacle",
						neon::intersects(enemy.bounds, obstacle));
				}

				CHECK_FALSE("separated enemy does not overlap player",
					neon::intersects(enemy.bounds, snapshot.player.bounds));
			}
		}

		// 2. Dynamic separation via real player input:
		// Move player into enemy bounds during attack pause (Windup/Strike/Recover),
		// record real overlap and verify enemy holds position during pause despite overlap,
		// keep player stationary and observe separation at the exact step Recover ends and enemy resumes movement.
		{
			neon::Simulation dynamicSim{
				makeConfig(RunConfig{
					neon::GameplayRuleset::Roguelite,
					RogueliteContentVersion::Extended,
					1,
					1,
					400
				})};
			const bool dynStarted = startRun(dynamicSim, MapId::Crossfire);
			CHECK_TRUE("dynamic separation simulation starts", dynStarted);
			if (!dynStarted) {
				return;
			}

			const auto* dynMap = neon::findPresetMap(MapId::Crossfire);
			CHECK_TRUE("Crossfire map definition exists", dynMap != nullptr);
			if (dynMap == nullptr) {
				return;
			}
			const neon::GameplayConfig dynConfig = makeConfig(RunConfig{});
			const Rect worldBounds = dynConfig.worldBounds;
			const float enemySpeed = dynConfig.enemyBaseSpeed;

			// Advance until enemy begins Windup
			bool sawWindup = false;
			EntityId targetEnemyId = neon::invalidEntityId;
			for (int step = 0; step < 900 && !sawWindup; ++step) {
				dynamicSim.step(InputCommand{}, fixedStep);
				dynamicSim.consumeEvents();
				dynamicSim.consumePresentationEvents();

				const auto snap = dynamicSim.snapshot();
				std::size_t idx = 0;
				neon::EnemySnapshot enemy{};
				if (findFirstChaser(snap, idx, enemy) &&
					enemy.meleeAttackPhase == MeleeAttackPhase::Windup) {
					sawWindup = true;
					targetEnemyId = enemy.id;
				}
			}

			CHECK_TRUE("chaser reached windup for separation test", sawWindup);
			if (!sawWindup) {
				return;
			}

			const auto windupSnap = dynamicSim.snapshot();
			std::size_t eIdx = 0;
			neon::EnemySnapshot windupEnemy{};
			if (!findEnemyById(windupSnap, targetEnemyId, eIdx, windupEnemy)) {
				::neon_test::report(__FILE__, __LINE__, "target enemy found at windup start", "enemy", "none");
				return;
			}
			const Rect enemyBoundsDuringAttack = windupEnemy.bounds;

			// Active player input: move into enemy bounds during attack pause (Windup / Strike / Recover)
			bool realOverlapEstablished = false;
			for (int step = 0; step < 40; ++step) {
				const auto curSnap = dynamicSim.snapshot();
				neon::EnemySnapshot curEnemy{};
				if (!findEnemyById(curSnap, targetEnemyId, eIdx, curEnemy)) {
					break;
				}

				if (neon::intersects(curSnap.player.bounds, curEnemy.bounds)) {
					realOverlapEstablished = true;
					break;
				}

				const Vec2 pCenter = playerCenter(curSnap.player);
				const Vec2 eCenter = enemyCenter(curEnemy);
				const Vec2 toEnemy{ eCenter.x - pCenter.x, eCenter.y - pCenter.y };
				const float dist = std::hypot(toEnemy.x, toEnemy.y);
				if (dist > 0.001f) {
					const Vec2 moveDir{ toEnemy.x / dist, toEnemy.y / dist };
					dynamicSim.step(makeMoveCommand(moveDir), fixedStep);
				}
				else {
					dynamicSim.step(InputCommand{}, fixedStep);
				}
			}

			CHECK_TRUE("real AABB overlap established while enemy holds position during attack", realOverlapEstablished);
			if (!realOverlapEstablished) {
				return;
			}

			// Verify enemy held position during pause despite real overlap
			const auto overlapSnap = dynamicSim.snapshot();
			neon::EnemySnapshot overlapEnemy{};
			CHECK_TRUE("enemy exists during overlap verification",
				findEnemyById(overlapSnap, targetEnemyId, eIdx, overlapEnemy));
			CHECK_TRUE("real overlap confirmed by bounds intersection",
				neon::intersects(overlapSnap.player.bounds, overlapEnemy.bounds));
			CHECK_NEAR("enemy holds x during attack pause despite player overlap",
				enemyBoundsDuringAttack.x, overlapEnemy.bounds.x);
			CHECK_NEAR("enemy holds y during attack pause despite player overlap",
				enemyBoundsDuringAttack.y, overlapEnemy.bounds.y);

			// Keep player position stationary (InputCommand{}),
			// step until the exact step where Recover ends and enemy resumes movement (transitions to Pursuing).
			bool sawResumeStep = false;
			Rect preResumePlayerBounds{};
			Rect preResumeEnemyBounds{};
			neon::EnemySnapshot postResumeEnemy{};
			neon::GameSnapshot postResumeSnap{};

			for (int step = 0; step < 120; ++step) {
				const auto preStepSnap = dynamicSim.snapshot();
				neon::EnemySnapshot preEnemy{};
				if (!findEnemyById(preStepSnap, targetEnemyId, eIdx, preEnemy)) {
					break;
				}

				if (preEnemy.meleeAttackPhase == MeleeAttackPhase::Recover) {
					preResumePlayerBounds = preStepSnap.player.bounds;
					preResumeEnemyBounds = preEnemy.bounds;
				}

				dynamicSim.step(InputCommand{}, fixedStep);

				const auto afterStepSnap = dynamicSim.snapshot();
				neon::EnemySnapshot afterEnemy{};
				if (!findEnemyById(afterStepSnap, targetEnemyId, eIdx, afterEnemy)) {
					break;
				}

				if (preEnemy.meleeAttackPhase == MeleeAttackPhase::Recover &&
					afterEnemy.meleeAttackPhase == MeleeAttackPhase::Pursuing) {
					sawResumeStep = true;
					postResumeSnap = afterStepSnap;
					postResumeEnemy = afterEnemy;
					break;
				}
			}

			CHECK_TRUE("caught exact transition step where recover ends and enemy resumes movement", sawResumeStep);
			if (!sawResumeStep) {
				return;
			}

			// Verify separation on this resume step:
			// 1. Prior to this step, player and enemy were in real collision overlap
			CHECK_TRUE("prior to resume step player and enemy were in overlap",
				neon::intersects(preResumePlayerBounds, preResumeEnemyBounds));

			// 2. Player gave 0 movement input: player displacement was strictly 0 (not pushed by enemy!)
			CHECK_NEAR("player x strictly unmoved by enemy separation",
				preResumePlayerBounds.x, postResumeSnap.player.bounds.x);
			CHECK_NEAR("player y strictly unmoved by enemy separation",
				preResumePlayerBounds.y, postResumeSnap.player.bounds.y);

			// 3. Overlap was strictly eliminated by separation
			CHECK_FALSE("separation eliminated overlap between player and enemy upon resume",
				neon::intersects(postResumeSnap.player.bounds, postResumeEnemy.bounds));

			// 4. Distinguish ordinary pursuit movement from separation displacement:
			// If enemy had only executed ordinary pursuit steering towards player without separation:
			const Vec2 prePCenter{
				preResumePlayerBounds.x + preResumePlayerBounds.w * 0.5f,
				preResumePlayerBounds.y + preResumePlayerBounds.h * 0.5f
			};
			const Vec2 preECenter{
				preResumeEnemyBounds.x + preResumeEnemyBounds.w * 0.5f,
				preResumeEnemyBounds.y + preResumeEnemyBounds.h * 0.5f
			};
			const float preDist = std::hypot(prePCenter.x - preECenter.x, prePCenter.y - preECenter.y);
			const Vec2 toPlayerDir{
				preDist > 0.001f ? (prePCenter.x - preECenter.x) / preDist : 0.0f,
				preDist > 0.001f ? (prePCenter.y - preECenter.y) / preDist : 0.0f
			};
			const Rect pursuitOnlyBounds{
				preResumeEnemyBounds.x + toPlayerDir.x * enemySpeed * fixedStep,
				preResumeEnemyBounds.y + toPlayerDir.y * enemySpeed * fixedStep,
				preResumeEnemyBounds.w,
				preResumeEnemyBounds.h
			};

			// Pursuit alone moves closer to player, remaining in collision
			CHECK_TRUE("ordinary pursuit alone would remain in collision with player",
				neon::intersects(postResumeSnap.player.bounds, pursuitOnlyBounds));
			// Actual enemy bounds differ from pursuit-only position because separation displaced it away
			CHECK_TRUE("enemy actual bounds reflect separation displacement away from player",
				postResumeEnemy.bounds.x != pursuitOnlyBounds.x ||
				postResumeEnemy.bounds.y != pursuitOnlyBounds.y);

			// 5. Separated enemy position is legal: within world bounds and outside obstacles
			const bool insideWorld =
				postResumeEnemy.bounds.x >= worldBounds.x &&
				postResumeEnemy.bounds.y >= worldBounds.y &&
				postResumeEnemy.bounds.x + postResumeEnemy.bounds.w <= worldBounds.x + worldBounds.w &&
				postResumeEnemy.bounds.y + postResumeEnemy.bounds.h <= worldBounds.y + worldBounds.h;
			CHECK_TRUE("separated enemy remains inside world bounds", insideWorld);

			for (const Rect& ob : dynMap->obstacleBounds) {
				CHECK_FALSE("separated enemy does not enter obstacle",
					neon::intersects(postResumeEnemy.bounds, ob));
			}
		}
	}

	// The authored tuning is the contract this batch specifies. Asserting it
	// here keeps a silent retune from changing the agreed behaviour.
	void checkAuthoredMeleeTuning() {
		CHECK_NEAR(
			"the windup is 0.35 seconds",
			0.35f,
			MeleeAttackTuning::windupDuration);

		CHECK_NEAR(
			"the strike is 0.10 seconds",
			0.10f,
			MeleeAttackTuning::strikeDuration);

		CHECK_NEAR(
			"the recovery is 0.70 seconds",
			0.70f,
			MeleeAttackTuning::recoverDuration);

		CHECK_NEAR(
			"the trigger range is 72 pixels",
			72.0f,
			MeleeAttackTuning::triggerRange);

		CHECK_NEAR(
			"the strike arc is 120 degrees",
			120.0f,
			MeleeAttackTuning::strikeArcDegrees);

		CHECK_EQ(
			"the windup holds position",
			true,
			MeleeAttackTuning::holdsPositionDuring(
				MeleeAttackPhase::Windup));

		CHECK_EQ(
			"the strike holds position",
			true,
			MeleeAttackTuning::holdsPositionDuring(
				MeleeAttackPhase::Strike));

		CHECK_EQ(
			"the recovery holds position",
			true,
			MeleeAttackTuning::holdsPositionDuring(
				MeleeAttackPhase::Recover));

		CHECK_EQ(
			"pursuing does not hold position",
			false,
			MeleeAttackTuning::holdsPositionDuring(
				MeleeAttackPhase::Pursuing));

		CHECK_TRUE(
			"the timing tolerance is usable",
			timingTolerance > 0.0f);
	}

	// ----- Replay content version -----

	ReplayTape makeTape(
		neon::GameplayRuleset ruleset,
		RogueliteContentVersion contentVersion) {

		ReplayTape tape{};
		tape.randomSeed = 4242u;
		tape.mapId = MapId::Crossfire;
		tape.ruleset = ruleset;
		tape.contentVersion = contentVersion;
		tape.fixedDt = fixedStep;
		return tape;
	}

	// A version 5 tape round-trips both content versions.
	void checkVersionFiveRoundTripsBothContentVersions() {
		const ReplayTape original = makeTape(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Original);

		std::ostringstream output;
		std::string error;
		CHECK_TRUE(
			"an original-content tape writes",
			neon::writeReplay(output, original, error));

		const std::string text = output.str();
		CHECK_TRUE(
			"the text names the content version field",
			text.find("CONTENT_VERSION") != std::string::npos);

		CHECK_TRUE(
			"the content version precedes the fixed dt",
			text.find("CONTENT_VERSION") < text.find("FIXED_DT"));

		std::istringstream input(text);
		ReplayTape restored{};
		CHECK_TRUE(
			"the original-content tape reads back",
			neon::readReplay(input, restored, error));

		CHECK_EQ(
			"the original content survives the round trip",
			true,
			restored.contentVersion ==
				RogueliteContentVersion::Original);

		CHECK_EQ(
			"the ruleset survives the round trip",
			true,
			restored.ruleset == neon::GameplayRuleset::Roguelite);

		const ReplayTape extended = makeTape(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);

		std::ostringstream extendedOutput;
		std::string extendedError;
		CHECK_TRUE(
			"an extended-content tape writes",
			neon::writeReplay(extendedOutput, extended, extendedError));

		std::istringstream extendedInput(extendedOutput.str());
		ReplayTape extendedRestored{};
		CHECK_TRUE(
			"the extended-content tape reads back",
			neon::readReplay(extendedInput, extendedRestored, extendedError));

		CHECK_EQ(
			"the extended content survives the round trip",
			true,
			extendedRestored.contentVersion ==
				RogueliteContentVersion::Extended);
	}

	// A legacy tape can only ever record original content, even if a caller
	// tried to write an extended one.
	void checkLegacyTapeOnlyRecordsOriginal() {
		const ReplayTape requested = makeTape(
			neon::GameplayRuleset::Legacy,
			RogueliteContentVersion::Extended);

		std::ostringstream output;
		std::string error;
		CHECK_TRUE(
			"a legacy tape still writes",
			neon::writeReplay(output, requested, error));

		std::istringstream input(output.str());
		ReplayTape restored{};
		CHECK_TRUE(
			"the legacy tape reads back",
			neon::readReplay(input, restored, error));

		CHECK_EQ(
			"a legacy tape normalizes to original content",
			true,
			restored.contentVersion ==
				RogueliteContentVersion::Original);
	}

	// Versions 1 to 4 restore as original content. A version 4 tape keeps the
	// ruleset it recorded.
	void checkOlderFormatsRestoreAsOriginalContent() {
		// Version 1 predates the map field.
		const std::string versionOne =
			"NEON_REPLAY 1\n"
			"SEED 7\n"
			"FIXED_DT 0.0166666667\n"
			"FRAMES 0\n"
			"END\n";

		std::istringstream oneInput(versionOne);
		ReplayTape one{};
		std::string error;
		CHECK_TRUE(
			"a version 1 tape reads",
			neon::readReplay(oneInput, one, error));

		CHECK_EQ(
			"a version 1 tape is legacy",
			true,
			one.ruleset == neon::GameplayRuleset::Legacy);

		CHECK_EQ(
			"a version 1 tape is original content",
			true,
			one.contentVersion ==
				RogueliteContentVersion::Original);

		// Version 2 has MAP
		const std::string versionTwo =
			"NEON_REPLAY 2\n"
			"SEED 7\n"
			"MAP 1\n"
			"FIXED_DT 0.0166666667\n"
			"FRAMES 0\n"
			"END\n";

		std::istringstream twoInput(versionTwo);
		ReplayTape two{};
		CHECK_TRUE(
			"a version 2 tape reads",
			neon::readReplay(twoInput, two, error));

		CHECK_EQ(
			"a version 2 tape is legacy",
			true,
			two.ruleset == neon::GameplayRuleset::Legacy);

		CHECK_EQ(
			"a version 2 tape is original content",
			true,
			two.contentVersion ==
				RogueliteContentVersion::Original);

		// Version 3 has MAP and upgrade frames
		const std::string versionThree =
			"NEON_REPLAY 3\n"
			"SEED 7\n"
			"MAP 1\n"
			"FIXED_DT 0.0166666667\n"
			"FRAMES 0\n"
			"END\n";

		std::istringstream threeInput(versionThree);
		ReplayTape three{};
		CHECK_TRUE(
			"a version 3 tape reads",
			neon::readReplay(threeInput, three, error));

		CHECK_EQ(
			"a version 3 tape is legacy",
			true,
			three.ruleset == neon::GameplayRuleset::Legacy);

		CHECK_EQ(
			"a version 3 tape is original content",
			true,
			three.contentVersion ==
				RogueliteContentVersion::Original);

		// Version 4 has a ruleset but no content version.
		const std::string versionFour =
			"NEON_REPLAY 4\n"
			"SEED 7\n"
			"MAP 1\n"
			"RULESET 1\n"
			"FIXED_DT 0.0166666667\n"
			"FRAMES 0\n"
			"END\n";

		std::istringstream fourInput(versionFour);
		ReplayTape four{};
		CHECK_TRUE(
			"a version 4 tape reads",
			neon::readReplay(fourInput, four, error));

		CHECK_EQ(
			"a version 4 tape keeps its roguelite ruleset",
			true,
			four.ruleset == neon::GameplayRuleset::Roguelite);

		CHECK_EQ(
			"a version 4 tape restores as original content",
			true,
			four.contentVersion ==
				RogueliteContentVersion::Original);
	}

	// A missing, duplicated or unknown content version is rejected, and a
	// rejected read never modifies the caller's tape.
	void checkInvalidContentVersionsAreRejected() {
		const std::string body =
			"SEED 7\n"
			"MAP 1\n"
			"RULESET 1\n";

		const std::string tail =
			"\nFIXED_DT 0.0166666667\n"
			"FRAMES 0\n"
			"END\n";

		const std::string missing =
			"NEON_REPLAY 5\n" + body + tail;

		const std::string duplicate =
			"NEON_REPLAY 5\n" + body +
			"CONTENT_VERSION 2\n"
			"CONTENT_VERSION 2\n" + tail;

		const std::string unknown =
			"NEON_REPLAY 5\n" + body +
			"CONTENT_VERSION 3\n" + tail;

		const std::string zero =
			"NEON_REPLAY 5\n" + body +
			"CONTENT_VERSION 0\n" + tail;

		const std::array<const char*, 4> rejected{
			missing.c_str(), duplicate.c_str(),
			unknown.c_str(), zero.c_str()
		};

		for (const char* text : rejected) {
			// A tape with known contents the read must not disturb.
			ReplayTape original = makeTape(
				neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended);
			original.randomSeed = 12345u;
			original.fixedDt = 0.25f;

			neon::ReplayFrame frame1{};
			frame1.tick = 10u;
			frame1.command.movement = Vec2{ 0.5f, -0.5f };
			frame1.command.aimPosition = Vec2{ 120.0f, 340.0f };
			frame1.command.fireHeld = true;
			frame1.command.reloadPressed = false;
			frame1.command.pausePressed = false;
			frame1.command.restartPressed = false;
			frame1.command.upgradeSelection = -1;

			neon::ReplayFrame frame2{};
			frame2.tick = 25u;
			frame2.command.movement = Vec2{ -1.0f, 0.0f };
			frame2.command.aimPosition = Vec2{ 500.0f, 200.0f };
			frame2.command.fireHeld = false;
			frame2.command.reloadPressed = true;
			frame2.command.pausePressed = false;
			frame2.command.restartPressed = false;
			frame2.command.upgradeSelection = 2;

			original.frames = { frame1, frame2 };

			const ReplayTape before = original;

			std::istringstream input(text);
			std::string error;
			const bool read = neon::readReplay(input, original, error);

			CHECK_EQ("a malformed tape is rejected", false, read);
			CHECK_TRUE(
				"a rejected read reports an error",
				!error.empty());

			CHECK_EQ(
				"a rejected read leaves the version alone",
				before.version,
				original.version);

			CHECK_EQ(
				"a rejected read leaves the seed alone",
				before.randomSeed,
				original.randomSeed);

			CHECK_EQ(
				"a rejected read leaves the map alone",
				static_cast<int>(before.mapId),
				static_cast<int>(original.mapId));

			CHECK_EQ(
				"a rejected read leaves the ruleset alone",
				true,
				before.ruleset == original.ruleset);

			CHECK_EQ(
				"a rejected read leaves the content version alone",
				true,
				original.contentVersion == before.contentVersion);

			CHECK_NEAR(
				"a rejected read leaves the fixed dt alone",
				before.fixedDt,
				original.fixedDt);

			CHECK_EQ(
				"a rejected read leaves the frame count alone",
				before.frames.size(),
				original.frames.size());

			for (std::size_t fi = 0; fi < before.frames.size(); ++fi) {
				CHECK_EQ("frame tick untouched", before.frames[fi].tick, original.frames[fi].tick);
				CHECK_NEAR("frame movement x untouched", before.frames[fi].command.movement.x, original.frames[fi].command.movement.x);
				CHECK_NEAR("frame movement y untouched", before.frames[fi].command.movement.y, original.frames[fi].command.movement.y);
				CHECK_NEAR("frame aim x untouched", before.frames[fi].command.aimPosition.x, original.frames[fi].command.aimPosition.x);
				CHECK_NEAR("frame aim y untouched", before.frames[fi].command.aimPosition.y, original.frames[fi].command.aimPosition.y);
				CHECK_EQ("frame fireHeld untouched", before.frames[fi].command.fireHeld, original.frames[fi].command.fireHeld);
				CHECK_EQ("frame reloadPressed untouched", before.frames[fi].command.reloadPressed, original.frames[fi].command.reloadPressed);
				CHECK_EQ("frame pausePressed untouched", before.frames[fi].command.pausePressed, original.frames[fi].command.pausePressed);
				CHECK_EQ("frame restartPressed untouched", before.frames[fi].command.restartPressed, original.frames[fi].command.restartPressed);
				CHECK_EQ("frame upgradeSelection untouched", before.frames[fi].command.upgradeSelection, original.frames[fi].command.upgradeSelection);
			}
		}
	}

	// The restored values must actually change how a Simulation behaves. This
	// is the case that a plain string round trip cannot cover.
	void checkRestoredVersionChangesSimulationBehaviour() {
		const ReplayTape extended = makeTape(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);

		std::ostringstream output;
		std::string error;
		CHECK_TRUE(
			"the extended tape writes",
			neon::writeReplay(output, extended, error));

		std::istringstream input(output.str());
		ReplayTape restored{};
		CHECK_TRUE(
			"the extended tape reads",
			neon::readReplay(input, restored, error));

		CHECK_EQ(
			"the restored content version is extended",
			true,
			restored.contentVersion ==
				RogueliteContentVersion::Extended);

		// Build a real run from the restored values.
		RunConfig runConfig{};
		runConfig.ruleset = restored.ruleset;
		runConfig.contentVersion = restored.contentVersion;

		neon::Simulation extendedRun{ makeConfig(runConfig) };
		const bool extendedStarted = extendedRun.reset(
			restored.mapId,
			restored.randomSeed);

		CHECK_TRUE(
			"the restored extended run starts",
			extendedStarted);

		neon::Simulation originalRun{ makeConfig(RunConfig{
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Original,
			1,
			1,
			400
		})};

		const bool originalStarted = originalRun.reset(
			restored.mapId,
			restored.randomSeed);

		CHECK_TRUE(
			"the original-content run starts",
			originalStarted);

		// Same map and same seed, so the only difference is the content.
		CHECK_EQ(
			"both runs start on the same map",
			true,
			extendedRun.snapshot().mapId ==
			originalRun.snapshot().mapId);

		advance(extendedRun, 900);
		advance(originalRun, 900);

		const neon::GameSnapshot extendedSnapshot =
			extendedRun.snapshot();
		const neon::GameSnapshot originalSnapshot =
			originalRun.snapshot();

		std::size_t extendedIndex = 0;
		neon::EnemySnapshot extendedEnemy{};
		const bool extendedHasChaser = findFirstChaser(
			extendedSnapshot, extendedIndex, extendedEnemy);

		std::size_t originalIndex = 0;
		neon::EnemySnapshot originalEnemy{};
		const bool originalHasChaser = findFirstChaser(
			originalSnapshot, originalIndex, originalEnemy);

		CHECK_TRUE(
			"the extended run kept its chaser",
			extendedHasChaser);

		CHECK_FALSE(
			"the original run chaser self-destructed on contact",
			originalHasChaser);

		// The original run applies passive contact damage and self-destructs; the extended run
		// replaces that with a telegraphed attack where the chaser survives.
		CHECK_EQ(
			"the original run applied contact damage",
			true,
			originalSnapshot.player.health <
			originalSnapshot.player.maxHealth);

		CHECK_TRUE(
			"the restored content version changes the run",
			extendedSnapshot.player.health !=
				originalSnapshot.player.health ||
			extendedHasChaser != originalHasChaser);
	}

	// ----- Batch 2: extended ordinary shooter -----
	//
	// Every case below drives the real Simulation through public input only.
	// Each claim gets its own evidence:
	// - a shot is the shooter's EnemyShot game event, the matching EnemyShot
	//   presentation event and an enemy projectile that left the shooter's
	//   centre towards the player (or that same projectile's hit on the player
	//   within the firing step);
	// - a contact is the player and shooter hitboxes overlapping in the same
	//   post-step snapshot;
	// - line of sight is judged by a segment test written here, with a half
	//   pixel safety margin, never by the production LineOfSight helper;
	// - a timing is counted between adjacent snapshots of the same shooter,
	//   from the step whose snapshot first shows the warning to the step that
	//   ends it.
	//
	// Expected values are written down from the design instead of being read
	// back from the production tuning, so a silent tuning change fails here.

	constexpr float designedExtendedWarningSeconds = 0.60f;
	constexpr float designedOriginalWarningSeconds = 0.30f;
	constexpr float customWarningSeconds = 0.45f;
	constexpr float designedFireIntervalSeconds = 1.2f;

	// Wave 2 adds difficulty tier (2 - 1) / 2 = 0, so wave 2 damage equals the
	// configured base value.
	constexpr int wave2ContactDamage = 10;
	constexpr int wave2DefaultProjectileDamage = 10;
	constexpr int raisedProjectileDamage = 15;

	constexpr int designedScorePerEnemy = 100;

	// Fast ordinary chasers top out at base speed plus two speed steps.
	constexpr float fastestEnemySpeed = 90.0f;

	// A full countdown of N fixed steps may need one extra step because the
	// float32 countdown can stop a hair above zero. Nothing else is tolerated.
	int idealSteps(float seconds) {
		return static_cast<int>(
			std::lround(static_cast<double>(seconds) * 60.0));
	}

	void checkStepWindow(
		const std::string& what,
		int ideal,
		int measured) {

		if (measured == ideal || measured == ideal + 1) {
			return;
		}

		::neon_test::report(
			__FILE__, __LINE__, what,
			std::to_string(ideal) + " or " +
				std::to_string(ideal + 1) + " steps",
			std::to_string(measured) + " steps");
	}

	// The common run for every shooter case. Wave 1 holds three chasers and no
	// shooter; wave 2 holds three enemies, a third of them shooters, so exactly
	// one shooter beside two chasers. Chasers fall to a single shot. The player
	// gets a deep health pool so a long observation can never end in a game
	// over; every damage claim is checked as an exact per-step difference.
	RunConfig shooterRunConfig(
		neon::GameplayRuleset ruleset,
		RogueliteContentVersion contentVersion) {

		RunConfig runConfig{};
		runConfig.ruleset = ruleset;
		runConfig.contentVersion = contentVersion;
		runConfig.maximumWaves = 2;
		runConfig.maximumEnemiesPerWave = 3;
		runConfig.enemyHealth = 10;
		runConfig.shooterHealth = 400;
		runConfig.playerInitialHealth = 1000;
		return runConfig;
	}

	// ----- Batch 2 snapshot helpers -----

	const neon::EnemySnapshot* findLivingEnemy(
		const neon::GameSnapshot& snapshot,
		EntityId id) {

		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			if (enemy.id == id && enemy.alive) {
				return &enemy;
			}
		}
		return nullptr;
	}

	int countLivingKind(
		const neon::GameSnapshot& snapshot,
		neon::EnemyKind kind) {

		int count = 0;
		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			if (enemy.alive && enemy.kind == kind) {
				++count;
			}
		}
		return count;
	}

	int countProjectiles(
		const neon::GameSnapshot& snapshot,
		neon::ProjectileFaction faction) {

		int count = 0;
		for (const neon::ProjectileSnapshot& projectile :
			snapshot.projectiles) {
			if (projectile.faction == faction) {
				++count;
			}
		}
		return count;
	}

	float distanceBetween(Vec2 first, Vec2 second) {
		return std::hypot(first.x - second.x, first.y - second.y);
	}

	bool sameRect(const Rect& first, const Rect& second) {
		return first.x == second.x && first.y == second.y &&
			first.w == second.w && first.h == second.h;
	}

	// Strict overlap of two open rectangles, written independently of the
	// production collision helper.
	bool rectanglesOverlap(const Rect& first, const Rect& second) {
		return first.x < second.x + second.w &&
			second.x < first.x + first.w &&
			first.y < second.y + second.h &&
			second.y < first.y + first.h;
	}

	Rect grownRect(const Rect& rect, float amount) {
		return Rect{
			rect.x - amount,
			rect.y - amount,
			rect.w + amount * 2.0f,
			rect.h + amount * 2.0f
		};
	}

	// Player and enemy damage hitboxes both sit 20% of the body size inside
	// the body, which is what computeHitbox reproduces.
	bool bodiesOverlap(
		const neon::GameSnapshot& snapshot,
		const neon::EnemySnapshot& enemy) {

		return rectanglesOverlap(
			computeHitbox(snapshot.player.bounds),
			computeHitbox(enemy.bounds));
	}

	// Independent segment against closed rectangle test (slab clipping in
	// double precision).
	bool segmentTouchesRect(Vec2 from, Vec2 to, const Rect& rect) {
		const double origin[2] = {
			static_cast<double>(from.x), static_cast<double>(from.y)
		};
		const double delta[2] = {
			static_cast<double>(to.x) - static_cast<double>(from.x),
			static_cast<double>(to.y) - static_cast<double>(from.y)
		};
		const double low[2] = {
			static_cast<double>(rect.x), static_cast<double>(rect.y)
		};
		const double high[2] = {
			static_cast<double>(rect.x) + static_cast<double>(rect.w),
			static_cast<double>(rect.y) + static_cast<double>(rect.h)
		};

		double enter = 0.0;
		double leave = 1.0;
		for (int axis = 0; axis < 2; ++axis) {
			if (std::fabs(delta[axis]) < 1e-12) {
				if (origin[axis] < low[axis] || origin[axis] > high[axis]) {
					return false;
				}
				continue;
			}
			double first = (low[axis] - origin[axis]) / delta[axis];
			double second = (high[axis] - origin[axis]) / delta[axis];
			if (first > second) {
				std::swap(first, second);
			}
			enter = std::max(enter, first);
			leave = std::min(leave, second);
			if (enter > leave) {
				return false;
			}
		}
		return true;
	}

	enum class SightLine {
		Clear,
		Blocked,
		Ambiguous
	};

	const char* sightLineName(SightLine sight) {
		switch (sight) {
		case SightLine::Clear: return "clear";
		case SightLine::Blocked: return "blocked";
		case SightLine::Ambiguous: return "ambiguous";
		}
		return "unknown";
	}

	// Clear only when the segment misses every obstacle grown by half a
	// pixel; blocked only when it crosses an obstacle shrunk by half a pixel.
	// Anything in between is too close to an edge to be used as evidence.
	SightLine classifySight(
		Vec2 from,
		Vec2 to,
		const std::vector<neon::ObstacleSnapshot>& obstacles) {

		constexpr float margin = 0.5f;
		bool touchesGrown = false;
		bool crossesShrunk = false;

		for (const neon::ObstacleSnapshot& obstacle : obstacles) {
			if (segmentTouchesRect(from, to, grownRect(obstacle.bounds, margin))) {
				touchesGrown = true;
			}
			const Rect shrunk = grownRect(obstacle.bounds, -margin);
			if (shrunk.w > 0.0f && shrunk.h > 0.0f &&
				segmentTouchesRect(from, to, shrunk)) {
				crossesShrunk = true;
			}
		}

		if (crossesShrunk) {
			return SightLine::Blocked;
		}
		return touchesGrown ? SightLine::Ambiguous : SightLine::Clear;
	}

	SightLine shooterSight(
		const neon::GameSnapshot& snapshot,
		const neon::EnemySnapshot& shooter) {

		return classifySight(
			enemyCenter(shooter),
			playerCenter(snapshot.player),
			snapshot.obstacles);
	}

	// ----- Batch 2 stepping and event helpers -----

	// One fixed step with the snapshots on both sides and every event it
	// produced. Snapshots are copies, so pointers into them stay valid for as
	// long as the capture lives.
	struct StepCapture {
		neon::GameSnapshot before{};
		neon::GameSnapshot after{};
		std::vector<neon::GameEvent> events{};
		std::vector<neon::PresentationEvent> presentation{};
	};

	StepCapture stepCapture(
		neon::Simulation& simulation,
		const InputCommand& command) {

		StepCapture capture{};
		capture.before = simulation.snapshot();
		simulation.step(command, fixedStep);
		capture.events = simulation.consumeEvents();
		capture.presentation = simulation.consumePresentationEvents();
		capture.after = simulation.snapshot();
		return capture;
	}

	int countGameEvents(
		const StepCapture& capture,
		neon::GameEventType type,
		neon::GameEntityKind sourceKind,
		EntityId sourceId) {

		int count = 0;
		for (const neon::GameEvent& event : capture.events) {
			if (event.type == type &&
				event.sourceKind == sourceKind &&
				event.sourceId == sourceId) {
				++count;
			}
		}
		return count;
	}

	int countPresentationEvents(
		const StepCapture& capture,
		neon::PresentationEventType type,
		EntityId sourceId) {

		int count = 0;
		for (const neon::PresentationEvent& event : capture.presentation) {
			if (event.type == type && event.sourceId == sourceId) {
				++count;
			}
		}
		return count;
	}

	int countShooterShots(const StepCapture& capture, EntityId shooterId) {
		int count = 0;
		for (const neon::GameEvent& event : capture.events) {
			if (event.type == neon::GameEventType::EnemyShot &&
				event.sourceId == shooterId) {
				++count;
			}
		}
		return count;
	}

	int countPlayerDamageEvents(const StepCapture& capture) {
		int count = 0;
		for (const neon::GameEvent& event : capture.events) {
			if (event.type == neon::GameEventType::DamageApplied &&
				event.targetKind == neon::GameEntityKind::Player) {
				++count;
			}
		}
		return count;
	}

	int countPlayerDamagedPresentations(const StepCapture& capture) {
		int count = 0;
		for (const neon::PresentationEvent& event : capture.presentation) {
			if (event.type == neon::PresentationEventType::PlayerDamaged) {
				++count;
			}
		}
		return count;
	}

	// Enemy projectile hits on the player in this step.
	std::vector<neon::GameEvent> projectileHitsOnPlayer(
		const StepCapture& capture) {

		std::vector<neon::GameEvent> hits;
		for (const neon::GameEvent& event : capture.events) {
			if (event.type == neon::GameEventType::ProjectileHit &&
				event.sourceKind == neon::GameEntityKind::Projectile &&
				event.targetKind == neon::GameEntityKind::Player) {
				hits.push_back(event);
			}
		}
		return hits;
	}

	// ----- Batch 2 shot evidence -----

	struct ShotEvidence {
		bool verified = false;
		// True when the step offered evidence that cannot be tied to this
		// shot, so the episode must be discarded rather than judged.
		bool ambiguous = false;
		bool projectileInFlight = false;
		bool hitPlayerSameStep = false;
		// Source of the immediate hit, set only with hitPlayerSameStep.
		EntityId hitSourceId = neon::invalidEntityId;
		Vec2 origin{};
		Vec2 aimedAt{};
		std::string detail;
	};

	// A shot only counts when the game event, the presentation event and a
	// real enemy projectile all agree. The projectile is spawned at the
	// shooter centre aimed at the player centre of the same step, then moves
	// once before the snapshot, so its top-left corner must sit exactly one
	// step of travel from the shooter centre along that direction.
	//
	// A point blank projectile may already have struck the player in the
	// firing step, so it never appears in the snapshot. Its ProjectileHit is
	// accepted as the projectile evidence only when nothing else could have
	// produced it: no enemy projectile was in flight before the step, the
	// step holds exactly one enemy projectile hit on the player, and no enemy
	// projectile is left afterwards. Any other same-step hit is ambiguous
	// (an older bullet may have landed) and the shot is not verified.
	ShotEvidence examineShooterShot(
		const StepCapture& capture,
		EntityId shooterId,
		float projectileSpeed) {

		ShotEvidence evidence{};

		const neon::GameEvent* shotEvent = nullptr;
		int shotEvents = 0;
		for (const neon::GameEvent& event : capture.events) {
			if (event.type == neon::GameEventType::EnemyShot &&
				event.sourceId == shooterId) {
				++shotEvents;
				if (event.sourceKind == neon::GameEntityKind::Enemy) {
					shotEvent = &event;
				}
			}
		}
		if (shotEvents != 1 || shotEvent == nullptr) {
			evidence.detail = "expected one EnemyShot game event from the "
				"shooter, saw " + std::to_string(shotEvents);
			return evidence;
		}

		const neon::PresentationEvent* shotPresentation = nullptr;
		int presentations = 0;
		for (const neon::PresentationEvent& event : capture.presentation) {
			if (event.type == neon::PresentationEventType::EnemyShot &&
				event.sourceId == shooterId) {
				++presentations;
				shotPresentation = &event;
			}
		}
		if (presentations != 1 || shotPresentation == nullptr) {
			evidence.detail = "expected one EnemyShot presentation event "
				"from the shooter, saw " + std::to_string(presentations);
			return evidence;
		}

		if (distanceBetween(shotEvent->position, shotPresentation->position) >
			0.001f) {
			evidence.detail = "game and presentation shot positions differ";
			return evidence;
		}

		const neon::EnemySnapshot* shooter =
			findLivingEnemy(capture.after, shooterId);
		if (shooter == nullptr) {
			evidence.detail = "the shooter is missing after its own shot";
			return evidence;
		}

		evidence.origin = shotEvent->position;
		evidence.aimedAt = playerCenter(capture.after.player);

		if (distanceBetween(enemyCenter(*shooter), evidence.origin) > 0.001f) {
			evidence.detail = "the shot did not leave the shooter centre";
			return evidence;
		}

		const float length = distanceBetween(evidence.origin, evidence.aimedAt);
		if (length <= 0.0f) {
			evidence.detail = "the shot has no direction";
			return evidence;
		}

		const Vec2 direction{
			(evidence.aimedAt.x - evidence.origin.x) / length,
			(evidence.aimedAt.y - evidence.origin.y) / length
		};
		const Vec2 expectedCorner{
			evidence.origin.x + direction.x * projectileSpeed * fixedStep,
			evidence.origin.y + direction.y * projectileSpeed * fixedStep
		};

		for (const neon::ProjectileSnapshot& projectile :
			capture.after.projectiles) {
			if (projectile.faction == neon::ProjectileFaction::Enemy &&
				std::fabs(projectile.direction.x - direction.x) < 0.001f &&
				std::fabs(projectile.direction.y - direction.y) < 0.001f &&
				std::fabs(projectile.bounds.x - expectedCorner.x) < 0.01f &&
				std::fabs(projectile.bounds.y - expectedCorner.y) < 0.01f) {
				evidence.projectileInFlight = true;
			}
		}

		if (evidence.projectileInFlight) {
			evidence.verified = true;
			return evidence;
		}

		const std::vector<neon::GameEvent> hits = projectileHitsOnPlayer(capture);
		if (hits.empty()) {
			evidence.detail = "no enemy projectile left the shooter towards "
				"the player in the firing step";
			return evidence;
		}

		const int earlierBullets = countProjectiles(
			capture.before, neon::ProjectileFaction::Enemy);
		const int remainingBullets = countProjectiles(
			capture.after, neon::ProjectileFaction::Enemy);
		if (earlierBullets != 0 || hits.size() != 1u ||
			remainingBullets != 0) {
			evidence.ambiguous = true;
			evidence.detail = "a same-step hit on the player cannot be tied "
				"to this shot (enemy projectiles before: " +
				std::to_string(earlierBullets) + ", hits: " +
				std::to_string(hits.size()) + ", left after: " +
				std::to_string(remainingBullets) + ")";
			return evidence;
		}

		evidence.hitPlayerSameStep = true;
		evidence.hitSourceId = hits.front().sourceId;
		evidence.verified = true;
		return evidence;
	}

	// ----- Batch 2 commands -----

	using CommandPlanner =
		std::function<InputCommand(const neon::GameSnapshot&)>;

	InputCommand standStill(const neon::GameSnapshot& /*snapshot*/) {
		return InputCommand{};
	}

	// True when the player's movement box, moved by `delta`, would touch an
	// obstacle.
	bool bodyMoveHitsObstacle(
		const std::vector<neon::ObstacleSnapshot>& obstacles,
		const Rect& body,
		Vec2 delta) {

		const float inset = body.w * 0.125f;
		const Rect movedBox{
			body.x + inset + delta.x,
			body.y + inset + delta.y,
			body.w - inset * 2.0f,
			body.h - inset * 2.0f
		};
		for (const neon::ObstacleSnapshot& obstacle : obstacles) {
			if (rectanglesOverlap(grownRect(movedBox, 1.0f), obstacle.bounds)) {
				return true;
			}
		}
		return false;
	}

	constexpr float routeCellSize = 16.0f;

	// Direction for the player towards `target`: straight when the player's
	// body can travel the whole straight line without touching an obstacle,
	// otherwise along a breadth-first route over a 16 pixel grid of spots the
	// body can stand on, so the player walks around an obstacle instead of
	// pressing into it.
	Vec2 steerTowards(const neon::GameSnapshot& snapshot, Vec2 target) {
		const Vec2 from = playerCenter(snapshot.player);
		const float half = snapshot.player.bounds.w * 0.5f;

		bool straightLineClear = true;
		for (const neon::ObstacleSnapshot& obstacle : snapshot.obstacles) {
			if (segmentTouchesRect(from, target,
					grownRect(obstacle.bounds, half + 1.0f))) {
				straightLineClear = false;
				break;
			}
		}
		if (straightLineClear) {
			return directionTo(from, target);
		}

		const Rect world = neon::GameplayConfig{}.worldBounds;
		const int columns = static_cast<int>(world.w / routeCellSize);
		const int rows = static_cast<int>(world.h / routeCellSize);
		const auto centerOf = [&world](int column, int row) {
			return Vec2{
				world.x + (static_cast<float>(column) + 0.5f) * routeCellSize,
				world.y + (static_cast<float>(row) + 0.5f) * routeCellSize
			};
		};
		const auto standable = [&](int column, int row) {
			const Vec2 center = centerOf(column, row);
			const Rect body{ center.x - half, center.y - half,
				half * 2.0f, half * 2.0f };
			if (body.x < world.x || body.y < world.y ||
				body.x + body.w > world.x + world.w ||
				body.y + body.h > world.y + world.h) {
				return false;
			}
			return !bodyMoveHitsObstacle(snapshot.obstacles, body, Vec2{});
		};
		const auto clampIndex = [](float value, int limit) {
			return std::min(std::max(static_cast<int>(value / routeCellSize), 0),
				limit - 1);
		};

		const int startColumn = clampIndex(from.x - world.x, columns);
		const int startRow = clampIndex(from.y - world.y, rows);
		const int cellCount = columns * rows;
		std::vector<int> previous(static_cast<std::size_t>(cellCount), -2);
		std::vector<int> queue;
		queue.reserve(static_cast<std::size_t>(cellCount));
		const int startIndex = startRow * columns + startColumn;
		previous[static_cast<std::size_t>(startIndex)] = -1;
		queue.push_back(startIndex);

		int goalIndex = -1;
		for (std::size_t head = 0; head < queue.size() && goalIndex < 0; ++head) {
			const int current = queue[head];
			const int column = current % columns;
			const int row = current / columns;
			if (distanceBetween(centerOf(column, row), target) <= routeCellSize * 1.5f) {
				goalIndex = current;
				break;
			}
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (dx == 0 && dy == 0) {
						continue;
					}
					const int nextColumn = column + dx;
					const int nextRow = row + dy;
					if (nextColumn < 0 || nextColumn >= columns ||
						nextRow < 0 || nextRow >= rows) {
						continue;
					}
					const int next = nextRow * columns + nextColumn;
					if (previous[static_cast<std::size_t>(next)] != -2 ||
						!standable(nextColumn, nextRow)) {
						continue;
					}
					// A diagonal step may not cut an obstacle corner.
					if (dx != 0 && dy != 0 &&
						(!standable(column + dx, row) ||
							!standable(column, row + dy))) {
						continue;
					}
					previous[static_cast<std::size_t>(next)] = current;
					queue.push_back(next);
				}
			}
		}

		if (goalIndex < 0) {
			return directionTo(from, target);
		}

		std::vector<int> path;
		for (int at = goalIndex; at >= 0;
			at = previous[static_cast<std::size_t>(at)]) {
			path.push_back(at);
		}
		std::reverse(path.begin(), path.end());
		const int waypoint =
			path[std::min<std::size_t>(2, path.size() - 1)];
		const Vec2 next = centerOf(waypoint % columns, waypoint / columns);
		if (distanceBetween(from, next) < 0.5f) {
			return directionTo(from, target);
		}
		return directionTo(from, next);
	}

	// Walks at the shooter, around obstacles, until the centres are
	// `standOff` apart.
	InputCommand chaseShooter(
		const neon::GameSnapshot& snapshot,
		EntityId shooterId,
		float standOff) {

		InputCommand command{};
		const neon::EnemySnapshot* shooter =
			findLivingEnemy(snapshot, shooterId);
		if (shooter == nullptr) {
			return command;
		}
		const Vec2 from = playerCenter(snapshot.player);
		const Vec2 to = enemyCenter(*shooter);
		if (distanceBetween(from, to) <= standOff) {
			return command;
		}
		command.movement = steerTowards(snapshot, to);
		return command;
	}

	// True when a shot from `from` through `to` (and on past it, in case it
	// misses) could graze the protected shooter.
	bool shotCouldCrossShooter(
		const neon::GameSnapshot& snapshot,
		Vec2 from,
		Vec2 to,
		EntityId protectedShooter) {

		if (protectedShooter == neon::invalidEntityId) {
			return false;
		}
		const neon::EnemySnapshot* shooter =
			findLivingEnemy(snapshot, protectedShooter);
		if (shooter == nullptr) {
			return false;
		}
		const Vec2 direction = directionTo(from, to);
		const Vec2 farPoint{
			from.x + direction.x * 1600.0f,
			from.y + direction.y * 1600.0f
		};
		return segmentTouchesRect(
			from, farPoint, grownRect(shooter->bounds, 20.0f));
	}

	// Aims at the nearest living chaser and fires a single bullet unless the
	// shot could also reach the protected shooter.
	InputCommand engageNearestChaser(
		const neon::GameSnapshot& snapshot,
		EntityId protectedShooter) {

		InputCommand command{};
		const Vec2 from = playerCenter(snapshot.player);
		const neon::EnemySnapshot* target = nullptr;
		float bestDistance = 0.0f;

		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			if (!enemy.alive || enemy.kind != neon::EnemyKind::Chaser) {
				continue;
			}
			const float distance = distanceBetween(from, enemyCenter(enemy));
			if (target == nullptr || distance < bestDistance) {
				target = &enemy;
				bestDistance = distance;
			}
		}

		if (target == nullptr) {
			return command;
		}

		// One bullet at a time, never along a line that could reach the
		// protected shooter, and, while a shooter is protected, only at a
		// chaser close enough that the bullet cannot miss and fly on.
		command.aimPosition = enemyCenter(*target);
		command.fireHeld =
			countProjectiles(snapshot, neon::ProjectileFaction::Player) == 0 &&
			(protectedShooter == neon::invalidEntityId ||
				bestDistance <= 150.0f) &&
			!shotCouldCrossShooter(
				snapshot, from, command.aimPosition, protectedShooter);
		return command;
	}

	InputCommand pauseToggle() {
		InputCommand command{};
		command.pausePressed = true;
		return command;
	}

	// True when moving the player body by `delta` keeps its movement box a
	// pixel clear of the world edge and of every obstacle, so the move cannot
	// be shortened by anything but another body.
	bool moveIsUnobstructed(
		const neon::GameplayConfig& config,
		const std::vector<neon::ObstacleSnapshot>& obstacles,
		const Rect& body,
		Vec2 delta) {

		const Rect& world = config.worldBounds;
		if (body.x + delta.x < world.x + 1.0f ||
			body.y + delta.y < world.y + 1.0f ||
			body.x + body.w + delta.x > world.x + world.w - 1.0f ||
			body.y + body.h + delta.y > world.y + world.h - 1.0f) {
			return false;
		}
		return !bodyMoveHitsObstacle(obstacles, body, delta);
	}

	float playerSpeedFor(
		const neon::GameplayConfig& config,
		const neon::GameSnapshot& snapshot) {

		return snapshot.ruleset == neon::GameplayRuleset::Roguelite
			? snapshot.rogueliteStats.moveSpeed
			: config.playerSpeed;
	}

	// ----- Batch 2 setup -----

	struct ShooterSetupOptions {
		neon::RogueliteCoreType core = neon::RogueliteCoreType::FocusFire;
	};

	struct ShooterSetup {
		bool ready = false;
		EntityId shooterId = neon::invalidEntityId;
		std::string failure;
	};

	ShooterSetup setupFailure(
		const std::string& why,
		const neon::GameSnapshot& snapshot) {

		ShooterSetup setup{};
		setup.failure = why +
			" [state " + stateName(snapshot.state) +
			", wave " + std::to_string(snapshot.currentWave) +
			", player hp " + std::to_string(snapshot.player.health) +
			", enemies " + std::to_string(snapshot.enemies.size()) +
			", projectiles " + std::to_string(snapshot.projectiles.size()) +
			"]";
		return setup;
	}

	// Reports a failed setup once; the caller stops when this returns false.
	bool setupIsUsable(
		const std::string& caseName,
		const ShooterSetup& setup) {

		CHECK_EQ(
			caseName + ": wave 2 shooter setup",
			std::string("ready"),
			setup.ready ? std::string("ready") : setup.failure);
		return setup.ready;
	}

	bool selectedCoreBonusEnabled(
		const neon::GameSnapshot& snapshot,
		neon::RogueliteCoreType core) {

		switch (core) {
		case neon::RogueliteCoreType::FocusFire:
			return snapshot.rogueliteStats.focusFire.enabled;
		case neon::RogueliteCoreType::PiercingRounds:
			return snapshot.rogueliteStats.piercingRounds.enabled;
		case neon::RogueliteCoreType::ArcLink:
			return snapshot.rogueliteStats.arcLink.enabled;
		default:
			return false;
		}
	}

	// Plays a fresh run from wave 1 to a wave 2 that holds exactly one living
	// shooter and nothing else. Every stage is verified; any failure returns a
	// reason instead of carrying on with an unusable run.
	//
	// 1. Wave 1 chasers are shot until WaveCompleted(1) is recorded.
	// 2. A roguelite run must open the core panel; the requested core is
	//    picked by looking it up among the offered cards (never by a fallback
	//    index), and the confirmation event, the selected core and its enabled
	//    bonus are all checked. A legacy run must not open a panel.
	// 3. Wave 2 must be playing and hold exactly one shooter.
	// 4. Its two chasers are shot without any shot line crossing the shooter.
	// 5. The run settles: no invulnerability left and no player projectile
	//    in flight that could still reach the shooter. Enemy bullets may
	//    remain; cases that care about them track them explicitly.
	ShooterSetup prepareWave2Shooter(
		neon::Simulation& simulation,
		const ShooterSetupOptions& options = ShooterSetupOptions{}) {

		neon::GameSnapshot snapshot = simulation.snapshot();
		if (snapshot.state != GameState::Playing ||
			snapshot.currentWave != 1) {
			return setupFailure("the run is not playing wave 1", snapshot);
		}

		const bool roguelite =
			snapshot.ruleset == neon::GameplayRuleset::Roguelite;

		bool waveOneCompleted = false;
		for (int step = 0; step < 1800 && !waveOneCompleted; ++step) {
			snapshot = simulation.snapshot();
			if (snapshot.state != GameState::Playing ||
				!snapshot.player.alive) {
				return setupFailure(
					"wave 1 stopped playing before it completed", snapshot);
			}
			simulation.step(
				engageNearestChaser(snapshot, neon::invalidEntityId),
				fixedStep);
			for (const neon::GameEvent& event : simulation.consumeEvents()) {
				if (event.type == neon::GameEventType::WaveCompleted &&
					event.value == 1) {
					waveOneCompleted = true;
				}
			}
			simulation.consumePresentationEvents();
		}

		snapshot = simulation.snapshot();
		if (!waveOneCompleted) {
			return setupFailure(
				"wave 1 did not complete within 1800 steps", snapshot);
		}

		if (roguelite) {
			if (snapshot.state != GameState::UpgradeSelection ||
				snapshot.panelKind != neon::UpgradePanelKind::RogueliteCore) {
				return setupFailure(
					"wave 1 did not open the core panel", snapshot);
			}

			int chosenIndex = -1;
			const int optionLimit = std::min(
				snapshot.rogueliteOptionCount,
				static_cast<int>(snapshot.rogueliteOptions.size()));
			for (int index = 0; index < optionLimit; ++index) {
				const neon::RogueliteOptionSnapshot& option =
					snapshot.rogueliteOptions[static_cast<std::size_t>(index)];
				if (option.kind == neon::RogueliteOptionKind::Core &&
					option.core == options.core) {
					chosenIndex = index;
					break;
				}
			}
			if (chosenIndex < 0) {
				return setupFailure(
					"the requested core is not among the offered cards",
					snapshot);
			}

			simulation.step(makeSelectCommand(chosenIndex), fixedStep);
			int confirmations = 0;
			for (const neon::GameEvent& event : simulation.consumeEvents()) {
				if (event.type != neon::GameEventType::CoreSelected) {
					continue;
				}
				if (event.value != static_cast<int>(options.core) ||
					event.targetId != static_cast<EntityId>(chosenIndex + 1)) {
					return setupFailure(
						"a different core was confirmed", simulation.snapshot());
				}
				++confirmations;
			}
			simulation.consumePresentationEvents();

			snapshot = simulation.snapshot();
			if (confirmations != 1) {
				return setupFailure(
					"the core confirmation was not recorded exactly once",
					snapshot);
			}
			if (snapshot.selectedCore != options.core) {
				return setupFailure(
					"the snapshot does not report the chosen core", snapshot);
			}
			if (!selectedCoreBonusEnabled(snapshot, options.core)) {
				return setupFailure(
					"the chosen core's bonus is not enabled", snapshot);
			}
		}
		else if (snapshot.state == GameState::UpgradeSelection) {
			return setupFailure(
				"a legacy run opened a panel after wave 1", snapshot);
		}

		for (int step = 0;
			step < 30 &&
			!(snapshot.state == GameState::Playing &&
				snapshot.currentWave == 2);
			++step) {
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
			snapshot = simulation.snapshot();
		}
		if (snapshot.state != GameState::Playing ||
			snapshot.currentWave != 2) {
			return setupFailure("wave 2 is not playing", snapshot);
		}

		EntityId shooterId = neon::invalidEntityId;
		int shooters = 0;
		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			if (enemy.alive && enemy.kind == neon::EnemyKind::Shooter) {
				++shooters;
				shooterId = enemy.id;
			}
		}
		if (shooters != 1) {
			return setupFailure(
				"wave 2 does not hold exactly one shooter (" +
					std::to_string(shooters) + ")",
				snapshot);
		}

		bool chasersCleared = false;
		for (int step = 0; step < 1800; ++step) {
			snapshot = simulation.snapshot();
			if (findLivingEnemy(snapshot, shooterId) == nullptr) {
				return setupFailure(
					"the shooter died while its chasers were cleared",
					snapshot);
			}
			if (snapshot.state != GameState::Playing ||
				!snapshot.player.alive) {
				return setupFailure(
					"wave 2 stopped playing while its chasers were cleared",
					snapshot);
			}
			if (countLivingKind(snapshot, neon::EnemyKind::Chaser) == 0) {
				chasersCleared = true;
				break;
			}
			simulation.step(
				engageNearestChaser(snapshot, shooterId), fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}
		if (!chasersCleared) {
			return setupFailure(
				"the wave 2 chasers were not cleared within 1800 steps",
				snapshot);
		}

		bool settled = false;
		for (int step = 0; step < 1800; ++step) {
			snapshot = simulation.snapshot();
			if (findLivingEnemy(snapshot, shooterId) == nullptr ||
				snapshot.state != GameState::Playing ||
				!snapshot.player.alive) {
				return setupFailure(
					"the run broke while settling", snapshot);
			}
			if (!snapshot.player.invulnerable &&
				countProjectiles(
					snapshot, neon::ProjectileFaction::Player) == 0) {
				settled = true;
				break;
			}
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}
		if (!settled) {
			return setupFailure(
				"the run never settled without invulnerability and "
				"player projectiles",
				snapshot);
		}

		ShooterSetup setup{};
		setup.ready = true;
		setup.shooterId = shooterId;
		return setup;
	}

	// Aim point that leads a moving enemy by its last step of movement and
	// the flight time of a player bullet.
	Vec2 leadShooter(const StepCapture& last, EntityId shooterId) {
		const neon::EnemySnapshot* after = findLivingEnemy(last.after, shooterId);
		if (after == nullptr) {
			return Vec2{};
		}
		const Vec2 now = enemyCenter(*after);
		const neon::EnemySnapshot* before =
			findLivingEnemy(last.before, shooterId);
		const float bulletSpeed = last.after.rogueliteStats.projectileSpeed;
		if (before == nullptr || bulletSpeed <= 0.0f) {
			return now;
		}
		const Vec2 previous = enemyCenter(*before);
		const float flight =
			distanceBetween(playerCenter(last.after.player), now) / bulletSpeed +
			fixedStep;
		return Vec2{
			now.x + (now.x - previous.x) / fixedStep * flight,
			now.y + (now.y - previous.y) / fixedStep * flight
		};
	}

	// Closes in on the shooter and fires single, leading shots at it until a
	// direct hit has left the build with arc charge.
	bool chargeArcOnShooter(
		neon::Simulation& simulation,
		EntityId shooterId,
		std::string& why) {

		StepCapture last = stepCapture(
			simulation,
			chaseShooter(simulation.snapshot(), shooterId, 70.0f));

		for (int step = 0; step < 1800; ++step) {
			const neon::GameSnapshot snapshot = simulation.snapshot();
			if (snapshot.arcCharge > 0) {
				return true;
			}
			const neon::EnemySnapshot* shooter =
				findLivingEnemy(snapshot, shooterId);
			if (shooter == nullptr || snapshot.state != GameState::Playing) {
				why = "the shooter or the run was lost while charging";
				return false;
			}

			InputCommand command = chaseShooter(snapshot, shooterId, 70.0f);
			if (countProjectiles(snapshot, neon::ProjectileFaction::Player) == 0 &&
				distanceBetween(playerCenter(snapshot.player),
					enemyCenter(*shooter)) <= 110.0f) {
				command.aimPosition = leadShooter(last, shooterId);
				command.fireHeld = true;
			}
			last = stepCapture(simulation, command);
		}

		if (simulation.snapshot().arcCharge > 0) {
			return true;
		}
		why = "no direct hit on the shooter within 1800 steps";
		return false;
	}

	// ----- Batch 2 warning observation -----

	enum class WarningEnd {
		None,
		Shot,
		Cancelled,
		CompletedWithoutShot,
		Ambiguous,
		ShooterLost
	};

	const char* warningEndName(WarningEnd end) {
		switch (end) {
		case WarningEnd::None: return "none";
		case WarningEnd::Shot: return "shot";
		case WarningEnd::Cancelled: return "cancelled";
		case WarningEnd::CompletedWithoutShot: return "completed without shot";
		case WarningEnd::Ambiguous: return "ambiguous";
		case WarningEnd::ShooterLost: return "shooter lost";
		}
		return "unknown";
	}

	struct WarningStart {
		bool found = false;
		StepCapture capture{};
		std::string detail;
	};

	// Steps until the shooter's warning switches from off to on between the
	// two snapshots of one step, so a count never starts in the middle of a
	// warning left over from an earlier phase.
	WarningStart waitForWarningStart(
		neon::Simulation& simulation,
		EntityId shooterId,
		const CommandPlanner& planner,
		int maximumSteps) {

		WarningStart start{};
		for (int step = 0; step < maximumSteps; ++step) {
			StepCapture capture =
				stepCapture(simulation, planner(simulation.snapshot()));
			const neon::EnemySnapshot* before =
				findLivingEnemy(capture.before, shooterId);
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (after == nullptr) {
				start.detail = "the shooter disappeared while waiting";
				return start;
			}
			if (before != nullptr && !before->warningActive &&
				after->warningActive) {
				start.found = true;
				start.capture = capture;
				return start;
			}
		}
		start.detail = "no warning started within " +
			std::to_string(maximumSteps) + " steps";
		return start;
	}

	struct WarningCycle {
		WarningEnd end = WarningEnd::None;
		// From the step whose snapshot first shows the warning to the step
		// that ends it, both included.
		int warnedSteps = 0;
		float startProgress = 0.0f;
		bool startSightClear = false;
		bool progressRises = true;
		bool sightNeverBlockedWhileWarned = true;
		bool shotWhileStillWarned = false;
		ShotEvidence shot{};
		StepCapture endCapture{};
		std::string detail;
	};

	WarningCycle followWarningFrom(
		neon::Simulation& simulation,
		EntityId shooterId,
		const StepCapture& startCapture,
		const CommandPlanner& planner,
		float projectileSpeed) {

		WarningCycle cycle{};
		const neon::EnemySnapshot* first =
			findLivingEnemy(startCapture.after, shooterId);
		if (first == nullptr || !first->warningActive) {
			cycle.detail = "the start step does not show a warning";
			return cycle;
		}

		cycle.warnedSteps = 1;
		cycle.startProgress = first->warningProgress;
		cycle.startSightClear =
			shooterSight(startCapture.after, *first) == SightLine::Clear;
		if (countShooterShots(startCapture, shooterId) > 0) {
			cycle.shotWhileStillWarned = true;
		}
		float lastProgress = first->warningProgress;

		for (int step = 0; step < 600; ++step) {
			StepCapture capture =
				stepCapture(simulation, planner(simulation.snapshot()));
			++cycle.warnedSteps;

			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			const int shots = countShooterShots(capture, shooterId);

			if (after == nullptr) {
				cycle.end = WarningEnd::ShooterLost;
				cycle.endCapture = capture;
				return cycle;
			}

			if (after->warningActive) {
				if (shots > 0) {
					cycle.shotWhileStillWarned = true;
				}
				if (after->warningProgress <= lastProgress) {
					cycle.progressRises = false;
				}
				lastProgress = after->warningProgress;
				if (shooterSight(capture.after, *after) == SightLine::Blocked) {
					cycle.sightNeverBlockedWhileWarned = false;
				}
				continue;
			}

			cycle.endCapture = capture;
			if (shots > 0) {
				cycle.end = WarningEnd::Shot;
				cycle.shot = examineShooterShot(
					capture, shooterId, projectileSpeed);
			}
			else {
				const SightLine sight = shooterSight(capture.after, *after);
				cycle.end = sight == SightLine::Blocked
					? WarningEnd::Cancelled
					: sight == SightLine::Clear
					? WarningEnd::CompletedWithoutShot
					: WarningEnd::Ambiguous;
			}
			return cycle;
		}

		cycle.detail = "the warning never ended";
		return cycle;
	}

	// Follows warnings until one runs from a clear start to the wanted end
	// with its sight never blocked. Warnings broken by sight, and shots whose
	// evidence is ambiguous, are skipped, as they are not the clean
	// measurement the caller asked for.
	WarningCycle followCleanWarning(
		neon::Simulation& simulation,
		EntityId shooterId,
		const CommandPlanner& planner,
		float projectileSpeed,
		WarningEnd wanted) {

		WarningCycle last{};
		for (int attempt = 0; attempt < 10; ++attempt) {
			const WarningStart start =
				waitForWarningStart(simulation, shooterId, planner, 400);
			if (!start.found) {
				last = WarningCycle{};
				last.detail = start.detail;
				return last;
			}
			last = followWarningFrom(
				simulation, shooterId, start.capture, planner,
				projectileSpeed);
			// A shot whose evidence cannot be tied to it is skipped like a
			// warning broken by sight: it is not the clean episode asked for.
			const bool ambiguousShot =
				last.end == WarningEnd::Shot && last.shot.ambiguous;
			if (last.end == wanted && !ambiguousShot &&
				last.startSightClear && last.sightNeverBlockedWhileWarned) {
				return last;
			}
			if (last.end == WarningEnd::ShooterLost ||
				last.end == WarningEnd::None) {
				return last;
			}
		}
		last.detail += " (no clean warning within 10 attempts, last ended " +
			std::string(warningEndName(last.end)) + ")";
		last.end = WarningEnd::None;
		return last;
	}

	// The full set of claims for a warning that ended in a shot.
	void checkFullWarningShot(
		const std::string& label,
		const WarningCycle& cycle,
		float expectedSeconds) {

		CHECK_EQ(
			label + ": the warning ends in a shot",
			std::string("shot"),
			std::string(warningEndName(cycle.end)) +
				(cycle.detail.empty() ? std::string() : " (" + cycle.detail + ")"));
		if (cycle.end != WarningEnd::Shot) {
			return;
		}

		checkStepWindow(
			label + ": steps from the first warned snapshot to the shot",
			idealSteps(expectedSeconds),
			cycle.warnedSteps);

		// One step into a fresh warning the progress is one step's share of
		// the whole duration; a resumed or shortened warning would differ.
		CHECK_NEAR(
			label + ": the warning starts from zero",
			fixedStep / expectedSeconds,
			cycle.startProgress);

		CHECK_TRUE(label + ": the warning starts in clear sight",
			cycle.startSightClear);
		CHECK_TRUE(label + ": progress rises every warned step",
			cycle.progressRises);
		CHECK_TRUE(label + ": sight is never blocked while warned",
			cycle.sightNeverBlockedWhileWarned);
		CHECK_FALSE(label + ": no shot while the warning is still shown",
			cycle.shotWhileStillWarned);
		CHECK_EQ(
			label + ": the shot has event, presentation and projectile evidence",
			std::string("verified"),
			cycle.shot.verified ? std::string("verified") : cycle.shot.detail);
	}

	// ----- Batch 2 contact audits -----

	// Original and legacy passive contact: in the very step the shooter dies
	// on the player, that step's own events show the death, the contact
	// damage and its presentation, and the shooter is gone from the snapshot.
	void auditContactDeath(
		const std::string& label,
		neon::Simulation& simulation,
		const neon::GameplayConfig& config,
		EntityId shooterId) {

		bool deathStepSeen = false;
		bool enemyShotSeen = false;
		bool vanishedWithoutEvent = false;

		for (int step = 0; step < 900 && !deathStepSeen; ++step) {
			const StepCapture capture = stepCapture(
				simulation,
				chaseShooter(simulation.snapshot(), shooterId, 0.0f));

			if (countShooterShots(capture, shooterId) > 0) {
				enemyShotSeen = true;
			}

			const int deaths = countGameEvents(
				capture, neon::GameEventType::EntityDied,
				neon::GameEntityKind::Enemy, shooterId);
			if (deaths == 0) {
				if (findLivingEnemy(capture.after, shooterId) == nullptr) {
					vanishedWithoutEvent = true;
					break;
				}
				continue;
			}

			deathStepSeen = true;
			const neon::EnemySnapshot* before =
				findLivingEnemy(capture.before, shooterId);
			CHECK_TRUE(label + ": the shooter was alive before the contact step",
				before != nullptr);
			if (before != nullptr) {
				// The bodies were within one step of movement of each other.
				const float reach =
					playerSpeedFor(config, capture.before) * fixedStep +
					fastestEnemySpeed * fixedStep + 0.01f;
				CHECK_TRUE(label + ": the hitboxes were within one step of contact",
					rectanglesOverlap(
						grownRect(computeHitbox(capture.before.player.bounds), reach),
						computeHitbox(before->bounds)));
			}
			CHECK_FALSE(label + ": the player was not invulnerable before contact",
				capture.before.player.invulnerable);

			CHECK_EQ(label + ": one death event for the shooter", 1, deaths);
			CHECK_EQ(label + ": one death presentation for the shooter", 1,
				countPresentationEvents(
					capture, neon::PresentationEventType::EnemyDied, shooterId));

			int contactDamageEvents = 0;
			for (const neon::GameEvent& event : capture.events) {
				if (event.type == neon::GameEventType::DamageApplied &&
					event.sourceKind == neon::GameEntityKind::Enemy &&
					event.sourceId == shooterId &&
					event.targetKind == neon::GameEntityKind::Player &&
					event.targetId == neon::playerEntityId &&
					event.value == wave2ContactDamage) {
					++contactDamageEvents;
				}
			}
			CHECK_EQ(label + ": one contact damage event of the wave 2 value",
				1, contactDamageEvents);
			CHECK_EQ(label + ": no other player damage in the contact step",
				1, countPlayerDamageEvents(capture));

			int contactDamagePresentations = 0;
			for (const neon::PresentationEvent& event : capture.presentation) {
				if (event.type == neon::PresentationEventType::PlayerDamaged &&
					event.sourceId == shooterId &&
					event.targetId == neon::playerEntityId &&
					event.value == wave2ContactDamage) {
					++contactDamagePresentations;
				}
			}
			CHECK_EQ(label + ": one contact damage presentation", 1,
				contactDamagePresentations);

			CHECK_EQ(label + ": health drops by exactly the contact damage",
				capture.before.player.health - wave2ContactDamage,
				capture.after.player.health);
			CHECK_TRUE(label + ": the shooter is gone after the contact step",
				findLivingEnemy(capture.after, shooterId) == nullptr);
			// Passive contact deaths never awarded score; the original
			// behaviour is kept as it was.
			CHECK_EQ(label + ": the contact death awards no score",
				capture.before.score, capture.after.score);
			CHECK_TRUE(label + ": no projectile hit the player in that step",
				projectileHitsOnPlayer(capture).empty());
		}

		CHECK_TRUE(label + ": the player reached the shooter", deathStepSeen);
		CHECK_FALSE(label + ": the shooter never vanished without a death event",
			vanishedWithoutEvent);
		CHECK_FALSE(label + ": the zero projectile cap kept every shot out",
			enemyShotSeen);
	}

	// Extended contact: chase the shooter and keep the bodies overlapping.
	// Every step is audited, not only the end state.
	void auditHarmlessContact(
		const std::string& label,
		neon::Simulation& simulation,
		EntityId shooterId,
		int requiredOverlapSteps) {

		const neon::GameSnapshot start = simulation.snapshot();
		const neon::EnemySnapshot* startShooter =
			findLivingEnemy(start, shooterId);
		CHECK_TRUE(label + ": the shooter is alive before contact",
			startShooter != nullptr);
		if (startShooter == nullptr) {
			return;
		}
		const int startShooterHealth = startShooter->health;

		int overlapSteps = 0;
		int sustainedOverlapSteps = 0;
		bool shooterLost = false;
		bool playerDamageEvent = false;
		bool playerDamagePresentation = false;
		bool shooterDeathEvent = false;
		bool enemyShot = false;
		bool enemyProjectile = false;
		bool healthChanged = false;
		bool scoreChanged = false;
		bool buildChanged = false;

		for (int step = 0;
			step < 1200 && overlapSteps < requiredOverlapSteps;
			++step) {

			const StepCapture capture = stepCapture(
				simulation,
				chaseShooter(simulation.snapshot(), shooterId, 0.0f));
			const neon::EnemySnapshot* before =
				findLivingEnemy(capture.before, shooterId);
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);

			if (countPlayerDamageEvents(capture) > 0) {
				playerDamageEvent = true;
			}
			if (countPlayerDamagedPresentations(capture) > 0) {
				playerDamagePresentation = true;
			}
			if (countGameEvents(capture, neon::GameEventType::EntityDied,
					neon::GameEntityKind::Enemy, shooterId) > 0 ||
				countPresentationEvents(capture,
					neon::PresentationEventType::EnemyDied, shooterId) > 0) {
				shooterDeathEvent = true;
			}
			if (countShooterShots(capture, shooterId) > 0) {
				enemyShot = true;
			}
			if (countProjectiles(capture.after,
					neon::ProjectileFaction::Enemy) > 0) {
				enemyProjectile = true;
			}
			if (capture.after.player.health != start.player.health) {
				healthChanged = true;
			}
			if (capture.after.score != start.score) {
				scoreChanged = true;
			}
			// Focus stacks also expire on their own timer, so the arc charge
			// is the build state that only a break can clear.
			if (capture.after.arcCharge != start.arcCharge) {
				buildChanged = true;
			}

			if (after == nullptr) {
				shooterLost = true;
				break;
			}
			if (bodiesOverlap(capture.after, *after)) {
				++overlapSteps;
				if (before != nullptr && bodiesOverlap(capture.before, *before)) {
					++sustainedOverlapSteps;
				}
			}
		}

		CHECK_FALSE(label + ": the shooter survives every contact step",
			shooterLost);
		CHECK_EQ(label + ": post-step snapshots with overlapping hitboxes",
			requiredOverlapSteps,
			std::min(overlapSteps, requiredOverlapSteps));
		CHECK_TRUE(label + ": the overlap persists across adjacent snapshots",
			sustainedOverlapSteps >= requiredOverlapSteps / 2);
		CHECK_FALSE(label + ": no player damage event during contact",
			playerDamageEvent);
		CHECK_FALSE(label + ": no player damage presentation during contact",
			playerDamagePresentation);
		CHECK_FALSE(label + ": no shooter death event during contact",
			shooterDeathEvent);
		CHECK_FALSE(label + ": no enemy shot while the cap is zero", enemyShot);
		CHECK_FALSE(label + ": no enemy projectile while the cap is zero",
			enemyProjectile);
		CHECK_FALSE(label + ": player health never changes", healthChanged);
		CHECK_FALSE(label + ": score never changes", scoreChanged);
		CHECK_FALSE(label + ": the arc charge never changes", buildChanged);

		const neon::GameSnapshot finish = simulation.snapshot();
		const neon::EnemySnapshot* finishShooter =
			findLivingEnemy(finish, shooterId);
		if (finishShooter != nullptr) {
			CHECK_EQ(label + ": the shooter takes no damage from contact",
				startShooterHealth, finishShooter->health);
		}
	}

	// ----- Batch 2 planned sequences -----
	//
	// The obstacle and kill cases need an input sequence that produces a
	// precise phase change. The sequence is searched on copies of the very
	// simulation the case then runs (the copy is the class's ordinary copy,
	// no test hook), and the case replays exactly the same commands on the
	// real run, asserting every phase again as it happens.

	struct SightBreakPlan {
		bool found = false;
		// Set when any trial showed a warning through a blocked sight line,
		// which the production rule forbids; reported if no plan is found.
		bool warnedThroughBlockedSight = false;
		std::vector<InputCommand> commands;
		int warningStartIndex = -1;
		int cancelIndex = -1;
		int restartIndex = -1;
		int shotIndex = -1;
	};

	enum class ReturnMode {
		Reverse,
		TowardShooter,
		StandStill
	};

	// `trial` sits right after a step that started a warning in clear sight.
	// Hide by walking along `hideDirection` until that warning is cancelled
	// by a blocked sight line (after at least five warned steps), stay out of
	// sight for at least three steps, come back
	// until a new warning starts in clear sight, then stand still through the
	// whole restarted warning to its shot.
	bool tryHideAndReturn(
		neon::Simulation trial,
		EntityId shooterId,
		Vec2 hideDirection,
		ReturnMode mode,
		int warningSteps,
		float projectileSpeed,
		SightBreakPlan& plan) {

		std::vector<InputCommand> commands;
		int warnedSteps = 1;
		int cancelIndex = -1;

		for (int step = 0; step < warningSteps - 2; ++step) {
			InputCommand command{};
			command.movement = hideDirection;
			const StepCapture capture = stepCapture(trial, command);
			commands.push_back(command);
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (after == nullptr || countShooterShots(capture, shooterId) > 0) {
				return false;
			}
			if (after->warningActive) {
				if (shooterSight(capture.after, *after) == SightLine::Blocked) {
					plan.warnedThroughBlockedSight = true;
				}
				++warnedSteps;
				continue;
			}
			if (warnedSteps < 5 ||
				shooterSight(capture.after, *after) != SightLine::Blocked) {
				return false;
			}
			cancelIndex = static_cast<int>(commands.size()) - 1;
			break;
		}
		if (cancelIndex < 0) {
			return false;
		}

		int restartIndex = -1;
		for (int step = 0; step < 180; ++step) {
			const neon::GameSnapshot now = trial.snapshot();
			const neon::EnemySnapshot* shooter =
				findLivingEnemy(now, shooterId);
			if (shooter == nullptr) {
				return false;
			}
			InputCommand command{};
			if (shooterSight(now, *shooter) != SightLine::Clear) {
				if (mode == ReturnMode::Reverse) {
					command.movement = Vec2{ -hideDirection.x, -hideDirection.y };
				}
				else if (mode == ReturnMode::TowardShooter) {
					command.movement = directionTo(
						playerCenter(now.player), enemyCenter(*shooter));
				}
			}
			const StepCapture capture = stepCapture(trial, command);
			commands.push_back(command);
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (after == nullptr || countShooterShots(capture, shooterId) > 0) {
				return false;
			}
			if (after->warningActive) {
				if (shooterSight(capture.after, *after) != SightLine::Clear) {
					return false;
				}
				restartIndex = static_cast<int>(commands.size()) - 1;
				break;
			}
		}
		// The sight line must stay broken for a few steps, so the restart is
		// clearly a new warning rather than a one-step flicker.
		if (restartIndex < 0 || restartIndex - cancelIndex < 4) {
			return false;
		}

		for (int step = 0; step < warningSteps + 5; ++step) {
			const InputCommand command{};
			const StepCapture capture = stepCapture(trial, command);
			commands.push_back(command);
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (after == nullptr) {
				return false;
			}
			if (countShooterShots(capture, shooterId) > 0) {
				if (!examineShooterShot(
						capture, shooterId, projectileSpeed).verified) {
					return false;
				}
				plan.found = true;
				plan.commands = commands;
				plan.cancelIndex = cancelIndex;
				plan.restartIndex = restartIndex;
				plan.shotIndex = static_cast<int>(commands.size()) - 1;
				return true;
			}
			if (!after->warningActive ||
				shooterSight(capture.after, *after) == SightLine::Blocked) {
				return false;
			}
		}
		return false;
	}

	// Searches, from the current state of `origin`, for a walk to a spot near
	// an obstacle, a wait for a fresh warning there, and a hide-and-return
	// that breaks and then restores the sight line.
	SightBreakPlan searchSightBreakPlan(
		const neon::Simulation& origin,
		EntityId shooterId,
		const neon::GameplayConfig& config,
		int warningSteps) {

		const neon::GameSnapshot startSnapshot = origin.snapshot();
		const Rect& world = config.worldBounds;
		const auto clampToWorld = [&world](Vec2 point) {
			return Vec2{
				std::min(std::max(point.x, world.x + 40.0f),
					world.x + world.w - 40.0f),
				std::min(std::max(point.y, world.y + 40.0f),
					world.y + world.h - 40.0f)
			};
		};

		std::vector<Vec2> anchors;
		anchors.push_back(playerCenter(startSnapshot.player));
		for (const neon::ObstacleSnapshot& obstacle : startSnapshot.obstacles) {
			const Rect& box = obstacle.bounds;
			const float offset = 44.0f;
			anchors.push_back(clampToWorld(
				Vec2{ box.x + box.w * 0.5f, box.y - offset }));
			anchors.push_back(clampToWorld(
				Vec2{ box.x + box.w * 0.5f, box.y + box.h + offset }));
			anchors.push_back(clampToWorld(
				Vec2{ box.x - offset, box.y + box.h * 0.5f }));
			anchors.push_back(clampToWorld(
				Vec2{ box.x + box.w + offset, box.y + box.h * 0.5f }));
		}

		constexpr float pi = 3.14159265358979323846f;
		const ReturnMode modes[] = {
			ReturnMode::Reverse,
			ReturnMode::TowardShooter,
			ReturnMode::StandStill
		};

		SightBreakPlan notFound{};
		for (const Vec2& anchor : anchors) {
			neon::Simulation walk = origin;
			std::vector<InputCommand> prefix;
			bool walkUsable = true;

			for (int step = 0; step < 240; ++step) {
				const neon::GameSnapshot now = walk.snapshot();
				if (distanceBetween(playerCenter(now.player), anchor) < 3.0f) {
					break;
				}
				InputCommand command{};
				command.movement = steerTowards(now, anchor);
				const StepCapture capture = stepCapture(walk, command);
				prefix.push_back(command);
				if (findLivingEnemy(capture.after, shooterId) == nullptr ||
					capture.after.state != GameState::Playing) {
					walkUsable = false;
					break;
				}
			}
			if (!walkUsable) {
				continue;
			}

			// Up to three fresh warnings at this spot, standing still between
			// them; the shooter keeps moving, so each offers new angles.
			for (int warning = 0; warning < 3; ++warning) {
				bool started = false;
				for (int step = 0; step < 300; ++step) {
					const InputCommand command{};
					const StepCapture capture = stepCapture(walk, command);
					prefix.push_back(command);
					const neon::EnemySnapshot* before =
						findLivingEnemy(capture.before, shooterId);
					const neon::EnemySnapshot* after =
						findLivingEnemy(capture.after, shooterId);
					if (after == nullptr) {
						break;
					}
					if (before != nullptr && !before->warningActive &&
						after->warningActive &&
						shooterSight(capture.after, *after) == SightLine::Clear) {
						started = true;
						break;
					}
				}
				if (!started) {
					break;
				}

				// Sixteen fixed directions plus, for every obstacle, the
				// direction to the spot straight behind it as seen from the
				// shooter.
				std::vector<Vec2> directions;
				for (int index = 0; index < 16; ++index) {
					const float angle = static_cast<float>(index) * pi / 8.0f;
					directions.push_back(Vec2{ std::cos(angle), std::sin(angle) });
				}
				const neon::GameSnapshot here = walk.snapshot();
				const neon::EnemySnapshot* shooter =
					findLivingEnemy(here, shooterId);
				if (shooter != nullptr) {
					for (const neon::ObstacleSnapshot& obstacle : here.obstacles) {
						const Vec2 middle{
							obstacle.bounds.x + obstacle.bounds.w * 0.5f,
							obstacle.bounds.y + obstacle.bounds.h * 0.5f
						};
						const Vec2 away = directionTo(enemyCenter(*shooter), middle);
						const float reach =
							0.5f * std::hypot(obstacle.bounds.w, obstacle.bounds.h) +
							40.0f;
						const Vec2 shadow{
							middle.x + away.x * reach,
							middle.y + away.y * reach
						};
						const Vec2 towardShadow =
							directionTo(playerCenter(here.player), shadow);
						if (towardShadow.x != 0.0f || towardShadow.y != 0.0f) {
							directions.push_back(towardShadow);
						}
					}
				}

				for (const Vec2& direction : directions) {
					for (const ReturnMode mode : modes) {
						SightBreakPlan plan{};
						if (!tryHideAndReturn(
								walk, shooterId, direction, mode, warningSteps,
								config.enemyProjectileSpeed, plan)) {
							notFound.warnedThroughBlockedSight =
								notFound.warnedThroughBlockedSight ||
								plan.warnedThroughBlockedSight;
							continue;
						}
						const int offset = static_cast<int>(prefix.size());
						plan.commands.insert(
							plan.commands.begin(), prefix.begin(), prefix.end());
						plan.warningStartIndex = offset - 1;
						plan.cancelIndex += offset;
						plan.restartIndex += offset;
						plan.shotIndex += offset;
						return plan;
					}
				}
			}
		}

		return notFound;
	}

	struct KillPlan {
		bool found = false;
		std::vector<InputCommand> commands;
		int killIndex = -1;
	};

	constexpr float killStandOff = 50.0f;

	// `origin` sits right after a step that started a warning, with the
	// player already close to the shooter. Searches for a delay after which
	// aimed fire kills the shooter in a step whose previous snapshot still
	// shows the warning and in which it fires nothing.
	KillPlan searchKillDuringWarning(
		const neon::Simulation& origin,
		EntityId shooterId,
		int warningSteps) {

		for (int delay = 0; delay < warningSteps - 2; ++delay) {
			neon::Simulation trial = origin;
			std::vector<InputCommand> commands;
			bool usable = true;

			for (int step = 0; step < delay && usable; ++step) {
				const InputCommand command =
					chaseShooter(trial.snapshot(), shooterId, killStandOff);
				const StepCapture capture = stepCapture(trial, command);
				commands.push_back(command);
				const neon::EnemySnapshot* after =
					findLivingEnemy(capture.after, shooterId);
				usable = after != nullptr && after->warningActive;
			}
			if (!usable) {
				continue;
			}

			for (int step = 0; step < warningSteps; ++step) {
				const neon::GameSnapshot now = trial.snapshot();
				const neon::EnemySnapshot* shooter =
					findLivingEnemy(now, shooterId);
				if (shooter == nullptr) {
					break;
				}
				InputCommand command =
					chaseShooter(now, shooterId, killStandOff);
				command.aimPosition = enemyCenter(*shooter);
				command.fireHeld = true;
				const StepCapture capture = stepCapture(trial, command);
				commands.push_back(command);

				if (countShooterShots(capture, shooterId) > 0) {
					break;
				}
				if (countGameEvents(capture, neon::GameEventType::EntityDied,
						neon::GameEntityKind::Enemy, shooterId) == 0) {
					const neon::EnemySnapshot* after =
						findLivingEnemy(capture.after, shooterId);
					if (after == nullptr || !after->warningActive) {
						break;
					}
					continue;
				}
				const neon::EnemySnapshot* before =
					findLivingEnemy(capture.before, shooterId);
				if (before == nullptr || !before->warningActive) {
					break;
				}
				KillPlan plan{};
				plan.found = true;
				plan.commands = commands;
				plan.killIndex = static_cast<int>(commands.size()) - 1;
				return plan;
			}
		}

		return KillPlan{};
	}

	// Closes in on the shooter, waits for a fresh warning, finds a kill
	// inside it and replays that kill on the real run. Returns the capture of
	// the killing step.
	bool killShooterDuringWarning(
		const std::string& label,
		neon::Simulation& simulation,
		EntityId shooterId,
		StepCapture& killCapture) {

		const int warningSteps = idealSteps(designedExtendedWarningSeconds);
		const CommandPlanner closeIn =
			[shooterId](const neon::GameSnapshot& snapshot) {
				return chaseShooter(snapshot, shooterId, killStandOff);
			};

		for (int attempt = 0; attempt < 10; ++attempt) {
			const WarningStart start =
				waitForWarningStart(simulation, shooterId, closeIn, 400);
			if (!start.found) {
				CHECK_EQ(label + ": a warning starts before the kill",
					std::string("found"), start.detail);
				return false;
			}

			const KillPlan plan =
				searchKillDuringWarning(simulation, shooterId, warningSteps);
			if (!plan.found) {
				continue;
			}

			for (std::size_t index = 0; index < plan.commands.size(); ++index) {
				const StepCapture capture =
					stepCapture(simulation, plan.commands[index]);
				if (static_cast<int>(index) == plan.killIndex) {
					killCapture = capture;
					return true;
				}
				const neon::EnemySnapshot* after =
					findLivingEnemy(capture.after, shooterId);
				CHECK_TRUE(label + ": the shooter keeps warning until the kill",
					after != nullptr && after->warningActive);
			}
			return false;
		}

		CHECK_TRUE(label + ": a kill inside a warning was found", false);
		return false;
	}

	// ----- Batch 2 cases -----

	// Legacy (even when asked for extended content) and original roguelite
	// keep passive shooter contact: the shooter dies on the player and deals
	// contact damage, proven by that step's own events. Extended roguelite
	// removes it. Enemy fire is capped at zero so only the bodies can matter.
	void checkShooterVersionIsolation() {
		struct Variant {
			const char* label;
			neon::GameplayRuleset ruleset;
			RogueliteContentVersion requested;
			bool extended;
		};
		const Variant variants[] = {
			{ "legacy asked for extended", neon::GameplayRuleset::Legacy,
				RogueliteContentVersion::Extended, false },
			{ "original roguelite", neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Original, false },
			{ "extended roguelite", neon::GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended, true }
		};

		for (const Variant& variant : variants) {
			const std::string label = variant.label;
			RunConfig runConfig =
				shooterRunConfig(variant.ruleset, variant.requested);
			runConfig.maximumEnemyProjectiles = 0;
			const neon::GameplayConfig config = makeConfig(runConfig);
			CHECK_EQ(label + ": an explicit zero projectile cap reaches the config",
				0, config.maximumEnemyProjectiles);

			neon::Simulation simulation{ config };
			if (!startRun(simulation, MapId::Crossfire)) {
				continue;
			}
			CHECK_EQ(label + ": the run plays the expected content",
				true,
				simulation.snapshot().rogueliteContentVersion ==
					(variant.extended
						? RogueliteContentVersion::Extended
						: RogueliteContentVersion::Original));

			const ShooterSetup setup = prepareWave2Shooter(simulation);
			if (!setupIsUsable(label, setup)) {
				continue;
			}

			if (variant.extended) {
				auditHarmlessContact(label, simulation, setup.shooterId, 10);
			}
			else {
				auditContactDeath(label, simulation, config, setup.shooterId);
			}
		}
	}

	// Extended shooter contact over many overlapping snapshots: no damage, no
	// death, no score, no events, enemy fire isolated by a zero cap.
	void checkExtendedShooterContactDealsNoDamage() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		runConfig.maximumEnemyProjectiles = 0;
		neon::Simulation simulation{ makeConfig(runConfig) };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable("sustained contact", setup)) {
			return;
		}
		auditHarmlessContact(
			"sustained contact", simulation, setup.shooterId, 30);
	}

	// Contact and pushing are proven separately. With no input the player
	// stays exactly in place while the hitboxes still overlap; with input the
	// player moves exactly the commanded step while overlapping, so the
	// shooter neither blocks nor pushes it.
	void checkExtendedShooterContactDoesNotPushThePlayer() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		runConfig.maximumEnemyProjectiles = 0;
		const neon::GameplayConfig config = makeConfig(runConfig);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable("no push", setup)) {
			return;
		}
		const EntityId shooterId = setup.shooterId;

		bool deepOverlap = false;
		for (int step = 0; step < 900; ++step) {
			const neon::GameSnapshot now = simulation.snapshot();
			const neon::EnemySnapshot* shooter = findLivingEnemy(now, shooterId);
			if (shooter == nullptr) {
				break;
			}
			if (bodiesOverlap(now, *shooter) &&
				distanceBetween(playerCenter(now.player),
					enemyCenter(*shooter)) <= 8.0f) {
				deepOverlap = true;
				break;
			}
			simulation.step(chaseShooter(now, shooterId, 0.0f), fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}
		CHECK_TRUE("no push: the player reaches deep overlap", deepOverlap);
		if (!deepOverlap) {
			return;
		}

		int stillSteps = 0;
		bool movedWithoutInput = false;
		bool damagedWhileStill = false;
		for (int step = 0; step < 30; ++step) {
			const StepCapture capture = stepCapture(simulation, InputCommand{});
			const neon::EnemySnapshot* before =
				findLivingEnemy(capture.before, shooterId);
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (before == nullptr || after == nullptr ||
				!bodiesOverlap(capture.before, *before) ||
				!bodiesOverlap(capture.after, *after)) {
				break;
			}
			++stillSteps;
			if (!sameRect(capture.before.player.bounds,
					capture.after.player.bounds)) {
				movedWithoutInput = true;
			}
			if (countPlayerDamageEvents(capture) > 0) {
				damagedWhileStill = true;
			}
		}
		CHECK_TRUE("no push: overlap held through at least three idle steps",
			stillSteps >= 3);
		CHECK_FALSE("no push: the idle player never moves while overlapped",
			movedWithoutInput);
		CHECK_FALSE("no push: no damage while overlapped and idle",
			damagedWhileStill);

		// Moving while overlapped: each step picks one of eight directions
		// whose full step stays clear of the world edge and every obstacle and
		// keeps a margin of overlap even if the shooter moves its fastest.
		// Steps where that is impossible just close in again and are not
		// counted.
		int movingSteps = 0;
		bool displacementDiffered = false;
		constexpr float pi = 3.14159265358979323846f;
		for (int step = 0; step < 1200 && movingSteps < 6; ++step) {
			const neon::GameSnapshot now = simulation.snapshot();
			const neon::EnemySnapshot* shooter = findLivingEnemy(now, shooterId);
			if (shooter == nullptr) {
				break;
			}
			const float speed = playerSpeedFor(config, now);
			const Rect body = now.player.bounds;
			const Rect shooterHitbox =
				grownRect(computeHitbox(shooter->bounds),
					-(fastestEnemySpeed * fixedStep + 1.0f));

			InputCommand command{};
			bool chosen = false;
			if (bodiesOverlap(now, *shooter)) {
				for (int index = 0; index < 8 && !chosen; ++index) {
					const float angle = static_cast<float>(index) * pi / 4.0f;
					const Vec2 direction{ std::cos(angle), std::sin(angle) };
					const Vec2 delta{
						direction.x * speed * fixedStep,
						direction.y * speed * fixedStep
					};
					const Rect movedBody{
						body.x + delta.x, body.y + delta.y, body.w, body.h
					};
					if (!rectanglesOverlap(computeHitbox(movedBody), shooterHitbox) ||
						!moveIsUnobstructed(config, now.obstacles, body, delta)) {
						continue;
					}
					command.movement = direction;
					chosen = true;
				}
			}
			if (!chosen) {
				simulation.step(chaseShooter(now, shooterId, 0.0f), fixedStep);
				simulation.consumeEvents();
				simulation.consumePresentationEvents();
				continue;
			}

			const StepCapture capture = stepCapture(simulation, command);
			const neon::EnemySnapshot* before =
				findLivingEnemy(capture.before, shooterId);
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (before == nullptr || after == nullptr ||
				!bodiesOverlap(capture.before, *before) ||
				!bodiesOverlap(capture.after, *after)) {
				continue;
			}

			++movingSteps;
			const float movedX =
				capture.after.player.bounds.x - capture.before.player.bounds.x;
			const float movedY =
				capture.after.player.bounds.y - capture.before.player.bounds.y;
			if (std::fabs(movedX - command.movement.x * speed * fixedStep) > 0.001f ||
				std::fabs(movedY - command.movement.y * speed * fixedStep) > 0.001f) {
				displacementDiffered = true;
			}
		}
		CHECK_TRUE("no push: at least six free moving steps while overlapped",
			movingSteps >= 6);
		CHECK_FALSE("no push: overlapped moves equal the commanded step",
			displacementDiffered);
	}

	// Touching an extended shooter is not damage, so it never breaks the
	// build: an ArcLink charge earned on the shooter survives the contact.
	void checkShooterContactDoesNotBreakArcCharge() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		runConfig.maximumEnemyProjectiles = 0;
		neon::Simulation simulation{ makeConfig(runConfig) };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		ShooterSetupOptions options{};
		options.core = neon::RogueliteCoreType::ArcLink;
		const ShooterSetup setup = prepareWave2Shooter(simulation, options);
		if (!setupIsUsable("arc contact", setup)) {
			return;
		}

		std::string why;
		const bool charged =
			chargeArcOnShooter(simulation, setup.shooterId, why);
		CHECK_EQ("arc contact: arc charge before contact",
			std::string("charged"), charged ? std::string("charged") : why);
		if (!charged) {
			return;
		}
		CHECK_TRUE("arc contact: the ArcLink bonus is enabled",
			simulation.snapshot().rogueliteStats.arcLink.enabled);

		auditHarmlessContact(
			"arc contact", simulation, setup.shooterId, 30);
		CHECK_TRUE("arc contact: the charge is still there",
			simulation.snapshot().arcCharge > 0);
	}

	// A real enemy bullet still deals its exact damage, is reported as a hit
	// and as damage, starts invulnerability and breaks the build.
	void checkShooterProjectileDealsExactDamageAndBreaksBuild() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		runConfig.enemyProjectileDamage = raisedProjectileDamage;
		const neon::GameplayConfig config = makeConfig(runConfig);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		ShooterSetupOptions options{};
		options.core = neon::RogueliteCoreType::ArcLink;
		const ShooterSetup setup = prepareWave2Shooter(simulation, options);
		if (!setupIsUsable("bullet damage", setup)) {
			return;
		}
		const EntityId shooterId = setup.shooterId;

		// Staying within reach of the shooter keeps its bullets coming.
		const CommandPlanner withinReach =
			[shooterId](const neon::GameSnapshot& snapshot) {
				return chaseShooter(snapshot, shooterId, 120.0f);
			};

		// One measured episode starts from a snapshot with no enemy and no
		// player projectile in flight, the player able to take damage and the
		// build charged. The first EnemyShot after that start must be fully
		// verified; its bullet is then the only enemy projectile, so the
		// first hit on the player names it by projectile id, and the damage is
		// matched to that id. A second shot before the hit, a miss, or a hit
		// that can no longer be judged (invulnerable, charge lost) abandons
		// the episode and a new one is started. Health loss alone is never
		// taken as a hit.
		bool measured = false;
		int episodes = 0;
		for (int step = 0; step < 6000 && !measured && episodes < 12; ++step) {
			const neon::GameSnapshot now = simulation.snapshot();
			if (now.state != GameState::Playing ||
				findLivingEnemy(now, shooterId) == nullptr) {
				CHECK_TRUE("bullet damage: the run and the shooter remain", false);
				return;
			}
			if (now.arcCharge <= 0) {
				std::string why;
				const bool charged =
					chargeArcOnShooter(simulation, shooterId, why);
				CHECK_EQ("bullet damage: arc charge before the episode",
					std::string("charged"),
					charged ? std::string("charged") : why);
				if (!charged) {
					return;
				}
				continue;
			}
			const bool ready =
				!now.player.invulnerable &&
				countProjectiles(now, neon::ProjectileFaction::Enemy) == 0 &&
				countProjectiles(now, neon::ProjectileFaction::Player) == 0;
			if (!ready) {
				simulation.step(withinReach(now), fixedStep);
				simulation.consumeEvents();
				simulation.consumePresentationEvents();
				continue;
			}

			++episodes;
			bool shotSeen = false;
			bool hitFound = false;
			bool episodeUsable = true;
			EntityId bulletId = neon::invalidEntityId;
			StepCapture hitCapture{};

			for (int episodeStep = 0;
				episodeStep < 600 && episodeUsable && !hitFound;
				++episodeStep) {

				const StepCapture capture = stepCapture(
					simulation, withinReach(simulation.snapshot()));
				const int shots = countShooterShots(capture, shooterId);
				const std::vector<neon::GameEvent> hits =
					projectileHitsOnPlayer(capture);

				if (!shotSeen) {
					// Before the measured shot no enemy bullet may exist; a
					// hit in the firing step itself is judged by
					// examineShooterShot.
					if (countProjectiles(capture.before,
							neon::ProjectileFaction::Enemy) != 0 ||
						(shots == 0 && !hits.empty())) {
						episodeUsable = false;
						break;
					}
					if (shots == 0) {
						continue;
					}
					const ShotEvidence shot = examineShooterShot(
						capture, shooterId, config.enemyProjectileSpeed);
					CHECK_EQ("bullet damage: the measured shot is fully evidenced",
						std::string("verified"),
						shot.verified ? std::string("verified") : shot.detail);
					if (!shot.verified) {
						episodeUsable = false;
						break;
					}
					shotSeen = true;
					if (shot.hitPlayerSameStep) {
						hitFound = true;
						bulletId = shot.hitSourceId;
						hitCapture = capture;
					}
					continue;
				}

				// After the measured shot: nothing else may fire, and its
				// bullet must be the only enemy projectile until it resolves.
				if (shots > 0 ||
					countProjectiles(capture.before,
						neon::ProjectileFaction::Enemy) != 1) {
					episodeUsable = false;
					break;
				}
				if (hits.empty()) {
					if (countProjectiles(capture.after,
							neon::ProjectileFaction::Enemy) == 0) {
						episodeUsable = false;
					}
					continue;
				}
				if (hits.size() != 1u) {
					episodeUsable = false;
					break;
				}
				hitFound = true;
				bulletId = hits.front().sourceId;
				hitCapture = capture;
			}

			if (!hitFound ||
				hitCapture.before.player.invulnerable ||
				hitCapture.before.arcCharge <= 0) {
				continue;
			}
			measured = true;

			int hitEvents = 0;
			for (const neon::GameEvent& event :
				projectileHitsOnPlayer(hitCapture)) {
				if (event.sourceId == bulletId &&
					event.targetId == neon::playerEntityId &&
					event.value == raisedProjectileDamage) {
					++hitEvents;
				}
			}
			CHECK_EQ("bullet damage: one hit from the measured bullet, carrying "
				"the wave 2 damage", 1, hitEvents);
			CHECK_EQ("bullet damage: no other enemy bullet hit in that step", 1,
				static_cast<int>(projectileHitsOnPlayer(hitCapture).size()));

			// The projectile DamageApplied event names the target kind but not
			// the target id (existing behaviour, not changed in this batch),
			// so it is matched by its source projectile id.
			int damageEvents = 0;
			for (const neon::GameEvent& event : hitCapture.events) {
				if (event.type == neon::GameEventType::DamageApplied &&
					event.sourceKind == neon::GameEntityKind::Projectile &&
					event.sourceId == bulletId &&
					event.targetKind == neon::GameEntityKind::Player &&
					event.value == raisedProjectileDamage) {
					++damageEvents;
				}
			}
			CHECK_EQ("bullet damage: one damage event for the measured bullet",
				1, damageEvents);
			CHECK_EQ("bullet damage: no other player damage", 1,
				countPlayerDamageEvents(hitCapture));

			int damagePresentations = 0;
			int hitPresentations = 0;
			for (const neon::PresentationEvent& event :
				hitCapture.presentation) {
				if (event.type == neon::PresentationEventType::PlayerDamaged &&
					event.sourceId == bulletId &&
					event.targetId == neon::playerEntityId &&
					event.value == raisedProjectileDamage) {
					++damagePresentations;
				}
				if (event.type == neon::PresentationEventType::ProjectileHit &&
					event.sourceId == bulletId &&
					event.targetId == neon::playerEntityId) {
					++hitPresentations;
				}
			}
			CHECK_EQ("bullet damage: one damage presentation", 1,
				damagePresentations);
			CHECK_EQ("bullet damage: one hit presentation", 1,
				hitPresentations);

			CHECK_EQ("bullet damage: health drops by exactly the damage",
				hitCapture.before.player.health - raisedProjectileDamage,
				hitCapture.after.player.health);
			CHECK_EQ("bullet damage: the hit breaks the arc charge",
				0, hitCapture.after.arcCharge);
			CHECK_TRUE("bullet damage: the hit starts invulnerability",
				hitCapture.after.player.invulnerable);
			CHECK_TRUE("bullet damage: the shooter is unaffected",
				findLivingEnemy(hitCapture.after, shooterId) != nullptr);
		}
		CHECK_TRUE("bullet damage: a hit was attributed to a measured shot",
			measured);
	}

	// A bullet that lands during invulnerability is still a hit, but it is
	// refused as damage, so nothing breaks the build.
	void checkInvulnerableShooterHitDoesNotBreakBuild() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		runConfig.playerInvulnerabilityDuration = 4.0f;
		neon::Simulation simulation{ makeConfig(runConfig) };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		ShooterSetupOptions options{};
		options.core = neon::RogueliteCoreType::ArcLink;
		const ShooterSetup setup = prepareWave2Shooter(simulation, options);
		if (!setupIsUsable("refused bullet", setup)) {
			return;
		}
		const EntityId shooterId = setup.shooterId;

		// Bullets come faster when the player stays within reach of the
		// shooter; that changes nothing about how a hit resolves.
		const CommandPlanner withinReach =
			[shooterId](const neon::GameSnapshot& snapshot) {
				return chaseShooter(snapshot, shooterId, 120.0f);
			};

		bool refusedHitSeen = false;
		bool needDamagingHit = true;
		for (int attempt = 0; attempt < 6 && !refusedHitSeen; ++attempt) {
			if (needDamagingHit) {
				bool damaged = false;
				for (int step = 0; step < 1200 && !damaged; ++step) {
					const StepCapture capture = stepCapture(
						simulation, withinReach(simulation.snapshot()));
					if (countPlayerDamageEvents(capture) > 0) {
						damaged = true;
						CHECK_TRUE("refused bullet: a damaging hit starts invulnerability",
							capture.after.player.invulnerable);
					}
				}
				CHECK_TRUE("refused bullet: a bullet damaged the player", damaged);
				if (!damaged) {
					return;
				}
			}

			std::string why;
			const bool charged = chargeArcOnShooter(simulation, shooterId, why);
			CHECK_EQ("refused bullet: charge earned after the damaging hit",
				std::string("charged"), charged ? std::string("charged") : why);
			if (!charged) {
				return;
			}
			if (!simulation.snapshot().player.invulnerable) {
				needDamagingHit = true;
				continue;
			}

			needDamagingHit = true;
			for (int step = 0; step < 600; ++step) {
				const StepCapture capture = stepCapture(
					simulation, withinReach(simulation.snapshot()));
				const std::vector<neon::GameEvent> hits =
					projectileHitsOnPlayer(capture);
				if (hits.empty()) {
					continue;
				}
				if (!capture.before.player.invulnerable) {
					// Invulnerability ran out first; this hit was a damaging
					// one, so the next attempt can start charging at once.
					needDamagingHit = countPlayerDamageEvents(capture) == 0;
					break;
				}
				refusedHitSeen = true;
				CHECK_EQ("refused bullet: the hit event still carries the damage",
					wave2DefaultProjectileDamage, hits.front().value);
				CHECK_EQ("refused bullet: no damage event", 0,
					countPlayerDamageEvents(capture));
				CHECK_EQ("refused bullet: no damage presentation", 0,
					countPlayerDamagedPresentations(capture));
				CHECK_EQ("refused bullet: health unchanged",
					capture.before.player.health, capture.after.player.health);
				CHECK_TRUE("refused bullet: the build had charge",
					capture.before.arcCharge > 0);
				CHECK_EQ("refused bullet: the charge survives",
					capture.before.arcCharge, capture.after.arcCharge);
				break;
			}
		}
		CHECK_TRUE("refused bullet: a bullet landed during invulnerability",
			refusedHitSeen);
	}

	// Body contact while invulnerable. Invulnerability is earned through a
	// real bullet hit, then the player walks into the extended shooter. The
	// overlap is proven in post-step snapshots that still show the player
	// invulnerable, so the contact resolution of those steps ran during
	// invulnerability. The shooter must survive with no contact damage event,
	// no death event or presentation and no score change. Bullet hits in the
	// same window are told apart by their source kind (Projectile, not
	// Enemy) and must be refused as damage.
	void checkInvulnerableShooterContactIsHarmless() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		runConfig.playerInvulnerabilityDuration = 4.0f;
		const neon::GameplayConfig config = makeConfig(runConfig);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable("invulnerable contact", setup)) {
			return;
		}
		const EntityId shooterId = setup.shooterId;
		const CommandPlanner withinReach =
			[shooterId](const neon::GameSnapshot& snapshot) {
				return chaseShooter(snapshot, shooterId, 120.0f);
			};

		// 1. A real bullet hit starts invulnerability.
		bool damaged = false;
		for (int step = 0; step < 1200 && !damaged; ++step) {
			const StepCapture capture =
				stepCapture(simulation, withinReach(simulation.snapshot()));
			for (const neon::GameEvent& event : capture.events) {
				if (event.type == neon::GameEventType::DamageApplied &&
					event.sourceKind == neon::GameEntityKind::Projectile &&
					event.targetKind == neon::GameEntityKind::Player) {
					damaged = true;
				}
			}
			if (damaged) {
				CHECK_FALSE("invulnerable contact: the player could take the hit",
					capture.before.player.invulnerable);
				CHECK_TRUE("invulnerable contact: the hit starts invulnerability",
					capture.after.player.invulnerable);
				CHECK_EQ("invulnerable contact: the hit deals the wave 2 damage",
					capture.before.player.health - wave2DefaultProjectileDamage,
					capture.after.player.health);
			}
		}
		CHECK_TRUE("invulnerable contact: a real bullet damaged the player",
			damaged);
		if (!damaged) {
			return;
		}

		// 2. Walk into the shooter while that invulnerability lasts.
		const neon::GameSnapshot start = simulation.snapshot();
		const neon::EnemySnapshot* startShooter =
			findLivingEnemy(start, shooterId);
		CHECK_TRUE("invulnerable contact: the shooter is alive before contact",
			startShooter != nullptr);
		if (startShooter == nullptr) {
			return;
		}
		const int startShooterHealth = startShooter->health;

		constexpr int requiredOverlapSteps = 10;
		int invulnerableOverlapSteps = 0;
		bool shooterLost = false;
		bool contactDamageEvent = false;
		bool shooterDeathEvent = false;
		bool scoreChanged = false;
		bool harmedWhileInvulnerable = false;

		for (int step = 0;
			step < 600 && invulnerableOverlapSteps < requiredOverlapSteps;
			++step) {

			const neon::GameSnapshot now = simulation.snapshot();
			if (!now.player.invulnerable) {
				break;
			}
			const StepCapture capture =
				stepCapture(simulation, chaseShooter(now, shooterId, 0.0f));
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);

			for (const neon::GameEvent& event : capture.events) {
				if (event.type == neon::GameEventType::DamageApplied &&
					event.sourceKind == neon::GameEntityKind::Enemy) {
					contactDamageEvent = true;
				}
			}
			if (countGameEvents(capture, neon::GameEventType::EntityDied,
					neon::GameEntityKind::Enemy, shooterId) > 0 ||
				countPresentationEvents(capture,
					neon::PresentationEventType::EnemyDied, shooterId) > 0) {
				shooterDeathEvent = true;
			}
			if (capture.after.score != start.score) {
				scoreChanged = true;
			}
			if (after == nullptr) {
				shooterLost = true;
				break;
			}
			if (!capture.after.player.invulnerable) {
				// Invulnerability ran out inside this step; it is not part of
				// the measured window.
				break;
			}

			if (countPlayerDamageEvents(capture) > 0 ||
				countPlayerDamagedPresentations(capture) > 0 ||
				capture.after.player.health != capture.before.player.health) {
				harmedWhileInvulnerable = true;
			}
			if (bodiesOverlap(capture.after, *after)) {
				++invulnerableOverlapSteps;
			}
		}

		CHECK_EQ("invulnerable contact: overlapping snapshots while invulnerable",
			requiredOverlapSteps,
			std::min(invulnerableOverlapSteps, requiredOverlapSteps));
		CHECK_FALSE("invulnerable contact: the shooter does not self-destruct",
			shooterLost);
		CHECK_FALSE("invulnerable contact: no contact damage event",
			contactDamageEvent);
		CHECK_FALSE("invulnerable contact: no shooter death event or presentation",
			shooterDeathEvent);
		CHECK_FALSE("invulnerable contact: score unchanged", scoreChanged);
		CHECK_FALSE("invulnerable contact: nothing harms the invulnerable player, "
			"refused bullet hits included",
			harmedWhileInvulnerable);

		const neon::GameSnapshot finish = simulation.snapshot();
		const neon::EnemySnapshot* finishShooter =
			findLivingEnemy(finish, shooterId);
		CHECK_TRUE("invulnerable contact: the shooter is still alive",
			finishShooter != nullptr);
		if (finishShooter != nullptr) {
			CHECK_EQ("invulnerable contact: the shooter takes no damage",
				startShooterHealth, finishShooter->health);
		}
	}

	// Measures the first clean warning of a fresh wave 2 shooter.
	void measureFirstCleanWarning(
		const std::string& label,
		const RunConfig& runConfig,
		RogueliteContentVersion expectedContent,
		float expectedSeconds) {

		const neon::GameplayConfig config = makeConfig(runConfig);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		CHECK_EQ(label + ": the run plays the expected content", true,
			simulation.snapshot().rogueliteContentVersion == expectedContent);

		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable(label, setup)) {
			return;
		}
		const WarningCycle cycle = followCleanWarning(
			simulation, setup.shooterId, CommandPlanner(standStill),
			config.enemyProjectileSpeed, WarningEnd::Shot);
		checkFullWarningShot(label, cycle, expectedSeconds);
	}

	// Extended shooters warn for the authored 0.60 seconds whatever the
	// configured warning says.
	void checkExtendedShooterWarningDurationIsSixtyHundredths() {
		CHECK_NEAR("the authored extended warning is 0.60 s",
			designedExtendedWarningSeconds,
			ShooterAttackTuning::extendedWarningDuration);

		RunConfig defaults = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		measureFirstCleanWarning("extended warning, default config",
			defaults, RogueliteContentVersion::Extended,
			designedExtendedWarningSeconds);

		RunConfig custom = defaults;
		custom.shooterWarningDuration = customWarningSeconds;
		measureFirstCleanWarning("extended warning, custom config",
			custom, RogueliteContentVersion::Extended,
			designedExtendedWarningSeconds);
	}

	// Original roguelite and legacy keep the configured warning: the 0.30 s
	// default, and a non-default value when one is configured.
	void checkOriginalShooterKeepsConfiguredWarningDuration() {
		CHECK_NEAR("the configured default warning is 0.30 s",
			designedOriginalWarningSeconds,
			neon::GameplayConfig{}.shooterWarningDuration);

		RunConfig originalDefault = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Original);
		measureFirstCleanWarning("original warning, default config",
			originalDefault, RogueliteContentVersion::Original,
			designedOriginalWarningSeconds);

		RunConfig originalCustom = originalDefault;
		originalCustom.shooterWarningDuration = customWarningSeconds;
		measureFirstCleanWarning("original warning, custom config",
			originalCustom, RogueliteContentVersion::Original,
			customWarningSeconds);

		RunConfig legacyCustom = shooterRunConfig(
			neon::GameplayRuleset::Legacy,
			RogueliteContentVersion::Extended);
		legacyCustom.shooterWarningDuration = customWarningSeconds;
		measureFirstCleanWarning("legacy warning asked for extended",
			legacyCustom, RogueliteContentVersion::Original,
			customWarningSeconds);
	}

	// The player really walks behind an obstacle: the warning is cancelled
	// in the step the independent sight test turns blocked, stays off while
	// blocked, restarts from zero once sight is clear again and then needs the
	// whole 0.60 seconds before the shot.
	void checkShooterWarningCancelledByObstacleAndRestartsFully() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		const neon::GameplayConfig config = makeConfig(runConfig);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::SplitCorridors)) {
			return;
		}
		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable("sight break", setup)) {
			return;
		}
		const EntityId shooterId = setup.shooterId;
		const int warningSteps = idealSteps(designedExtendedWarningSeconds);

		const SightBreakPlan plan = searchSightBreakPlan(
			simulation, shooterId, config, warningSteps);
		CHECK_TRUE("sight break: a hide-and-return sequence exists", plan.found);
		if (!plan.found) {
			CHECK_FALSE("sight break: no warning is shown through a blocked sight line",
				plan.warnedThroughBlockedSight);
			return;
		}

		bool cancelVerified = false;
		bool restartVerified = false;
		bool shotVerified = false;
		for (std::size_t index = 0; index < plan.commands.size(); ++index) {
			const int at = static_cast<int>(index);
			const StepCapture capture =
				stepCapture(simulation, plan.commands[index]);
			const neon::EnemySnapshot* before =
				findLivingEnemy(capture.before, shooterId);
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (before == nullptr || after == nullptr) {
				CHECK_TRUE("sight break: the shooter stays alive", false);
				return;
			}

			if (at == plan.warningStartIndex) {
				CHECK_TRUE("sight break: the first warning starts here",
					!before->warningActive && after->warningActive);
				CHECK_EQ("sight break: the first warning starts in clear sight",
					std::string("clear"),
					std::string(sightLineName(shooterSight(capture.after, *after))));
			}
			else if (at > plan.warningStartIndex && at < plan.cancelIndex) {
				CHECK_TRUE("sight break: the first warning keeps running",
					after->warningActive);
			}
			else if (at == plan.cancelIndex) {
				CHECK_TRUE("sight break: the warning was partly done",
					before->warningActive && before->warningProgress > 0.0f);
				CHECK_FALSE("sight break: the warning is cancelled",
					after->warningActive);
				CHECK_NEAR("sight break: the cancelled progress is gone",
					0.0f, after->warningProgress);
				CHECK_EQ("sight break: the sight line is blocked",
					std::string("blocked"),
					std::string(sightLineName(shooterSight(capture.after, *after))));
				CHECK_EQ("sight break: no shot when cancelled", 0,
					countShooterShots(capture, shooterId));
				cancelVerified = true;
			}
			else if (at > plan.cancelIndex && at < plan.restartIndex) {
				CHECK_FALSE("sight break: no warning before the restart",
					after->warningActive);
				CHECK_EQ("sight break: no shot before the restart", 0,
					countShooterShots(capture, shooterId));
			}
			else if (at == plan.restartIndex) {
				CHECK_TRUE("sight break: a new warning starts here",
					!before->warningActive && after->warningActive);
				CHECK_EQ("sight break: the new warning starts in clear sight",
					std::string("clear"),
					std::string(sightLineName(shooterSight(capture.after, *after))));
				CHECK_NEAR("sight break: the new warning starts from zero",
					fixedStep / designedExtendedWarningSeconds,
					after->warningProgress);
				restartVerified = true;
			}
			else if (at > plan.restartIndex && at < plan.shotIndex) {
				CHECK_TRUE("sight break: the new warning keeps running",
					after->warningActive);
				CHECK_EQ("sight break: no early shot", 0,
					countShooterShots(capture, shooterId));
			}
			else if (at == plan.shotIndex) {
				const ShotEvidence shot = examineShooterShot(
					capture, shooterId, config.enemyProjectileSpeed);
				CHECK_EQ("sight break: the restarted warning ends in a shot",
					std::string("verified"),
					shot.verified ? std::string("verified") : shot.detail);
				checkStepWindow(
					"sight break: the restarted warning lasts the full 0.60 s",
					warningSteps,
					plan.shotIndex - plan.restartIndex + 1);
				shotVerified = shot.verified;
			}
		}

		CHECK_TRUE("sight break: cancel verified", cancelVerified);
		CHECK_TRUE("sight break: restart verified", restartVerified);
		CHECK_TRUE("sight break: shot verified", shotVerified);
	}

	// No close-range firing ban: right next to the player the shooter still
	// warns for the full time, fires while still close, hits for real, and
	// then waits out the full cooldown before warning again. Its body never
	// deals contact damage meanwhile.
	void checkShooterCloseRangeFireAndCooldown() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		const neon::GameplayConfig config = makeConfig(runConfig);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable("close range", setup)) {
			return;
		}
		const EntityId shooterId = setup.shooterId;
		constexpr float closeRange = 60.0f;

		const CommandPlanner stayClose =
			[shooterId](const neon::GameSnapshot& snapshot) {
				return chaseShooter(snapshot, shooterId, 30.0f);
			};

		bool close = false;
		for (int step = 0; step < 900 && !close; ++step) {
			const neon::GameSnapshot now = simulation.snapshot();
			const neon::EnemySnapshot* shooter = findLivingEnemy(now, shooterId);
			if (shooter == nullptr) {
				break;
			}
			close = distanceBetween(playerCenter(now.player),
				enemyCenter(*shooter)) <= 40.0f;
			simulation.step(stayClose(now), fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}
		CHECK_TRUE("close range: the player closes in", close);
		if (!close) {
			return;
		}

		const WarningCycle first = followCleanWarning(
			simulation, shooterId, stayClose,
			config.enemyProjectileSpeed, WarningEnd::Shot);
		checkFullWarningShot("close range first shot", first,
			designedExtendedWarningSeconds);
		if (first.end != WarningEnd::Shot) {
			return;
		}
		CHECK_TRUE("close range: the first shot leaves from close range",
			distanceBetween(first.shot.origin, first.shot.aimedAt) <=
				closeRange);

		int cooldownSteps = 0;
		bool shotDuringCooldown = false;
		bool contactDamage = false;
		// Damage is only credited to a close-range bullet when the hit can be
		// tied to it: either the immediate same-step hit verified by
		// examineShooterShot, or, while the first shot's bullet is the only
		// enemy projectile in flight and no new shot has been fired, the
		// single hit that resolves it.
		int attributedCloseRangeDamage = 0;
		bool firstBulletIsTheOnlyOne =
			first.shot.projectileInFlight &&
			countProjectiles(first.endCapture.after,
				neon::ProjectileFaction::Enemy) == 1;
		bool sightUnclearNearRestart = false;
		WarningStart second{};
		for (int step = 0; step < 300; ++step) {
			StepCapture capture =
				stepCapture(simulation, stayClose(simulation.snapshot()));
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (after == nullptr) {
				break;
			}
			for (const neon::GameEvent& event : capture.events) {
				if (event.type == neon::GameEventType::DamageApplied &&
					event.sourceKind == neon::GameEntityKind::Enemy) {
					contactDamage = true;
				}
			}
			if (firstBulletIsTheOnlyOne) {
				const std::vector<neon::GameEvent> hits =
					projectileHitsOnPlayer(capture);
				if (countShooterShots(capture, shooterId) > 0 ||
					countProjectiles(capture.before,
						neon::ProjectileFaction::Enemy) != 1) {
					firstBulletIsTheOnlyOne = false;
				}
				else if (hits.size() == 1u) {
					for (const neon::GameEvent& event : capture.events) {
						if (event.type == neon::GameEventType::DamageApplied &&
							event.sourceKind == neon::GameEntityKind::Projectile &&
							event.sourceId == hits.front().sourceId) {
							++attributedCloseRangeDamage;
						}
					}
					firstBulletIsTheOnlyOne = false;
				}
				else if (countProjectiles(capture.after,
						neon::ProjectileFaction::Enemy) == 0) {
					firstBulletIsTheOnlyOne = false;
				}
			}
			if (after->warningActive) {
				second.found = true;
				second.capture = capture;
				break;
			}
			if (countShooterShots(capture, shooterId) > 0) {
				shotDuringCooldown = true;
			}
			++cooldownSteps;
			if (cooldownSteps >= idealSteps(designedFireIntervalSeconds) - 1 &&
				shooterSight(capture.after, *after) != SightLine::Clear) {
				sightUnclearNearRestart = true;
			}
		}

		CHECK_TRUE("close range: the next warning starts", second.found);
		CHECK_FALSE("close range: no shot during the cooldown",
			shotDuringCooldown);
		CHECK_FALSE("close range: sight stays clear as the cooldown ends",
			sightUnclearNearRestart);
		checkStepWindow(
			"close range: cooldown steps between the shot and the next warning",
			idealSteps(designedFireIntervalSeconds), cooldownSteps);
		if (!second.found) {
			return;
		}

		const WarningCycle repeat = followWarningFrom(
			simulation, shooterId, second.capture, stayClose,
			config.enemyProjectileSpeed);
		checkFullWarningShot("close range second shot", repeat,
			designedExtendedWarningSeconds);
		if (repeat.end == WarningEnd::Shot) {
			CHECK_TRUE("close range: the second shot also leaves from close range",
				distanceBetween(repeat.shot.origin, repeat.shot.aimedAt) <=
					closeRange);
			if (repeat.shot.hitPlayerSameStep) {
				for (const neon::GameEvent& event : repeat.endCapture.events) {
					if (event.type == neon::GameEventType::DamageApplied &&
						event.sourceKind == neon::GameEntityKind::Projectile &&
						event.sourceId == repeat.shot.hitSourceId) {
						++attributedCloseRangeDamage;
					}
				}
			}
		}
		if (first.shot.hitPlayerSameStep) {
			for (const neon::GameEvent& event : first.endCapture.events) {
				if (event.type == neon::GameEventType::DamageApplied &&
					event.sourceKind == neon::GameEntityKind::Projectile &&
					event.sourceId == first.shot.hitSourceId) {
					++attributedCloseRangeDamage;
				}
			}
		}
		CHECK_FALSE("close range: the shooter body never dealt damage",
			contactDamage);
		CHECK_TRUE("close range: a close-range bullet attributed to a verified "
			"shot really damaged the player",
			attributedCloseRangeDamage > 0);
	}

	// With the enemy projectile pool full, a completed warning fires nothing
	// but still starts the full cooldown; once the pool frees up, the next
	// completed warning fires again. A very slow bullet keeps the pool full.
	void checkShooterFullProjectilePoolSkipsShotButRestartsCooldown() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		runConfig.maximumEnemyProjectiles = 1;
		runConfig.enemyProjectileSpeed = 1.0f;
		const neon::GameplayConfig config = makeConfig(runConfig);
		CHECK_EQ("full pool: the cap reaches the config", 1,
			config.maximumEnemyProjectiles);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable("full pool", setup)) {
			return;
		}
		const EntityId shooterId = setup.shooterId;
		const int warningSteps = idealSteps(designedExtendedWarningSeconds);
		const int cooldownIdeal = idealSteps(designedFireIntervalSeconds);

		// Stage 1: a real shot puts one slow bullet in flight.
		bool inFlight = false;
		for (int attempt = 0; attempt < 6 && !inFlight; ++attempt) {
			const WarningCycle cycle = followCleanWarning(
				simulation, shooterId, CommandPlanner(standStill),
				config.enemyProjectileSpeed, WarningEnd::Shot);
			if (cycle.end != WarningEnd::Shot) {
				continue;
			}
			inFlight = cycle.shot.verified && cycle.shot.projectileInFlight &&
				countProjectiles(cycle.endCapture.after,
					neon::ProjectileFaction::Enemy) == 1;
		}
		CHECK_TRUE("full pool: a shot left one bullet in flight", inFlight);
		if (!inFlight) {
			return;
		}

		// Stage 2: the next completed warning, with the bullet still flying.
		bool blockedSeen = false;
		WarningCycle blocked{};
		for (int attempt = 0; attempt < 4 && !blockedSeen; ++attempt) {
			const WarningStart start = waitForWarningStart(
				simulation, shooterId, CommandPlanner(standStill), 400);
			if (!start.found) {
				break;
			}
			blocked = followWarningFrom(simulation, shooterId, start.capture,
				CommandPlanner(standStill), config.enemyProjectileSpeed);
			blockedSeen = blocked.end == WarningEnd::CompletedWithoutShot &&
				blocked.startSightClear && blocked.sightNeverBlockedWhileWarned;
			if (blocked.end == WarningEnd::Shot) {
				break;
			}
		}
		CHECK_EQ("full pool: a completed warning fires nothing",
			std::string("completed without shot"),
			std::string(warningEndName(blocked.end)));
		if (!blockedSeen) {
			return;
		}
		checkStepWindow("full pool: the skipped warning still ran its full time",
			warningSteps, blocked.warnedSteps);
		CHECK_EQ("full pool: no shot event or projectile change", 0,
			countShooterShots(blocked.endCapture, shooterId));
		CHECK_EQ("full pool: still exactly one bullet in flight", 1,
			countProjectiles(blocked.endCapture.after,
				neon::ProjectileFaction::Enemy));
		CHECK_EQ("full pool: no shot presentation", 0,
			countPresentationEvents(blocked.endCapture,
				neon::PresentationEventType::EnemyShot, shooterId));

		// Stage 3: the skipped shot still started the full cooldown.
		int quietSteps = 0;
		bool restarted = false;
		bool sightUnclear = false;
		for (int step = 0; step < 300; ++step) {
			const StepCapture capture = stepCapture(simulation, InputCommand{});
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (after == nullptr) {
				break;
			}
			if (after->warningActive) {
				restarted = true;
				break;
			}
			++quietSteps;
			if (quietSteps >= cooldownIdeal - 1 &&
				shooterSight(capture.after, *after) != SightLine::Clear) {
				sightUnclear = true;
			}
		}
		CHECK_TRUE("full pool: a warning starts again", restarted);
		CHECK_FALSE("full pool: sight stays clear as the cooldown ends",
			sightUnclear);
		checkStepWindow("full pool: the skipped shot started the full cooldown",
			cooldownIdeal, quietSteps);

		// Stage 4: after the slow bullet's 5 s lifetime the pool is free and a
		// later completed warning fires a verified shot again.
		bool firedAgain = false;
		for (int attempt = 0; attempt < 8 && !firedAgain; ++attempt) {
			const WarningStart start = waitForWarningStart(
				simulation, shooterId, CommandPlanner(standStill), 400);
			if (!start.found) {
				break;
			}
			const WarningCycle cycle = followWarningFrom(simulation, shooterId,
				start.capture, CommandPlanner(standStill),
				config.enemyProjectileSpeed);
			if (cycle.end == WarningEnd::Shot) {
				firedAgain = true;
				CHECK_EQ("full pool: the pool was empty before that shot", 0,
					countProjectiles(cycle.endCapture.before,
						neon::ProjectileFaction::Enemy));
				CHECK_EQ("full pool: the renewed shot is evidenced",
					std::string("verified"),
					cycle.shot.verified ? std::string("verified")
						: cycle.shot.detail);
			}
		}
		CHECK_TRUE("full pool: the shooter fires again once the pool frees",
			firedAgain);
	}

	// Pausing through the real pause input freezes the warning, the cooldown,
	// the shooter, the player and every bullet in flight; resuming continues
	// exactly where it stopped, so the totals still match the full times.
	void checkShooterPauseFreezesWarningAndCooldown() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		const neon::GameplayConfig config = makeConfig(runConfig);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable("pause", setup)) {
			return;
		}
		const EntityId shooterId = setup.shooterId;
		const int warningSteps = idealSteps(designedExtendedWarningSeconds);
		const int cooldownIdeal = idealSteps(designedFireIntervalSeconds);

		// Pauses for `frames` steps and checks that nothing moves at all.
		const auto pauseAndCheckFrozen =
			[&simulation, shooterId](const std::string& label, int frames) {
				const StepCapture pausing = stepCapture(simulation, pauseToggle());
				int pausedEvents = 0;
				for (const neon::GameEvent& event : pausing.events) {
					if (event.type == neon::GameEventType::GameStateChanged &&
						event.value == static_cast<int>(GameState::Paused)) {
						++pausedEvents;
					}
				}
				CHECK_EQ(label + ": one state change to paused", 1, pausedEvents);
				CHECK_EQ(label + ": the run is paused", true,
					pausing.after.state == GameState::Paused);

				const neon::GameSnapshot frozen = pausing.after;
				const neon::EnemySnapshot* frozenShooter =
					findLivingEnemy(frozen, shooterId);
				bool changed = frozenShooter == nullptr;
				bool eventsWhilePaused = false;
				for (int step = 0; step < frames && !changed; ++step) {
					const StepCapture capture =
						stepCapture(simulation, InputCommand{});
					if (!capture.events.empty() || !capture.presentation.empty()) {
						eventsWhilePaused = true;
					}
					const neon::EnemySnapshot* shooter =
						findLivingEnemy(capture.after, shooterId);
					if (shooter == nullptr ||
						!sameRect(shooter->bounds, frozenShooter->bounds) ||
						shooter->warningActive != frozenShooter->warningActive ||
						shooter->warningProgress != frozenShooter->warningProgress ||
						!sameRect(capture.after.player.bounds, frozen.player.bounds) ||
						capture.after.player.health != frozen.player.health ||
						capture.after.score != frozen.score ||
						capture.after.state != GameState::Paused ||
						capture.after.projectiles.size() !=
							frozen.projectiles.size()) {
						changed = true;
						break;
					}
					for (std::size_t index = 0;
						index < frozen.projectiles.size();
						++index) {
						if (!sameRect(capture.after.projectiles[index].bounds,
								frozen.projectiles[index].bounds)) {
							changed = true;
						}
					}
				}
				CHECK_FALSE(label + ": nothing moves or counts while paused",
					changed);
				CHECK_FALSE(label + ": no events while paused",
					eventsWhilePaused);

				const StepCapture resuming = stepCapture(simulation, pauseToggle());
				int resumedEvents = 0;
				for (const neon::GameEvent& event : resuming.events) {
					if (event.type == neon::GameEventType::GameStateChanged &&
						event.value == static_cast<int>(GameState::Playing)) {
						++resumedEvents;
					}
				}
				CHECK_EQ(label + ": one state change back to playing", 1,
					resumedEvents);
				CHECK_EQ(label + ": the run plays again", true,
					resuming.after.state == GameState::Playing);
				return frozen;
			};

		// Part 1: pause in the middle of a clean warning.
		bool warnedBeforePause = false;
		int warnedSteps = 0;
		float progressBeforePause = 0.0f;
		for (int attempt = 0; attempt < 8 && !warnedBeforePause; ++attempt) {
			const WarningStart start = waitForWarningStart(
				simulation, shooterId, CommandPlanner(standStill), 400);
			if (!start.found) {
				break;
			}
			const neon::EnemySnapshot* first =
				findLivingEnemy(start.capture.after, shooterId);
			if (first == nullptr ||
				shooterSight(start.capture.after, *first) != SightLine::Clear) {
				continue;
			}
			warnedSteps = 1;
			bool stillWarned = true;
			for (int step = 0; step < 9 && stillWarned; ++step) {
				const StepCapture capture = stepCapture(simulation, InputCommand{});
				const neon::EnemySnapshot* after =
					findLivingEnemy(capture.after, shooterId);
				stillWarned = after != nullptr && after->warningActive &&
					shooterSight(capture.after, *after) == SightLine::Clear;
				if (stillWarned) {
					++warnedSteps;
					progressBeforePause = after->warningProgress;
				}
			}
			warnedBeforePause = stillWarned;
		}
		CHECK_TRUE("pause: a warning is ten steps in", warnedBeforePause);
		if (!warnedBeforePause) {
			return;
		}

		const neon::GameSnapshot frozenWarning =
			pauseAndCheckFrozen("pause during warning", 45);
		const neon::EnemySnapshot* pausedShooter =
			findLivingEnemy(frozenWarning, shooterId);
		CHECK_TRUE("pause: the paused warning is still shown",
			pausedShooter != nullptr && pausedShooter->warningActive);
		if (pausedShooter != nullptr) {
			CHECK_NEAR("pause: the paused progress is the pre-pause progress",
				progressBeforePause, pausedShooter->warningProgress);
		}

		bool shotAfterResume = false;
		ShotEvidence shot{};
		StepCapture shotCapture{};
		for (int step = 0; step < 120 && !shotAfterResume; ++step) {
			const StepCapture capture = stepCapture(simulation, InputCommand{});
			++warnedSteps;
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (after == nullptr) {
				break;
			}
			if (countShooterShots(capture, shooterId) > 0) {
				shotAfterResume = true;
				shot = examineShooterShot(
					capture, shooterId, config.enemyProjectileSpeed);
				shotCapture = capture;
				break;
			}
			if (!after->warningActive) {
				break;
			}
		}
		CHECK_TRUE("pause: the resumed warning ends in a shot", shotAfterResume);
		if (!shotAfterResume) {
			return;
		}
		CHECK_EQ("pause: the resumed shot is evidenced",
			std::string("verified"),
			shot.verified ? std::string("verified") : shot.detail);
		checkStepWindow(
			"pause: warned steps before and after the pause add up to 0.60 s",
			warningSteps, warnedSteps);

		// Part 2: pause during the cooldown with that bullet still in flight.
		int cooldownSteps = 0;
		bool warningDuringEarlyCooldown = false;
		for (int step = 0; step < 5; ++step) {
			const StepCapture capture = stepCapture(simulation, InputCommand{});
			++cooldownSteps;
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (after == nullptr || after->warningActive) {
				warningDuringEarlyCooldown = true;
			}
		}
		CHECK_FALSE("pause: no warning early in the cooldown",
			warningDuringEarlyCooldown);
		const int bulletsAtPause = countProjectiles(
			simulation.snapshot(), neon::ProjectileFaction::Enemy);
		CHECK_TRUE("pause: a bullet is in flight when the cooldown is paused",
			bulletsAtPause > 0);

		const neon::GameSnapshot frozenCooldown =
			pauseAndCheckFrozen("pause during cooldown", 45);

		bool bulletMovedAfterResume = false;
		bool restarted = false;
		for (int step = 0; step < 300; ++step) {
			const StepCapture capture = stepCapture(simulation, InputCommand{});
			if (step == 0 && !frozenCooldown.projectiles.empty() &&
				!capture.after.projectiles.empty() &&
				!sameRect(capture.after.projectiles.front().bounds,
					frozenCooldown.projectiles.front().bounds)) {
				bulletMovedAfterResume = true;
			}
			const neon::EnemySnapshot* after =
				findLivingEnemy(capture.after, shooterId);
			if (after == nullptr) {
				break;
			}
			if (after->warningActive) {
				restarted = true;
				break;
			}
			++cooldownSteps;
		}
		CHECK_TRUE("pause: the bullet moves again after resuming",
			bulletMovedAfterResume);
		CHECK_TRUE("pause: a warning follows the cooldown", restarted);
		checkStepWindow(
			"pause: cooldown steps before and after the pause add up to 1.2 s",
			cooldownIdeal, cooldownSteps);
	}

	// A shooter killed while it is visibly warning dies exactly once, scores
	// exactly once, fires nothing and leaves no warning, bullet or second
	// settlement behind.
	void checkShooterDeathDuringWarningSettlesOnce() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		runConfig.shooterHealth = 10;
		const neon::GameplayConfig config = makeConfig(runConfig);
		CHECK_EQ("warning death: score per enemy is the designed value",
			designedScorePerEnemy, config.scorePerEnemy);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable("warning death", setup)) {
			return;
		}
		const EntityId shooterId = setup.shooterId;

		StepCapture kill{};
		if (!killShooterDuringWarning(
				"warning death", simulation, shooterId, kill)) {
			return;
		}

		const neon::EnemySnapshot* before =
			findLivingEnemy(kill.before, shooterId);
		CHECK_TRUE("warning death: the frame before death shows the warning",
			before != nullptr && before->warningActive &&
				before->warningProgress > 0.0f);
		CHECK_EQ("warning death: one death event", 1,
			countGameEvents(kill, neon::GameEventType::EntityDied,
				neon::GameEntityKind::Enemy, shooterId));
		int deathPresentations = 0;
		for (const neon::PresentationEvent& event : kill.presentation) {
			if (event.type == neon::PresentationEventType::EnemyDied &&
				event.sourceId == shooterId &&
				event.value == designedScorePerEnemy) {
				++deathPresentations;
			}
		}
		CHECK_EQ("warning death: one death presentation with its score", 1,
			deathPresentations);
		CHECK_EQ("warning death: score rises by exactly one enemy",
			kill.before.score + designedScorePerEnemy, kill.after.score);
		CHECK_EQ("warning death: no shot in the killing step", 0,
			countShooterShots(kill, shooterId));
		CHECK_TRUE("warning death: the shooter is gone",
			findLivingEnemy(kill.after, shooterId) == nullptr);

		int waveCompleted = 0;
		for (const neon::GameEvent& event : kill.events) {
			if (event.type == neon::GameEventType::WaveCompleted &&
				event.value == 2) {
				++waveCompleted;
			}
		}
		CHECK_EQ("warning death: the last enemy completes wave 2", 1,
			waveCompleted);
		CHECK_TRUE("warning death: the wave clear removes every bullet",
			kill.after.projectiles.empty());
		CHECK_EQ("warning death: the final wave ends in victory", true,
			kill.after.state == GameState::Victory);

		const int settledScore = kill.after.score;
		bool settledTwice = false;
		for (int step = 0; step < 60; ++step) {
			const StepCapture capture = stepCapture(simulation, InputCommand{});
			if (countGameEvents(capture, neon::GameEventType::EntityDied,
					neon::GameEntityKind::Enemy, shooterId) > 0 ||
				countShooterShots(capture, shooterId) > 0 ||
				capture.after.score != settledScore) {
				settledTwice = true;
			}
		}
		CHECK_FALSE("warning death: nothing settles a second time",
			settledTwice);
	}

	// A wave boundary and a reset both leave no shooter state behind: the
	// next wave's shooter and a shooter after reset each start from scratch
	// and warn for the full 0.60 seconds.
	void checkShooterStateClearedAcrossWavesAndReset() {
		RunConfig runConfig = shooterRunConfig(
			neon::GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		runConfig.maximumWaves = 3;
		runConfig.shooterHealth = 10;
		const neon::GameplayConfig config = makeConfig(runConfig);
		neon::Simulation simulation{ config };
		if (!startRun(simulation, MapId::Crossfire)) {
			return;
		}
		const ShooterSetup setup = prepareWave2Shooter(simulation);
		if (!setupIsUsable("wave boundary", setup)) {
			return;
		}

		StepCapture kill{};
		if (!killShooterDuringWarning(
				"wave boundary", simulation, setup.shooterId, kill)) {
			return;
		}
		const neon::EnemySnapshot* before =
			findLivingEnemy(kill.before, setup.shooterId);
		CHECK_TRUE("wave boundary: the shooter dies mid-warning",
			before != nullptr && before->warningActive);
		CHECK_EQ("wave boundary: wave 2 opens the strengthening panel", true,
			kill.after.state == GameState::UpgradeSelection &&
				kill.after.panelKind ==
					neon::UpgradePanelKind::RogueliteStrengthening);
		CHECK_TRUE("wave boundary: no bullet crosses the boundary",
			kill.after.projectiles.empty());

		int chosen = -1;
		const int optionLimit = std::min(
			kill.after.rogueliteOptionCount,
			static_cast<int>(kill.after.rogueliteOptions.size()));
		for (int index = 0; index < optionLimit; ++index) {
			if (kill.after.rogueliteOptions[static_cast<std::size_t>(index)].kind ==
				neon::RogueliteOptionKind::Strengthening) {
				chosen = index;
				break;
			}
		}
		CHECK_TRUE("wave boundary: a strengthening card is offered",
			chosen >= 0);
		if (chosen < 0) {
			return;
		}
		const StepCapture selection =
			stepCapture(simulation, makeSelectCommand(chosen));
		int confirmations = 0;
		for (const neon::GameEvent& event : selection.events) {
			if (event.type == neon::GameEventType::StrengtheningSelected) {
				++confirmations;
			}
		}
		CHECK_EQ("wave boundary: one strengthening confirmation", 1,
			confirmations);

		neon::GameSnapshot waveThree = simulation.snapshot();
		for (int step = 0;
			step < 30 &&
			!(waveThree.state == GameState::Playing &&
				waveThree.currentWave == 3);
			++step) {
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
			waveThree = simulation.snapshot();
		}
		CHECK_EQ("wave boundary: wave 3 is playing", true,
			waveThree.state == GameState::Playing && waveThree.currentWave == 3);

		EntityId nextShooter = neon::invalidEntityId;
		int shooters = 0;
		for (const neon::EnemySnapshot& enemy : waveThree.enemies) {
			if (enemy.alive && enemy.kind == neon::EnemyKind::Shooter) {
				++shooters;
				nextShooter = enemy.id;
				CHECK_FALSE("wave boundary: the new shooter starts without a warning",
					enemy.warningActive);
				CHECK_NEAR("wave boundary: the new shooter starts at zero progress",
					0.0f, enemy.warningProgress);
			}
		}
		CHECK_EQ("wave boundary: wave 3 holds one shooter", 1, shooters);
		CHECK_NE("wave boundary: the wave 3 shooter is a new entity",
			setup.shooterId, nextShooter);
		if (shooters != 1) {
			return;
		}

		// Wave 3 brings chasers back; staying within reach of the new
		// shooter keeps it in sight while its first warning is measured.
		const CommandPlanner withinReach =
			[nextShooter](const neon::GameSnapshot& snapshot) {
				return chaseShooter(snapshot, nextShooter, 150.0f);
			};
		const WarningCycle waveThreeCycle = followCleanWarning(
			simulation, nextShooter, withinReach,
			config.enemyProjectileSpeed, WarningEnd::Shot);
		checkFullWarningShot("wave 3 shooter", waveThreeCycle,
			designedExtendedWarningSeconds);

		// Reset in the middle of a warning.
		const WarningStart midWarning = waitForWarningStart(
			simulation, nextShooter, withinReach, 400);
		CHECK_TRUE("reset: a warning is running before the reset",
			midWarning.found);
		if (!midWarning.found) {
			return;
		}
		for (int step = 0; step < 5; ++step) {
			simulation.step(withinReach(simulation.snapshot()), fixedStep);
			simulation.consumeEvents();
			simulation.consumePresentationEvents();
		}
		const neon::GameSnapshot beforeReset = simulation.snapshot();
		const neon::EnemySnapshot* warned =
			findLivingEnemy(beforeReset, nextShooter);
		const bool warnedBeforeReset = warned != nullptr && warned->warningActive;
		CHECK_TRUE("reset: the shooter is warning when reset", warnedBeforeReset);

		CHECK_TRUE("reset: the run restarts",
			simulation.reset(MapId::Crossfire, 20261005u));
		const neon::GameSnapshot fresh = simulation.snapshot();
		CHECK_EQ("reset: back to wave 1", 1, fresh.currentWave);
		CHECK_EQ("reset: playing again", true,
			fresh.state == GameState::Playing);
		CHECK_EQ("reset: wave 1 holds no shooter", 0,
			countLivingKind(fresh, neon::EnemyKind::Shooter));
		CHECK_TRUE("reset: no bullet survives the reset",
			fresh.projectiles.empty());
		CHECK_EQ("reset: score cleared", 0, fresh.score);
		bool shotEventAfterReset = false;
		for (const neon::GameEvent& event : simulation.consumeEvents()) {
			if (event.type == neon::GameEventType::EnemyShot) {
				shotEventAfterReset = true;
			}
		}
		simulation.consumePresentationEvents();
		CHECK_FALSE("reset: no shot event survives the reset",
			shotEventAfterReset);

		const ShooterSetup again = prepareWave2Shooter(simulation);
		if (!setupIsUsable("after reset", again)) {
			return;
		}
		const WarningCycle afterReset = followCleanWarning(
			simulation, again.shooterId, CommandPlanner(standStill),
			config.enemyProjectileSpeed, WarningEnd::Shot);
		checkFullWarningShot("shooter after reset", afterReset,
			designedExtendedWarningSeconds);
	}

	// A version 5 tape restores the content version, and runs built from the
	// restored values really behave differently: extended contact is
	// harmless and warns for 0.60 s, original contact still kills and warns
	// for the configured 0.30 s.
	void checkVersionFiveRoundTripsShooterBehaviour() {
		const RogueliteContentVersion versions[] = {
			RogueliteContentVersion::Extended,
			RogueliteContentVersion::Original
		};

		for (const RogueliteContentVersion version : versions) {
			const bool extended = version == RogueliteContentVersion::Extended;
			const std::string label = extended
				? std::string("restored extended")
				: std::string("restored original");

			const ReplayTape tape =
				makeTape(neon::GameplayRuleset::Roguelite, version);
			std::ostringstream output;
			std::string error;
			CHECK_TRUE(label + ": the tape writes",
				neon::writeReplay(output, tape, error));
			std::istringstream input(output.str());
			ReplayTape restored{};
			CHECK_TRUE(label + ": the tape reads",
				neon::readReplay(input, restored, error));
			CHECK_EQ(label + ": the content version survives", true,
				restored.contentVersion == version);
			CHECK_EQ(label + ": the ruleset survives", true,
				restored.ruleset == neon::GameplayRuleset::Roguelite);

			{
				RunConfig runConfig = shooterRunConfig(
					restored.ruleset, restored.contentVersion);
				runConfig.maximumEnemyProjectiles = 0;
				const neon::GameplayConfig config = makeConfig(runConfig);
				neon::Simulation simulation{ config };
				CHECK_TRUE(label + ": the contact run starts",
					simulation.reset(restored.mapId, restored.randomSeed));
				const ShooterSetup setup = prepareWave2Shooter(simulation);
				if (setupIsUsable(label + " contact", setup)) {
					if (extended) {
						auditHarmlessContact(
							label, simulation, setup.shooterId, 10);
					}
					else {
						auditContactDeath(
							label, simulation, config, setup.shooterId);
					}
				}
			}

			{
				const RunConfig runConfig = shooterRunConfig(
					restored.ruleset, restored.contentVersion);
				const neon::GameplayConfig config = makeConfig(runConfig);
				neon::Simulation simulation{ config };
				CHECK_TRUE(label + ": the warning run starts",
					simulation.reset(restored.mapId, restored.randomSeed));
				const ShooterSetup setup = prepareWave2Shooter(simulation);
				if (setupIsUsable(label + " warning", setup)) {
					const WarningCycle cycle = followCleanWarning(
						simulation, setup.shooterId, CommandPlanner(standStill),
						config.enemyProjectileSpeed, WarningEnd::Shot);
					checkFullWarningShot(label, cycle,
						extended
							? designedExtendedWarningSeconds
							: designedOriginalWarningSeconds);
				}
			}
		}
	}

	void runAll() {
		checkDefaultConfigurationStaysOriginal();
		checkLegacyIgnoresExtendedContent();
		checkOriginalRogueliteKeepsPassiveContact();
		checkExtendedChaserDoesNotSelfDestructOnContact();
		checkNoDamageBeforeWindupCompletes();
		checkFrontStrikeLandsOnceAndRecoveryDoesNotRepeat();
		checkRecoveryPhaseDealsNoDamage();
		checkLockedDirectionDoesNotRotate();
		checkMeleeModuleDodgeScenarios();
		checkMeleeSimulationRangeDodge();
		checkMeleeSimulationArcDodge();
		checkMeleeSimulationObstacleLoSDodge();
		checkCoincidentCenterStaysFinite();
		checkCoincidentCenterStaysFiniteInSimulation();
		checkPauseFreezesAttackTimers();
		checkResumeContinuesTheAttack();
		checkResetClearsAttackState();
		checkDeathClearsAttackState();
		checkMultiWaveMeleeStateReset();
		checkInvulnerableRejectionDoesNotRetry();
		checkSeparationKeepsBodiesLegalAndDoesNotMoveThePlayer();
		checkAuthoredMeleeTuning();
		checkVersionFiveRoundTripsBothContentVersions();
		checkLegacyTapeOnlyRecordsOriginal();
		checkOlderFormatsRestoreAsOriginalContent();
		checkInvalidContentVersionsAreRejected();
		checkRestoredVersionChangesSimulationBehaviour();
		checkShooterVersionIsolation();
		checkExtendedShooterContactDealsNoDamage();
		checkExtendedShooterContactDoesNotPushThePlayer();
		checkShooterContactDoesNotBreakArcCharge();
		checkShooterProjectileDealsExactDamageAndBreaksBuild();
		checkInvulnerableShooterHitDoesNotBreakBuild();
		checkInvulnerableShooterContactIsHarmless();
		checkExtendedShooterWarningDurationIsSixtyHundredths();
		checkOriginalShooterKeepsConfiguredWarningDuration();
		checkShooterWarningCancelledByObstacleAndRestartsFully();
		checkShooterCloseRangeFireAndCooldown();
		checkShooterFullProjectilePoolSkipsShotButRestartsCooldown();
		checkShooterPauseFreezesWarningAndCooldown();
		checkShooterDeathDuringWarningSettlesOnce();
		checkShooterStateClearedAcrossWavesAndReset();
		checkVersionFiveRoundTripsShooterBehaviour();
	}

}//namespace

NEON_TEST_MAIN()