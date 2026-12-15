// Extended roguelite content, stage 3: bounded mid-wave reinforcements and the
// shared production profile.
//
// Two kinds of cases live here.
//
// Module cases drive RogueliteReinforcementSystem directly with ordinary
// production context objects (real Enemy and Obstacle values and a real
// GameplayConfig), so blocked placement, interference and unusual step sizes
// can be arranged exactly.
//
// Simulation cases drive the real Simulation through its public interface and
// InputCommand only. Nothing writes to an enemy's health, position or state,
// and no test hook was added to the production code: every scenario is
// produced by stepping fixed-seed runs with bounded preparation.
//
// Expected values come from literal tables and independent arithmetic in this
// file. A production function is never the only source of an expectation.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "core/Collision.h"
#include "core/Enemy.h"
#include "core/GameEvent.h"
#include "core/GameplayConfig.h"
#include "core/GameplayProfile.h"
#include "core/LineOfSight.h"
#include "core/MapCatalog.h"
#include "core/Obstacle.h"
#include "core/PresentationEvent.h"
#include "core/ReplayTape.h"
#include "core/RogueliteContentVersion.h"
#include "core/RogueliteReinforcementSystem.h"
#include "core/Simulation.h"
#include "roguelite_test_support.h"

namespace {

	using neon::EntityId;
	using neon::GameEntityKind;
	using neon::GameEventType;
	using neon::GameState;
	using neon::GameplayRuleset;
	using neon::InputCommand;
	using neon::MapId;
	using neon::Rect;
	using neon::ReinforcementTuning;
	using neon::RogueliteContentVersion;
	using neon::Vec2;

	constexpr float fixedStep = 1.0f / 60.0f;
	constexpr std::uint32_t testSeed = 20261006u;

	// ------------------------------------------------------------------
	// Independent literal expectations
	// ------------------------------------------------------------------

	// Approved table B, written out literally.
	struct ExpectedWave {
		int wave = 0;
		int initial = 0;
		int total = 0;
		int groupCount = 0;
		std::array<int, 2> groups{};
		int livingCap = 0;
		int threshold = 0;
		double deadline = 0.0;
	};

	const std::array<ExpectedWave, 7> expectedTableB{ {
		{ 4, 6, 8, 1, { { 2, 0 } }, 8, 3, 8.0 },
		{ 5, 7, 10, 1, { { 3, 0 } }, 9, 3, 8.0 },
		{ 6, 8, 11, 1, { { 3, 0 } }, 10, 4, 8.0 },
		{ 7, 9, 12, 1, { { 3, 0 } }, 11, 4, 7.0 },
		{ 8, 10, 13, 1, { { 3, 0 } }, 12, 5, 7.0 },
		{ 9, 11, 14, 1, { { 3, 0 } }, 13, 5, 7.0 },
		{ 10, 12, 16, 2, { { 2, 2 } }, 14, 6, 6.0 }
	} };

	// Reinforcement budgets per wave, index 0 = wave 1, worked out by hand
	// from R = max(0, min(T, M) - min(wave + 2, M)).
	const std::array<int, 10> budgetsAtLimit16{ { 0, 0, 0, 2, 3, 3, 3, 3, 3, 4 } };
	const std::array<int, 10> budgetsAtLimit15{ { 0, 0, 0, 2, 3, 3, 3, 3, 3, 3 } };
	const std::array<int, 10> budgetsAtLimit12{ { 0, 0, 0, 2, 3, 3, 3, 2, 1, 0 } };

	int literalBudget(
		const std::array<int, 10>& budgets,
		int wave) {
		if (wave < 1 || wave > 10) {
			return 0;
		}
		return budgets[static_cast<std::size_t>(wave - 1)];
	}

	int productionBudget(int wave) {
		return literalBudget(budgetsAtLimit16, wave);
	}

	// ------------------------------------------------------------------
	// Small shared helpers
	// ------------------------------------------------------------------

	Vec2 rectCenter(const Rect& rect) {
		return Vec2{
			rect.x + rect.w * 0.5f,
			rect.y + rect.h * 0.5f
		};
	}

	bool sameRect(const Rect& first, const Rect& second) {
		return first.x == second.x &&
			first.y == second.y &&
			first.w == second.w &&
			first.h == second.h;
	}

	InputCommand makeSelectCommand(int selection) {
		InputCommand command{};
		command.upgradeSelection = selection;
		return command;
	}

	InputCommand makeMoveCommand(Vec2 movement) {
		InputCommand command{};
		command.movement = movement;
		return command;
	}

	InputCommand makePauseCommand() {
		InputCommand command{};
		command.pausePressed = true;
		return command;
	}

	int countEvents(
		const std::vector<neon::GameEvent>& events,
		GameEventType type) {
		return static_cast<int>(std::count_if(
			events.begin(),
			events.end(),
			[type](const neon::GameEvent& event) {
				return event.type == type;
			}));
	}

	bool hasEventWithValue(
		const std::vector<neon::GameEvent>& events,
		GameEventType type,
		int value) {
		return std::any_of(
			events.begin(),
			events.end(),
			[type, value](const neon::GameEvent& event) {
				return event.type == type && event.value == value;
			});
	}

	int outstandingOf(const neon::ReinforcementSnapshot& snapshot) {
		return snapshot.queued + snapshot.placing + snapshot.warning;
	}

	// Conservation and reservation identities of one reinforcement readout.
	void checkConservation(
		const std::string& what,
		const neon::ReinforcementSnapshot& snapshot,
		int living,
		bool checkCapacity) {

		CHECK_EQ(
			what + ": queued + placing + warning + spawned + forfeited == budget",
			snapshot.budget,
			snapshot.queued + snapshot.placing + snapshot.warning +
				snapshot.spawned + snapshot.forfeited);
		CHECK_EQ(
			what + ": reserved == placing + warning",
			snapshot.placing + snapshot.warning,
			snapshot.reserved);
		CHECK_EQ(
			what + ": one marker per warning member",
			snapshot.warning,
			static_cast<int>(snapshot.markers.size()));
		if (checkCapacity && snapshot.planned) {
			CHECK_TRUE(
				what + ": living + reserved <= living cap",
				living + snapshot.reserved <= snapshot.livingCap);
		}
	}

	bool reinforcementSnapshotIsNeutral(
		const neon::ReinforcementSnapshot& snapshot) {
		return !snapshot.planned &&
			snapshot.wave == 0 &&
			snapshot.budget == 0 &&
			snapshot.queued == 0 &&
			snapshot.placing == 0 &&
			snapshot.warning == 0 &&
			snapshot.spawned == 0 &&
			snapshot.forfeited == 0 &&
			snapshot.reserved == 0 &&
			snapshot.livingCap == 0 &&
			snapshot.groupCount == 0 &&
			snapshot.groupsResolved == 0 &&
			snapshot.activeGroup == -1 &&
			!snapshot.holding &&
			!snapshot.deploying &&
			snapshot.markers.empty() &&
			snapshot.runSpawned == 0 &&
			snapshot.runForfeited == 0 &&
			!snapshot.runDegraded;
	}

	// ------------------------------------------------------------------
	// Module harness: production context objects, exact control
	// ------------------------------------------------------------------

	struct ModuleHarness {
		neon::GameplayConfig config{};
		std::vector<neon::Obstacle> obstacles{};
		std::vector<neon::Enemy> enemies{};
		Rect playerBounds{ 616.0f, 336.0f, 48.0f, 48.0f };
		neon::RogueliteReinforcementSystem system{};

		std::vector<neon::ReinforcementRelease> releases{};
		std::vector<int> releaseSteps{};
		std::vector<neon::ReinforcementForfeit> forfeits{};
		std::vector<int> forfeitSteps{};

		EntityId nextId = 5000u;
		int stepIndex = 0;

		explicit ModuleHarness(
			int maximumEnemiesPerWave = 16,
			std::uint32_t seed = testSeed) {
			config = neon::makeProductionGameplayConfig(
				GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended);
			config.maximumEnemiesPerWave = maximumEnemiesPerWave;
			system.resetRun(seed);
		}

		void addEnemyAt(Vec2 position) {
			enemies.emplace_back(
				position,
				config.enemySize,
				config.enemyBaseSpeed,
				config.enemyHealth,
				neon::EnemyKind::Chaser,
				config.shooterRetreatDistance,
				config.shooterApproachDistance,
				config.shooterWarningDuration,
				config.shooterFireInterval,
				nextId);
			++nextId;
		}

		// Living enemies along the top edge, well away from the default
		// player position.
		void addLivingEnemies(int count) {
			for (int index = 0; index < count; ++index) {
				addEnemyAt(Vec2{
					40.0f + 60.0f * static_cast<float>(index % 20),
					10.0f + 40.0f * static_cast<float>(index / 20)
				});
			}
		}

		void begin(int wave) {
			system.beginWave(wave, config, enemies);
		}

		void step(float dt = fixedStep) {
			++stepIndex;

			neon::ReinforcementWorld world{};
			world.playerBounds = playerBounds;
			world.obstacles = &obstacles;
			world.enemies = &enemies;

			system.update(
				dt,
				world,
				[this](const neon::ReinforcementRelease& release) {
					releases.push_back(release);
					releaseSteps.push_back(stepIndex);
					const EntityId id = nextId;
					enemies.emplace_back(
						release.position,
						config.enemySize,
						config.enemyBaseSpeed,
						config.enemyHealth,
						neon::EnemyKind::Chaser,
						config.shooterRetreatDistance,
						config.shooterApproachDistance,
						config.shooterWarningDuration,
						config.shooterFireInterval,
						id);
					++nextId;
					return id;
				},
				[this](const neon::ReinforcementForfeit& forfeit) {
					forfeits.push_back(forfeit);
					forfeitSteps.push_back(stepIndex);
				});
		}

		neon::ReinforcementSnapshot read() const {
			neon::ReinforcementSnapshot snapshot{};
			system.fillSnapshot(snapshot);
			return snapshot;
		}

		int living() const {
			return static_cast<int>(enemies.size());
		}
	};

	// Obstacles that cover the whole default world except the given 32 px
	// pockets, which must all lie in one row at pocketY and be sorted by x.
	std::vector<neon::Obstacle> pocketWorld(
		float pocketY,
		const std::vector<float>& pocketXs) {

		const Rect world = neon::GameplayConfig{}.worldBounds;
		const float size = neon::GameplayConfig{}.enemySize;
		std::vector<neon::Obstacle> result{};

		const auto add = [&result](Rect rect) {
			if (rect.w > 0.0f && rect.h > 0.0f) {
				result.emplace_back(rect);
			}
		};

		add(Rect{ world.x, world.y, world.w, pocketY - world.y });
		add(Rect{
			world.x,
			pocketY + size,
			world.w,
			world.y + world.h - pocketY - size });

		float cursor = world.x;
		for (float pocketX : pocketXs) {
			add(Rect{ cursor, pocketY, pocketX - cursor, size });
			cursor = pocketX + size;
		}
		add(Rect{ cursor, pocketY, world.x + world.w - cursor, size });

		return result;
	}

	// ------------------------------------------------------------------
	// Module cases
	// ------------------------------------------------------------------

	void checkTableBLiteralValuesAndInvariants() {
		const auto& table = neon::reinforcementTableB();

		CHECK_EQ(
			"table B lists waves 4 to 10",
			7,
			static_cast<int>(table.size()));

		for (std::size_t index = 0;
			index < expectedTableB.size() && index < table.size();
			++index) {

			const ExpectedWave& expected = expectedTableB[index];
			const neon::ReinforcementWaveAuthoring& row = table[index];
			const std::string label =
				"table B wave " + std::to_string(expected.wave);

			CHECK_EQ(label + " wave", expected.wave, row.wave);
			CHECK_EQ(label + " initial", expected.initial, row.initialCount);
			CHECK_EQ(label + " total", expected.total, row.authoredTotal);
			CHECK_EQ(label + " group count", expected.groupCount, row.groupCount);
			CHECK_EQ(label + " first group", expected.groups[0], row.groupSizes[0]);
			CHECK_EQ(label + " second group", expected.groups[1], row.groupSizes[1]);
			CHECK_EQ(label + " living cap", expected.livingCap, row.livingCap);
			CHECK_EQ(label + " threshold", expected.threshold, row.countThreshold);
			CHECK_TRUE(
				label + " deadline",
				row.deadlineSeconds == expected.deadline);
			CHECK_TRUE(
				label + " is found by its wave",
				neon::findReinforcementAuthoring(expected.wave) == &row);

			// Invariants, checked on the literal values.
			const int groupSum = expected.groups[0] + expected.groups[1];
			const int largestGroup =
				std::max(expected.groups[0], expected.groups[1]);
			CHECK_EQ(
				label + " groups add up to total minus initial",
				expected.total - expected.initial,
				groupSum);
			CHECK_EQ(
				label + " initial is wave + 2",
				expected.wave + 2,
				expected.initial);
			CHECK_TRUE(
				label + " living cap holds every initial enemy",
				expected.livingCap >= expected.initial);
			CHECK_TRUE(
				label + " every group fits the living cap",
				largestGroup <= expected.livingCap);
			CHECK_TRUE(
				label + " threshold + largest group fits the living cap",
				expected.threshold + largestGroup <= expected.livingCap);
		}

		for (int wave : { -1, 0, 1, 2, 3, 11, 12 }) {
			CHECK_TRUE(
				"no authored reinforcements for wave " +
					std::to_string(wave),
				neon::findReinforcementAuthoring(wave) == nullptr);
		}

		int initialTotal = 3 + 4 + 5;
		int reinforcementTotal = 0;
		int combinedTotal = 3 + 4 + 5;
		for (const ExpectedWave& expected : expectedTableB) {
			initialTotal += expected.initial;
			reinforcementTotal += expected.total - expected.initial;
			combinedTotal += expected.total;
		}
		CHECK_EQ("initial planned total", 75, initialTotal);
		CHECK_EQ("reinforcement planned total", 21, reinforcementTotal);
		CHECK_EQ("combined planned total", 96, combinedTotal);
		CHECK_EQ(
			"increase is exactly 28 percent of 75",
			28 * 75,
			reinforcementTotal * 100);

		CHECK_EQ("first reinforced wave", 4, ReinforcementTuning::firstReinforcedWave);
		CHECK_TRUE("warning is 1.0 s", ReinforcementTuning::warningSeconds == 1.0);
		CHECK_TRUE(
			"minimum group gap is 2.0 s",
			ReinforcementTuning::minimumGroupGapSeconds == 2.0);
		CHECK_TRUE(
			"placement retry is 0.5 s",
			ReinforcementTuning::placementRetrySeconds == 0.5);
		CHECK_EQ(
			"at most 5 placement passes",
			5,
			ReinforcementTuning::maximumPlacementPasses);
		CHECK_EQ("at most 3 warnings", 3, ReinforcementTuning::maximumWarnings);
		CHECK_TRUE(
			"fallback grid is 16 px",
			ReinforcementTuning::fallbackGridStep == 16.0f);
		CHECK_EQ(
			"hard active budget is 307 steps at 60 Hz",
			307L,
			std::lround(ReinforcementTuning::hardActiveBudgetSeconds * 60.0));
		CHECK_EQ(
			"member keys are wave * 100 + ordinal",
			1001,
			neon::reinforcementMemberKey(10, 1));
		CHECK_EQ("member key wave", 10, neon::reinforcementMemberKeyWave(1001));
		CHECK_EQ("member key ordinal", 1, neon::reinforcementMemberKeyOrdinal(1001));
	}

	// Every GameplayConfig field that differs between two configurations.
	std::string configDifferences(
		const neon::GameplayConfig& first,
		const neon::GameplayConfig& second) {

		std::string result;
		const auto note = [&result](bool differs, const char* name) {
			if (differs) {
				result += name;
				result += ' ';
			}
		};

		note(first.ruleset != second.ruleset, "ruleset");
		note(
			first.rogueliteContentVersion != second.rogueliteContentVersion,
			"rogueliteContentVersion");
		note(!sameRect(first.worldBounds, second.worldBounds), "worldBounds");
		note(
			first.playerStartPosition.x != second.playerStartPosition.x ||
				first.playerStartPosition.y != second.playerStartPosition.y,
			"playerStartPosition");
		note(first.playerSize != second.playerSize, "playerSize");
		note(first.playerSpeed != second.playerSpeed, "playerSpeed");
		note(first.playerInitialHealth != second.playerInitialHealth, "playerInitialHealth");
		note(
			first.playerInvulnerabilityDuration !=
				second.playerInvulnerabilityDuration,
			"playerInvulnerabilityDuration");
		note(first.enemyContactDamage != second.enemyContactDamage, "enemyContactDamage");
		note(first.enemySize != second.enemySize, "enemySize");
		note(first.enemyBaseSpeed != second.enemyBaseSpeed, "enemyBaseSpeed");
		note(first.enemySpeedStep != second.enemySpeedStep, "enemySpeedStep");
		note(first.enemyHealth != second.enemyHealth, "enemyHealth");
		note(
			first.shooterRetreatDistance != second.shooterRetreatDistance,
			"shooterRetreatDistance");
		note(
			first.shooterApproachDistance != second.shooterApproachDistance,
			"shooterApproachDistance");
		note(first.shooterHealth != second.shooterHealth, "shooterHealth");
		note(
			first.shooterWarningDuration != second.shooterWarningDuration,
			"shooterWarningDuration");
		note(first.shooterFireInterval != second.shooterFireInterval, "shooterFireInterval");
		note(
			first.maximumEnemiesPerWave != second.maximumEnemiesPerWave,
			"maximumEnemiesPerWave");
		note(first.maximumWaves != second.maximumWaves, "maximumWaves");
		note(
			first.waveIntermissionDuration != second.waveIntermissionDuration,
			"waveIntermissionDuration");
		note(
			first.spawnMaxAttemptsPerEnemy != second.spawnMaxAttemptsPerEnemy,
			"spawnMaxAttemptsPerEnemy");
		note(
			first.playerSpawnSafeMargin != second.playerSpawnSafeMargin,
			"playerSpawnSafeMargin");
		note(first.randomSeed != second.randomSeed, "randomSeed");
		note(first.magazineCapacity != second.magazineCapacity, "magazineCapacity");
		note(first.fireInterval != second.fireInterval, "fireInterval");
		note(first.reloadDuration != second.reloadDuration, "reloadDuration");
		note(first.playerProjectileSize != second.playerProjectileSize, "playerProjectileSize");
		note(first.playerProjectileSpeed != second.playerProjectileSpeed, "playerProjectileSpeed");
		note(
			first.playerProjectileSpreadDegrees !=
				second.playerProjectileSpreadDegrees,
			"playerProjectileSpreadDegrees");
		note(first.playerProjectileDamage != second.playerProjectileDamage, "playerProjectileDamage");
		note(
			first.playerProjectileLifetime != second.playerProjectileLifetime,
			"playerProjectileLifetime");
		note(first.enemyProjectileSize != second.enemyProjectileSize, "enemyProjectileSize");
		note(first.enemyProjectileSpeed != second.enemyProjectileSpeed, "enemyProjectileSpeed");
		note(first.enemyProjectileDamage != second.enemyProjectileDamage, "enemyProjectileDamage");
		note(
			first.enemyProjectileLifetime != second.enemyProjectileLifetime,
			"enemyProjectileLifetime");
		note(
			first.maximumEnemyProjectiles != second.maximumEnemyProjectiles,
			"maximumEnemyProjectiles");
		note(first.scorePerEnemy != second.scorePerEnemy, "scorePerEnemy");

		return result;
	}

	void checkProductionProfilesAndExplicitOverrides() {
		const neon::GameplayConfig defaults{};

		CHECK_EQ(
			"GameplayConfig default per-wave maximum is unchanged",
			12,
			defaults.maximumEnemiesPerWave);
		CHECK_TRUE(
			"GameplayConfig default ruleset is unchanged",
			defaults.ruleset == GameplayRuleset::Legacy);
		CHECK_TRUE(
			"GameplayConfig default content is unchanged",
			defaults.rogueliteContentVersion ==
				RogueliteContentVersion::Original);
		CHECK_EQ(
			"extended production per-wave maximum",
			16,
			neon::ExtendedContentProductionProfile::maximumEnemiesPerWave);

		CHECK_EQ(
			"Legacy/Original profile is the default configuration",
			std::string{},
			configDifferences(
				neon::makeProductionGameplayConfig(
					GameplayRuleset::Legacy,
					RogueliteContentVersion::Original),
				defaults));

		// A legacy request for extended content normalizes to Original.
		CHECK_EQ(
			"Legacy/Extended profile normalizes to the default configuration",
			std::string{},
			configDifferences(
				neon::makeProductionGameplayConfig(
					GameplayRuleset::Legacy,
					RogueliteContentVersion::Extended),
				defaults));

		neon::GameplayConfig expectedOriginal{};
		expectedOriginal.ruleset = GameplayRuleset::Roguelite;
		CHECK_EQ(
			"Roguelite/Original profile only switches the ruleset",
			std::string{},
			configDifferences(
				neon::makeProductionGameplayConfig(
					GameplayRuleset::Roguelite,
					RogueliteContentVersion::Original),
				expectedOriginal));

		neon::GameplayConfig expectedExtended{};
		expectedExtended.ruleset = GameplayRuleset::Roguelite;
		expectedExtended.rogueliteContentVersion =
			RogueliteContentVersion::Extended;
		expectedExtended.maximumEnemiesPerWave = 16;
		CHECK_EQ(
			"Roguelite/Extended profile adds only the extended values",
			std::string{},
			configDifferences(
				neon::makeProductionGameplayConfig(
					GameplayRuleset::Roguelite,
					RogueliteContentVersion::Extended),
				expectedExtended));

		const neon::GameplayConfig invalid =
			neon::makeProductionGameplayConfig(
				GameplayRuleset::Roguelite,
				static_cast<RogueliteContentVersion>(9));
		CHECK_TRUE(
			"an invalid content version stays on Original content",
			invalid.rogueliteContentVersion ==
				RogueliteContentVersion::Original);
		CHECK_EQ(
			"an invalid content version keeps the default maximum",
			12,
			invalid.maximumEnemiesPerWave);

		// Explicit caller values are respected; an explicit 12 is 12.
		neon::GameplayConfig explicitTwelve =
			neon::makeProductionGameplayConfig(
				GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended);
		explicitTwelve.maximumEnemiesPerWave = 12;
		CHECK_EQ(
			"explicit 12: wave 8 budget is truncated to 2",
			2,
			neon::planReinforcementWave(8, explicitTwelve).budget);
		CHECK_EQ(
			"explicit 12: wave 10 has no reinforcements",
			0,
			neon::planReinforcementWave(10, explicitTwelve).budget);

		const neon::GameplayConfig production =
			neon::makeProductionGameplayConfig(
				GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended);
		CHECK_EQ(
			"production: wave 8 budget is 3",
			3,
			neon::planReinforcementWave(8, production).budget);
		CHECK_EQ(
			"production: wave 10 budget is 4",
			4,
			neon::planReinforcementWave(10, production).budget);
	}

	void checkLimitSemanticsAndPartialGroups() {
		struct LimitCase {
			int limit = 0;
			int plannedTotal = 0;
		};

		// Planned totals, worked out by hand: initial min(w + 2, M) over ten
		// waves plus the reinforcement budgets.
		const std::array<LimitCase, 7> cases{ {
			{ 0, 0 },
			{ 1, 10 },
			{ 3, 30 },
			{ 6, 54 },
			{ 12, 89 },
			{ 15, 95 },
			{ 16, 96 }
		} };

		for (const LimitCase& limitCase : cases) {
			neon::GameplayConfig config =
				neon::makeProductionGameplayConfig(
					GameplayRuleset::Roguelite,
					RogueliteContentVersion::Extended);
			config.maximumEnemiesPerWave = limitCase.limit;

			const std::string label =
				"limit " + std::to_string(limitCase.limit);

			int plannedTotal = 0;
			for (int wave = 1; wave <= 10; ++wave) {
				const neon::ReinforcementWavePlan plan =
					neon::planReinforcementWave(wave, config);
				const std::string waveLabel =
					label + " wave " + std::to_string(wave);

				const int expectedInitial =
					std::max(0, std::min(wave + 2, limitCase.limit));
				int expectedBudget = 0;
				if (limitCase.limit == 16) {
					expectedBudget = literalBudget(budgetsAtLimit16, wave);
				}
				else if (limitCase.limit == 15) {
					expectedBudget = literalBudget(budgetsAtLimit15, wave);
				}
				else if (limitCase.limit == 12) {
					expectedBudget = literalBudget(budgetsAtLimit12, wave);
				}

				CHECK_EQ(waveLabel + " planned initial", expectedInitial, plan.plannedInitial);
				CHECK_EQ(waveLabel + " budget", expectedBudget, plan.budget);
				CHECK_EQ(
					waveLabel + " authored",
					wave >= 4,
					plan.authored);

				int groupSum = 0;
				for (int group = 0; group < plan.groupCount; ++group) {
					const int size =
						plan.groupSizes[static_cast<std::size_t>(group)];
					CHECK_TRUE(waveLabel + " no empty group", size > 0);
					groupSum += size;
				}
				CHECK_EQ(waveLabel + " groups add up to the budget", plan.budget, groupSum);

				plannedTotal += plan.plannedInitial + plan.budget;
			}

			CHECK_EQ(label + " planned total", limitCase.plannedTotal, plannedTotal);
		}

		// Partial final groups and omitted empty groups.
		neon::GameplayConfig twelve =
			neon::makeProductionGameplayConfig(
				GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended);
		twelve.maximumEnemiesPerWave = 12;

		const neon::ReinforcementWavePlan waveEight =
			neon::planReinforcementWave(8, twelve);
		CHECK_EQ("limit 12 wave 8: one group", 1, waveEight.groupCount);
		CHECK_EQ("limit 12 wave 8: partial group of 2", 2, waveEight.groupSizes[0]);

		const neon::ReinforcementWavePlan waveNine =
			neon::planReinforcementWave(9, twelve);
		CHECK_EQ("limit 12 wave 9: one group", 1, waveNine.groupCount);
		CHECK_EQ("limit 12 wave 9: partial group of 1", 1, waveNine.groupSizes[0]);

		const neon::ReinforcementWavePlan waveTen =
			neon::planReinforcementWave(10, twelve);
		CHECK_EQ("limit 12 wave 10: no group", 0, waveTen.groupCount);

		neon::GameplayConfig fifteen = twelve;
		fifteen.maximumEnemiesPerWave = 15;
		const neon::ReinforcementWavePlan fifteenTen =
			neon::planReinforcementWave(10, fifteen);
		CHECK_EQ("limit 15 wave 10: two groups", 2, fifteenTen.groupCount);
		CHECK_EQ("limit 15 wave 10: full first group", 2, fifteenTen.groupSizes[0]);
		CHECK_EQ("limit 15 wave 10: partial second group", 1, fifteenTen.groupSizes[1]);

		neon::GameplayConfig sixteen = twelve;
		sixteen.maximumEnemiesPerWave = 16;
		const neon::ReinforcementWavePlan sixteenTen =
			neon::planReinforcementWave(10, sixteen);
		CHECK_EQ("limit 16 wave 10: two groups", 2, sixteenTen.groupCount);
		CHECK_EQ("limit 16 wave 10: first group", 2, sixteenTen.groupSizes[0]);
		CHECK_EQ("limit 16 wave 10: second group", 2, sixteenTen.groupSizes[1]);
	}

	void checkDeadlineEligibilityWaitsForCapacity() {
		// Wave 5: seven living, group of three, cap nine.
		ModuleHarness harness{};
		harness.addLivingEnemies(7);
		harness.begin(5);

		neon::ReinforcementSnapshot snapshot = harness.read();
		CHECK_TRUE("wave 5 is planned", snapshot.planned);
		CHECK_EQ("wave 5 budget", 3, snapshot.budget);
		CHECK_EQ("wave 5 starts queued", 3, snapshot.queued);
		CHECK_EQ("wave 5 living cap", 9, snapshot.livingCap);

		for (int index = 1; index < 480; ++index) {
			harness.step();
		}
		snapshot = harness.read();
		CHECK_EQ("step 479: still queued", 3, snapshot.queued);
		CHECK_FALSE("step 479: not eligible yet", snapshot.holding);

		harness.step();
		snapshot = harness.read();
		CHECK_TRUE("step 480: deadline reached but no room: holding", snapshot.holding);
		CHECK_EQ("step 480: nothing reserved", 0, snapshot.reserved);
		CHECK_EQ("step 480: still queued", 3, snapshot.queued);
		checkConservation("step 480", snapshot, harness.living(), true);

		for (int index = 0; index < 120; ++index) {
			harness.step();
			snapshot = harness.read();
			if (!snapshot.holding || snapshot.reserved != 0) {
				break;
			}
		}
		CHECK_TRUE("living 7: still holding after 2 more seconds", snapshot.holding);
		CHECK_EQ("living 7: nothing reserved", 0, snapshot.reserved);

		// One enemy fewer leaves room for the whole group.
		harness.enemies.pop_back();
		harness.step();
		snapshot = harness.read();
		CHECK_FALSE("living 6: no longer holding", snapshot.holding);
		CHECK_EQ("living 6: the group activates", 0, snapshot.activeGroup);
		CHECK_EQ("living 6: all three slots reserved", 3, snapshot.reserved);
		CHECK_EQ("living 6: nothing queued", 0, snapshot.queued);
		checkConservation("activation", snapshot, harness.living(), true);
		CHECK_EQ("living 6 + reserved 3 == cap 9", 9, harness.living() + snapshot.reserved);
	}

	void checkCountTriggerAndOneLivingEnemy() {
		// Wave 4: threshold 3. One living enemy does not prevent eligibility.
		{
			ModuleHarness harness{};
			harness.addLivingEnemies(6);
			harness.begin(4);

			for (int index = 0; index < 10; ++index) {
				harness.step();
			}
			CHECK_EQ("living 6 before the deadline: queued", 2, harness.read().queued);

			while (harness.living() > 1) {
				harness.enemies.pop_back();
			}
			harness.step();
			const neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("living 1: the group activates at once", 0, snapshot.activeGroup);
			CHECK_EQ("living 1: two slots reserved", 2, snapshot.reserved);
			checkConservation("living 1", snapshot, harness.living(), true);
		}

		// Living 4 is above the threshold: the deadline decides, exactly.
		{
			ModuleHarness harness{};
			harness.addLivingEnemies(4);
			harness.begin(4);

			for (int index = 1; index < 480; ++index) {
				harness.step();
			}
			CHECK_EQ("living 4, step 479: queued", 2, harness.read().queued);
			harness.step();
			const neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("living 4, step 480: the deadline activates", 0, snapshot.activeGroup);
			CHECK_EQ("living 4, step 480: two reserved", 2, snapshot.reserved);
		}

		// Living exactly at the threshold activates on the next step.
		{
			ModuleHarness harness{};
			harness.addLivingEnemies(3);
			harness.begin(4);
			harness.step();
			CHECK_EQ(
				"living 3 == threshold: activates on the first step",
				0,
				harness.read().activeGroup);
		}
	}

	void checkWarningIsFullAndMarkersAreNotEnemies() {
		ModuleHarness harness{};
		harness.addLivingEnemies(12);
		harness.begin(10);

		for (int index = 1; index < 360; ++index) {
			harness.step();
		}
		CHECK_EQ("wave 10 step 359: queued", 4, harness.read().queued);

		harness.step();
		neon::ReinforcementSnapshot snapshot = harness.read();
		CHECK_EQ("step 360: group 0 activates", 0, snapshot.activeGroup);
		CHECK_EQ("step 360: both members warn", 2, snapshot.warning);
		CHECK_EQ("step 360: second group still queued", 2, snapshot.queued);
		CHECK_EQ("step 360: markers", 2, static_cast<int>(snapshot.markers.size()));

		std::vector<Rect> markerBounds{};
		for (const neon::ReinforcementMarkerSnapshot& marker : snapshot.markers) {
			markerBounds.push_back(marker.bounds);
			CHECK_TRUE("marker starts at zero progress", marker.progress == 0.0f);
			CHECK_EQ("first warning", 1, marker.warningNumber);
			CHECK_EQ("marker wave in key", 10, neon::reinforcementMemberKeyWave(marker.memberKey));
		}
		if (markerBounds.size() == 2) {
			CHECK_FALSE(
				"two reservations never overlap",
				neon::intersects(markerBounds[0], markerBounds[1]));
		}

		for (int index = 361; index < 420; ++index) {
			harness.step();
			snapshot = harness.read();
			CHECK_EQ("during the warning nothing spawns", 0, snapshot.spawned);
			CHECK_EQ(
				"markers are not living enemies",
				12,
				harness.living());
			checkConservation("warning", snapshot, harness.living(), true);
		}
		if (!snapshot.markers.empty()) {
			CHECK_NEAR(
				"progress after 59 steps",
				59.0f / 60.0f,
				snapshot.markers.front().progress);
		}

		harness.step();
		snapshot = harness.read();
		CHECK_EQ("step 420: both spawn after exactly 60 steps", 2, snapshot.spawned);
		CHECK_EQ("step 420: two releases", 2, static_cast<int>(harness.releases.size()));
		for (std::size_t index = 0; index < harness.releases.size(); ++index) {
			CHECK_EQ("release step", 420, harness.releaseSteps[index]);
			const neon::ReinforcementRelease& release = harness.releases[index];
			bool atMarker = false;
			for (const Rect& bounds : markerBounds) {
				atMarker = atMarker ||
					(bounds.x == release.position.x &&
						bounds.y == release.position.y);
			}
			CHECK_TRUE("spawned exactly at its warned position", atMarker);
			CHECK_EQ(
				"speed index continues after the planned initial count",
				12 + release.memberOrdinal,
				release.speedIndex);
		}
		CHECK_EQ("living includes the new enemies", 14, harness.living());
		CHECK_EQ("group 0 resolved", 1, snapshot.groupsResolved);
		CHECK_EQ("no group active", -1, snapshot.activeGroup);
		CHECK_EQ("run-wide spawned", 2, snapshot.runSpawned);
		checkConservation("after release", snapshot, harness.living(), true);
	}

	void checkMinimumGapAndZeroLivingAcceleration() {
		// Later group: the gap counts from the complete resolution of group 0.
		{
			ModuleHarness harness{};
			harness.addLivingEnemies(12);
			harness.begin(10);
			for (int index = 0; index < 420; ++index) {
				harness.step();
			}
			CHECK_EQ("group 0 released at step 420", 2, harness.read().spawned);

			for (int index = 421; index <= 425; ++index) {
				harness.step();
			}
			while (harness.living() > 5) {
				harness.enemies.pop_back();
			}

			for (int index = 426; index < 540; ++index) {
				harness.step();
				const neon::ReinforcementSnapshot snapshot = harness.read();
				if (snapshot.activeGroup >= 0) {
					CHECK_TRUE(
						"group 1 never activates inside the 2.0 s gap",
						false);
					break;
				}
			}
			harness.step();
			const neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ(
				"step 540: count met and gap passed: group 1 activates",
				1,
				snapshot.activeGroup);
			CHECK_EQ("group 1 reserves two", 2, snapshot.reserved);
		}

		// An empty arena skips the gap but still places and warns.
		{
			ModuleHarness harness{};
			harness.addLivingEnemies(12);
			harness.begin(10);
			for (int index = 0; index < 420; ++index) {
				harness.step();
			}
			harness.enemies.clear();

			harness.step();
			neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("living 0: group 1 activates on the next step", 1, snapshot.activeGroup);
			CHECK_EQ("living 0: members warn, they do not appear", 2, snapshot.warning);
			CHECK_EQ("living 0: nothing new spawned yet", 2, snapshot.spawned);
			CHECK_TRUE("the wave still has outstanding members", harness.system.hasOutstanding());

			for (int index = 0; index < 59; ++index) {
				harness.step();
			}
			CHECK_EQ("59 steps later: still warning", 2, harness.read().warning);
			harness.step();
			snapshot = harness.read();
			CHECK_EQ("60 steps later: all four spawned", 4, snapshot.spawned);
			CHECK_FALSE("nothing outstanding", harness.system.hasOutstanding());
		}

		// First group with an empty arena: warns from the first step.
		{
			ModuleHarness harness{};
			harness.begin(4);
			harness.step();
			neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("empty wave 4: activates on step 1", 0, snapshot.activeGroup);
			CHECK_EQ("empty wave 4: warning", 2, snapshot.warning);
			for (int index = 2; index <= 60; ++index) {
				harness.step();
			}
			CHECK_EQ("empty wave 4: not spawned at step 60", 0, harness.read().spawned);
			harness.step();
			CHECK_EQ("empty wave 4: spawned at step 61", 2, harness.read().spawned);
		}
	}

	void checkPartialResolutionDelaysNextGroup() {
		ModuleHarness harness{};
		harness.addLivingEnemies(12);
		harness.begin(10);

		for (int index = 0; index < 360; ++index) {
			harness.step();
		}
		neon::ReinforcementSnapshot snapshot = harness.read();
		CHECK_EQ("activation at 360", 2, snapshot.warning);
		if (snapshot.markers.size() != 2) {
			neon_test::report(
				__FILE__, __LINE__,
				"partial resolution needs two markers",
				"2",
				std::to_string(snapshot.markers.size()));
			return;
		}

		// Member 0's position becomes occupied by an enemy just before its
		// warning ends; one other enemy leaves so the living count stays 12.
		int blockedOrdinal = -1;
		Rect blockedBounds{};
		for (const neon::ReinforcementMarkerSnapshot& marker : snapshot.markers) {
			if (neon::reinforcementMemberKeyOrdinal(marker.memberKey) == 0) {
				blockedOrdinal = 0;
				blockedBounds = marker.bounds;
			}
		}
		CHECK_EQ("member 0 has a marker", 0, blockedOrdinal);

		for (int index = 361; index < 420; ++index) {
			harness.step();
		}
		harness.enemies.erase(harness.enemies.begin());
		harness.addEnemyAt(Vec2{ blockedBounds.x, blockedBounds.y });

		harness.step();
		snapshot = harness.read();
		CHECK_EQ("step 420: one member spawned", 1, snapshot.spawned);
		CHECK_EQ("step 420: one release", 1, static_cast<int>(harness.releases.size()));
		if (!harness.releases.empty()) {
			CHECK_EQ("the free member spawned", 1, harness.releases.front().memberOrdinal);
		}
		CHECK_EQ("the blocked member keeps its slot", 1, snapshot.reserved);
		CHECK_EQ("the blocked member re-warns at once", 1, snapshot.warning);
		if (!snapshot.markers.empty()) {
			CHECK_EQ("second warning", 2, snapshot.markers.front().warningNumber);
			CHECK_FALSE(
				"relocated away from the blocking enemy",
				neon::intersects(snapshot.markers.front().bounds, blockedBounds));
		}
		CHECK_EQ("group 0 still active", 0, snapshot.activeGroup);
		CHECK_EQ("group 1 still queued", 2, snapshot.queued);
		checkConservation("partial", snapshot, harness.living(), true);

		// Even with the count far below the threshold the next group waits
		// for every member of the active group.
		for (int index = 421; index <= 425; ++index) {
			harness.step();
		}
		while (harness.living() > 3) {
			harness.enemies.pop_back();
		}
		for (int index = 426; index < 480; ++index) {
			harness.step();
			snapshot = harness.read();
			if (snapshot.activeGroup != 0) {
				CHECK_TRUE("group 0 stays active until member 0 resolves", false);
				break;
			}
			CHECK_EQ("group 1 cannot activate yet", 2, snapshot.queued);
		}

		harness.step();
		snapshot = harness.read();
		CHECK_EQ("step 480: the re-warned member spawns", 2, snapshot.spawned);
		CHECK_EQ("step 480: group 0 resolved", 1, snapshot.groupsResolved);
		CHECK_EQ("step 480: group 1 waits for its gap", 2, snapshot.queued);

		for (int index = 481; index < 600; ++index) {
			harness.step();
		}
		CHECK_EQ("step 599: group 1 still queued", 2, harness.read().queued);
		harness.step();
		snapshot = harness.read();
		CHECK_EQ(
			"step 600: the gap from the complete resolution has passed",
			1,
			snapshot.activeGroup);
	}

	void checkRandomFailureUsesDeterministicFallback() {
		// One 32 px pocket on the grid; random search can essentially never
		// produce its exact corner, the grid can.
		{
			ModuleHarness harness{};
			harness.obstacles = pocketWorld(64.0f, { 1216.0f });
			harness.playerBounds = Rect{ 100.0f, 600.0f, 48.0f, 48.0f };
			harness.begin(4);

			harness.step();
			neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("pocket: one member warns", 1, snapshot.warning);
			CHECK_EQ("pocket: the other keeps looking", 1, snapshot.placing);
			CHECK_TRUE("pocket: deploying is reported", snapshot.deploying);
			CHECK_EQ("pocket: both slots reserved", 2, snapshot.reserved);
			if (!snapshot.markers.empty()) {
				CHECK_TRUE(
					"pocket: the fallback found the exact pocket",
					sameRect(
						snapshot.markers.front().bounds,
						Rect{ 1216.0f, 64.0f, 32.0f, 32.0f }));
			}

			// Member 1 retries every 0.5 s; member 0's warning, then its
			// enemy, keeps the pocket occupied.
			for (int index = 2; index <= 120; ++index) {
				harness.step();
				const neon::ReinforcementSnapshot running = harness.read();
				checkConservation("pocket", running, harness.living(), true);
				if (!harness.forfeits.empty()) {
					break;
				}
			}
			CHECK_EQ("pocket: member 0 spawned at step 61", 1, static_cast<int>(harness.releases.size()));
			if (!harness.releaseSteps.empty()) {
				CHECK_EQ("pocket: release step", 61, harness.releaseSteps.front());
			}
			CHECK_TRUE("pocket: no forfeit before the fifth pass", harness.forfeits.empty());

			harness.step();
			snapshot = harness.read();
			CHECK_EQ(
				"pocket: the fifth failed pass forfeits at step 121",
				1,
				static_cast<int>(harness.forfeits.size()));
			if (!harness.forfeits.empty()) {
				const neon::ReinforcementForfeit& forfeit = harness.forfeits.front();
				CHECK_EQ("forfeit step", 121, harness.forfeitSteps.front());
				CHECK_EQ("forfeit key", 401, forfeit.memberKey);
				CHECK_FALSE("never had a position", forfeit.hasPosition);
				CHECK_TRUE(
					"forfeit position is the origin",
					forfeit.position.x == 0.0f && forfeit.position.y == 0.0f);
			}
			CHECK_EQ("pocket: wave-local loss", 1, snapshot.forfeited);
			CHECK_EQ("pocket: run-wide loss", 1, snapshot.runForfeited);
			CHECK_TRUE("pocket: run degraded", snapshot.runDegraded);
			CHECK_FALSE("pocket: nothing outstanding", harness.system.hasOutstanding());
			CHECK_EQ("pocket: slot released", 0, snapshot.reserved);
			checkConservation("pocket end", snapshot, harness.living(), true);

			// Nothing more happens afterwards: exactly one forfeit.
			for (int index = 0; index < 120; ++index) {
				harness.step();
			}
			CHECK_EQ("forfeit reported exactly once", 1, static_cast<int>(harness.forfeits.size()));
			CHECK_EQ("run-wide loss counted once", 1, harness.read().runForfeited);
		}

		// Two pockets at exactly equal distance: the stable tie order picks
		// the earlier grid cell first (same row, smaller x).
		{
			ModuleHarness harness{};
			harness.obstacles = pocketWorld(336.0f, { 64.0f, 1184.0f });
			harness.playerBounds = Rect{ 616.0f, 600.0f, 48.0f, 48.0f };
			harness.begin(10);
			harness.enemies.clear();

			harness.step();
			const neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("tie: both members warn", 2, snapshot.warning);
			for (const neon::ReinforcementMarkerSnapshot& marker : snapshot.markers) {
				const int ordinal =
					neon::reinforcementMemberKeyOrdinal(marker.memberKey);
				const Rect expected = ordinal == 0
					? Rect{ 64.0f, 336.0f, 32.0f, 32.0f }
					: Rect{ 1184.0f, 336.0f, 32.0f, 32.0f };
				CHECK_TRUE(
					"tie: member " + std::to_string(ordinal) +
						" takes the expected pocket",
					sameRect(marker.bounds, expected));
			}
		}

		// Farthest first: of two pockets, the one farther from the player.
		{
			ModuleHarness harness{ 7 };
			harness.obstacles = pocketWorld(336.0f, { 64.0f, 1184.0f });
			harness.playerBounds = Rect{ 1000.0f, 600.0f, 48.0f, 48.0f };
			harness.begin(4);

			harness.step();
			const neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("farthest: single member warns", 1, snapshot.warning);
			if (!snapshot.markers.empty()) {
				CHECK_TRUE(
					"farthest: the far pocket is chosen",
					sameRect(
						snapshot.markers.front().bounds,
						Rect{ 64.0f, 336.0f, 32.0f, 32.0f }));
			}
		}
	}

	void checkInterferenceExhaustsWarnings() {
		// Limit 7 leaves a single wave-4 member. The player stands on every
		// warned position, so each warning ends unsafe.
		ModuleHarness harness{ 7 };
		harness.begin(4);
		CHECK_EQ("limit 7: wave 4 budget 1", 1, harness.read().budget);

		int lastWarningNumber = 0;
		Rect lastMarker{};
		for (int index = 0; index < 400 && harness.forfeits.empty(); ++index) {
			harness.step();
			const neon::ReinforcementSnapshot snapshot = harness.read();
			checkConservation("interference", snapshot, harness.living(), true);
			if (!snapshot.markers.empty()) {
				const neon::ReinforcementMarkerSnapshot& marker =
					snapshot.markers.front();
				if (marker.warningNumber != lastWarningNumber) {
					CHECK_EQ(
						"warnings count up by one",
						lastWarningNumber + 1,
						marker.warningNumber);
					lastWarningNumber = marker.warningNumber;
				}
				lastMarker = marker.bounds;
				harness.playerBounds = Rect{
					marker.bounds.x - 8.0f,
					marker.bounds.y - 8.0f,
					48.0f,
					48.0f
				};
			}
		}

		CHECK_TRUE("never released next to the player", harness.releases.empty());
		CHECK_EQ("three warnings were shown", 3, lastWarningNumber);
		CHECK_EQ("one forfeit", 1, static_cast<int>(harness.forfeits.size()));
		if (!harness.forfeits.empty()) {
			CHECK_EQ(
				"forfeit when the third warning ends (1 + 3 * 60)",
				181,
				harness.forfeitSteps.front());
			CHECK_TRUE("the forfeit had a position", harness.forfeits.front().hasPosition);
			const Vec2 center = rectCenter(lastMarker);
			CHECK_TRUE(
				"forfeit position is the last warned centre",
				harness.forfeits.front().position.x == center.x &&
					harness.forfeits.front().position.y == center.y);
		}
		CHECK_FALSE("no deadlock", harness.system.hasOutstanding());
	}

	void checkFifthPassSuccessThenInvalidForfeits() {
		ModuleHarness harness{ 7 };
		harness.obstacles = pocketWorld(64.0f, { 1216.0f });
		harness.playerBounds = Rect{ 100.0f, 600.0f, 48.0f, 48.0f };
		// A living enemy sits in the only pocket.
		harness.addEnemyAt(Vec2{ 1216.0f, 64.0f });
		harness.begin(4);

		for (int index = 1; index <= 120; ++index) {
			harness.step();
		}
		neon::ReinforcementSnapshot snapshot = harness.read();
		CHECK_EQ("four failed passes: still placing", 1, snapshot.placing);
		CHECK_TRUE("four failed passes: no forfeit yet", harness.forfeits.empty());

		// The pocket frees up just before the fifth pass.
		harness.enemies.clear();
		harness.step();
		snapshot = harness.read();
		CHECK_EQ("step 121: the fifth pass succeeds", 1, snapshot.warning);

		for (int index = 122; index < 181; ++index) {
			harness.step();
		}
		// The player steps next to the warned position before it ends.
		harness.playerBounds = Rect{ 1200.0f, 50.0f, 48.0f, 48.0f };
		harness.step();
		snapshot = harness.read();
		CHECK_EQ("step 181: forfeited with no passes left", 1, static_cast<int>(harness.forfeits.size()));
		if (!harness.forfeitSteps.empty()) {
			CHECK_EQ("forfeit step", 181, harness.forfeitSteps.front());
		}
		CHECK_TRUE("never spawned unsafely", harness.releases.empty());
		CHECK_FALSE("no deadlock", harness.system.hasOutstanding());
		CHECK_EQ("slot released", 0, snapshot.reserved);
	}

	void checkHardActiveBudget() {
		// Large steps (0.9 s): the hard bound, not an allowance, forfeits a
		// member whose last warning would only end after it.
		{
			ModuleHarness harness{ 7 };
			harness.obstacles = pocketWorld(64.0f, { 1216.0f });
			const Rect away{ 100.0f, 600.0f, 48.0f, 48.0f };
			const Rect onPocket{ 1200.0f, 50.0f, 48.0f, 48.0f };
			harness.playerBounds = away;
			harness.begin(4);

			const float largeStep = 0.9f;
			harness.step(largeStep);   // 0.0 s active: pass 1, warning 1
			CHECK_EQ("large: warning after activation", 1, harness.read().warning);
			harness.step(largeStep);   // 0.9 s
			harness.playerBounds = onPocket;
			harness.step(largeStep);   // 1.8 s: unsafe, pass 2 fails
			CHECK_EQ("large: placing after an unsafe end", 1, harness.read().placing);
			harness.step(largeStep);   // 2.7 s: pass 3 fails
			harness.step(largeStep);   // 3.6 s: pass 4 fails
			harness.playerBounds = away;
			harness.step(largeStep);   // 4.5 s: pass 5 succeeds, warning 2
			neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("large: warning again at 4.5 s", 1, snapshot.warning);
			CHECK_TRUE("large: nothing forfeited at 4.5 s", harness.forfeits.empty());

			harness.step(largeStep);   // 5.4 s >= 307/60 s
			snapshot = harness.read();
			CHECK_EQ("large: hard bound forfeits at 5.4 s", 1, static_cast<int>(harness.forfeits.size()));
			if (!harness.forfeitSteps.empty()) {
				CHECK_EQ("large: forfeit on the seventh update", 7, harness.forfeitSteps.front());
			}
			CHECK_TRUE("large: a shortened warning never spawns", harness.releases.empty());
			CHECK_FALSE("large: nothing outstanding", harness.system.hasOutstanding());
		}

		// Regression: a safe warning starts at 4.5 s and the next update is
		// 1.5 s long. The warning would complete inside that update, but the
		// update ends at 6.0 s, past the 307/60 s bound: no late spawn.
		{
			ModuleHarness harness{ 7 };
			harness.obstacles = pocketWorld(64.0f, { 1216.0f });
			const Rect away{ 100.0f, 600.0f, 48.0f, 48.0f };
			const Rect onPocket{ 1200.0f, 50.0f, 48.0f, 48.0f };
			harness.playerBounds = away;
			harness.begin(4);

			const float largeStep = 0.9f;
			harness.step(largeStep);   // 0.0 s: pass 1, warning 1
			harness.step(largeStep);   // 0.9 s
			harness.playerBounds = onPocket;
			harness.step(largeStep);   // 1.8 s: unsafe, pass 2 fails
			harness.step(largeStep);   // 2.7 s: pass 3 fails
			harness.step(largeStep);   // 3.6 s: pass 4 fails
			harness.playerBounds = away;
			harness.step(largeStep);   // 4.5 s: pass 5 succeeds, warning starts
			neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("late: a safe warning is running at 4.5 s", 1, snapshot.warning);
			CHECK_EQ("late: its slot is reserved", 1, snapshot.reserved);
			CHECK_TRUE("late: nothing forfeited yet", harness.forfeits.empty());

			// The player stays away, so the position would be safe.
			harness.step(1.5f);        // ends at 6.0 s, past 307/60 s
			snapshot = harness.read();
			CHECK_TRUE("late: no spawn after the hard deadline", harness.releases.empty());
			CHECK_EQ("late: no enemy inserted", 0, harness.living());
			CHECK_EQ("late: forfeited exactly once", 1, static_cast<int>(harness.forfeits.size()));
			if (!harness.forfeits.empty()) {
				const neon::ReinforcementForfeit& forfeit = harness.forfeits.front();
				CHECK_EQ("late: forfeit on the seventh update", 7, harness.forfeitSteps.front());
				CHECK_EQ("late: forfeit key", 400, forfeit.memberKey);
				CHECK_TRUE("late: forfeit keeps its warned position", forfeit.hasPosition);
				CHECK_TRUE(
					"late: forfeit position is the pocket centre",
					forfeit.position.x == 1232.0f && forfeit.position.y == 80.0f);
			}
			CHECK_EQ("late: wave-local loss", 1, snapshot.forfeited);
			CHECK_EQ("late: run-wide loss", 1, snapshot.runForfeited);
			CHECK_TRUE("late: run degraded", snapshot.runDegraded);
			CHECK_EQ("late: nothing spawned", 0, snapshot.spawned);
			CHECK_EQ("late: reservation released", 0, snapshot.reserved);
			CHECK_EQ("late: no warning left", 0, snapshot.warning);
			CHECK_TRUE("late: no marker left", snapshot.markers.empty());
			CHECK_FALSE("late: nothing outstanding", harness.system.hasOutstanding());
			checkConservation("late", snapshot, harness.living(), true);

			harness.step(1.5f);
			CHECK_EQ("late: no second forfeit", 1, static_cast<int>(harness.forfeits.size()));
			CHECK_EQ("late: run-wide loss counted once", 1, harness.read().runForfeited);
			CHECK_TRUE("late: still no spawn", harness.releases.empty());
		}

		// Boundary policy: six updates, the last five each exactly budget / 5
		// long (as a float step). The third warning starts at 4/5 of the
		// budget and completes on the update that ends at the budget, within
		// the documented tolerance. A full warning completing at the deadline
		// is released; the warning is never shortened.
		{
			ModuleHarness harness{ 7 };
			const Rect defaultPlayer = harness.playerBounds;
			const std::vector<neon::Obstacle> fullCover{
				neon::Obstacle{ neon::GameplayConfig{}.worldBounds } };
			harness.begin(4);

			const float boundaryStep = static_cast<float>(
				ReinforcementTuning::hardActiveBudgetSeconds / 5.0);
			CHECK_TRUE(
				"boundary: one step is at least a full warning",
				boundaryStep >= 1.0f);
			CHECK_TRUE(
				"boundary: five steps end within the tolerance of the budget",
				std::fabs(5.0 * static_cast<double>(boundaryStep) -
					ReinforcementTuning::hardActiveBudgetSeconds) <=
					ReinforcementTuning::hardDeadlineTolerance);

			const auto standOnMarker = [&harness]() {
				const neon::ReinforcementSnapshot current = harness.read();
				if (!current.markers.empty()) {
					const Rect marker = current.markers.front().bounds;
					harness.playerBounds = Rect{
						marker.x - 8.0f,
						marker.y - 8.0f,
						48.0f,
						48.0f
					};
				}
			};

			// Update 1 ends at 0: activation, pass 1, warning 1.
			harness.step(boundaryStep);
			CHECK_EQ("boundary: warning 1", 1, harness.read().warning);

			// Update 2 ends at 1 step: warning 1 ends unsafe, pass 2 relocates.
			standOnMarker();
			harness.step(boundaryStep);
			neon::ReinforcementSnapshot snapshot = harness.read();
			CHECK_EQ("boundary: warning 2 running", 1, snapshot.warning);
			if (!snapshot.markers.empty()) {
				CHECK_EQ("boundary: second warning", 2, snapshot.markers.front().warningNumber);
			}

			// Update 3 ends at 2 steps: warning 2 ends unsafe, pass 3 finds nothing.
			standOnMarker();
			harness.obstacles = fullCover;
			harness.step(boundaryStep);
			CHECK_EQ("boundary: placing after pass 3", 1, harness.read().placing);

			// Update 4 ends at 3 steps: pass 4 finds nothing.
			harness.step(boundaryStep);
			CHECK_EQ("boundary: placing after pass 4", 1, harness.read().placing);

			// Update 5 ends at 4 steps: pass 5 succeeds, warning 3 starts.
			harness.obstacles.clear();
			harness.playerBounds = defaultPlayer;
			harness.step(boundaryStep);
			snapshot = harness.read();
			CHECK_EQ("boundary: warning 3 running", 1, snapshot.warning);
			if (!snapshot.markers.empty()) {
				CHECK_EQ("boundary: third warning", 3, snapshot.markers.front().warningNumber);
			}
			CHECK_TRUE("boundary: nothing forfeited before the deadline", harness.forfeits.empty());

			// Update 6 ends at 5 steps == the budget: the full warning completes
			// exactly at the deadline and is released.
			harness.step(boundaryStep);
			snapshot = harness.read();
			CHECK_EQ("boundary: released at the deadline", 1, static_cast<int>(harness.releases.size()));
			if (!harness.releaseSteps.empty()) {
				CHECK_EQ("boundary: release on the sixth update", 6, harness.releaseSteps.front());
			}
			CHECK_TRUE("boundary: no forfeit", harness.forfeits.empty());
			CHECK_EQ("boundary: spawned", 1, snapshot.spawned);
			CHECK_EQ("boundary: reservation released", 0, snapshot.reserved);
			CHECK_FALSE("boundary: nothing outstanding", harness.system.hasOutstanding());
			checkConservation("boundary", snapshot, harness.living(), true);
		}

		// 60 Hz: the longest allowed sequence ends well inside 307 steps.
		// Passes at steps 1 and 31 find nothing (the whole world is covered for
		// those two steps only); the pass at 61 succeeds; every warning end
		// (121, 181, 241) is made unsafe by the player standing on it, so the
		// open world lets each relocation succeed elsewhere.
		{
			ModuleHarness harness{ 7 };
			const Rect defaultPlayer = harness.playerBounds;
			const std::vector<neon::Obstacle> fullCover{
				neon::Obstacle{ neon::GameplayConfig{}.worldBounds } };
			harness.begin(4);

			for (int step = 1; step <= 400 && harness.forfeits.empty(); ++step) {
				const bool blockPass = step == 1 || step == 31;
				const bool blockWarningEnd =
					step == 121 || step == 181 || step == 241;

				harness.obstacles = blockPass
					? fullCover
					: std::vector<neon::Obstacle>{};

				harness.playerBounds = defaultPlayer;
				if (blockWarningEnd) {
					const neon::ReinforcementSnapshot current = harness.read();
					if (!current.markers.empty()) {
						const Rect marker = current.markers.front().bounds;
						harness.playerBounds = Rect{
							marker.x - 8.0f,
							marker.y - 8.0f,
							48.0f,
							48.0f
						};
					}
				}
				harness.step();
			}
			CHECK_EQ("60 Hz: one forfeit", 1, static_cast<int>(harness.forfeits.size()));
			if (!harness.forfeitSteps.empty()) {
				CHECK_EQ(
					"60 Hz: forfeited when the third warning ends",
					241,
					harness.forfeitSteps.front());
				CHECK_TRUE(
					"60 Hz: 240 active steps after activation, under 307",
					harness.forfeitSteps.front() - 1 <= 307);
			}
			CHECK_TRUE("60 Hz: never spawned", harness.releases.empty());
		}
	}

	void checkDeterminismSelectedSeedsAndNoReseed() {
		const auto firstMarker =
			[](std::uint32_t seed, int wave) {
				ModuleHarness harness{ 16, seed };
				harness.begin(wave);
				harness.step();
				const neon::ReinforcementSnapshot snapshot = harness.read();
				return snapshot.markers.empty()
					? Rect{ -1.0f, -1.0f, 0.0f, 0.0f }
					: snapshot.markers.front().bounds;
			};

		const Rect first = firstMarker(testSeed, 4);
		const Rect second = firstMarker(testSeed, 4);
		CHECK_TRUE("same seed: a marker exists", first.w > 0.0f);
		CHECK_TRUE("same seed: identical placement", sameRect(first, second));

		// Selected seeds: at least two of them must place differently. This
		// does not claim that every pair of seeds differs.
		const std::array<std::uint32_t, 4> seeds{ { 101u, 202u, 303u, 404u } };
		std::vector<Rect> placements{};
		for (std::uint32_t seed : seeds) {
			placements.push_back(firstMarker(seed, 4));
		}
		bool anyDifferent = false;
		for (std::size_t index = 1; index < placements.size(); ++index) {
			anyDifferent = anyDifferent ||
				!sameRect(placements[0], placements[index]);
		}
		CHECK_TRUE("selected seeds produce at least two placements", anyDifferent);

		// Wave-local clearing does not reseed: a run that already placed in
		// wave 4 places differently in wave 5 than a fresh run would.
		ModuleHarness continued{ 16, testSeed };
		continued.begin(4);
		continued.step();
		continued.system.closeWave();
		continued.begin(5);
		continued.step();
		const neon::ReinforcementSnapshot continuedSnapshot = continued.read();

		const Rect fresh = firstMarker(testSeed, 5);
		CHECK_TRUE("continued wave 5 has a marker", !continuedSnapshot.markers.empty());
		if (!continuedSnapshot.markers.empty()) {
			CHECK_FALSE(
				"the stream continues across waves",
				sameRect(continuedSnapshot.markers.front().bounds, fresh));
		}
	}

	void checkCloseAbandonAndResetRun() {
		ModuleHarness harness{};
		harness.begin(4);
		harness.step();
		CHECK_EQ("abandon: warning before", 2, harness.read().warning);

		harness.system.abandonWave();
		neon::ReinforcementSnapshot snapshot = harness.read();
		CHECK_FALSE("abandon: no plan", snapshot.planned);
		CHECK_EQ("abandon: no budget", 0, snapshot.budget);
		CHECK_TRUE("abandon: no markers", snapshot.markers.empty());
		CHECK_FALSE("abandon: nothing outstanding", harness.system.hasOutstanding());
		CHECK_TRUE("abandon: not a forfeit", harness.forfeits.empty());
		CHECK_EQ("abandon: run-wide loss unchanged", 0, snapshot.runForfeited);

		// Closing a resolved wave keeps its wave-local counts readable.
		ModuleHarness closing{};
		closing.begin(4);
		for (int index = 0; index < 61; ++index) {
			closing.step();
		}
		CHECK_EQ("close: both spawned", 2, closing.read().spawned);
		closing.system.closeWave();
		snapshot = closing.read();
		CHECK_TRUE("close: plan stays readable", snapshot.planned);
		CHECK_EQ("close: spawned stays readable", 2, snapshot.spawned);
		closing.step();
		CHECK_EQ("close: a closed wave does nothing", 2, closing.read().spawned);

		// A new run clears the run-wide record.
		ModuleHarness degraded{ 7 };
		degraded.obstacles = pocketWorld(64.0f, { 1216.0f });
		degraded.playerBounds = Rect{ 1200.0f, 50.0f, 48.0f, 48.0f };
		degraded.begin(4);
		for (int index = 0; index < 200 && degraded.forfeits.empty(); ++index) {
			degraded.step();
		}
		CHECK_TRUE("reset: degraded before", degraded.read().runDegraded);
		degraded.system.resetRun(testSeed);
		snapshot = degraded.read();
		CHECK_FALSE("reset: degraded flag cleared", snapshot.runDegraded);
		CHECK_EQ("reset: run-wide loss cleared", 0, snapshot.runForfeited);
		CHECK_FALSE("reset: no plan", snapshot.planned);
	}

	// ------------------------------------------------------------------
	// Simulation driver: public interface and InputCommand only
	// ------------------------------------------------------------------

	enum class Policy {
		// No movement and no fire.
		Hold,
		// Fire at the nearest visible enemy without moving.
		KillStationary,
		// Fire at the nearest visible enemy; walk towards the nearest enemy
		// along a grid path when none is visible.
		KillHunting,
		// Fire at the nearest visible enemy while keeping distance from
		// enemies, sidestepping enemy bullets and avoiding walls; approach
		// only when no enemy is near and none is visible.
		Kite
	};

	bool isTerminal(GameState state) {
		return state == GameState::Gameover ||
			state == GameState::Victory;
	}

	std::vector<neon::Obstacle> obstaclesOf(
		const neon::GameSnapshot& snapshot) {
		std::vector<neon::Obstacle> result{};
		result.reserve(snapshot.obstacles.size());
		for (const neon::ObstacleSnapshot& obstacle : snapshot.obstacles) {
			result.emplace_back(obstacle.bounds);
		}
		return result;
	}

	std::string describe(const neon::GameSnapshot& snapshot) {
		const neon::ReinforcementSnapshot& reinforcements =
			snapshot.reinforcements;
		std::ostringstream out;
		out << "state=" << static_cast<int>(snapshot.state)
			<< " wave=" << snapshot.currentWave
			<< " enemies=" << snapshot.enemies.size()
			<< " player=(" << snapshot.player.bounds.x
			<< "," << snapshot.player.bounds.y << ")"
			<< " hp=" << snapshot.player.health
			<< " score=" << snapshot.score
			<< " reinforcements[w=" << reinforcements.wave
			<< " b=" << reinforcements.budget
			<< " q=" << reinforcements.queued
			<< " p=" << reinforcements.placing
			<< " wn=" << reinforcements.warning
			<< " s=" << reinforcements.spawned
			<< " f=" << reinforcements.forfeited
			<< " hold=" << reinforcements.holding
			<< " runF=" << reinforcements.runForfeited << "]";
		return out.str();
	}

	Vec2 normalized(Vec2 value) {
		const float length = std::sqrt(value.x * value.x + value.y * value.y);
		if (length <= 0.0f) {
			return Vec2{};
		}
		return Vec2{ value.x / length, value.y / length };
	}

	bool playerCellIsFree(
		const Rect& rect,
		const Rect& world,
		const std::vector<neon::Obstacle>& obstacles) {

		if (rect.x < world.x ||
			rect.y < world.y ||
			rect.x + rect.w > world.x + world.w ||
			rect.y + rect.h > world.y + world.h) {
			return false;
		}
		const Rect padded = neon::inflateRect(rect, 3.0f);
		for (const neon::Obstacle& obstacle : obstacles) {
			if (neon::intersects(padded, obstacle.bounds())) {
				return false;
			}
		}
		return true;
	}

	// One movement direction along a breadth-first path over a 16 px grid
	// from the player towards a target point. Test-side navigation only.
	Vec2 pathDirection(
		const neon::GameSnapshot& snapshot,
		Vec2 target) {

		const Rect world = neon::GameplayConfig{}.worldBounds;
		const std::vector<neon::Obstacle> obstacles = obstaclesOf(snapshot);
		const Rect player = snapshot.player.bounds;
		const Vec2 playerCenter = rectCenter(player);
		const float cell = 16.0f;

		const int columns =
			static_cast<int>((world.w - player.w) / cell) + 1;
		const int rows =
			static_cast<int>((world.h - player.h) / cell) + 1;
		if (columns <= 0 || rows <= 0) {
			return normalized(Vec2{
				target.x - playerCenter.x,
				target.y - playerCenter.y });
		}

		const auto clampIndex = [](long value, int count) {
			return static_cast<int>(std::max(
				0L,
				std::min(static_cast<long>(count - 1), value)));
		};

		const int startColumn = clampIndex(
			std::lround((player.x - world.x) / cell), columns);
		const int startRow = clampIndex(
			std::lround((player.y - world.y) / cell), rows);
		const int goalColumn = clampIndex(
			std::lround((target.x - player.w * 0.5f - world.x) / cell),
			columns);
		const int goalRow = clampIndex(
			std::lround((target.y - player.h * 0.5f - world.y) / cell),
			rows);

		const int start = startRow * columns + startColumn;
		const int goal = goalRow * columns + goalColumn;

		std::vector<int> parent(
			static_cast<std::size_t>(columns * rows), -2);
		std::vector<int> queue{};
		queue.reserve(static_cast<std::size_t>(columns * rows));
		parent[static_cast<std::size_t>(start)] = -1;
		queue.push_back(start);

		int closest = start;
		long closestDistance = -1;
		bool reachedGoal = false;

		const int offsets[4][2] = {
			{ 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }
		};

		for (std::size_t head = 0; head < queue.size(); ++head) {
			const int current = queue[head];
			const int column = current % columns;
			const int row = current / columns;

			const long deltaColumn = column - goalColumn;
			const long deltaRow = row - goalRow;
			const long distance =
				deltaColumn * deltaColumn + deltaRow * deltaRow;
			if (closestDistance < 0 || distance < closestDistance) {
				closestDistance = distance;
				closest = current;
			}
			if (current == goal) {
				reachedGoal = true;
				break;
			}

			for (const auto& offset : offsets) {
				const int nextColumn = column + offset[0];
				const int nextRow = row + offset[1];
				if (nextColumn < 0 || nextColumn >= columns ||
					nextRow < 0 || nextRow >= rows) {
					continue;
				}
				const int next = nextRow * columns + nextColumn;
				if (parent[static_cast<std::size_t>(next)] != -2) {
					continue;
				}
				const Rect nextRect{
					world.x + static_cast<float>(nextColumn) * cell,
					world.y + static_cast<float>(nextRow) * cell,
					player.w,
					player.h
				};
				if (!playerCellIsFree(nextRect, world, obstacles)) {
					continue;
				}
				parent[static_cast<std::size_t>(next)] = current;
				queue.push_back(next);
			}
		}

		const int destination = reachedGoal ? goal : closest;
		if (destination == start) {
			return normalized(Vec2{
				target.x - playerCenter.x,
				target.y - playerCenter.y });
		}

		int stepCell = destination;
		while (parent[static_cast<std::size_t>(stepCell)] != start &&
			parent[static_cast<std::size_t>(stepCell)] >= 0) {
			stepCell = parent[static_cast<std::size_t>(stepCell)];
		}

		const Vec2 waypoint{
			world.x + static_cast<float>(stepCell % columns) * cell,
			world.y + static_cast<float>(stepCell / columns) * cell
		};
		return normalized(Vec2{
			waypoint.x - player.x,
			waypoint.y - player.y });
	}

	class RunDriver {
	public:
		explicit RunDriver(neon::Simulation& simulation)
			: simulation_(simulation),
			last_(simulation.snapshot()),
			previous_(last_) {
		}

		void step(const InputCommand& command) {
			previous_ = last_;
			simulation_.step(command, fixedStep);
			events_ = simulation_.consumeEvents();
			presentations_ = simulation_.consumePresentationEvents();
			last_ = simulation_.snapshot();
			allEvents_.insert(
				allEvents_.end(),
				events_.begin(),
				events_.end());
		}

		InputCommand command(Policy policy) const {
			if (last_.state == GameState::UpgradeSelection) {
				return makeSelectCommand(0);
			}

			const Vec2 origin = rectCenter(last_.player.bounds);
			InputCommand result{};
			result.aimPosition = Vec2{ origin.x + 1.0f, origin.y };

			if (last_.state != GameState::Playing ||
				policy == Policy::Hold) {
				return result;
			}

			const std::vector<neon::Obstacle> obstacles =
				obstaclesOf(last_);
			const neon::EnemySnapshot* visible = nullptr;
			const neon::EnemySnapshot* nearest = nullptr;
			float visibleDistance = 0.0f;
			float nearestDistance = 0.0f;

			for (const neon::EnemySnapshot& enemy : last_.enemies) {
				if (!enemy.alive) {
					continue;
				}
				const Vec2 center = rectCenter(enemy.bounds);
				const float distance = std::hypot(
					center.x - origin.x,
					center.y - origin.y);
				if (nearest == nullptr || distance < nearestDistance) {
					nearest = &enemy;
					nearestDistance = distance;
				}
				if ((visible == nullptr || distance < visibleDistance) &&
					neon::hasLineOfSight(origin, center, obstacles)) {
					visible = &enemy;
					visibleDistance = distance;
				}
			}

			// The evasive player keeps its distance and sidesteps bullets
			// while it fires; the other policies never move while firing.
			const Vec2 evade = policy == Policy::Kite
				? kiteMovement(obstacles)
				: Vec2{};

			if (visible != nullptr) {
				result.aimPosition = leadPoint(*visible, origin);
				result.fireHeld = true;
				result.movement = evade;
				return result;
			}

			if (policy == Policy::Kite &&
				(evade.x != 0.0f || evade.y != 0.0f)) {
				result.movement = evade;
				return result;
			}

			if (nearest != nullptr &&
				(policy == Policy::KillHunting ||
					(policy == Policy::Kite && nearestDistance > 260.0f))) {
				const Vec2 center = rectCenter(nearest->bounds);
				result.movement = pathDirection(last_, center);
				result.aimPosition = center;
			}

			return result;
		}

		// Test-side evasion for the canonical production profile: move away
		// from nearby enemies, sidestep enemy bullets heading for the player,
		// and keep clear of walls and obstacles. Returns a unit vector, or
		// zero when nothing is close.
		Vec2 kiteMovement(
			const std::vector<neon::Obstacle>& obstacles) const {

			const Rect world = neon::GameplayConfig{}.worldBounds;
			const Vec2 origin = rectCenter(last_.player.bounds);
			Vec2 push{};

			for (const neon::EnemySnapshot& enemy : last_.enemies) {
				if (!enemy.alive) {
					continue;
				}
				const Vec2 center = rectCenter(enemy.bounds);
				Vec2 away{ origin.x - center.x, origin.y - center.y };
				float distance = std::hypot(away.x, away.y);
				if (distance < 0.001f) {
					away = Vec2{ 1.0f, 0.0f };
					distance = 1.0f;
				}
				const float danger =
					enemy.kind == neon::EnemyKind::Chaser ? 170.0f : 140.0f;
				if (distance < danger) {
					const float weight = 2.0f * (danger - distance) / danger;
					push.x += away.x / distance * weight;
					push.y += away.y / distance * weight;
				}
			}

			for (const neon::ProjectileSnapshot& projectile :
				last_.projectiles) {
				if (projectile.faction != neon::ProjectileFaction::Enemy) {
					continue;
				}
				const Vec2 center = rectCenter(projectile.bounds);
				const Vec2 relative{ origin.x - center.x, origin.y - center.y };
				const float distance = std::hypot(relative.x, relative.y);
				const Vec2 direction = normalized(projectile.direction);
				const float along =
					relative.x * direction.x + relative.y * direction.y;
				if (distance > 220.0f || along <= 0.0f) {
					continue;
				}
				const Vec2 lateral{
					relative.x - direction.x * along,
					relative.y - direction.y * along
				};
				const float lateralLength = std::hypot(lateral.x, lateral.y);
				if (lateralLength >= 40.0f) {
					continue;
				}
				const Vec2 sidestep = lateralLength > 0.5f
					? Vec2{ lateral.x / lateralLength, lateral.y / lateralLength }
					: Vec2{ -direction.y, direction.x };
				push.x += sidestep.x * 1.5f;
				push.y += sidestep.y * 1.5f;
			}

			const float wallMargin = 100.0f;
			if (origin.x - world.x < wallMargin) {
				push.x += (wallMargin - (origin.x - world.x)) / wallMargin;
			}
			if (world.x + world.w - origin.x < wallMargin) {
				push.x -= (wallMargin - (world.x + world.w - origin.x)) / wallMargin;
			}
			if (origin.y - world.y < wallMargin) {
				push.y += (wallMargin - (origin.y - world.y)) / wallMargin;
			}
			if (world.y + world.h - origin.y < wallMargin) {
				push.y -= (wallMargin - (world.y + world.h - origin.y)) / wallMargin;
			}

			const float obstacleMargin = 60.0f;
			for (const neon::Obstacle& obstacle : obstacles) {
				const Rect bounds = obstacle.bounds();
				const Vec2 closest{
					std::clamp(origin.x, bounds.x, bounds.x + bounds.w),
					std::clamp(origin.y, bounds.y, bounds.y + bounds.h)
				};
				const Vec2 away{ origin.x - closest.x, origin.y - closest.y };
				const float distance = std::hypot(away.x, away.y);
				if (distance > 0.001f && distance < obstacleMargin) {
					const float weight =
						(obstacleMargin - distance) / obstacleMargin;
					push.x += away.x / distance * weight;
					push.y += away.y / distance * weight;
				}
			}

			if (std::hypot(push.x, push.y) < 0.05f) {
				return Vec2{};
			}
			return normalized(push);
		}

		const neon::GameSnapshot& last() const noexcept {
			return last_;
		}

		const neon::GameSnapshot& previous() const noexcept {
			return previous_;
		}

		const std::vector<neon::GameEvent>& events() const noexcept {
			return events_;
		}

		const std::vector<neon::PresentationEvent>&
			presentations() const noexcept {
			return presentations_;
		}

		const std::vector<neon::GameEvent>& allEvents() const noexcept {
			return allEvents_;
		}

	private:
		Vec2 leadPoint(
			const neon::EnemySnapshot& enemy,
			Vec2 origin) const {

			const Vec2 center = rectCenter(enemy.bounds);
			Vec2 velocity{};
			for (const neon::EnemySnapshot& before : previous_.enemies) {
				if (before.id == enemy.id) {
					const Vec2 previousCenter = rectCenter(before.bounds);
					velocity = Vec2{
						(center.x - previousCenter.x) / fixedStep,
						(center.y - previousCenter.y) / fixedStep
					};
					break;
				}
			}

			const float projectileSpeed =
				last_.ruleset == GameplayRuleset::Roguelite
				? last_.rogueliteStats.projectileSpeed
				: last_.upgradeStats.projectileSpeed;
			if (projectileSpeed <= 1.0f) {
				return center;
			}

			const float flightTime = std::hypot(
				center.x - origin.x,
				center.y - origin.y) / projectileSpeed;
			return Vec2{
				center.x + velocity.x * flightTime,
				center.y + velocity.y * flightTime
			};
		}

		neon::Simulation& simulation_;
		neon::GameSnapshot last_;
		neon::GameSnapshot previous_;
		std::vector<neon::GameEvent> events_{};
		std::vector<neon::PresentationEvent> presentations_{};
		std::vector<neon::GameEvent> allEvents_{};
	};

	template <typename Done>
	bool driveUntil(
		RunDriver& driver,
		Policy policy,
		int maximumSteps,
		Done done) {

		for (int index = 0; index < maximumSteps; ++index) {
			if (done(driver)) {
				return true;
			}
			if (isTerminal(driver.last().state)) {
				return false;
			}
			driver.step(driver.command(policy));
		}
		return done(driver);
	}

	bool driveToWaveStart(
		RunDriver& driver,
		int wave,
		Policy policy) {

		const bool reached = driveUntil(
			driver,
			policy,
			60 * 60 * 20,
			[wave](const RunDriver& current) {
				return hasEventWithValue(
					current.events(),
					GameEventType::WaveStarted,
					wave);
			});
		CHECK_TRUE(
			"reached the start of wave " + std::to_string(wave) +
				" (" + describe(driver.last()) + ")",
			reached);
		return reached;
	}

	// The extended production profile plus test-only combat values that make
	// a scripted player clear waves quickly and survive long waits. The
	// per-wave maximum stays at the production value 16.
	neon::GameplayConfig makeTrialConfig(int maximumWaves) {
		neon::GameplayConfig config =
			neon::makeProductionGameplayConfig(
				GameplayRuleset::Roguelite,
				RogueliteContentVersion::Extended);
		config.maximumWaves = maximumWaves;
		config.randomSeed = testSeed;
		config.waveIntermissionDuration = 0.0f;
		config.playerInitialHealth = 1000000;
		config.enemyHealth = 1;
		config.shooterHealth = 1;
		config.shooterRetreatDistance = 0.0f;
		config.shooterApproachDistance = 0.0f;
		config.fireInterval = 0.05f;
		config.magazineCapacity = 200;
		config.playerProjectileSpeed = 1500.0f;
		config.playerProjectileSpreadDegrees = 0.0f;
		return config;
	}

	std::vector<EntityId> enemyIds(const neon::GameSnapshot& snapshot) {
		std::vector<EntityId> result{};
		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			result.push_back(enemy.id);
		}
		return result;
	}

	const neon::EnemySnapshot* findEnemy(
		const neon::GameSnapshot& snapshot,
		EntityId id) {
		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			if (enemy.id == id) {
				return &enemy;
			}
		}
		return nullptr;
	}

	int enemyDeathsIn(const std::vector<neon::GameEvent>& events) {
		return static_cast<int>(std::count_if(
			events.begin(),
			events.end(),
			[](const neon::GameEvent& event) {
				return event.type == GameEventType::EntityDied &&
					event.sourceKind == GameEntityKind::Enemy;
			}));
	}

	// When each member's current warning started, by logical key. The
	// clock is supplied by the caller (ticks, or Playing steps when a case
	// pauses).
	struct WarningClock {
		struct Start {
			int warningNumber = 0;
			std::uint64_t at = 0;
			Rect bounds{};
		};

		std::map<int, Start> starts{};

		void observe(
			const neon::ReinforcementSnapshot& snapshot,
			std::uint64_t now) {
			for (const neon::ReinforcementMarkerSnapshot& marker :
				snapshot.markers) {
				auto found = starts.find(marker.memberKey);
				if (found == starts.end() ||
					found->second.warningNumber != marker.warningNumber) {
					starts[marker.memberKey] =
						Start{ marker.warningNumber, now, marker.bounds };
				}
			}
		}

		// A spawn must follow its last warning start by exactly 60 steps and
		// appear at that warning's position.
		void checkSpawn(
			const std::string& label,
			const neon::GameEvent& spawn,
			std::uint64_t now) const {
			const auto found = starts.find(spawn.value);
			CHECK_TRUE(label + ": the spawned member had a warning", found != starts.end());
			if (found == starts.end()) {
				return;
			}
			CHECK_EQ(
				label + ": spawned exactly 60 steps after its warning began",
				std::uint64_t{ 60 },
				now - found->second.at);
			const Vec2 center = rectCenter(found->second.bounds);
			CHECK_TRUE(
				label + ": spawned at its warned position",
				spawn.position.x == center.x &&
					spawn.position.y == center.y);
		}
	};

	// Per-wave settlement ledger for long runs.
	struct WaveLedger {
		std::array<int, 12> started{};
		std::array<int, 12> completed{};
		std::array<int, 12> initial{};
		std::array<int, 12> deaths{};
		std::array<int, 12> spawned{};
		std::array<int, 12> forfeited{};
		WarningClock clock{};
		int totalDeaths = 0;
		int panelsOpened = 0;
		std::vector<int> panelWaves{};

		static int& at(std::array<int, 12>& values, int wave) {
			static int discard = 0;
			if (wave < 0 || wave >= 12) {
				discard = 0;
				return discard;
			}
			return values[static_cast<std::size_t>(wave)];
		}

		int value(const std::array<int, 12>& values, int wave) const {
			if (wave < 0 || wave >= 12) {
				return 0;
			}
			return values[static_cast<std::size_t>(wave)];
		}

		void observe(
			const neon::GameSnapshot& before,
			const RunDriver& driver,
			std::uint64_t tick,
			int reinforcementHealth,
			const std::vector<EntityId>& encounterIds = {}) {

			const neon::GameSnapshot& after = driver.last();
			const int beforeWave = before.currentWave;
			std::vector<int> completedWaves{};
			bool offered = false;

			for (const neon::GameEvent& event : driver.events()) {
				switch (event.type) {
				case GameEventType::WaveStarted:
					++at(started, event.value);
					at(initial, event.value) =
						static_cast<int>(after.enemies.size());
					break;
				case GameEventType::WaveCompleted:
					++at(completed, event.value);
					completedWaves.push_back(event.value);
					break;
				case GameEventType::EntityDied:
					if (event.sourceKind == GameEntityKind::Enemy &&
						std::find(encounterIds.begin(), encounterIds.end(), event.sourceId) == encounterIds.end()) {
						++at(deaths, beforeWave);
						++totalDeaths;
					}
					break;
				case GameEventType::ReinforcementSpawned: {
					const int wave =
						neon::reinforcementMemberKeyWave(event.value);
					++at(spawned, wave);
					CHECK_EQ("spawn belongs to the running wave", beforeWave, wave);
					CHECK_TRUE(
						"spawn names a real enemy",
						event.sourceKind == GameEntityKind::Enemy &&
							event.sourceId != neon::invalidEntityId);
					const neon::EnemySnapshot* enemy =
						findEnemy(after, event.sourceId);
					CHECK_TRUE("spawned enemy is in the snapshot", enemy != nullptr);
					if (enemy != nullptr) {
						CHECK_TRUE(
							"reinforcements are ordinary chasers",
							enemy->kind == neon::EnemyKind::Chaser);
						if (reinforcementHealth > 0) {
							CHECK_EQ(
								"reinforcement health",
								reinforcementHealth,
								enemy->health);
						}
					}
					clock.checkSpawn("wave " + std::to_string(wave), event, tick);
					break;
				}
				case GameEventType::ReinforcementForfeited:
					++at(
						forfeited,
						neon::reinforcementMemberKeyWave(event.value));
					CHECK_TRUE(
						"a forfeit names no entity",
						event.sourceKind == GameEntityKind::None &&
							event.sourceId == neon::invalidEntityId);
					break;
				case GameEventType::CoreOffered:
				case GameEventType::StrengtheningOffered:
				case GameEventType::UpgradeOffered:
					offered = true;
					break;
				default:
					break;
				}
			}

			if (offered) {
				++panelsOpened;
				CHECK_FALSE(
					"a selection panel opens only on a true completion",
					completedWaves.empty());
				if (!completedWaves.empty()) {
					panelWaves.push_back(completedWaves.front());
				}
			}

			for (int wave : completedWaves) {
				const std::string label =
					"wave " + std::to_string(wave) + " settlement";
				CHECK_EQ(
					label + ": deaths == initial + spawned",
					value(initial, wave) + value(spawned, wave),
					value(deaths, wave));
				CHECK_EQ(
					label + ": every member resolved",
					productionBudget(wave),
					value(spawned, wave) + value(forfeited, wave));

				// A zero-length intermission starts the next wave in the same
				// step; its plan must be the new wave's, not cleared after.
				if (hasEventWithValue(
						driver.events(),
						GameEventType::WaveStarted,
						wave + 1) &&
					wave + 1 >= ReinforcementTuning::firstReinforcedWave) {
					const neon::ReinforcementSnapshot& next =
						after.reinforcements;
					CHECK_TRUE(label + ": next wave planned at once", next.planned);
					CHECK_EQ(label + ": next wave number", wave + 1, next.wave);
					CHECK_EQ(
						label + ": next wave fully queued",
						productionBudget(wave + 1),
						next.queued);
				}
			}

			clock.observe(after.reinforcements, tick);

			if (after.state == GameState::Playing &&
				after.bossEncounter.phase == neon::BossEncounterPhase::Inactive) {
				if (after.reinforcements.planned) {
					checkConservation(
						"wave " + std::to_string(after.currentWave),
						after.reinforcements,
						static_cast<int>(after.enemies.size()),
						true);
				}
				if (after.currentWave > 0 && after.enemies.empty()) {
					CHECK_TRUE(
						"an empty arena while Playing always has outstanding members",
						outstandingOf(after.reinforcements) > 0);
				}
			}
		}
	};

	// ------------------------------------------------------------------
	// Simulation cases
	// ------------------------------------------------------------------

	void checkProductionPlanSettlesEveryWave() {
		neon::Simulation simulation{ makeTrialConfig(10) };
		RunDriver driver{ simulation };
		WaveLedger ledger{};
		std::vector<EntityId> encounterIds;
		int encounterDeaths = 0;

		const int maximumSteps = 60 * 60 * 30;
		int steps = 0;
		while (!isTerminal(driver.last().state) && steps < maximumSteps) {
			const neon::GameSnapshot before = driver.last();
			driver.step(driver.command(Policy::KillHunting));
			++steps;
			for (const auto& event : driver.events()) {
				if (event.type == GameEventType::BossSpawned || event.type == GameEventType::BossMinionSpawned) {
					CHECK_TRUE("encounter spawn uses a fresh entity id",
						std::find(encounterIds.begin(), encounterIds.end(), event.sourceId) == encounterIds.end());
					encounterIds.push_back(event.sourceId);
				}
				if (event.type == GameEventType::EntityDied &&
					std::find(encounterIds.begin(), encounterIds.end(), event.sourceId) != encounterIds.end()) ++encounterDeaths;
			}
			ledger.observe(before, driver, simulation.tick(), 1, encounterIds);
		}

		CHECK_TRUE(
			"the production plan run reaches Victory (" +
				describe(driver.last()) + ")",
			driver.last().state == GameState::Victory);

		int budgetTotal = 0;
		int spawnedTotal = 0;
		int forfeitedTotal = 0;
		for (int wave = 1; wave <= 10; ++wave) {
			const std::string label = "wave " + std::to_string(wave);
			CHECK_EQ(label + " started once", 1, ledger.value(ledger.started, wave));
			CHECK_EQ(label + " completed once", 1, ledger.value(ledger.completed, wave));
			CHECK_TRUE(
				label + " initial count within the planned initial",
				ledger.value(ledger.initial, wave) >= 1 &&
					ledger.value(ledger.initial, wave) <= wave + 2);
			budgetTotal += productionBudget(wave);
			spawnedTotal += ledger.value(ledger.spawned, wave);
			forfeitedTotal += ledger.value(ledger.forfeited, wave);
		}
		CHECK_EQ("planned reinforcement total", 21, budgetTotal);
		CHECK_EQ("every planned member resolved", 21, spawnedTotal + forfeitedTotal);

		const neon::ReinforcementSnapshot& endReadout =
			driver.last().reinforcements;
		CHECK_EQ("run-wide spawned", spawnedTotal, endReadout.runSpawned);
		CHECK_EQ("run-wide forfeited", forfeitedTotal, endReadout.runForfeited);
		CHECK_EQ(
			"degraded exactly when something was lost",
			forfeitedTotal > 0,
			endReadout.runDegraded);
		CHECK_EQ("ordinary plus encounter deaths each award 100", 100 * (ledger.totalDeaths + encounterDeaths), driver.last().score);
		CHECK_EQ("all spawned encounter enemies settle", static_cast<int>(encounterIds.size()), encounterDeaths);
		CHECK_EQ("Boss encounter starts once", 1, countEvents(driver.allEvents(), GameEventType::BossEncounterStarted));
		CHECK_EQ("Boss spawns once", 1, countEvents(driver.allEvents(), GameEventType::BossSpawned));
		CHECK_EQ("Boss encounter completes once", 1, countEvents(driver.allEvents(), GameEventType::BossEncounterCompleted));
		CHECK_EQ(
			"reinforcement spawn events",
			spawnedTotal,
			countEvents(driver.allEvents(), GameEventType::ReinforcementSpawned));
		CHECK_EQ(
			"reinforcement forfeit events",
			forfeitedTotal,
			countEvents(driver.allEvents(), GameEventType::ReinforcementForfeited));
		CHECK_EQ("WaveStarted exactly ten times", 10, countEvents(driver.allEvents(), GameEventType::WaveStarted));
		CHECK_EQ("WaveCompleted exactly ten times", 10, countEvents(driver.allEvents(), GameEventType::WaveCompleted));

		const std::vector<int> expectedPanels{ 1, 2, 3, 4, 6, 7, 8 };
		CHECK_EQ("seven selection panels", 7, ledger.panelsOpened);
		CHECK_TRUE("panels follow the authored node waves", ledger.panelWaves == expectedPanels);
	}

	void checkDeadlineActivationAndFullWarningInSimulation() {
		neon::Simulation simulation{ makeTrialConfig(10) };
		RunDriver driver{ simulation };
		if (!driveToWaveStart(driver, 4, Policy::KillHunting)) {
			return;
		}

		const int initial = static_cast<int>(driver.last().enemies.size());
		CHECK_TRUE("wave 4 has its initial enemies", initial > 0 && initial <= 6);
		const neon::ReinforcementSnapshot start = driver.last().reinforcements;
		CHECK_TRUE("wave 4 planned", start.planned);
		CHECK_EQ("wave 4 budget", 2, start.budget);
		CHECK_EQ("wave 4 queued", 2, start.queued);
		CHECK_EQ("wave 4 living cap", 8, start.livingCap);

		const std::vector<EntityId> initialIds = enemyIds(driver.last());
		const int expectedActivation = initial <= 3 ? 1 : 480;
		WarningClock clock{};
		int activationStep = -1;
		int spawnedSeen = 0;

		for (int playing = 1; playing <= 700 && spawnedSeen < 2; ++playing) {
			driver.step(InputCommand{});
			const neon::GameSnapshot& after = driver.last();
			const neon::ReinforcementSnapshot& snapshot = after.reinforcements;
			const int living = static_cast<int>(after.enemies.size());

			if (after.state != GameState::Playing) {
				CHECK_TRUE("wave 4 hold stays Playing (" + describe(after) + ")", false);
				return;
			}
			checkConservation("wave 4 hold", snapshot, living, true);

			if (activationStep < 0 && snapshot.activeGroup >= 0) {
				activationStep = playing;
			}
			if (activationStep < 0) {
				CHECK_EQ("before activation: queued", 2, snapshot.queued);
				CHECK_TRUE("before activation: no markers", snapshot.markers.empty());
			}

			for (const neon::GameEvent& event : driver.events()) {
				if (event.type == GameEventType::ReinforcementSpawned) {
					++spawnedSeen;
					clock.checkSpawn("wave 4 hold", event, static_cast<std::uint64_t>(playing));
					CHECK_TRUE(
						"the new enemy is not an initial enemy",
						std::find(initialIds.begin(), initialIds.end(), event.sourceId) ==
							initialIds.end());
					const neon::EnemySnapshot* enemy = findEnemy(after, event.sourceId);
					CHECK_TRUE("the new enemy exists", enemy != nullptr);
					if (enemy != nullptr) {
						CHECK_TRUE("the new enemy is a chaser", enemy->kind == neon::EnemyKind::Chaser);
						CHECK_EQ("the new enemy has wave-4 health", 1, enemy->health);
					}
				}
				CHECK_TRUE(
					"no forfeit while holding still",
					event.type != GameEventType::ReinforcementForfeited);
			}

			if (spawnedSeen == 0) {
				CHECK_EQ("markers are not enemies: living unchanged", initial, living);
			}
			clock.observe(snapshot, static_cast<std::uint64_t>(playing));
		}

		CHECK_EQ("activation Playing step", expectedActivation, activationStep);
		CHECK_EQ("both members spawned", 2, spawnedSeen);
		CHECK_EQ(
			"living includes both reinforcements",
			initial + 2,
			static_cast<int>(driver.last().enemies.size()));

		int deaths = 0;
		bool completed = false;
		for (int index = 0; index < 60 * 60 * 5 && !completed; ++index) {
			driver.step(driver.command(Policy::KillHunting));
			deaths += enemyDeathsIn(driver.events());
			completed = hasEventWithValue(
				driver.events(), GameEventType::WaveCompleted, 4);
		}
		CHECK_TRUE("wave 4 completes (" + describe(driver.last()) + ")", completed);
		CHECK_EQ("wave 4 deaths == initial + 2", initial + 2, deaths);
	}

	void checkCapacityHoldsEligibleGroupInSimulation() {
		neon::Simulation simulation{ makeTrialConfig(10) };
		RunDriver driver{ simulation };
		if (!driveToWaveStart(driver, 5, Policy::KillHunting)) {
			return;
		}

		const int initial = static_cast<int>(driver.last().enemies.size());
		if (initial + 3 <= 9) {
			neon_test::report(
				__FILE__, __LINE__,
				"wave 5 capacity scenario needs 7 initial enemies",
				"7",
				std::to_string(initial));
			return;
		}

		for (int playing = 1; playing <= 600; ++playing) {
			driver.step(InputCommand{});
			const neon::ReinforcementSnapshot& snapshot =
				driver.last().reinforcements;
			checkConservation(
				"wave 5 hold",
				snapshot,
				static_cast<int>(driver.last().enemies.size()),
				true);
			CHECK_EQ("wave 5 hold: nothing reserved", 0, snapshot.reserved);
			CHECK_EQ("wave 5 hold: queued", 3, snapshot.queued);
			if (playing < 480) {
				CHECK_FALSE("before the deadline: not holding", snapshot.holding);
			}
			else {
				CHECK_TRUE("after the deadline: eligible but holding", snapshot.holding);
			}
		}

		// Fire until the first death, then hold again; the group must activate
		// on the first step with room for all three.
		int deaths = 0;
		int activationLiving = -1;
		int spawned = 0;
		for (int index = 0; index < 60 * 60 * 3 && spawned < 3; ++index) {
			const int livingBefore =
				static_cast<int>(driver.last().enemies.size());
			driver.step(deaths == 0
				? driver.command(Policy::KillStationary)
				: InputCommand{});
			deaths += enemyDeathsIn(driver.events());
			spawned += countEvents(
				driver.events(), GameEventType::ReinforcementSpawned);

			const neon::ReinforcementSnapshot& snapshot =
				driver.last().reinforcements;
			const int living = static_cast<int>(driver.last().enemies.size());
			checkConservation("wave 5 release", snapshot, living, true);

			if (activationLiving < 0) {
				if (snapshot.activeGroup >= 0) {
					activationLiving = living;
					CHECK_TRUE("activation only with room: living <= 6", living <= 6);
					CHECK_TRUE(
						"activation on the first step with room",
						livingBefore >= 7);
				}
				else {
					CHECK_TRUE(
						"no activation while living + 3 > 9 (" + describe(driver.last()) + ")",
						living >= 7);
				}
			}
		}
		CHECK_TRUE("the held group activated", activationLiving >= 0);
		CHECK_EQ("all three spawned", 3, spawned);
	}

	// True when every living enemy is within the radius of the player's
	// centre and has a clear line of sight to it.
	bool allEnemiesCloseAndVisible(
		const neon::GameSnapshot& snapshot,
		float radius) {

		if (snapshot.enemies.empty()) {
			return false;
		}
		const std::vector<neon::Obstacle> obstacles = obstaclesOf(snapshot);
		const Vec2 origin = rectCenter(snapshot.player.bounds);
		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			const Vec2 center = rectCenter(enemy.bounds);
			if (std::hypot(center.x - origin.x, center.y - origin.y) > radius ||
				!neon::hasLineOfSight(origin, center, obstacles)) {
				return false;
			}
		}
		return true;
	}

	// Geometry of the given enemies relative to the player, for diagnostics.
	std::string describeEnemies(
		const neon::GameSnapshot& snapshot,
		const std::vector<EntityId>& ids) {

		const std::vector<neon::Obstacle> obstacles = obstaclesOf(snapshot);
		const Vec2 origin = rectCenter(snapshot.player.bounds);
		std::ostringstream out;
		out << "player=(" << origin.x << "," << origin.y << ")";
		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			if (std::find(ids.begin(), ids.end(), enemy.id) == ids.end()) {
				continue;
			}
			const Vec2 center = rectCenter(enemy.bounds);
			out << " #" << enemy.id
				<< (enemy.kind == neon::EnemyKind::Shooter ? "S" : "C")
				<< "@(" << center.x << "," << center.y << ")"
				<< " d=" << std::hypot(center.x - origin.x, center.y - origin.y)
				<< " los=" << neon::hasLineOfSight(origin, center, obstacles);
		}
		return out.str();
	}

	// Count-trigger activation and an empty arena with members pending.
	//
	// Owner-run Debug (stage 3, first build) showed that a stationary player
	// firing from wave start does not guarantee that the last initial enemies
	// die inside the 1.0 s warning: the empty-arena condition was never
	// reached, while activation, conservation, completion and settlement all
	// held. The scenario is therefore prepared deterministically:
	//
	// 1. Reach wave 4 with the ordinary test player.
	// 2. Hold fire (at most 400 Playing steps, well before the 8 s deadline)
	//    until every initial enemy is within 150 px and visible.
	// 3. Fire continuously without moving. The count trigger activates
	//    mid-burst and the remaining initial enemies die inside the warning.
	//
	// A fixed, ordered list of seeds is tried; the first candidate that
	// reaches Playing && living == 0 && outstanding > 0 is the evidence. The
	// invariants below are asserted for every candidate that is run.
	void checkCountTriggerAndEmptyArenaInSimulation() {
		const std::array<std::uint32_t, 6> seeds{ {
			testSeed, 7u, 1337u, 424242u, 9001u, 31337u } };

		bool emptyArenaWithPending = false;
		std::string traces;

		for (std::uint32_t seed : seeds) {
			neon::GameplayConfig config = makeTrialConfig(10);
			config.randomSeed = seed;
			neon::Simulation simulation{ config };
			RunDriver driver{ simulation };

			std::ostringstream trace;
			trace << " [seed " << seed;

			const bool reachedWaveFour = driveUntil(
				driver,
				Policy::KillHunting,
				60 * 60 * 20,
				[](const RunDriver& current) {
					return hasEventWithValue(
						current.events(),
						GameEventType::WaveStarted,
						4);
				});
			if (!reachedWaveFour) {
				trace << ": wave 4 not reached, " << describe(driver.last()) << "]";
				traces += trace.str();
				continue;
			}

			const std::vector<EntityId> initialIds = enemyIds(driver.last());
			const int initial = static_cast<int>(initialIds.size());
			std::vector<EntityId> reinforcementIds{};
			WarningClock clock{};

			int playing = 0;
			int activationStep = -1;
			int lastInitialDeathStep = -1;
			int emptyPendingStep = -1;
			int completionStep = -1;
			int initialDeaths = 0;
			int reinforcementDeaths = 0;
			int otherDeaths = 0;
			int completions = 0;
			int forfeits = 0;
			std::vector<int> spawnSteps{};
			std::vector<int> warningStartSteps{};
			std::string remainingAtFirstSpawn;
			bool converged = false;

			const auto observe = [&](int livingBefore) {
				const neon::GameSnapshot& after = driver.last();
				const neon::ReinforcementSnapshot& snapshot =
					after.reinforcements;
				const int living = static_cast<int>(after.enemies.size());
				const bool completedNow = hasEventWithValue(
					driver.events(), GameEventType::WaveCompleted, 4);

				for (const neon::GameEvent& event : driver.events()) {
					if (event.type == GameEventType::EntityDied &&
						event.sourceKind == GameEntityKind::Enemy) {
						if (std::find(initialIds.begin(), initialIds.end(), event.sourceId) !=
							initialIds.end()) {
							++initialDeaths;
							lastInitialDeathStep = playing;
						}
						else if (std::find(reinforcementIds.begin(), reinforcementIds.end(), event.sourceId) !=
							reinforcementIds.end()) {
							++reinforcementDeaths;
						}
						else {
							++otherDeaths;
						}
					}
					if (event.type == GameEventType::ReinforcementSpawned) {
						if (spawnSteps.empty()) {
							remainingAtFirstSpawn =
								describeEnemies(after, initialIds);
						}
						spawnSteps.push_back(playing);
						reinforcementIds.push_back(event.sourceId);
						clock.checkSpawn(
							"empty arena seed " + std::to_string(seed),
							event,
							static_cast<std::uint64_t>(playing));
					}
					if (event.type == GameEventType::ReinforcementForfeited) {
						++forfeits;
					}
					if (event.type == GameEventType::WaveCompleted &&
						event.value == 4) {
						++completions;
						completionStep = playing;
					}
				}

				const std::size_t markersBefore = clock.starts.size();
				clock.observe(snapshot, static_cast<std::uint64_t>(playing));
				if (clock.starts.size() != markersBefore) {
					warningStartSteps.push_back(playing);
				}

				if (!completedNow) {
					checkConservation("wave 4 count trigger", snapshot, living, true);
				}

				if (activationStep < 0 && snapshot.activeGroup >= 0) {
					activationStep = playing;
					CHECK_TRUE(
						"activation needs living <= 3 or the deadline",
						living <= 3 || playing >= 480);
					CHECK_TRUE(
						"activation on the first eligible step",
						livingBefore > 3 && playing - 1 < 480);
				}

				if (!completedNow &&
					after.state == GameState::Playing &&
					after.enemies.empty() &&
					outstandingOf(snapshot) > 0) {

					if (emptyPendingStep < 0) {
						emptyPendingStep = playing;
					}
					CHECK_EQ(
						"no completion while members are pending",
						0,
						countEvents(driver.events(), GameEventType::WaveCompleted));
					CHECK_EQ(
						"no selection panel while members are pending",
						0,
						countEvents(driver.events(), GameEventType::StrengtheningOffered) +
							countEvents(driver.events(), GameEventType::CoreOffered));
					CHECK_TRUE(
						"no panel state while members are pending",
						after.panelKind == neon::UpgradePanelKind::None);
					CHECK_TRUE(
						"pending members have not all spawned",
						snapshot.spawned < snapshot.budget);
				}

				return completedNow;
			};

			// Phase 2: hold fire until every initial enemy is close and visible.
			while (!converged && playing < 400) {
				converged = allEnemiesCloseAndVisible(driver.last(), 150.0f);
				if (converged) {
					break;
				}
				const int livingBefore =
					static_cast<int>(driver.last().enemies.size());
				driver.step(InputCommand{});
				++playing;
				observe(livingBefore);
			}

			// Phase 3: burst fire without moving, then clear the wave.
			bool completed = false;
			while (!completed && playing < 60 * 60 * 3) {
				const int livingBefore =
					static_cast<int>(driver.last().enemies.size());
				driver.step(driver.command(Policy::KillStationary));
				++playing;
				completed = observe(livingBefore);
			}

			trace << ": initial " << initial
				<< ", converged " << converged
				<< ", activation " << activationStep
				<< ", warning starts";
			for (int step : warningStartSteps) {
				trace << " " << step;
			}
			trace << ", last initial death " << lastInitialDeathStep
				<< ", spawns";
			for (int step : spawnSteps) {
				trace << " " << step;
			}
			trace << ", forfeits " << forfeits
				<< ", empty+pending " << emptyPendingStep
				<< ", completion " << completionStep
				<< ", initial left at first spawn {" << remainingAtFirstSpawn << "}"
				<< "]";
			traces += trace.str();

			// Settlement, asserted for every candidate that was run.
			const std::string label = "seed " + std::to_string(seed);
			CHECK_TRUE(label + ": the group activated", activationStep > 0);
			CHECK_TRUE(label + ": wave 4 completes (" + describe(driver.last()) + ")", completed);
			CHECK_EQ(label + ": wave 4 completed exactly once", 1, completions);
			CHECK_EQ(label + ": every initial enemy died", initial, initialDeaths);
			CHECK_EQ(label + ": both reinforcements spawned", 2, static_cast<int>(spawnSteps.size()));
			CHECK_EQ(label + ": both reinforcements died", 2, reinforcementDeaths);
			CHECK_EQ(label + ": no other enemy died", 0, otherDeaths);
			CHECK_EQ(label + ": no forfeit", 0, forfeits);
			for (int step : spawnSteps) {
				CHECK_TRUE(
					label + ": completion only after every spawn",
					completionStep > step);
			}

			if (emptyPendingStep >= 0) {
				emptyArenaWithPending = true;
				CHECK_TRUE(
					label + ": every initial enemy had died by the empty-arena step",
					lastInitialDeathStep > 0 &&
						lastInitialDeathStep <= emptyPendingStep);
				CHECK_TRUE(
					label + ": the group was already active when the arena emptied",
					activationStep > 0 && activationStep <= emptyPendingStep);
				CHECK_TRUE(
					label + ": completion came after the empty arena",
					completionStep > emptyPendingStep);
				break;
			}
		}

		CHECK_TRUE(
			"the arena was empty while members were still pending:" + traces,
			emptyArenaWithPending);
	}

	void checkForfeitPersistsThroughCleanWaveToVictory() {
		// The player starts at the left edge and the spawn safety margin is
		// 620 px, so spawns are possible only far to the right of the player.
		// Standing at x = 616 the margin covers the whole world: reinforcement
		// placement then finds nothing, without bypassing any safety rule.
		neon::GameplayConfig config = makeTrialConfig(5);
		config.playerStartPosition = Vec2{ 0.0f, 200.0f };
		config.playerSpawnSafeMargin = 620.0f;

		neon::Simulation simulation{ config };
		RunDriver driver{ simulation };
		CHECK_TRUE(
			"wave 1 spawned to the right of the player",
			driver.last().currentWave == 1 && !driver.last().enemies.empty());

		if (!driveToWaveStart(driver, 4, Policy::KillStationary)) {
			return;
		}
		const int initial = static_cast<int>(driver.last().enemies.size());
		if (initial <= 3) {
			neon_test::report(
				__FILE__, __LINE__,
				"forfeit scenario needs more than 3 initial enemies",
				"> 3",
				std::to_string(initial));
			return;
		}

		int playing = 0;
		while (driver.last().player.bounds.x < 614.0f && playing < 400) {
			driver.step(makeMoveCommand(Vec2{ 1.0f, 0.0f }));
			++playing;
			CHECK_EQ("walking: no activation yet", -1, driver.last().reinforcements.activeGroup);
		}
		const float centerX = driver.last().player.bounds.x;
		CHECK_TRUE(
			"standing where the margin covers the world",
			centerX >= 612.0f && centerX <= 620.0f);

		int activationStep = -1;
		int forfeitStep = -1;
		int forfeitEvents = 0;
		while (forfeitStep < 0 && playing < 1200) {
			const int scoreBefore = driver.last().score;
			driver.step(InputCommand{});
			++playing;
			const neon::GameSnapshot& after = driver.last();
			const neon::ReinforcementSnapshot& snapshot = after.reinforcements;
			checkConservation(
				"blocked wave 4",
				snapshot,
				static_cast<int>(after.enemies.size()),
				true);

			if (activationStep < 0 && snapshot.activeGroup >= 0) {
				activationStep = playing;
				CHECK_EQ("blocked: both members placing", 2, snapshot.placing);
				CHECK_EQ("blocked: no warning", 0, snapshot.warning);
				CHECK_TRUE("blocked: deploying shown", snapshot.deploying);
				CHECK_TRUE("blocked: no markers", snapshot.markers.empty());
			}

			const int forfeitsThisStep = countEvents(
				driver.events(), GameEventType::ReinforcementForfeited);
			if (forfeitsThisStep > 0) {
				forfeitStep = playing;
				forfeitEvents += forfeitsThisStep;
				for (const neon::GameEvent& event : driver.events()) {
					if (event.type != GameEventType::ReinforcementForfeited) {
						continue;
					}
					CHECK_TRUE(
						"forfeit: no entity",
						event.sourceKind == GameEntityKind::None &&
							event.sourceId == neon::invalidEntityId);
					CHECK_TRUE(
						"forfeit: logical keys 400 and 401",
						event.value == 400 || event.value == 401);
					CHECK_TRUE(
						"forfeit: no position was ever found",
						event.position.x == 0.0f && event.position.y == 0.0f);
				}
				CHECK_EQ("forfeit step: no enemy death", 0, enemyDeathsIn(driver.events()));
				CHECK_EQ("forfeit step: no score", scoreBefore, after.score);
				for (const neon::PresentationEvent& presentation : driver.presentations()) {
					CHECK_TRUE(
						"forfeit step: no enemy death or damage presentation",
						presentation.type != neon::PresentationEventType::EnemyDied &&
							presentation.type != neon::PresentationEventType::EnemyDamaged);
				}
				CHECK_EQ("forfeit: wave-local loss", 2, snapshot.forfeited);
				CHECK_EQ("forfeit: run-wide loss", 2, snapshot.runForfeited);
				CHECK_TRUE("forfeit: run degraded", snapshot.runDegraded);
				CHECK_EQ("forfeit: nothing spawned", 0, snapshot.spawned);
				CHECK_EQ("forfeit: nothing outstanding", 0, outstandingOf(snapshot));
				CHECK_EQ("forfeit: no reservation", 0, snapshot.reserved);
			}
		}

		CHECK_EQ("blocked: deadline activation at Playing step 480", 480, activationStep);
		CHECK_EQ(
			"blocked: forfeits after five passes, 120 steps after activation",
			activationStep + 120,
			forfeitStep);
		CHECK_EQ("blocked: two forfeit events", 2, forfeitEvents);

		// Walk back to the left edge before finishing the wave, so the next
		// wave can spawn to the right of the player again.
		for (int index = 0; index < 400 && driver.last().player.bounds.x > 0.5f; ++index) {
			driver.step(makeMoveCommand(Vec2{ -1.0f, 0.0f }));
		}

		int deaths = 0;
		bool waveFourCompleted = false;
		for (int index = 0; index < 60 * 60 * 5 && !waveFourCompleted; ++index) {
			driver.step(driver.command(Policy::KillStationary));
			deaths += enemyDeathsIn(driver.events());
			waveFourCompleted = hasEventWithValue(
				driver.events(), GameEventType::WaveCompleted, 4);
		}
		CHECK_TRUE("degraded wave 4 completes (" + describe(driver.last()) + ")", waveFourCompleted);
		CHECK_EQ("degraded wave 4: deaths == initial", initial, deaths);
		CHECK_EQ(
			"degraded wave 4 completed once",
			1,
			countEvents(driver.allEvents(), GameEventType::WaveCompleted) -
				3);
		{
			const neon::ReinforcementSnapshot& snapshot =
				driver.last().reinforcements;
			CHECK_EQ("after wave 4: wave-local readout is wave 4", 4, snapshot.wave);
			CHECK_EQ("after wave 4: wave-local loss", 2, snapshot.forfeited);
			CHECK_TRUE("after wave 4: run degraded", snapshot.runDegraded);
		}

		if (!driveToWaveStart(driver, 5, Policy::KillStationary)) {
			return;
		}
		{
			const neon::ReinforcementSnapshot& snapshot =
				driver.last().reinforcements;
			CHECK_EQ("wave 5: new wave-local readout", 5, snapshot.wave);
			CHECK_EQ("wave 5: no wave-local loss", 0, snapshot.forfeited);
			CHECK_EQ("wave 5: run-wide loss persists", 2, snapshot.runForfeited);
			CHECK_TRUE("wave 5: run still degraded", snapshot.runDegraded);
		}

		const int initialFive = static_cast<int>(driver.last().enemies.size());
		int deathsFive = 0;
		int spawnedFive = 0;
		int forfeitedFive = 0;
		for (int index = 0;
			index < 60 * 60 * 5 && !isTerminal(driver.last().state);
			++index) {
			driver.step(driver.command(Policy::KillStationary));
			deathsFive += enemyDeathsIn(driver.events());
			spawnedFive += countEvents(
				driver.events(), GameEventType::ReinforcementSpawned);
			forfeitedFive += countEvents(
				driver.events(), GameEventType::ReinforcementForfeited);
		}

		const neon::GameSnapshot& victory = driver.last();
		CHECK_TRUE("the run ends in Victory (" + describe(victory) + ")", victory.state == GameState::Victory);
		CHECK_EQ("clean wave 5: all three spawned", 3, spawnedFive);
		CHECK_EQ("clean wave 5: no loss", 0, forfeitedFive);
		CHECK_EQ("clean wave 5: deaths == initial + 3", initialFive + 3, deathsFive);
		CHECK_EQ("Victory: wave-local loss of the clean wave", 0, victory.reinforcements.forfeited);
		CHECK_EQ("Victory: run-wide loss persists", 2, victory.reinforcements.runForfeited);
		CHECK_TRUE("Victory: run is degraded", victory.reinforcements.runDegraded);

		// Restart, map change and a new seed each start a clean run.
		InputCommand restart{};
		restart.restartPressed = true;
		driver.step(restart);
		CHECK_TRUE("restart: Playing", driver.last().state == GameState::Playing);
		CHECK_EQ("restart: wave 1", 1, driver.last().currentWave);
		CHECK_FALSE("restart: degraded cleared", driver.last().reinforcements.runDegraded);
		CHECK_EQ("restart: run-wide loss cleared", 0, driver.last().reinforcements.runForfeited);

		CHECK_TRUE("map change accepted", simulation.reset(MapId::Crossfire));
		CHECK_FALSE("map change: degraded cleared", simulation.snapshot().reinforcements.runDegraded);
		CHECK_EQ("map change: run-wide loss cleared", 0, simulation.snapshot().reinforcements.runForfeited);

		simulation.resetWithSeed(testSeed + 1u);
		CHECK_FALSE("new seed: degraded cleared", simulation.snapshot().reinforcements.runDegraded);
	}

	bool sameMarkers(
		const std::vector<neon::ReinforcementMarkerSnapshot>& first,
		const std::vector<neon::ReinforcementMarkerSnapshot>& second) {
		if (first.size() != second.size()) {
			return false;
		}
		for (std::size_t index = 0; index < first.size(); ++index) {
			if (first[index].memberKey != second[index].memberKey ||
				!sameRect(first[index].bounds, second[index].bounds) ||
				first[index].progress != second[index].progress ||
				first[index].warningNumber != second[index].warningNumber) {
				return false;
			}
		}
		return true;
	}

	void checkPauseDoesNotAdvanceReinforcementClocks() {
		neon::Simulation simulation{ makeTrialConfig(10) };
		RunDriver driver{ simulation };
		if (!driveToWaveStart(driver, 4, Policy::KillHunting)) {
			return;
		}
		if (driver.last().enemies.size() <= 3u) {
			neon_test::report(
				__FILE__, __LINE__,
				"pause scenario needs more than 3 initial enemies",
				"> 3",
				std::to_string(driver.last().enemies.size()));
			return;
		}

		int playing = 0;
		for (int index = 0; index < 200; ++index) {
			driver.step(InputCommand{});
			++playing;
		}

		driver.step(makePauseCommand());
		CHECK_TRUE("paused", driver.last().state == GameState::Paused);
		for (int index = 0; index < 100; ++index) {
			driver.step(InputCommand{});
			CHECK_TRUE("still paused", driver.last().state == GameState::Paused);
			CHECK_TRUE("no events while paused", driver.events().empty());
			CHECK_EQ("paused: queued", 2, driver.last().reinforcements.queued);
			CHECK_EQ("paused: nothing reserved", 0, driver.last().reinforcements.reserved);
		}
		driver.step(makePauseCommand());
		CHECK_TRUE("resumed", driver.last().state == GameState::Playing);

		int activationPlaying = -1;
		while (activationPlaying < 0 && playing < 1000) {
			driver.step(InputCommand{});
			++playing;
			if (driver.last().reinforcements.activeGroup >= 0) {
				activationPlaying = playing;
			}
		}
		CHECK_EQ(
			"the deadline counts Playing steps only",
			480,
			activationPlaying);

		WarningClock clock{};
		clock.observe(driver.last().reinforcements, static_cast<std::uint64_t>(playing));
		for (int index = 0; index < 30; ++index) {
			driver.step(InputCommand{});
			++playing;
			clock.observe(driver.last().reinforcements, static_cast<std::uint64_t>(playing));
		}

		driver.step(makePauseCommand());
		const std::vector<neon::ReinforcementMarkerSnapshot> frozen =
			driver.last().reinforcements.markers;
		CHECK_FALSE("markers exist when pausing", frozen.empty());
		for (int index = 0; index < 45; ++index) {
			driver.step(InputCommand{});
			CHECK_TRUE("markers frozen while paused", sameMarkers(frozen, driver.last().reinforcements.markers));
			CHECK_TRUE("no events while paused", driver.events().empty());
		}
		driver.step(makePauseCommand());
		CHECK_TRUE("resumed again", driver.last().state == GameState::Playing);

		int spawned = 0;
		for (int index = 0; index < 200 && spawned < 2; ++index) {
			driver.step(InputCommand{});
			++playing;
			for (const neon::GameEvent& event : driver.events()) {
				if (event.type == GameEventType::ReinforcementSpawned) {
					++spawned;
					clock.checkSpawn(
						"after a pause",
						event,
						static_cast<std::uint64_t>(playing));
				}
			}
			clock.observe(driver.last().reinforcements, static_cast<std::uint64_t>(playing));
		}
		CHECK_EQ("both spawned after the paused warning", 2, spawned);
	}

	void checkGameoverClearsPendingAndRestartResets() {
		neon::GameplayConfig config = makeTrialConfig(10);
		config.playerInitialHealth = 2500;
		neon::Simulation simulation{ config };
		RunDriver driver{ simulation };
		if (!driveToWaveStart(driver, 5, Policy::KillHunting)) {
			return;
		}
		if (driver.last().enemies.size() + 3u <= 9u) {
			neon_test::report(
				__FILE__, __LINE__,
				"gameover scenario needs a capacity-held wave 5",
				"7 initial enemies",
				std::to_string(driver.last().enemies.size()));
			return;
		}

		bool sawGameover = false;
		for (int index = 0; index < 60 * 60 * 10 && !sawGameover; ++index) {
			const neon::ReinforcementSnapshot before =
				driver.last().reinforcements;
			driver.step(InputCommand{});
			if (driver.last().state == GameState::Gameover) {
				sawGameover = true;
				CHECK_TRUE(
					"members were still pending when the run ended",
					outstandingOf(before) > 0);
				const neon::ReinforcementSnapshot& after =
					driver.last().reinforcements;
				CHECK_FALSE("gameover: plan dropped", after.planned);
				CHECK_EQ("gameover: no queued", 0, after.queued);
				CHECK_EQ("gameover: no placing", 0, after.placing);
				CHECK_EQ("gameover: no warning", 0, after.warning);
				CHECK_TRUE("gameover: no markers", after.markers.empty());
				CHECK_FALSE("gameover: not holding", after.holding);
				CHECK_EQ("gameover: dropping is not a forfeit", 0, after.runForfeited);
				CHECK_FALSE("gameover: not degraded", after.runDegraded);
			}
		}
		CHECK_TRUE("the held run ends in Gameover (" + describe(driver.last()) + ")", sawGameover);
		CHECK_EQ(
			"no forfeit events in the whole run",
			0,
			countEvents(driver.allEvents(), GameEventType::ReinforcementForfeited));

		InputCommand restart{};
		restart.restartPressed = true;
		driver.step(restart);
		CHECK_TRUE("restart: Playing", driver.last().state == GameState::Playing);
		CHECK_EQ("restart: wave 1", 1, driver.last().currentWave);
		CHECK_FALSE("restart: wave 1 has no plan", driver.last().reinforcements.planned);
		CHECK_EQ("restart: wave-local readout", 1, driver.last().reinforcements.wave);
	}

	bool sameEvent(const neon::GameEvent& first, const neon::GameEvent& second) {
		return first.tick == second.tick &&
			first.type == second.type &&
			first.sourceKind == second.sourceKind &&
			first.sourceId == second.sourceId &&
			first.targetKind == second.targetKind &&
			first.targetId == second.targetId &&
			first.value == second.value &&
			first.position.x == second.position.x &&
			first.position.y == second.position.y;
	}

	void checkSameSeedConfigAndInputsAreDeterministic() {
		neon::Simulation first{ makeTrialConfig(10) };
		neon::Simulation second{ makeTrialConfig(10) };
		RunDriver firstDriver{ first };
		RunDriver secondDriver{ second };

		bool reachedWaveFive = false;
		bool identical = true;
		for (int index = 0;
			index < 60 * 60 * 20 && !reachedWaveFive && identical;
			++index) {

			const InputCommand command = firstDriver.command(Policy::KillHunting);
			firstDriver.step(command);
			secondDriver.step(command);

			const std::vector<neon::GameEvent>& a = firstDriver.events();
			const std::vector<neon::GameEvent>& b = secondDriver.events();
			identical = a.size() == b.size();
			for (std::size_t eventIndex = 0;
				identical && eventIndex < a.size();
				++eventIndex) {
				identical = sameEvent(a[eventIndex], b[eventIndex]);
			}
			identical = identical &&
				sameMarkers(
					firstDriver.last().reinforcements.markers,
					secondDriver.last().reinforcements.markers) &&
				enemyIds(firstDriver.last()) == enemyIds(secondDriver.last());

			reachedWaveFive = hasEventWithValue(
				a, GameEventType::WaveStarted, 5);
		}

		CHECK_TRUE("lockstep runs stay identical", identical);
		CHECK_TRUE("lockstep runs reach wave 5", reachedWaveFive);
		CHECK_TRUE(
			"lockstep runs include reinforcement spawns",
			countEvents(firstDriver.allEvents(), GameEventType::ReinforcementSpawned) > 0);
	}

	void checkFormatFiveTapeRebuildsTheProductionRun() {
		// Canonical production-profile replay: the tape's ruleset and content
		// version select the profile; seed, map and fixed step come from the
		// tape. No custom value is involved, so nothing beyond format 5 is
		// needed. Arbitrary custom configurations are not covered by this.
		//
		// The recording must reach a reinforced wave and contain at least one
		// ReinforcementSpawned event. A fixed, ordered list of (map, seed)
		// candidates is tried with the evasive test player; the first
		// recording that contains a reinforcement spawn is used. Combat values
		// are the unchanged production profile.
		struct Candidate {
			MapId map;
			std::uint32_t seed;
		};
		const std::array<Candidate, 6> candidates{ {
			{ MapId::Crossfire, testSeed },
			{ MapId::Crossfire, 7u },
			{ MapId::BrokenDistrict, testSeed },
			{ MapId::SplitCorridors, testSeed },
			{ MapId::Crossfire, 1337u },
			{ MapId::BrokenDistrict, 424242u }
		} };

		bool recordedReinforcement = false;
		Candidate chosen{ MapId::Crossfire, testSeed };
		std::vector<neon::ReplayFrame> recordedFrames{};
		std::vector<neon::GameEvent> original{};
		neon::GameSnapshot recordedEnd{};
		std::uint64_t recordedTick = 0;
		std::string diagnostics;

		for (const Candidate& candidate : candidates) {
			neon::Simulation recorded{
				neon::makeProductionGameplayConfig(
					GameplayRuleset::Roguelite,
					RogueliteContentVersion::Extended) };
			if (!recorded.reset(candidate.map, candidate.seed)) {
				diagnostics += " [map " +
					std::to_string(static_cast<int>(candidate.map)) +
					" rejected]";
				continue;
			}

			RunDriver driver{ recorded };
			int stepsAfterSpawn = -1;
			for (int index = 0;
				index < 60 * 60 * 8 &&
				!isTerminal(driver.last().state) &&
				stepsAfterSpawn < 60;
				++index) {
				driver.step(driver.command(Policy::Kite));
				if (stepsAfterSpawn >= 0) {
					++stepsAfterSpawn;
				}
				else if (countEvents(
					driver.events(),
					GameEventType::ReinforcementSpawned) > 0) {
					stepsAfterSpawn = 0;
				}
			}

			diagnostics += " [map " +
				std::to_string(static_cast<int>(candidate.map)) +
				" seed " + std::to_string(candidate.seed) + ": " +
				describe(driver.last()) + "]";

			if (stepsAfterSpawn >= 0) {
				recordedReinforcement = true;
				chosen = candidate;
				recordedFrames = recorded.consumeRecordedInputs();
				original = driver.allEvents();
				recordedEnd = recorded.snapshot();
				recordedTick = recorded.tick();
				break;
			}
		}

		CHECK_TRUE(
			"a production-profile recording reached a reinforcement spawn:" +
				diagnostics,
			recordedReinforcement);
		if (!recordedReinforcement) {
			return;
		}

		bool reachedReinforcedWave = false;
		for (const neon::GameEvent& event : original) {
			reachedReinforcedWave = reachedReinforcedWave ||
				(event.type == GameEventType::WaveStarted &&
					event.value >=
						ReinforcementTuning::firstReinforcedWave);
		}
		CHECK_TRUE("the recording reached a reinforced wave", reachedReinforcedWave);

		neon::ReplayTape tape{};
		tape.randomSeed = chosen.seed;
		tape.mapId = chosen.map;
		tape.ruleset = GameplayRuleset::Roguelite;
		tape.contentVersion = RogueliteContentVersion::Extended;
		tape.fixedDt = fixedStep;
		tape.frames = recordedFrames;

		std::ostringstream output;
		std::string error;
		CHECK_TRUE("tape written: " + error, neon::writeReplay(output, tape, error));

		std::istringstream input(output.str());
		neon::ReplayTape restored{};
		CHECK_TRUE("tape read: " + error, neon::readReplay(input, restored, error));
		CHECK_EQ("format 5", 5u, restored.version);
		CHECK_TRUE("restored ruleset", restored.ruleset == GameplayRuleset::Roguelite);
		CHECK_TRUE(
			"restored content version",
			restored.contentVersion == RogueliteContentVersion::Extended);
		CHECK_TRUE("restored map", restored.mapId == chosen.map);
		CHECK_EQ("restored seed", chosen.seed, restored.randomSeed);
		CHECK_TRUE("restored fixed step", restored.fixedDt == fixedStep);
		CHECK_EQ(
			"restored frame count",
			static_cast<int>(tape.frames.size()),
			static_cast<int>(restored.frames.size()));

		const neon::GameplayConfig rebuiltConfig =
			neon::makeProductionGameplayConfig(
				restored.ruleset,
				restored.contentVersion);
		CHECK_EQ("rebuilt per-wave maximum", 16, rebuiltConfig.maximumEnemiesPerWave);

		neon::Simulation replayed{ rebuiltConfig };
		CHECK_TRUE(
			"replayed run starts",
			replayed.reset(restored.mapId, restored.randomSeed));
		std::vector<neon::GameEvent> replayedEvents = replayed.consumeEvents();
		for (const neon::ReplayFrame& frame : restored.frames) {
			replayed.step(frame.command, restored.fixedDt);
			const std::vector<neon::GameEvent> stepEvents = replayed.consumeEvents();
			replayedEvents.insert(
				replayedEvents.end(),
				stepEvents.begin(),
				stepEvents.end());
		}

		CHECK_EQ(
			"replayed event count",
			static_cast<int>(original.size()),
			static_cast<int>(replayedEvents.size()));
		bool sameStream = original.size() == replayedEvents.size();
		for (std::size_t index = 0;
			sameStream && index < original.size();
			++index) {
			sameStream = sameEvent(original[index], replayedEvents[index]);
		}
		CHECK_TRUE("the replayed event stream is identical", sameStream);
		CHECK_EQ("same final tick", recordedTick, replayed.tick());

		// The reinforcement spawns themselves, compared field by field.
		const auto spawnsOf = [](const std::vector<neon::GameEvent>& events) {
			std::vector<neon::GameEvent> spawns{};
			for (const neon::GameEvent& event : events) {
				if (event.type == GameEventType::ReinforcementSpawned) {
					spawns.push_back(event);
				}
			}
			return spawns;
		};
		const std::vector<neon::GameEvent> recordedSpawns = spawnsOf(original);
		const std::vector<neon::GameEvent> replayedSpawns = spawnsOf(replayedEvents);
		CHECK_TRUE("the recording contains a reinforcement spawn", !recordedSpawns.empty());
		CHECK_EQ(
			"the replay reproduces every reinforcement spawn",
			static_cast<int>(recordedSpawns.size()),
			static_cast<int>(replayedSpawns.size()));
		for (std::size_t index = 0;
			index < recordedSpawns.size() && index < replayedSpawns.size();
			++index) {
			const neon::GameEvent& expected = recordedSpawns[index];
			const neon::GameEvent& actual = replayedSpawns[index];
			const std::string label =
				"replayed spawn " + std::to_string(index);
			CHECK_EQ(label + " tick", expected.tick, actual.tick);
			CHECK_EQ(label + " logical member key", expected.value, actual.value);
			CHECK_EQ(label + " real entity id", expected.sourceId, actual.sourceId);
			CHECK_TRUE(
				label + " source is an enemy",
				actual.sourceKind == GameEntityKind::Enemy);
			CHECK_TRUE(
				label + " position",
				expected.position.x == actual.position.x &&
					expected.position.y == actual.position.y);
			CHECK_TRUE(
				label + " belongs to a reinforced wave",
				neon::reinforcementMemberKeyWave(actual.value) >=
					ReinforcementTuning::firstReinforcedWave);
		}

		const neon::GameSnapshot replayedEnd = replayed.snapshot();
		CHECK_EQ("same final score", recordedEnd.score, replayedEnd.score);
		CHECK_EQ("same final wave", recordedEnd.currentWave, replayedEnd.currentWave);
		CHECK_TRUE("same final enemies", enemyIds(recordedEnd) == enemyIds(replayedEnd));
		CHECK_EQ(
			"same reinforcement spawns",
			recordedEnd.reinforcements.runSpawned,
			replayedEnd.reinforcements.runSpawned);
		CHECK_TRUE(
			"the replayed run plays extended content",
			replayed.rogueliteContentVersion() ==
				RogueliteContentVersion::Extended);

		// A legacy tape that asked for extended content restores as Original
		// and rebuilds the unchanged default configuration.
		neon::ReplayTape legacyTape = tape;
		legacyTape.ruleset = GameplayRuleset::Legacy;
		legacyTape.frames.clear();
		std::ostringstream legacyOutput;
		CHECK_TRUE("legacy tape written", neon::writeReplay(legacyOutput, legacyTape, error));
		std::istringstream legacyInput(legacyOutput.str());
		neon::ReplayTape legacyRestored{};
		CHECK_TRUE("legacy tape read", neon::readReplay(legacyInput, legacyRestored, error));
		CHECK_TRUE(
			"legacy tape restores as Original",
			legacyRestored.contentVersion == RogueliteContentVersion::Original);
		CHECK_EQ(
			"legacy tape rebuilds the default configuration",
			std::string{},
			configDifferences(
				neon::makeProductionGameplayConfig(
					legacyRestored.ruleset,
					legacyRestored.contentVersion),
				neon::GameplayConfig{}));
	}

	void checkLegacyAndOriginalNeverReinforce() {
		struct Variant {
			const char* name;
			GameplayRuleset ruleset;
			RogueliteContentVersion requested;
		};
		const std::array<Variant, 2> variants{ {
			{ "Legacy requesting Extended", GameplayRuleset::Legacy, RogueliteContentVersion::Extended },
			{ "Original roguelite", GameplayRuleset::Roguelite, RogueliteContentVersion::Original }
		} };

		for (const Variant& variant : variants) {
			const std::string name = variant.name;
			neon::GameplayConfig config =
				neon::makeProductionGameplayConfig(
					variant.ruleset,
					variant.requested);
			const neon::GameplayConfig trial = makeTrialConfig(6);
			config.maximumWaves = trial.maximumWaves;
			config.randomSeed = trial.randomSeed;
			config.waveIntermissionDuration = trial.waveIntermissionDuration;
			config.playerInitialHealth = trial.playerInitialHealth;
			config.enemyHealth = trial.enemyHealth;
			config.shooterHealth = trial.shooterHealth;
			config.shooterRetreatDistance = trial.shooterRetreatDistance;
			config.shooterApproachDistance = trial.shooterApproachDistance;
			config.fireInterval = trial.fireInterval;
			config.magazineCapacity = trial.magazineCapacity;
			config.playerProjectileSpeed = trial.playerProjectileSpeed;
			config.playerProjectileSpreadDegrees = trial.playerProjectileSpreadDegrees;
			// The same limit as the extended production run, so waves 4 to 6
			// would carry reinforcements if the gate leaked.
			config.maximumEnemiesPerWave = 16;

			neon::Simulation simulation{ config };
			RunDriver driver{ simulation };

			std::array<int, 8> initial{};
			std::array<int, 8> deaths{};
			std::array<int, 8> completed{};
			bool neutral = true;
			bool neverGrew = true;

			for (int index = 0;
				index < 60 * 60 * 20 && !isTerminal(driver.last().state);
				++index) {
				const neon::GameSnapshot before = driver.last();
				driver.step(driver.command(Policy::KillHunting));
				const neon::GameSnapshot& after = driver.last();

				neutral = neutral &&
					reinforcementSnapshotIsNeutral(after.reinforcements);

				bool waveStarted = false;
				for (const neon::GameEvent& event : driver.events()) {
					if (event.type == GameEventType::WaveStarted &&
						event.value >= 0 && event.value < 8) {
						initial[static_cast<std::size_t>(event.value)] =
							static_cast<int>(after.enemies.size());
						waveStarted = true;
					}
					if (event.type == GameEventType::EntityDied &&
						event.sourceKind == GameEntityKind::Enemy &&
						before.currentWave >= 0 && before.currentWave < 8) {
						++deaths[static_cast<std::size_t>(before.currentWave)];
					}
					if (event.type == GameEventType::WaveCompleted &&
						event.value >= 0 && event.value < 8) {
						++completed[static_cast<std::size_t>(event.value)];
						CHECK_EQ(
							name + ": wave " + std::to_string(event.value) +
								" deaths == initial",
							initial[static_cast<std::size_t>(event.value)],
							deaths[static_cast<std::size_t>(event.value)]);
					}
				}
				if (!waveStarted && after.enemies.size() > before.enemies.size()) {
					neverGrew = false;
				}
			}

			CHECK_TRUE(name + ": Victory (" + describe(driver.last()) + ")",
				driver.last().state == GameState::Victory);
			CHECK_TRUE(name + ": reinforcement readout stays neutral", neutral);
			CHECK_TRUE(name + ": no enemy appears mid-wave", neverGrew);
			CHECK_EQ(
				name + ": no spawn events",
				0,
				countEvents(driver.allEvents(), GameEventType::ReinforcementSpawned));
			CHECK_EQ(
				name + ": no forfeit events",
				0,
				countEvents(driver.allEvents(), GameEventType::ReinforcementForfeited));
			for (int wave = 1; wave <= 6; ++wave) {
				CHECK_EQ(
					name + ": wave " + std::to_string(wave) + " completed once",
					1,
					completed[static_cast<std::size_t>(wave)]);
			}
			CHECK_TRUE(
				name + ": reports Original content",
				driver.last().rogueliteContentVersion ==
					RogueliteContentVersion::Original);
		}
	}

	void runAll() {
		// Module cases.
		NEON_TEST_CASE(checkTableBLiteralValuesAndInvariants);
		NEON_TEST_CASE(checkProductionProfilesAndExplicitOverrides);
		NEON_TEST_CASE(checkLimitSemanticsAndPartialGroups);
		NEON_TEST_CASE(checkDeadlineEligibilityWaitsForCapacity);
		NEON_TEST_CASE(checkCountTriggerAndOneLivingEnemy);
		NEON_TEST_CASE(checkWarningIsFullAndMarkersAreNotEnemies);
		NEON_TEST_CASE(checkMinimumGapAndZeroLivingAcceleration);
		NEON_TEST_CASE(checkPartialResolutionDelaysNextGroup);
		NEON_TEST_CASE(checkRandomFailureUsesDeterministicFallback);
		NEON_TEST_CASE(checkInterferenceExhaustsWarnings);
		NEON_TEST_CASE(checkFifthPassSuccessThenInvalidForfeits);
		NEON_TEST_CASE(checkHardActiveBudget);
		NEON_TEST_CASE(checkDeterminismSelectedSeedsAndNoReseed);
		NEON_TEST_CASE(checkCloseAbandonAndResetRun);

		// Simulation cases.
		NEON_TEST_CASE(checkProductionPlanSettlesEveryWave);
		NEON_TEST_CASE(checkDeadlineActivationAndFullWarningInSimulation);
		NEON_TEST_CASE(checkCapacityHoldsEligibleGroupInSimulation);
		NEON_TEST_CASE(checkCountTriggerAndEmptyArenaInSimulation);
		NEON_TEST_CASE(checkForfeitPersistsThroughCleanWaveToVictory);
		NEON_TEST_CASE(checkPauseDoesNotAdvanceReinforcementClocks);
		NEON_TEST_CASE(checkGameoverClearsPendingAndRestartResets);
		NEON_TEST_CASE(checkSameSeedConfigAndInputsAreDeterministic);
		NEON_TEST_CASE(checkFormatFiveTapeRebuildsTheProductionRun);
		NEON_TEST_CASE(checkLegacyAndOriginalNeverReinforce);
	}

}//namespace

NEON_TEST_MAIN()
