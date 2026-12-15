// Integration checks for the second roguelite slice: the real game loop.
//
// These cases drive a real Simulation through the public interface only. They
// never touch private state and never require a setter that the game itself
// does not use. The scenes are deliberately deterministic: enemy movement is
// disabled, projectile spread is zeroed and the aim always points at the
// nearest living enemy, so a core's damage numbers are exactly the authored
// table applied to the base shot.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "core/Collision.h"
#include "core/EntityId.h"
#include "core/LineOfSight.h"
#include "core/GameEvent.h"
#include "core/GameplayRuleset.h"
#include "core/ReplayTape.h"
#include "core/RogueliteUpgradeCatalog.h"
#include "core/RogueliteUpgradeTypes.h"
#include "core/Simulation.h"
#include "core/WaveDifficulty.h"
#include "roguelite_test_support.h"

namespace {

	using namespace neon;

	constexpr float fixedStep = 1.0f / 60.0f;
	// Bounded wait: 333 simulated seconds, well above these short fixtures.
	constexpr int maximumFrameBudget = 20000;
	constexpr std::uint32_t loopSeed = 20261004u;

	// A roguelite configuration whose waves are beaten almost immediately, used
	// by the panel sequence checks.
	GameplayConfig fastConfig() {
		GameplayConfig config{};
		config.ruleset = GameplayRuleset::Roguelite;
		config.randomSeed = loopSeed;
		// All legacy obstacles lie above y=650. This one-row arena keeps
		// stationary targets visible and collinear without disabling collision.
		config.worldBounds = Rect{ 0.0f, 650.0f, 400.0f, 16.0f };
		config.playerSize = 16.0f;
		config.enemySize = 16.0f;
		config.playerStartPosition = Vec2{ 192.0f, 650.0f };
		config.playerSpawnSafeMargin = 40.0f;
		config.waveIntermissionDuration = 0.0f;
		config.enemyHealth = 4;
		config.shooterHealth = 4;
		config.enemyContactDamage = 0;
		config.enemyProjectileDamage = 0;
		config.enemyBaseSpeed = 0.0f;
		config.enemySpeedStep = 0.0f;
		config.playerProjectileDamage = 100;
		config.magazineCapacity = 60;
		config.fireInterval = 0.05f;
		config.playerProjectileSpreadDegrees = 0.0f;
		return config;
	}

	// Enough health for both 80-frame combat measurements without ending the
	// wave, yet beatable within the bounded wait for selection nodes.
	GameplayConfig sceneConfig() {
		GameplayConfig config = fastConfig();
		config.enemyHealth = 5000;
		config.shooterHealth = 5000;
		config.playerProjectileDamage = 100;
		config.magazineCapacity = 200;
		config.fireInterval = 0.05f;
		return config;
	}

	struct DamageObservation {
		int wave = 0;
		std::vector<int> allDamages;
		std::vector<int> arcDamages;
		std::vector<int> firstEnemyDamages;
		std::vector<int> secondEnemyDamages;
		int playerShots = 0;
		int waveOneDamage = 0;
	};

	Vec2 boundsCenter(const Rect& bounds) {
		return Vec2{
			bounds.x + bounds.w * 0.5f,
			bounds.y + bounds.h * 0.5f
		};
	}

	bool hasLivingEnemy(const GameSnapshot& snapshot) {
		for (const EnemySnapshot& enemy : snapshot.enemies) {
			if (enemy.alive) {
				return true;
			}
		}
		return false;
	}

	// Aim at the nearest living enemy, or keep the previous aim when the field
	// is empty. `InputCommand::aimPosition` is a world position: the simulation
	// derives the shot direction from the player centre itself, so the value
	// here must stay a real point in the world and must never be normalised.
	// The aim is not part of the build, so it never hides a difference between
	// two configurations.
	InputCommand aimedCommand(const GameSnapshot& snapshot) {
		InputCommand command{};
		command.aimPosition = snapshot.aimPosition;

		const Vec2 playerCenter = boundsCenter(snapshot.player.bounds);
		float bestDistance = -1.0f;

		for (const EnemySnapshot& enemy : snapshot.enemies) {
			if (!enemy.alive) {
				continue;
			}

			const Vec2 enemyCenter = boundsCenter(enemy.bounds);
			const float dx = enemyCenter.x - playerCenter.x;
			const float dy = enemyCenter.y - playerCenter.y;
			const float distance = dx * dx + dy * dy;

			if (bestDistance < 0.0f || distance < bestDistance) {
				bestDistance = distance;
				command.aimPosition = enemyCenter;
			}
		}

		return command;
	}

	// A command that always moves the player to the left. The movement vector
	// is independent of the build, so the displacement can be compared.
	InputCommand leftCommand(const GameSnapshot& snapshot) {
		InputCommand command = aimedCommand(snapshot);
		command.movement = Vec2{ -1.0f, 0.0f };
		return command;
	}

	const char* stateName(GameState state) {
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

	void reportStoppedRun(
		const Simulation& simulation, const char* reason, int steps) {
		const GameSnapshot snapshot = simulation.snapshot();
		const Vec2 playerCenter = boundsCenter(snapshot.player.bounds);
		const auto living = std::count_if(
			snapshot.enemies.begin(), snapshot.enemies.end(),
			[](const EnemySnapshot& enemy) { return enemy.alive; });
		std::fprintf(stderr,
			"  STOP reason=%s steps=%d state=%s wave=%d/%d "
			"panel=%d options=%d seed=%u map=%d\n"
			"       hp=%d/%d ammo=%d/%d reloading=%d "
			"living=%zu enemies=%zu projectiles=%zu obstacles=%zu score=%d\n"
			"       player=(%.3f,%.3f) aim=(%.3f,%.3f)\n",
			reason, steps, stateName(snapshot.state), snapshot.currentWave,
			snapshot.maximumWaves, static_cast<int>(snapshot.panelKind),
			snapshot.rogueliteOptionCount, static_cast<unsigned>(snapshot.runSeed),
			static_cast<int>(snapshot.mapId), snapshot.player.health,
			snapshot.player.maxHealth, snapshot.player.ammoInMagazine,
			snapshot.player.magazineCapacity, snapshot.player.reloading ? 1 : 0,
			static_cast<std::size_t>(living), snapshot.enemies.size(),
			snapshot.projectiles.size(), snapshot.obstacles.size(), snapshot.score,
			static_cast<double>(playerCenter.x), static_cast<double>(playerCenter.y),
			static_cast<double>(snapshot.aimPosition.x),
			static_cast<double>(snapshot.aimPosition.y));
		for (const EnemySnapshot& enemy : snapshot.enemies) {
			if (!enemy.alive) {
				continue;
			}
			const Vec2 center = boundsCenter(enemy.bounds);
			std::fprintf(stderr, "       enemy id=%u kind=%d hp=%d center=(%.3f,%.3f)\n",
				static_cast<unsigned>(enemy.id), static_cast<int>(enemy.kind),
				enemy.health, static_cast<double>(center.x), static_cast<double>(center.y));
		}
		std::fflush(stderr);
	}

	// Steps until a selection panel is reached or the run/budget ends.
	bool runUntil(
		Simulation& simulation,
		int maximumSteps,
		bool aim,
		bool fire,
		const std::vector<GameEventType>& captured,
		std::vector<int>& capturedValues) {

		for (int step = 0; step < maximumSteps; ++step) {
			const GameSnapshot snapshot = simulation.snapshot();
			InputCommand command = aim
				? aimedCommand(snapshot)
				: InputCommand{};
			command.fireHeld = fire;
			simulation.step(command, fixedStep);

			for (const GameEvent& event :
				simulation.consumeEvents()) {
				for (const GameEventType type : captured) {
					if (event.type == type) {
						capturedValues.push_back(event.value);
					}
				}
			}

			if (simulation.state() ==
				GameState::UpgradeSelection) {
				return true;
			}
			if (simulation.state() == GameState::Gameover ||
				simulation.state() == GameState::Victory) {
				reportStoppedRun(simulation, "terminal state before panel", step + 1);
				return false;
			}
		}

		reportStoppedRun(simulation, "frame budget exhausted before panel", maximumSteps);
		return false;
	}

	// Collects the values of the requested event types for a fixed number of
	// steps while firing at the nearest enemy.
	void collectDamages(
		Simulation& simulation,
		int steps,
		std::vector<int>& values,
		const std::vector<GameEventType>& types) {

		for (int step = 0; step < steps; ++step) {
			const GameSnapshot snapshot = simulation.snapshot();
			InputCommand command = aimedCommand(snapshot);
			command.fireHeld = true;
			simulation.step(command, fixedStep);

			for (const GameEvent& event :
				simulation.consumeEvents()) {
				for (const GameEventType type : types) {
					if (event.type == type) {
						values.push_back(event.value);
					}
				}
			}
		}
	}

	// Applies a real offer and waits for the next playable wave. Merely
	// leaving the panel for Intermission is not enough for movement checks.
	bool takeOption(Simulation& simulation, int index) {
		const GameSnapshot offered = simulation.snapshot();
		const int count = gameplayRulesetIsRoguelite(offered.ruleset)
			? offered.rogueliteOptionCount : offered.upgradeOptionCount;
		if (offered.state != GameState::UpgradeSelection ||
			index < 0 || index >= count) {
			return false;
		}
		InputCommand command{};
		command.upgradeSelection = index;
		simulation.step(command, fixedStep);

		for (int step = 0; step < 400; ++step) {
			if (simulation.state() == GameState::Playing) {
				return true;
			}
			if (simulation.state() == GameState::UpgradeSelection ||
				simulation.state() == GameState::Victory ||
				simulation.state() == GameState::Gameover) {
				return false;
			}
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
		}

		reportStoppedRun(simulation, "selection did not reach playable state", 400);
		return false;
	}

	// Plays the given number of waves, taking the requested option index at
	// every panel. Returns the visited panel kinds in order.
	std::vector<UpgradePanelKind> playWaves(
		Simulation& simulation,
		int waves,
		int optionIndex) {

		std::vector<UpgradePanelKind> panels;

		for (int wave = 0; wave < waves; ++wave) {
			std::vector<int> ignored;
			const bool reached = runUntil(
				simulation,
				maximumFrameBudget,
				true,
				true,
				{},
				ignored);
			std::printf(
				"  PANEL attempt=%d reached=%d state=%d panelKind=%d\n",
				wave,
				reached ? 1 : 0,
				static_cast<int>(simulation.state()),
				static_cast<int>(simulation.snapshot().panelKind));
			if (!reached) {

				panels.push_back(UpgradePanelKind::None);
				return panels;
			}

			panels.push_back(
				simulation.snapshot().panelKind);

			if (!takeOption(simulation, optionIndex)) {
				reportStoppedRun(simulation, "selection did not leave panel", 400);
				return panels;
			}
		}

		return panels;
	}

	// Repeatedly runs a wave, looks for `wanted` in the panel and takes it.
	// When it is not offered, the first option is taken so the pools advance.
	// Returns false when the card was never offered within the budget.
	bool takeStrengthening(
		Simulation& simulation,
		RogueliteStrengtheningType wanted,
		int maximumPanels) {

		for (int panel = 0; panel < maximumPanels; ++panel) {
			std::vector<int> ignored;
			if (!runUntil(
				simulation,
				maximumFrameBudget,
				true,
				true,
				{},
				ignored)) {
				return false;
			}

			const GameSnapshot snapshot = simulation.snapshot();
			if (snapshot.panelKind !=
					UpgradePanelKind::RogueliteStrengthening) {
				if (!takeOption(simulation, 0)) {
					return false;
				}
				continue;
			}

			int chosen = -1;
			for (int index = 0;
				index < snapshot.rogueliteOptionCount;
				++index) {
				const RogueliteOptionSnapshot& option =
					snapshot.rogueliteOptions[index];
				if (option.strengthening != wanted ||
					option.currentLevel >= option.maximumLevel) {
					continue;
				}
				chosen = index;
				break;
			}

			if (chosen >= 0) {
				return takeOption(simulation, chosen);
			}

			// Not offered (or already maxed) at this node, so keep the run
			// moving with the first legal card. A panel reached here always
			// has at least one legal card, because the run only reaches a
			// node when a draw succeeded.
			if (snapshot.rogueliteOptionCount <= 0) {
				return false;
			}
			if (!takeOption(simulation, 0)) {
				return false;
			}
		}

		return false;
	}

	// A deterministic plan for taking one general card to a wanted level inside
	// one real run. The plan is searched on the cheap fixture and replayed on
	// the measurement scene: the draws depend only on the run seed and on the
	// levels already taken, never on the combat tuning, so the panels of the
	// two fixtures agree node for node.
	struct StrengtheningPlan {
		std::uint32_t seed = 0;
		// One entry per strengthening node, in visit order.
		std::vector<int> optionIndices;
		// The target card's level before the pick, or -1 when this node did
		// not offer the target.
		std::vector<int> targetLevelBefore;
		int firstLevelNode = -1;
		int secondLevelNode = -1;
		bool valid = false;
	};

	// What one replayed node did, including the player health around the
	// selection step, which is the only frame that may heal.
	struct NodeObservation {
		int optionIndex = -1;
		RogueliteStrengtheningType offered =
			RogueliteStrengtheningType::None;
		int levelBefore = -1;
		int levelAfter = -1;
		int maximumLevel = 0;
		int healthBefore = 0;
		int maximumHealthBefore = 0;
		int healthAfter = 0;
		int maximumHealthAfter = 0;
		bool targetTaken = false;
	};

	// Fixed, finite seed table for the plan search. There is no random
	// sampling and no unbounded reroll: a card that cannot be planned inside
	// this table is reported as a failure by the caller.
	constexpr int strengtheningSeedCount = 64;

	std::uint32_t strengtheningSeed(int index) {
		return loopSeed +
			static_cast<std::uint32_t>(index) * 7919u;
	}

	// The scene shared by the general-card measurements. Enemies are
	// stationary and harmless, the weapon is slow enough that a magazine dump
	// stays countable, there is no spread and no enemy shot, so a measured
	// difference can only come from the selected card.
	GameplayConfig generalCardConfig() {
		GameplayConfig config = fastConfig();
		config.enemyHealth = 40;
		config.shooterHealth = 40;
		config.playerProjectileDamage = 1;
		config.magazineCapacity = 30;
		config.reloadDuration = 1.2f;
		config.fireInterval = 0.5f;
		config.shooterFireInterval = 1000.0f;
		return config;
	}

	// Applies one real offer and keeps the events of the selection step
	// itself, which takeOption discards while it waits for the next playable
	// frame.
	bool applyOption(
		Simulation& simulation,
		int index,
		std::vector<GameEvent>& selectionEvents) {

		const GameSnapshot offered = simulation.snapshot();
		const int count = gameplayRulesetIsRoguelite(offered.ruleset)
			? offered.rogueliteOptionCount
			: offered.upgradeOptionCount;
		if (offered.state != GameState::UpgradeSelection ||
			index < 0 || index >= count) {
			return false;
		}

		InputCommand command{};
		command.upgradeSelection = index;
		simulation.step(command, fixedStep);
		for (const GameEvent& event : simulation.consumeEvents()) {
			selectionEvents.push_back(event);
		}

		for (int step = 0; step < 400; ++step) {
			if (simulation.state() == GameState::Playing) {
				return true;
			}
			if (simulation.state() == GameState::UpgradeSelection ||
				simulation.state() == GameState::Victory ||
				simulation.state() == GameState::Gameover) {
				return false;
			}
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
		}

		reportStoppedRun(
			simulation,
			"planned selection did not reach playable state",
			400
		);
		return false;
	}

	// Bounded search for one seed whose run offers `wanted` often enough to
	// reach `targetLevel`, plus the option taken at every node of that run.
	StrengtheningPlan planStrengthening(
		RogueliteStrengtheningType wanted,
		int targetLevel) {

		for (int candidate = 0;
			candidate < strengtheningSeedCount;
			++candidate) {

			GameplayConfig config = fastConfig();
			config.randomSeed = strengtheningSeed(candidate);
			Simulation simulation(config);

			StrengtheningPlan attempt;
			attempt.seed = config.randomSeed;

			std::vector<int> ignored;
			if (!runUntil(
				simulation,
				maximumFrameBudget,
				true,
				true,
				{},
				ignored)) {
				continue;
			}

			std::vector<GameEvent> selected;
			if (!applyOption(simulation, 0, selected)) {
				continue;
			}

			int level = 0;
			bool complete = false;

			for (int node = 0;
				node < 6 && !complete;
				++node) {

				if (!runUntil(
					simulation,
					maximumFrameBudget,
					true,
					true,
					{},
					ignored)) {
					break;
				}

				const GameSnapshot offered = simulation.snapshot();
				if (offered.panelKind !=
						UpgradePanelKind::RogueliteStrengthening ||
					offered.rogueliteOptionCount <= 0) {
					break;
				}

				int chosen = 0;
				int levelBefore = -1;
				for (int index = 0;
					index < offered.rogueliteOptionCount;
					++index) {
					const RogueliteOptionSnapshot& option =
						offered.rogueliteOptions[index];
					if (option.strengthening == wanted &&
						option.currentLevel <
							option.maximumLevel) {
						chosen = index;
						levelBefore = option.currentLevel;
						break;
					}
				}

				if (levelBefore < 0) {
					// Require clean consecutive offerings of the target card to avoid
					// taking filler cards that could alter combat measurements.
					break;
				}

				attempt.optionIndices.push_back(chosen);
				attempt.targetLevelBefore.push_back(levelBefore);

				++level;
				if (level == 1) {
					attempt.firstLevelNode = node;
				}
				if (level >= targetLevel) {
					attempt.secondLevelNode = node;
					complete = true;
				}

				if (!applyOption(simulation, chosen, selected)) {
					break;
				}
			}

			if (complete) {
				attempt.valid = true;
				return attempt;
			}
		}

		return StrengtheningPlan{};
	}

	// Replays the planned draws on a measurement scene. Every deviation is a
	// reported failure: the tests must never silently skip a card that the
	// plan could not confirm.
	bool replayStrengtheningPlan(
		Simulation& simulation,
		const StrengtheningPlan& plan,
		RogueliteStrengtheningType wanted,
		int nodesToVisit,
		const char* caseName,
		int& targetLevel,
		std::vector<NodeObservation>& observed) {

		targetLevel = 0;
		observed.clear();

		CHECK_TRUE(caseName, plan.valid);
		if (!plan.valid) {
			return false;
		}

		std::vector<int> ignored;
		const bool reachedCorePanel = runUntil(
			simulation,
			maximumFrameBudget,
			true,
			true,
			{},
			ignored
		);
		CHECK_TRUE(caseName, reachedCorePanel);
		if (!reachedCorePanel) {
			return false;
		}

		const GameSnapshot corePanel = simulation.snapshot();
		CHECK_EQ(
			caseName,
			static_cast<int>(UpgradePanelKind::RogueliteCore),
			static_cast<int>(corePanel.panelKind)
		);
		CHECK_EQ(caseName, 3, corePanel.rogueliteOptionCount);
		if (corePanel.panelKind !=
				UpgradePanelKind::RogueliteCore ||
			corePanel.rogueliteOptionCount != 3) {
			return false;
		}

		std::vector<GameEvent> selected;
		if (!applyOption(simulation, 0, selected)) {
			CHECK_TRUE(caseName, false);
			return false;
		}

		bool coreSelected = false;
		for (const GameEvent& event : selected) {
			if (event.type != GameEventType::CoreSelected) {
				continue;
			}
			coreSelected = true;
			CHECK_EQ(
				caseName,
				static_cast<int>(RogueliteCoreType::FocusFire),
				event.value
			);
		}
		CHECK_TRUE(caseName, coreSelected);
		if (!coreSelected) {
			return false;
		}

		for (int node = 0; node < nodesToVisit; ++node) {
			const bool reachedPanel = runUntil(
				simulation,
				maximumFrameBudget,
				true,
				true,
				{},
				ignored
			);
			CHECK_TRUE(caseName, reachedPanel);
			if (!reachedPanel) {
				return false;
			}

			const GameSnapshot panel = simulation.snapshot();
			CHECK_EQ(
				caseName,
				static_cast<int>(
					UpgradePanelKind::RogueliteStrengthening),
				static_cast<int>(panel.panelKind)
			);
			if (panel.panelKind !=
					UpgradePanelKind::RogueliteStrengthening ||
				panel.rogueliteOptionCount <= 0 ||
				node >= static_cast<int>(plan.optionIndices.size())) {
				return false;
			}

			// Showing a panel must change nothing, and an illegal index must
			// leave the panel and the build exactly as they were.
			if (node == 0) {
				for (int idle = 0; idle < 8; ++idle) {
					simulation.step(InputCommand{}, fixedStep);
					simulation.consumeEvents();
				}
				const GameSnapshot preview = simulation.snapshot();
				CHECK_EQ(caseName, panel.player.health,
					preview.player.health);
				CHECK_EQ(caseName, panel.player.maxHealth,
					preview.player.maxHealth);
				CHECK_EQ(
					caseName,
					static_cast<int>(
						UpgradePanelKind::RogueliteStrengthening),
					static_cast<int>(preview.panelKind)
				);

				InputCommand illegal{};
				illegal.upgradeSelection =
					preview.rogueliteOptionCount;
				simulation.step(illegal, fixedStep);
				simulation.consumeEvents();
				const GameSnapshot rejected = simulation.snapshot();
				CHECK_EQ(
					caseName,
					static_cast<int>(
						UpgradePanelKind::RogueliteStrengthening),
					static_cast<int>(rejected.panelKind)
				);
				CHECK_EQ(caseName, preview.player.health,
					rejected.player.health);
				CHECK_EQ(caseName, preview.player.maxHealth,
					rejected.player.maxHealth);
				CHECK_EQ(caseName, preview.rogueliteOptionCount,
					rejected.rogueliteOptionCount);
			}

			const GameSnapshot offered = simulation.snapshot();
			const int chosen = plan.optionIndices[node];

			int targetIndex = -1;
			int levelBefore = -1;
			for (int index = 0;
				index < offered.rogueliteOptionCount;
				++index) {
				const RogueliteOptionSnapshot& option =
					offered.rogueliteOptions[index];
				if (option.strengthening == wanted &&
					option.currentLevel < option.maximumLevel) {
					targetIndex = index;
					levelBefore = option.currentLevel;
					break;
				}
			}

			CHECK_EQ(caseName, targetIndex, chosen);
			CHECK_EQ(caseName, levelBefore,
				plan.targetLevelBefore[node]);
			if (targetIndex != chosen ||
				levelBefore != plan.targetLevelBefore[node]) {
				return false;
			}

			CHECK_TRUE(caseName,
				chosen >= 0 &&
				chosen < offered.rogueliteOptionCount);
			if (chosen < 0 ||
				chosen >= offered.rogueliteOptionCount) {
				return false;
			}
			const RogueliteOptionSnapshot& option =
				offered.rogueliteOptions[chosen];
			CHECK_EQ(
				caseName,
				static_cast<int>(RogueliteOptionKind::Strengthening),
				static_cast<int>(option.kind)
			);
			if (option.kind != RogueliteOptionKind::Strengthening) {
				return false;
			}
			CHECK_EQ(
				caseName,
				static_cast<int>(wanted),
				static_cast<int>(option.strengthening)
			);
			if (option.strengthening != wanted) {
				return false;
			}

			NodeObservation observation{};
			observation.optionIndex = chosen;
			observation.offered = option.strengthening;
			observation.levelBefore = option.currentLevel;
			observation.levelAfter = option.currentLevel + 1;
			observation.maximumLevel = option.maximumLevel;
			observation.healthBefore = offered.player.health;
			observation.maximumHealthBefore = offered.player.maxHealth;
			observation.targetTaken = option.strengthening == wanted;
			CHECK_TRUE(caseName, observation.levelAfter <= observation.maximumLevel);

			selected.clear();
			if (!applyOption(simulation, chosen, selected)) {
				CHECK_TRUE(caseName, false);
				return false;
			}

			const GameSnapshot applied = simulation.snapshot();
			observation.healthAfter = applied.player.health;
			observation.maximumHealthAfter = applied.player.maxHealth;

			bool selectedEvent = false;
			for (const GameEvent& event : selected) {
				if (event.type !=
					GameEventType::StrengtheningSelected) {
					continue;
				}
				selectedEvent = true;
				CHECK_EQ(
					caseName,
					static_cast<int>(option.strengthening),
					event.value
				);
				CHECK_EQ(caseName, chosen + 1,
					static_cast<int>(event.targetId));
			}
			CHECK_TRUE(caseName, selectedEvent);
			if (!selectedEvent) {
				return false;
			}

			observed.push_back(observation);
			if (observation.targetTaken) {
				++targetLevel;
			}
		}

		return true;
	}

	// The real weapon only fires on the frame its cooldown reaches zero, so
	// the reference cadence is derived with the same per-frame subtraction
	// instead of an ideal continuous-time average.
	std::vector<int> referenceShotFrames(float interval, int steps) {
		std::vector<int> frames;
		float cooldown = 0.0f;

		for (int step = 0; step < steps; ++step) {
			cooldown = std::max(0.0f, cooldown - fixedStep);
			if (cooldown <= 0.0f) {
				frames.push_back(step);
				cooldown = interval;
			}
		}

		return frames;
	}

	// Frames the real reload needs: the weapon subtracts one fixed step per
	// frame, so the reference repeats that instead of dividing the duration.
	int referenceReloadFrames(float duration) {
		int frames = 0;
		float remaining = duration;

		while (remaining > 0.0f && frames < 100000) {
			remaining -= fixedStep;
			++frames;
		}

		return frames;
	}

	std::string joinValues(const std::vector<int>& values) {
		std::string text;
		for (const int value : values) {
			if (!text.empty()) {
				text += ',';
			}
			text += std::to_string(value);
		}
		return text;
	}

	// The next strengthings offered after a run's first wave. Used to show
	// that two runs with different seeds can draw different cards.
	std::vector<int> offeringSnapshot(std::uint32_t seed) {
		GameplayConfig config = fastConfig();
		config.randomSeed = seed;
		Simulation simulation(config);

		std::vector<int> ignored;
		if (!runUntil(
			simulation,
			maximumFrameBudget,
			true,
			true,
			{},
			ignored)) {
			return {};
		}
		if (!takeOption(simulation, 0)) {
			return {};
		}

		std::vector<int> signature;
		for (int panel = 0; panel < 2; ++panel) {
			if (!runUntil(
				simulation,
				maximumFrameBudget,
				true,
				true,
				{},
				ignored)) {
				return signature;
			}
			const GameSnapshot snapshot = simulation.snapshot();
			for (int index = 0;
				index < snapshot.rogueliteOptionCount;
				++index) {
				signature.push_back(
					static_cast<int>(
						snapshot.rogueliteOptions[index]
							.strengthening
					)
				);
			}
			if (!takeOption(simulation, 0)) {
				return signature;
			}
		}

		return signature;
	}

	void checkRulesetReachesTheSimulation() {
		const char* caseName = "ruleset reaches the simulation";

		const Simulation legacy{ GameplayConfig{} };
		CHECK_EQ(
			caseName,
			false,
			gameplayRulesetIsRoguelite(legacy.ruleset())
		);
		CHECK_EQ(
			caseName,
			1337u,
			legacy.runSeed()
		);

		GameplayConfig config = fastConfig();
		const Simulation roguelite{ config };
		CHECK_EQ(
			caseName,
			true,
			gameplayRulesetIsRoguelite(roguelite.ruleset())
		);
		CHECK_EQ(
			caseName,
			loopSeed,
			roguelite.runSeed()
		);

		const GameSnapshot snapshot = roguelite.snapshot();
		CHECK_EQ(
			caseName,
			static_cast<int>(GameplayRuleset::Roguelite),
			static_cast<int>(snapshot.ruleset)
		);
		CHECK_EQ(caseName, loopSeed, snapshot.runSeed);
		CHECK_EQ(
			caseName,
			static_cast<int>(RogueliteCoreType::None),
			static_cast<int>(snapshot.selectedCore)
		);
		CHECK_NEAR(
			caseName,
			1.0f,
			snapshot.rogueliteStats.damageMultiplier
		);
	}

	void checkMapResetKeepsSeedAndRejectsInvalidMap() {
		const char* caseName = "map reset keeps seed and rejects invalid map";

		GameplayConfig config = fastConfig();
		Simulation simulation(config);
		CHECK_EQ(caseName, loopSeed, simulation.runSeed());

		CHECK_FALSE(
			caseName,
			simulation.reset(
				static_cast<MapId>(99u),
				424242u
			)
		);
		CHECK_EQ(caseName, loopSeed, simulation.runSeed());
		CHECK_EQ(
			caseName,
			static_cast<int>(MapId::Legacy),
			static_cast<int>(
				simulation.snapshot().mapId)
		);

		CHECK_TRUE(
			caseName,
			simulation.reset(
				MapId::SplitCorridors,
				777u
			)
		);
		CHECK_EQ(caseName, 777u, simulation.runSeed());
		CHECK_EQ(
			caseName,
			static_cast<int>(MapId::SplitCorridors),
			static_cast<int>(
				simulation.snapshot().mapId)
		);

		simulation.resetWithSeed(42u);
		CHECK_EQ(caseName, 42u, simulation.runSeed());
		CHECK_EQ(
			caseName,
			static_cast<int>(MapId::SplitCorridors),
			static_cast<int>(
				simulation.snapshot().mapId)
		);
	}

	// The first six panels are core at wave 1, then strengthenings at
	// waves 2, 3, 4, 6 and 7. Wave 5 is skipped; the remaining strengthening
	// at wave 8 and the final victory are not part of this six-panel sample.
	void checkPanelSequence() {
		const char* caseName = "panel sequence";

		GameplayConfig config = fastConfig();
		Simulation simulation(config);

		const std::vector<UpgradePanelKind> panels =
			playWaves(simulation, 6, 0);

		CHECK_EQ(caseName, 6, panels.size());
		if (panels.size() != 6u) {
			// The assertion above remains a failure; do not index a short vector.
			return;
		}
		CHECK_EQ(
			caseName,
			static_cast<int>(
				UpgradePanelKind::RogueliteCore),
			static_cast<int>(panels[0])
		);
		for (int index = 1; index < 6; ++index) {
			CHECK_EQ(
				caseName,
				static_cast<int>(
					UpgradePanelKind::
						RogueliteStrengthening),
				static_cast<int>(panels[index])
			);
		}

		// The fifth panel belongs to wave 6, so wave 5 was an ordinary
		// intermission.
		const GameSnapshot snapshot = simulation.snapshot();
		CHECK_EQ(caseName, 1, snapshot.rogueliteStats.focusFire.enabled ?
			1 : 0);
	}

	void checkFinalWaveHasNoPanel() {
		const char* caseName = "final wave has no panel";

		GameplayConfig config = fastConfig();
		config.maximumWaves = 3;
		Simulation simulation(config);

		// Waves 1 and 2 are played, so the third wave is the last one.
		const std::vector<UpgradePanelKind> panels =
			playWaves(simulation, 2, 0);
		CHECK_EQ(caseName, 2, panels.size());
		if (panels.size() != 2u) {
			return;
		}

		for (int step = 0; step < maximumFrameBudget; ++step) {
			if (simulation.state() == GameState::Victory ||
				simulation.state() == GameState::Gameover) {
				break;
			}
			const GameSnapshot snapshot = simulation.snapshot();
			InputCommand command = aimedCommand(snapshot);
			command.fireHeld = true;
			simulation.step(command, fixedStep);
			simulation.consumeEvents();
		}

		CHECK_EQ(
			caseName,
			static_cast<int>(GameState::Victory),
			static_cast<int>(simulation.state())
		);
		const GameSnapshot snapshot = simulation.snapshot();
		CHECK_EQ(
			caseName,
			static_cast<int>(UpgradePanelKind::None),
			static_cast<int>(snapshot.panelKind)
		);
		CHECK_EQ(caseName, 0, snapshot.rogueliteOptionCount);
	}

	// A run with fewer waves than the core node has no core panel at all. The
	// only wave is the last wave, so it ends the run.
	void checkShortRunHasNoCorePanel() {
		const char* caseName = "short run has no core panel";

		GameplayConfig config = fastConfig();
		config.maximumWaves = 1;
		Simulation simulation(config);

		for (int step = 0; step < maximumFrameBudget; ++step) {
			if (simulation.state() == GameState::Victory ||
				simulation.state() == GameState::Gameover ||
				simulation.state() == GameState::UpgradeSelection) {
				break;
			}
			const GameSnapshot snapshot = simulation.snapshot();
			InputCommand command = aimedCommand(snapshot);
			command.fireHeld = true;
			simulation.step(command, fixedStep);
			simulation.consumeEvents();
		}

		CHECK_EQ(
			caseName,
			static_cast<int>(GameState::Victory),
			static_cast<int>(simulation.state())
		);
		CHECK_EQ(
			caseName,
			static_cast<int>(RogueliteCoreType::None),
			static_cast<int>(
				simulation.snapshot().selectedCore)
		);
	}

	void checkCoreOfferPanelIsLegal() {
		const char* caseName = "core offer panel is legal";

		GameplayConfig config = fastConfig();
		Simulation simulation(config);

		std::vector<int> ignored;
		const bool reachedCorePanel = runUntil(
			simulation,
			maximumFrameBudget,
			true,
			true,
			{},
			ignored
		);
		CHECK_TRUE(caseName, reachedCorePanel);
		if (!reachedCorePanel) {
			return;
		}

		const GameSnapshot snapshot = simulation.snapshot();
		CHECK_EQ(
			caseName,
			static_cast<int>(GameState::UpgradeSelection),
			static_cast<int>(snapshot.state)
		);
		CHECK_EQ(
			caseName,
			static_cast<int>(UpgradePanelKind::RogueliteCore),
			static_cast<int>(snapshot.panelKind)
		);
		CHECK_EQ(caseName, 3, snapshot.rogueliteOptionCount);

		for (int index = 0;
			index < snapshot.rogueliteOptionCount;
			++index) {
			const RogueliteOptionSnapshot& option =
				snapshot.rogueliteOptions[index];
			CHECK_EQ(
				caseName,
				static_cast<int>(RogueliteOptionKind::Core),
				static_cast<int>(option.kind)
			);
			CHECK_TRUE(
				caseName,
				rogueliteCoreIsValid(option.core)
			);
			CHECK_EQ(caseName, 0, option.currentLevel);
			CHECK_EQ(caseName, 1, option.maximumLevel);
		}

		CHECK_NE(
			caseName,
			static_cast<int>(snapshot.rogueliteOptions[0].core),
			static_cast<int>(snapshot.rogueliteOptions[1].core)
		);
		CHECK_NE(
			caseName,
			static_cast<int>(snapshot.rogueliteOptions[1].core),
			static_cast<int>(snapshot.rogueliteOptions[2].core)
		);
	}

	void checkIllegalSelectionKeepsThePanel() {
		const char* caseName = "illegal selection keeps the panel";

		GameplayConfig config = fastConfig();
		Simulation simulation(config);

		std::vector<int> ignored;
		const bool reachedCorePanel = runUntil(
			simulation,
			maximumFrameBudget,
			true,
			true,
			{},
			ignored
		);
		CHECK_TRUE(caseName, reachedCorePanel);
		if (!reachedCorePanel) {
			return;
		}

		const GameSnapshot before = simulation.snapshot();

		InputCommand illegal{};
		illegal.upgradeSelection = before.rogueliteOptionCount;
		simulation.step(illegal, fixedStep);
		simulation.consumeEvents();

		const GameSnapshot after = simulation.snapshot();
		CHECK_EQ(
			caseName,
			static_cast<int>(GameState::UpgradeSelection),
			static_cast<int>(after.state)
		);
		CHECK_EQ(
			caseName,
			static_cast<int>(UpgradePanelKind::RogueliteCore),
			static_cast<int>(after.panelKind)
		);
		CHECK_EQ(
			caseName,
			before.rogueliteOptionCount,
			after.rogueliteOptionCount
		);
		CHECK_EQ(
			caseName,
			static_cast<int>(RogueliteCoreType::None),
			static_cast<int>(after.selectedCore)
		);
		CHECK_EQ(caseName, before.rogueliteStats.maximumHealth,
			after.rogueliteStats.maximumHealth);
	}

	void checkRejectedSelectionLeavesTheBuildAlone() {
		const char* caseName = "rejected selection leaves the build alone";

		GameplayConfig config = sceneConfig();
		Simulation simulation(config);

		std::vector<int> ignored;
		const bool reachedCorePanel = runUntil(
			simulation,
			maximumFrameBudget,
			true,
			true,
			{},
			ignored
		);
		CHECK_TRUE(caseName, reachedCorePanel);
		if (!reachedCorePanel) {
			return;
		}

		// -1 is the "no selection" value the game sends every ordinary frame
		// and index 0 is a real offer, so both must be distinguished.
		InputCommand none{};
		none.upgradeSelection = -1;
		simulation.step(none, fixedStep);
		simulation.consumeEvents();
		CHECK_EQ(
			caseName,
			static_cast<int>(GameState::UpgradeSelection),
			static_cast<int>(simulation.state())
		);

		const bool selectedCore = takeOption(simulation, 0);
		CHECK_TRUE(caseName, selectedCore);
		if (!selectedCore) {
			return;
		}
		const GameSnapshot snapshot = simulation.snapshot();
		CHECK_TRUE(caseName, gameplayRulesetIsRoguelite(snapshot.ruleset));
		CHECK_TRUE(
			caseName,
			snapshot.selectedCore == RogueliteCoreType::FocusFire
		);
		CHECK_EQ(
			caseName,
			static_cast<int>(UpgradePanelKind::None),
			static_cast<int>(snapshot.panelKind)
		);
		CHECK_EQ(caseName, 0, snapshot.rogueliteOptionCount);
		CHECK_TRUE(
			caseName,
			snapshot.rogueliteStats.focusFire.enabled
		);
	}

	void checkCoreOffersNeverDependOnTheSeed() {
		const char* caseName = "core offers never depend on the seed";

		for (std::uint32_t seed = 1u; seed <= 4u; ++seed) {
			GameplayConfig config = fastConfig();
			config.randomSeed = seed;
			Simulation simulation(config);

			std::vector<int> ignored;
			const bool reachedCorePanel = runUntil(
				simulation,
				maximumFrameBudget,
				true,
				true,
				{},
				ignored
			);
			CHECK_TRUE(caseName, reachedCorePanel);
			if (!reachedCorePanel) {
				return;
			}

			const GameSnapshot snapshot = simulation.snapshot();
			CHECK_EQ(caseName, 3, snapshot.rogueliteOptionCount);
			CHECK_EQ(
				caseName,
				static_cast<int>(RogueliteCoreType::FocusFire),
				static_cast<int>(
					snapshot.rogueliteOptions[0].core)
			);
			CHECK_EQ(
				caseName,
				static_cast<int>(RogueliteCoreType::PiercingRounds),
				static_cast<int>(
					snapshot.rogueliteOptions[1].core)
			);
			CHECK_EQ(
				caseName,
				static_cast<int>(RogueliteCoreType::ArcLink),
				static_cast<int>(
					snapshot.rogueliteOptions[2].core)
			);
		}
	}

	void checkSameSeedIsDeterministic() {
		const char* caseName = "same seed is deterministic";

		std::string firstRun;
		std::string secondRun;

		for (int pass = 0; pass < 2; ++pass) {
			GameplayConfig config = fastConfig();
			Simulation simulation(config);

			std::string signature;
			for (int step = 0; step < 2400; ++step) {
				const GameSnapshot snapshot =
					simulation.snapshot();
				InputCommand command = aimedCommand(snapshot);
				command.fireHeld = true;
				simulation.step(command, fixedStep);

				for (const GameEvent& event :
					simulation.consumeEvents()) {
					signature +=
						std::to_string(
							static_cast<int>(
								event.type)) +
						":" +
						std::to_string(event.value) +
						";";
				}
			}

			if (pass == 0) {
				firstRun = signature;
			}
			else {
				secondRun = signature;
			}
		}

		CHECK_TRUE(caseName, !firstRun.empty());
		CHECK_EQ(caseName, firstRun, secondRun);
	}

	void checkDifferentSeedsChangeTheOffering() {
		const char* caseName = "different seeds change the offering";

		const std::vector<int> first = offeringSnapshot(11u);
		const std::vector<int> second = offeringSnapshot(12u);

		CHECK_TRUE(caseName, !first.empty());
		CHECK_TRUE(caseName, !second.empty());
		CHECK_EQ(caseName, first.size(), second.size());
		CHECK_TRUE(
			caseName,
			joinValues(first) != joinValues(second)
		);
	}

	const EnemySnapshot* findEnemy(
		const GameSnapshot& snapshot,
		EntityId id) {

		for (const EnemySnapshot& enemy : snapshot.enemies) {
			if (enemy.id == id) {
				return &enemy;
			}
		}
		return nullptr;
	}

	// Direct hits on enemies only. ProjectileHit is also emitted for shots
	// that hit the player or an obstacle, so the target kind is filtered.
	bool collectDirectHits(
		Simulation& simulation,
		int wanted,
		int maximumSteps,
		std::vector<GameEvent>& hits) {

		for (int step = 0;
			step < maximumSteps &&
				static_cast<int>(hits.size()) < wanted;
			++step) {

			InputCommand command = aimedCommand(simulation.snapshot());
			command.fireHeld = true;
			simulation.step(command, fixedStep);

			for (const GameEvent& event : simulation.consumeEvents()) {
				if (event.type != GameEventType::ProjectileHit ||
					event.sourceKind != GameEntityKind::Projectile ||
					event.targetKind != GameEntityKind::Enemy) {
					continue;
				}
				hits.push_back(event);
			}
		}

		return static_cast<int>(hits.size()) >= wanted;
	}

	// Damage Boost. The multiplier is linear per level, never a product of the
	// levels, and the engine rounds once at the end: the shot keeps its
	// unrounded base damage until every multiplier was applied.
	//
	// The base shot is 11 on purpose, so the rounded results differ from a
	// "round first, multiply later" implementation:
	//   level 0: 11.0  -> 11, 12.1 -> 12, 13.2 -> 13, 14.3 -> 14
	//   level 1: 12.65 -> 13, 13.915 -> 14, 15.18 -> 15, 16.445 -> 16
	//   level 2: 14.3  -> 14, 15.73 -> 16, 17.16 -> 17, 18.59 -> 19
	// The four hits are the first four of a fresh wave, so the first one has
	// no focus bonus and the next three add one focus stack each. A focus
	// chain is the only extra multiplier here: the core is Focus Fire and the
	// piercing and arc bonuses are verified disabled.
	void checkGeneralStrengtheningsTakeEffect() {
		const char* caseName = "general strengthenings take effect";

		GameplayConfig config = generalCardConfig();
		config.enemyHealth = 60;
		config.shooterHealth = 60;
		config.playerProjectileDamage = 11;

		const StrengtheningPlan plan = planStrengthening(
			RogueliteStrengtheningType::DamageBoost,
			2
		);
		CHECK_TRUE(caseName, plan.valid);
		if (!plan.valid) {
			return;
		}

		const int expectedDamages[3][4] = {
			{ 11, 12, 13, 14 },
			{ 13, 14, 15, 16 },
			{ 14, 16, 17, 19 }
		};

		for (int level = 0; level <= 2; ++level) {
			GameplayConfig runConfig = config;
			runConfig.randomSeed = plan.seed;
			Simulation simulation(runConfig);

			const int nodesToVisit = level == 0
				? 0
				: (level == 1
					? plan.firstLevelNode + 1
					: plan.secondLevelNode + 1);

			int targetLevel = 0;
			std::vector<NodeObservation> observed;
			const bool replayed = replayStrengtheningPlan(
				simulation,
				plan,
				RogueliteStrengtheningType::DamageBoost,
				nodesToVisit,
				caseName,
				targetLevel,
				observed
			);
			CHECK_TRUE(caseName, replayed);
			if (!replayed) {
				return;
			}
			CHECK_EQ(caseName, level, targetLevel);

			const GameSnapshot before = simulation.snapshot();
			// 1 + 0.15 * level, never 1.15 * 1.15 for the second level.
			CHECK_NEAR(
				caseName,
				1.0f + 0.15f * static_cast<float>(level),
				before.rogueliteStats.damageMultiplier
			);
			// Nothing else may scale this shot: no piercing bonus on the
			// first target, no arc discharge, and no focus stack carried into
			// the measurement.
			CHECK_FALSE(
				caseName,
				before.rogueliteStats.piercingRounds.enabled
			);
			CHECK_FALSE(caseName, before.rogueliteStats.arcLink.enabled);
			CHECK_EQ(caseName, 0, before.focusStacks);

			std::vector<GameEvent> firstThree;
			const bool threeHits = collectDirectHits(
				simulation,
				3,
				120,
				firstThree
			);
			CHECK_TRUE(caseName, threeHits);
			if (!threeHits || firstThree.size() < 3) {
				return;
			}

			const EnemySnapshot* target =
				findEnemy(before, firstThree[0].targetId);
			CHECK_TRUE(caseName, target != nullptr);
			if (target == nullptr) {
				return;
			}

			int damageSum = 0;
			for (int index = 0; index < 3; ++index) {
				CHECK_EQ(caseName, firstThree[0].targetId,
					firstThree[index].targetId);
				CHECK_EQ(caseName, expectedDamages[level][index],
					firstThree[index].value);
				damageSum += firstThree[index].value;
			}

			// The event damage and the health of the real enemy must agree
			// after every single hit, not just at the end.
			const GameSnapshot afterThree = simulation.snapshot();
			const EnemySnapshot* wounded =
				findEnemy(afterThree, firstThree[0].targetId);
			CHECK_TRUE(caseName, wounded != nullptr);
			if (wounded == nullptr) {
				return;
			}
			CHECK_EQ(caseName, target->health - damageSum, wounded->health);
			CHECK_TRUE(caseName, wounded->health > 0);

			std::vector<GameEvent> fourthHit;
			const bool oneHit = collectDirectHits(
				simulation,
				1,
				120,
				fourthHit
			);
			CHECK_TRUE(caseName, oneHit);
			if (!oneHit || fourthHit.empty()) {
				return;
			}
			CHECK_EQ(caseName, firstThree[0].targetId,
				fourthHit[0].targetId);
			CHECK_EQ(caseName, expectedDamages[level][3],
				fourthHit[0].value);
			damageSum += fourthHit[0].value;

			const GameSnapshot afterFour = simulation.snapshot();
			const EnemySnapshot* remaining =
				findEnemy(afterFour, firstThree[0].targetId);

			if (remaining != nullptr) {
				// A surviving target loses exactly the damage it reported,
				// and the total stayed below its health.
				CHECK_EQ(caseName, target->health - damageSum,
					remaining->health);
				CHECK_TRUE(caseName, damageSum < target->health);
				CHECK_TRUE(caseName, remaining->health > 0);
			}
			else {
				// An overkill removes the target instead of reporting a
				// negative health, and it did happen on this fourth hit.
				CHECK_TRUE(caseName, damageSum >= target->health);
				CHECK_TRUE(caseName, wounded->health > 0);
			}
		}
	}

	// Fire Rate. The card changes the real cadence of the weapon, so the
	// PlayerShot frames of three real runs are compared with a discrete
	// reference that repeats the weapon's own per-frame cooldown subtraction.
	// A continuous "shots per second" average would not match the frame the
	// weapon actually fires on.
	//
	// Selecting a card calls applyCurrentUpgradeStats(true), which refills the
	// magazine and clears the weapon cooldown, so the first shot of the window
	// is expected on its first frame.
	void checkFireRateChangesTheRealShotCount() {
		const char* caseName = "fire rate changes the real shot count";

		GameplayConfig config = generalCardConfig();

		const StrengtheningPlan plan = planStrengthening(
			RogueliteStrengtheningType::FireRate,
			2
		);
		CHECK_TRUE(caseName, plan.valid);
		if (!plan.valid) {
			return;
		}

		// 300 frames hold at least ten shots at every level, which is enough
		// to compare the whole frame sequence and not just one gap.
		constexpr int measurementSteps = 300;

		std::vector<int> levelFrames[3];
		int firstSpacing[3] = { 0, 0, 0 };

		for (int level = 0; level <= 2; ++level) {
			GameplayConfig runConfig = config;
			runConfig.randomSeed = plan.seed;
			Simulation simulation(runConfig);

			const int nodesToVisit = level == 0
				? 0
				: (level == 1
					? plan.firstLevelNode + 1
					: plan.secondLevelNode + 1);

			int targetLevel = 0;
			std::vector<NodeObservation> observed;
			const bool replayed = replayStrengtheningPlan(
				simulation,
				plan,
				RogueliteStrengtheningType::FireRate,
				nodesToVisit,
				caseName,
				targetLevel,
				observed
			);
			CHECK_TRUE(caseName, replayed);
			if (!replayed) {
				return;
			}
			CHECK_EQ(caseName, level, targetLevel);

			const GameSnapshot before = simulation.snapshot();
			CHECK_NEAR(
				caseName,
				config.fireInterval /
					(1.0f + 0.10f * static_cast<float>(level)),
				before.rogueliteStats.fireInterval
			);

			const int waveBefore = before.currentWave;
			int livingBefore = 0;
			for (const EnemySnapshot& enemy : before.enemies) {
				if (enemy.alive) {
					++livingBefore;
				}
			}

			std::vector<int> shotFrames;
			for (int step = 0; step < measurementSteps; ++step) {
				InputCommand command =
					aimedCommand(simulation.snapshot());
				command.fireHeld = true;
				simulation.step(command, fixedStep);

				for (const GameEvent& event :
					simulation.consumeEvents()) {
					if (event.type ==
						GameEventType::PlayerShot) {
						shotFrames.push_back(step);
					}
				}
			}

			// The independent expectation: the authored formula drives the
			// reference model, which is then compared frame by frame.
			const std::vector<int> expected = referenceShotFrames(
				before.rogueliteStats.fireInterval,
				measurementSteps
			);
			CHECK_EQ(caseName, expected.size(), shotFrames.size());
			if (expected.size() != shotFrames.size()) {
				return;
			}
			for (std::size_t index = 0;
				index < expected.size();
				++index) {
				CHECK_EQ(caseName, expected[index],
					shotFrames[index]);
			}

			// No reload, no wave change and no dead target may disturb the
			// measurement window.
			const GameSnapshot after = simulation.snapshot();
			CHECK_TRUE(caseName, after.state == GameState::Playing);
			CHECK_FALSE(caseName, after.player.reloading);
			CHECK_EQ(caseName, waveBefore, after.currentWave);
			int livingAfter = 0;
			for (const EnemySnapshot& enemy : after.enemies) {
				if (enemy.alive) {
					++livingAfter;
				}
			}
			CHECK_EQ(caseName, livingBefore, livingAfter);
			CHECK_TRUE(caseName, livingAfter > 0);
			CHECK_EQ(
				caseName,
				after.player.magazineCapacity -
					static_cast<int>(shotFrames.size()),
				after.player.ammoInMagazine
			);

			levelFrames[level] = shotFrames;
			if (shotFrames.size() < 2) {
				return;
			}
			firstSpacing[level] = shotFrames[1] - shotFrames[0];
		}

		// Each level really fires on its own cadence, and the first gap is
		// strictly shorter as the card level rises.
		CHECK_TRUE(caseName, levelFrames[0].size() >= 4);
		CHECK_TRUE(caseName, levelFrames[1].size() >= 4);
		CHECK_TRUE(caseName, levelFrames[2].size() >= 4);
		if (levelFrames[0].size() < 4 ||
			levelFrames[1].size() < 4 ||
			levelFrames[2].size() < 4) {
			return;
		}
		CHECK_TRUE(caseName, levelFrames[0] != levelFrames[1]);
		CHECK_TRUE(caseName, levelFrames[1] != levelFrames[2]);
		CHECK_TRUE(caseName, firstSpacing[2] < firstSpacing[1]);
		CHECK_TRUE(caseName, firstSpacing[1] < firstSpacing[0]);
	}

	// Mobility Calibration. The card scales the speed the simulation really
	// applies, so the check is made on the displacement of one real step, with
	// the whole arena free for the player to move into.
	void checkMobilityCalibrationMovesTheRealPlayer() {
		const char* caseName = "mobility calibration moves the real player";

		GameplayConfig config = generalCardConfig();

		const StrengtheningPlan plan = planStrengthening(
			RogueliteStrengtheningType::MobilityCalibration,
			2
		);
		CHECK_TRUE(caseName, plan.valid);
		if (!plan.valid) {
			return;
		}

		float measuredDistance[3] = { 0.0f, 0.0f, 0.0f };

		for (int level = 0; level <= 2; ++level) {
			GameplayConfig runConfig = config;
			runConfig.randomSeed = plan.seed;
			Simulation simulation(runConfig);

			const int nodesToVisit = level == 0
				? 0
				: (level == 1
					? plan.firstLevelNode + 1
					: plan.secondLevelNode + 1);

			int targetLevel = 0;
			std::vector<NodeObservation> observed;
			const bool replayed = replayStrengtheningPlan(
				simulation,
				plan,
				RogueliteStrengtheningType::MobilityCalibration,
				nodesToVisit,
				caseName,
				targetLevel,
				observed
			);
			CHECK_TRUE(caseName, replayed);
			if (!replayed) {
				return;
			}
			CHECK_EQ(caseName, level, targetLevel);
			if (level != targetLevel) {
				return;
			}

			// Before any card is taken the run must already move at the
			// authored base speed, so a card that changes the speed is a real
			// change and not a silent default.
			const GameSnapshot before = simulation.snapshot();
			CHECK_NEAR(
				caseName,
				config.playerSpeed *
					(1.0f + 0.08f * static_cast<float>(level)),
				before.rogueliteStats.moveSpeed
			);

			// The displacement actually applied by one step is the build's
			// speed, which is what the picked card scales.
			simulation.step(leftCommand(before), fixedStep);
			simulation.consumeEvents();
			const GameSnapshot moved = simulation.snapshot();

			const float distance =
				static_cast<float>(before.player.bounds.x) -
				static_cast<float>(moved.player.bounds.x);

			CHECK_TRUE(caseName, distance > 0.0f);
			CHECK_NEAR(
				caseName,
				before.rogueliteStats.moveSpeed * fixedStep,
				distance
			);

			// The arena must not have clipped the movement, otherwise the
			// displacement would not show the card at all.
			const float worldLeft = config.worldBounds.x;
			const float worldRight =
				config.worldBounds.x + config.worldBounds.w;
			CHECK_TRUE(caseName, moved.player.bounds.x > worldLeft);
			CHECK_TRUE(
				caseName,
				moved.player.bounds.x + moved.player.bounds.w <
					worldRight
			);
			for (const ObstacleSnapshot& obstacle :
				moved.obstacles) {
				CHECK_FALSE(
					caseName,
					neon::intersects(
						moved.player.bounds,
						obstacle.bounds
					)
				);
			}

			measuredDistance[level] = distance;
		}

		// Level 1 and level 2 really move the player further than the
		// unstrengthened run does.
		CHECK_TRUE(caseName, measuredDistance[1] > measuredDistance[0]);
		CHECK_TRUE(caseName, measuredDistance[2] > measuredDistance[1]);
	}

	// Ammo System. The card changes the real magazine and the real reload, so
	// the capacity, the refill, the shots and the reload frames are all read
	// from the running weapon and compared with a frame-based expectation.
	void checkAmmoSystemChangesTheRealMagazine() {
		const char* caseName = "ammo system changes the real magazine";

		GameplayConfig config = generalCardConfig();

		const StrengtheningPlan plan = planStrengthening(
			RogueliteStrengtheningType::AmmoSystem,
			2
		);
		CHECK_TRUE(caseName, plan.valid);
		if (!plan.valid) {
			return;
		}

		for (int level = 0; level <= 2; ++level) {
			GameplayConfig runConfig = config;
			runConfig.randomSeed = plan.seed;
			Simulation simulation(runConfig);

			const int nodesToVisit = level == 0
				? 0
				: (level == 1
					? plan.firstLevelNode + 1
					: plan.secondLevelNode + 1);

			int targetLevel = 0;
			std::vector<NodeObservation> observed;
			const bool replayed = replayStrengtheningPlan(
				simulation,
				plan,
				RogueliteStrengtheningType::AmmoSystem,
				nodesToVisit,
				caseName,
				targetLevel,
				observed
			);
			CHECK_TRUE(caseName, replayed);
			if (!replayed) {
				return;
			}
			CHECK_EQ(caseName, level, targetLevel);

			const float expectedReload = std::max(
				0.0f,
				config.reloadDuration -
					0.10f * static_cast<float>(level)
			);

			// The real build sizes the real weapon, and taking the card
			// leaves a full magazine with no timer running.
			const GameSnapshot selected = simulation.snapshot();
			CHECK_EQ(
				caseName,
				config.magazineCapacity + 3 * level,
				selected.rogueliteStats.magazineCapacity
			);
			CHECK_NEAR(
				caseName,
				expectedReload,
				selected.rogueliteStats.reloadDuration
			);
			const int capacity =
				selected.player.magazineCapacity;
			CHECK_EQ(
				caseName,
				config.magazineCapacity + 3 * level,
				capacity
			);
			CHECK_EQ(caseName, capacity,
				selected.player.ammoInMagazine);
			CHECK_FALSE(caseName, selected.player.reloading);
			CHECK_NEAR(caseName, 0.0f,
				selected.player.reloadProgress);

			// Real shots spend real rounds.
			constexpr int shotsToFire = 3;
			int fired = 0;
			for (int step = 0;
				step < 600 && fired < shotsToFire;
				++step) {
				InputCommand command =
					aimedCommand(simulation.snapshot());
				command.fireHeld = true;
				simulation.step(command, fixedStep);
				for (const GameEvent& event :
					simulation.consumeEvents()) {
					if (event.type ==
						GameEventType::PlayerShot) {
						++fired;
					}
				}
			}
			CHECK_EQ(caseName, shotsToFire, fired);
			const GameSnapshot spent = simulation.snapshot();
			CHECK_EQ(caseName, capacity - fired,
				spent.player.ammoInMagazine);
			CHECK_FALSE(caseName, spent.player.reloading);

			// A manual reload. It may not refill early, it may not advance
			// while the run is paused, and it ends after exactly the frames
			// the real timer needs.
			const int expectedReloadFrames =
				referenceReloadFrames(expectedReload);
			CHECK_TRUE(caseName, expectedReloadFrames > 40);
			CHECK_TRUE(caseName, expectedReloadFrames < 200);

			const int ammoBeforeReload =
				spent.player.ammoInMagazine;
			InputCommand startReload =
				aimedCommand(simulation.snapshot());
			startReload.reloadPressed = true;
			simulation.step(startReload, fixedStep);
			int starts = 0;
			for (const GameEvent& event :
				simulation.consumeEvents()) {
				if (event.type ==
					GameEventType::ReloadStarted) {
					++starts;
				}
			}
			CHECK_EQ(caseName, 1, starts);
			CHECK_TRUE(caseName,
				simulation.snapshot().player.reloading);

			constexpr int framesBeforePause = 20;
			for (int step = 0;
				step < framesBeforePause;
				++step) {
				simulation.step(InputCommand{}, fixedStep);
				simulation.consumeEvents();
				const GameSnapshot during =
					simulation.snapshot();
				CHECK_TRUE(caseName, during.player.reloading);
				CHECK_EQ(caseName, ammoBeforeReload,
					during.player.ammoInMagazine);
			}

			InputCommand pause{};
			pause.pausePressed = true;
			simulation.step(pause, fixedStep);
			simulation.consumeEvents();
			const GameSnapshot atPause = simulation.snapshot();
			CHECK_TRUE(caseName,
				atPause.state == GameState::Paused);
			CHECK_TRUE(caseName, atPause.player.reloading);
			CHECK_TRUE(caseName,
				atPause.player.reloadProgress > 0.0f);

			// Paused frames may not advance the reload at all.
			for (int step = 0; step < 30; ++step) {
				simulation.step(InputCommand{}, fixedStep);
				simulation.consumeEvents();
				const GameSnapshot paused =
					simulation.snapshot();
				CHECK_NEAR(caseName,
					atPause.player.reloadProgress,
					paused.player.reloadProgress);
				CHECK_EQ(caseName, ammoBeforeReload,
					paused.player.ammoInMagazine);
			}

			InputCommand resume{};
			resume.pausePressed = true;
			simulation.step(resume, fixedStep);
			simulation.consumeEvents();
			CHECK_TRUE(caseName,
				simulation.snapshot().state ==
					GameState::Playing);

			// The remaining progress is kept across the pause.
			int framesAfterResume = 0;
			bool completed = false;
			for (int step = 0; step < 400; ++step) {
				simulation.step(InputCommand{}, fixedStep);
				++framesAfterResume;
				bool completedNow = false;
				for (const GameEvent& event :
					simulation.consumeEvents()) {
					if (event.type ==
						GameEventType::ReloadCompleted) {
						completedNow = true;
					}
				}
				const GameSnapshot during =
					simulation.snapshot();
				if (completedNow) {
					completed = true;
					CHECK_EQ(caseName, capacity,
						during.player.ammoInMagazine);
					CHECK_FALSE(caseName,
						during.player.reloading);
					break;
				}
				CHECK_TRUE(caseName, during.player.reloading);
				CHECK_EQ(caseName, ammoBeforeReload,
					during.player.ammoInMagazine);
			}
			CHECK_TRUE(caseName, completed);
			if (!completed) {
				return;
			}
			CHECK_EQ(
				caseName,
				expectedReloadFrames,
				framesBeforePause + framesAfterResume
			);

			const GameSnapshot refilled = simulation.snapshot();
			CHECK_EQ(caseName, capacity,
				refilled.player.ammoInMagazine);
			CHECK_FALSE(caseName, refilled.player.reloading);

			// Emptying the magazine starts the automatic reload, and the
			// magazine stays empty until that reload ends.
			int emptiedShots = 0;
			bool autoStarted = false;
			for (int step = 0;
				step < 3000 && !autoStarted;
				++step) {
				InputCommand command =
					aimedCommand(simulation.snapshot());
				command.fireHeld = true;
				simulation.step(command, fixedStep);
				for (const GameEvent& event :
					simulation.consumeEvents()) {
					if (event.type ==
						GameEventType::PlayerShot) {
						++emptiedShots;
					}
					if (event.type ==
						GameEventType::ReloadStarted) {
						autoStarted = true;
					}
				}
			}
			CHECK_TRUE(caseName, autoStarted);
			CHECK_EQ(caseName, capacity, emptiedShots);
			const GameSnapshot emptied = simulation.snapshot();
			CHECK_EQ(caseName, 0,
				emptied.player.ammoInMagazine);
			CHECK_TRUE(caseName, emptied.player.reloading);

			int autoFrames = 0;
			bool autoCompleted = false;
			for (int step = 0; step < 400; ++step) {
				simulation.step(InputCommand{}, fixedStep);
				++autoFrames;
				bool completedNow = false;
				for (const GameEvent& event :
					simulation.consumeEvents()) {
					if (event.type ==
						GameEventType::ReloadCompleted) {
						completedNow = true;
					}
				}
				const GameSnapshot during =
					simulation.snapshot();
				if (completedNow) {
					autoCompleted = true;
					CHECK_EQ(caseName, capacity,
						during.player.ammoInMagazine);
					CHECK_FALSE(caseName,
						during.player.reloading);
					break;
				}
				CHECK_EQ(caseName, 0,
					during.player.ammoInMagazine);
			}
			CHECK_TRUE(caseName, autoCompleted);
			if (!autoCompleted) {
				return;
			}
			CHECK_EQ(caseName, expectedReloadFrames,
				autoFrames);
		}

		// The boundary of the reload timer: the second card level leaves
		// nothing to subtract, and the reload then ends inside the frame that
		// starts it.
		GameplayConfig instantConfig = generalCardConfig();
		instantConfig.reloadDuration = 0.15f;
		instantConfig.randomSeed = plan.seed;
		Simulation instant(instantConfig);

		int instantLevel = 0;
		std::vector<NodeObservation> instantObserved;
		const bool instantReplayed = replayStrengtheningPlan(
			instant,
			plan,
			RogueliteStrengtheningType::AmmoSystem,
			plan.secondLevelNode + 1,
			caseName,
			instantLevel,
			instantObserved
		);
		CHECK_TRUE(caseName, instantReplayed);
		if (!instantReplayed) {
			return;
		}
		CHECK_EQ(caseName, 2, instantLevel);

		const GameSnapshot instantSelected = instant.snapshot();
		CHECK_NEAR(caseName, 0.0f,
			instantSelected.rogueliteStats.reloadDuration);
		CHECK_EQ(caseName, 0, referenceReloadFrames(
			instantSelected.rogueliteStats.reloadDuration));

		const int instantCapacity =
			instantSelected.player.magazineCapacity;
		CHECK_EQ(caseName,
			instantConfig.magazineCapacity + 3 * 2,
			instantCapacity);
		CHECK_EQ(caseName, instantCapacity,
			instantSelected.player.ammoInMagazine);

		int instantShots = 0;
		for (int step = 0;
			step < 600 && instantShots < 1;
			++step) {
			InputCommand command =
				aimedCommand(instant.snapshot());
			command.fireHeld = true;
			instant.step(command, fixedStep);
			for (const GameEvent& event :
				instant.consumeEvents()) {
				if (event.type ==
					GameEventType::PlayerShot) {
					++instantShots;
				}
			}
		}
		CHECK_EQ(caseName, 1, instantShots);
		if (instantShots != 1) {
			return;
		}
		CHECK_EQ(caseName, instantCapacity - 1,
			instant.snapshot().player.ammoInMagazine);

		InputCommand instantReload =
			aimedCommand(instant.snapshot());
		instantReload.reloadPressed = true;
		instant.step(instantReload, fixedStep);

		int instantStarts = 0;
		int instantCompletions = 0;
		for (const GameEvent& event : instant.consumeEvents()) {
			if (event.type == GameEventType::ReloadStarted) {
				++instantStarts;
			}
			if (event.type ==
				GameEventType::ReloadCompleted) {
				++instantCompletions;
			}
		}
		CHECK_EQ(caseName, 1, instantStarts);
		CHECK_EQ(caseName, 1, instantCompletions);
		const GameSnapshot instantAfter = instant.snapshot();
		CHECK_EQ(caseName, instantCapacity,
			instantAfter.player.ammoInMagazine);
		CHECK_FALSE(caseName, instantAfter.player.reloading);
	}

	// The measurement scenes fire one shot at a time, so the single player
	// projectile of a snapshot is the shot that was just fired.
	int playerProjectileCount(const GameSnapshot& snapshot) {
		int count = 0;
		for (const ProjectileSnapshot& projectile :
			snapshot.projectiles) {
			if (projectile.faction ==
				ProjectileFaction::Player) {
				++count;
			}
		}
		return count;
	}

	const ProjectileSnapshot* firstPlayerProjectile(
		const GameSnapshot& snapshot) {

		for (const ProjectileSnapshot& projectile :
			snapshot.projectiles) {
			if (projectile.faction ==
				ProjectileFaction::Player) {
				return &projectile;
			}
		}
		return nullptr;
	}

	Vec2 normalizedDirection(const Vec2& from, const Vec2& to) {
		const float dx = to.x - from.x;
		const float dy = to.y - from.y;
		const float length = std::sqrt(dx * dx + dy * dy);
		if (length <= 0.0f) {
			return Vec2{ 0.0f, 0.0f };
		}
		return Vec2{ dx / length, dy / length };
	}

	// One measured shot: the aim that fired it, its direction on the frame it
	// moved and how far it travelled in that frame.
	struct SingleProjectileMeasurement {
		bool valid = false;
		Vec2 aimDirection{};
		Vec2 direction{};
		Rect bounds{};
		float distance = 0.0f;
	};

	SingleProjectileMeasurement measureSingleProjectile(
		Simulation& simulation,
		const char* caseName) {

		SingleProjectileMeasurement measurement;

		// The field must hold no player projectile, so the two frames below
		// can only describe the shot that is fired here.
		bool fieldClear = false;
		for (int step = 0; step < 600; ++step) {
			if (playerProjectileCount(
					simulation.snapshot()) == 0) {
				fieldClear = true;
				break;
			}
			simulation.step(InputCommand{}, fixedStep);
			simulation.consumeEvents();
		}
		CHECK_TRUE(caseName, fieldClear);
		if (!fieldClear) {
			return measurement;
		}

		bool fired = false;
		for (int step = 0; step < 600 && !fired; ++step) {
			InputCommand command =
				aimedCommand(simulation.snapshot());
			command.fireHeld = true;
			simulation.step(command, fixedStep);
			for (const GameEvent& event :
				simulation.consumeEvents()) {
				if (event.type ==
					GameEventType::PlayerShot) {
					fired = true;
				}
			}
		}
		CHECK_TRUE(caseName, fired);
		if (!fired) {
			return measurement;
		}

		// A shot is spawned at the player centre and only moves on the next
		// frame, so the muzzle frame and the following frame of the very same
		// projectile give its real speed.
		const GameSnapshot created = simulation.snapshot();
		CHECK_EQ(caseName, 1,
			playerProjectileCount(created));
		if (playerProjectileCount(created) != 1) {
			return measurement;
		}
		const ProjectileSnapshot* muzzle =
			firstPlayerProjectile(created);
		CHECK_TRUE(caseName, muzzle != nullptr);
		if (muzzle == nullptr) {
			return measurement;
		}
		measurement.aimDirection = normalizedDirection(
			boundsCenter(created.player.bounds),
			created.aimPosition
		);
		const Vec2 muzzleCenter = boundsCenter(muzzle->bounds);

		simulation.step(
			aimedCommand(simulation.snapshot()),
			fixedStep
		);
		simulation.consumeEvents();
		const GameSnapshot travelled = simulation.snapshot();
		CHECK_EQ(caseName, 1,
			playerProjectileCount(travelled));
		if (playerProjectileCount(travelled) != 1) {
			return measurement;
		}
		const ProjectileSnapshot* moved =
			firstPlayerProjectile(travelled);
		CHECK_TRUE(caseName, moved != nullptr);
		if (moved == nullptr) {
			return measurement;
		}

		const Vec2 movedCenter = boundsCenter(moved->bounds);
		const float deltaX = movedCenter.x - muzzleCenter.x;
		const float deltaY = movedCenter.y - muzzleCenter.y;
		measurement.direction = moved->direction;
		measurement.bounds = moved->bounds;
		measurement.distance =
			std::sqrt(deltaX * deltaX + deltaY * deltaY);
		measurement.valid = true;
		return measurement;
	}

	// Ballistic Calibration. The card changes the real projectile, so the
	// check is made on the single player projectile of a real shot: how far it
	// moves in one frame, and how far its direction is from the aim that fired
	// it. Enemies are cheap, so a wave cannot end inside a sample window.
	void checkBallisticCalibrationChangesTheRealProjectile() {
		const char* caseName =
			"ballistic calibration changes the real projectile";

		GameplayConfig config = generalCardConfig();
		config.playerStartPosition = Vec2{ 8.0f, 650.0f };
		config.playerProjectileSpreadDegrees = 3.0f;
		config.playerProjectileSize = 2.0f;
		config.enemyHealth = 12;
		config.shooterHealth = 12;

		const StrengtheningPlan plan = planStrengthening(
			RogueliteStrengtheningType::BallisticCalibration,
			2
		);
		CHECK_TRUE(caseName, plan.valid);
		if (!plan.valid) {
			return;
		}

		constexpr int sampleCount = 16;
		float measuredStep[3] = { 0.0f, 0.0f, 0.0f };
		float measuredAngle[3] = { 0.0f, 0.0f, 0.0f };

		for (int level = 0; level <= 2; ++level) {
			GameplayConfig runConfig = config;
			runConfig.randomSeed = plan.seed;
			Simulation simulation(runConfig);

			const int nodesToVisit = level == 0
				? 0
				: (level == 1
					? plan.firstLevelNode + 1
					: plan.secondLevelNode + 1);

			int targetLevel = 0;
			std::vector<NodeObservation> observed;
			const bool replayed = replayStrengtheningPlan(
				simulation,
				plan,
				RogueliteStrengtheningType::BallisticCalibration,
				nodesToVisit,
				caseName,
				targetLevel,
				observed
			);
			CHECK_TRUE(caseName, replayed);
			if (!replayed) {
				return;
			}
			CHECK_EQ(caseName, level, targetLevel);

			const GameSnapshot selected = simulation.snapshot();
			CHECK_NEAR(
				caseName,
				config.playerProjectileSpeed +
					60.0f * static_cast<float>(level),
				selected.rogueliteStats.projectileSpeed
			);
			const float spreadLimit = std::max(
				0.0f,
				config.playerProjectileSpreadDegrees -
					1.0f * static_cast<float>(level)
			);
			CHECK_NEAR(
				caseName,
				spreadLimit,
				selected.rogueliteStats.projectileSpreadDegrees
			);
			const float expectedDistance =
				selected.rogueliteStats.projectileSpeed *
				fixedStep;

			int samples = 0;
			float largestAngle = 0.0f;
			float lastDistance = 0.0f;

			for (int sample = 0; sample < sampleCount;
				++sample) {

				const SingleProjectileMeasurement shot =
					measureSingleProjectile(
						simulation,
						caseName
					);
				if (!shot.valid) {
					return;
				}

				// The card adds sixty pixels per second per level, which is a
				// whole pixel per frame at this fixed step.
				CHECK_NEAR(caseName, expectedDistance,
					shot.distance);

				// The projectile is still alive and still inside the arena,
				// so it was not clipped or consumed while it was measured.
				CHECK_TRUE(caseName,
					shot.bounds.x >= config.worldBounds.x);
				CHECK_TRUE(caseName,
					shot.bounds.y >= config.worldBounds.y);
				CHECK_TRUE(caseName,
					shot.bounds.x + shot.bounds.w <=
						config.worldBounds.x +
							config.worldBounds.w);
				CHECK_TRUE(caseName,
					shot.bounds.y + shot.bounds.h <=
						config.worldBounds.y +
							config.worldBounds.h);

				const float dot =
					shot.direction.x *
						shot.aimDirection.x +
					shot.direction.y *
						shot.aimDirection.y;
				constexpr float pi = 3.14159265358979323846f;
				const float angleRadians = std::acos(std::max(
					-1.0f,
					std::min(1.0f, dot)
				));
				const float angle = angleRadians * 180.0f / pi;
				CHECK_TRUE(caseName,
					angle <= spreadLimit + 0.0001f);

				largestAngle = std::max(largestAngle, angle);
				lastDistance = shot.distance;
				++samples;
			}

			CHECK_EQ(caseName, sampleCount, samples);
			measuredStep[level] = lastDistance;
			measuredAngle[level] = largestAngle;
		}

		// The measured speeds differ by exactly one pixel per frame per level,
		// and the authored spread of the unstrengthened run is really applied:
		// sixteen samples of a three degree spread cannot all stay inside one
		// degree, which is the limit of the fully strengthened run.
		CHECK_NEAR(caseName, measuredStep[0] + 1.0f,
			measuredStep[1]);
		CHECK_NEAR(caseName, measuredStep[1] + 1.0f,
			measuredStep[2]);
		CHECK_TRUE(caseName, measuredAngle[0] > 1.0f);
		CHECK_TRUE(caseName,
			measuredAngle[2] <= 1.0f + 0.0001f);

		// The boundary: one point of base spread and one card level cancel the
		// spread completely, so the direction is exactly the aim that fired it.
		GameplayConfig straightConfig = config;
		straightConfig.playerProjectileSpreadDegrees = 1.0f;
		straightConfig.randomSeed = plan.seed;
		Simulation straight(straightConfig);

		int straightLevel = 0;
		std::vector<NodeObservation> straightObserved;
		const bool straightReplayed = replayStrengtheningPlan(
			straight,
			plan,
			RogueliteStrengtheningType::BallisticCalibration,
			plan.firstLevelNode + 1,
			caseName,
			straightLevel,
			straightObserved
		);
		CHECK_TRUE(caseName, straightReplayed);
		if (!straightReplayed) {
			return;
		}
		CHECK_EQ(caseName, 1, straightLevel);

		const GameSnapshot straightSelected =
			straight.snapshot();
		CHECK_NEAR(caseName, 0.0f,
			straightSelected.rogueliteStats
				.projectileSpreadDegrees);
		const float straightSpeed =
			straightConfig.playerProjectileSpeed + 60.0f;
		CHECK_NEAR(caseName, straightSpeed,
			straightSelected.rogueliteStats.projectileSpeed);

		constexpr int straightSamples = 3;
		for (int sample = 0; sample < straightSamples;
			++sample) {

			const SingleProjectileMeasurement shot =
				measureSingleProjectile(straight, caseName);
			if (!shot.valid) {
				return;
			}

			CHECK_NEAR(caseName, straightSpeed * fixedStep,
				shot.distance);
			CHECK_NEAR(caseName, shot.aimDirection.x,
				shot.direction.x);
			CHECK_NEAR(caseName, shot.aimDirection.y,
				shot.direction.y);
		}
	}

	void checkPiercingProjectileLifetimeHits(bool killsTargets) {
		const char* caseName = killsTargets
			? "piercing continues across frames after killing its first target"
			: "piercing retains target count and damage across frames";

		GameplayConfig config = killsTargets ? fastConfig() : sceneConfig();
		config.maximumWaves = 2;
		// Starting at the left edge puts every stationary enemy on one ray.
		// Spawned enemies cannot overlap; their centres are at least 16px
		// apart, whereas this projectile travels only 10px each frame.
		config.playerStartPosition = Vec2{ 0.0f, 650.0f };
		Simulation simulation(config);
		std::vector<int> ignored;
		const bool reached = runUntil(simulation, maximumFrameBudget,
			true, true, {}, ignored);
		CHECK_TRUE(caseName, reached);
		if (!reached) {
			return;
		}
		const bool selected = takeOption(simulation, 1);
		CHECK_TRUE(caseName, selected);
		if (!selected) {
			return;
		}

		const GameSnapshot before = simulation.snapshot();
		CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::PiercingRounds),
			static_cast<int>(before.selectedCore));
		std::vector<EnemySnapshot> targets;
		for (const EnemySnapshot& enemy : before.enemies) {
			if (enemy.alive) {
				targets.push_back(enemy);
			}
		}
		std::sort(targets.begin(), targets.end(),
			[](const EnemySnapshot& left, const EnemySnapshot& right) {
				return left.bounds.x < right.bounds.x;
			});
		CHECK_TRUE(caseName, targets.size() >= 3u);
		if (targets.size() < 3u) {
			return;
		}
		CHECK_TRUE(caseName,
			targets[1].bounds.x - targets[0].bounds.x >
			config.playerProjectileSpeed * fixedStep);
		CHECK_EQ(caseName, 1,
			before.rogueliteStats.piercingRounds.maximumExtraTargets);

		simulation.consumeEvents();
		std::vector<GameEvent> hits;
		int shots = 0;
		int firstDeaths = 0;
		int secondDeaths = 0;
		bool checkedDirection = false;
		const Vec2 playerCenter = boundsCenter(before.player.bounds);
		const Vec2 targetCenter = boundsCenter(targets.back().bounds);
		const Vec2 aimDelta{
			targetCenter.x - playerCenter.x, targetCenter.y - playerCenter.y
		};
		const float aimLength = std::hypot(aimDelta.x, aimDelta.y);
		CHECK_TRUE(caseName, aimLength > 0.0f);
		if (aimLength <= 0.0f) {
			return;
		}
		for (int step = 0; step < 120; ++step) {
			InputCommand command{};
			// Turn the player's aim after firing: the existing bullet's visual
			// direction must continue to come from that bullet, not the cursor.
			command.aimPosition = step == 0 ? targetCenter
				: Vec2{ playerCenter.x - 100.0f, playerCenter.y - 100.0f };
			command.fireHeld = step == 0; // Exactly one shot, no refiring.
			simulation.step(command, fixedStep);
			const GameSnapshot flight = simulation.snapshot();
			for (const ProjectileSnapshot& projectile : flight.projectiles) {
				if (projectile.faction == ProjectileFaction::Player) {
					checkedDirection = true;
					CHECK_TRUE(caseName, projectile.piercing);
					CHECK_NEAR(caseName, aimDelta.x / aimLength, projectile.direction.x);
					CHECK_NEAR(caseName, aimDelta.y / aimLength, projectile.direction.y);
				}
			}
			for (const GameEvent& event : simulation.consumeEvents()) {
				if (event.type == GameEventType::PlayerShot) {
					++shots;
				}
				if (event.type == GameEventType::ProjectileHit &&
					event.sourceKind == GameEntityKind::Projectile &&
					event.targetKind == GameEntityKind::Enemy) {
					hits.push_back(event);
				}
				if (event.type == GameEventType::EntityDied &&
					event.sourceKind == GameEntityKind::Enemy) {
					if (event.sourceId == targets[0].id) {
						++firstDeaths;
					}
					if (event.sourceId == targets[1].id) {
						++secondDeaths;
					}
				}
			}
		}
		CHECK_EQ(caseName, 1, shots);
		CHECK_TRUE(caseName, checkedDirection);
		CHECK_EQ(caseName, 2u, hits.size());
		if (hits.size() != 2u) {
			return;
		}
		CHECK_NE(caseName, invalidEntityId, hits[0].sourceId);
		CHECK_EQ(caseName, hits[0].sourceId, hits[1].sourceId);
		CHECK_EQ(caseName, targets[0].id, hits[0].targetId);
		CHECK_EQ(caseName, targets[1].id, hits[1].targetId);
		CHECK_TRUE(caseName, hits[1].tick > hits[0].tick);
		CHECK_EQ(caseName, 110, hits[0].value);
		CHECK_EQ(caseName, 60, hits[1].value);
		CHECK_EQ(caseName, killsTargets ? 1 : 0, firstDeaths);
		CHECK_EQ(caseName, killsTargets ? 1 : 0, secondDeaths);

		const GameSnapshot after = simulation.snapshot();
		CHECK_EQ(caseName,
			before.score + (killsTargets ? 2 * config.scorePerEnemy : 0),
			after.score);
		for (int index = 0; index < 2; ++index) {
			const auto target = std::find_if(after.enemies.begin(), after.enemies.end(),
				[&targets, index](const EnemySnapshot& enemy) {
					return enemy.id == targets[index].id;
				});
			if (killsTargets) {
				CHECK_TRUE(caseName, target == after.enemies.end());
			}
			else {
				CHECK_TRUE(caseName, target != after.enemies.end());
				if (target != after.enemies.end()) {
					CHECK_EQ(caseName,
						targets[index].health - (index == 0 ? 110 : 60),
						target->health);
				}
			}
		}
		// The third enemy must survive untouched: the same shot has already
		// spent both allowed hits, even when the first two enemies died.
		const auto third = std::find_if(after.enemies.begin(), after.enemies.end(),
			[&targets](const EnemySnapshot& enemy) { return enemy.id == targets[2].id; });
		CHECK_TRUE(caseName, third != after.enemies.end());
		if (third != after.enemies.end()) {
			CHECK_TRUE(caseName, third->alive);
			CHECK_EQ(caseName, targets[2].health, third->health);
		}
	}

	// Choose an exclusive through real panels, not a setter or a lucky reroll.
	// Taking the other exclusive makes the requested one the next exclusive.
	bool prepareExclusiveCombat(Simulation& simulation, int coreIndex,
		RogueliteStrengtheningType wanted = RogueliteStrengtheningType::None) {
		std::vector<int> ignored;
		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored) ||
			!takeOption(simulation, coreIndex)) {
			return false;
		}
		if (wanted == RogueliteStrengtheningType::None) {
			return true;
		}
		for (int panel = 0; panel < 2; ++panel) {
			if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
				return false;
			}
			const GameSnapshot offered = simulation.snapshot();
			int chosen = -1;
			bool found = false;
			for (int index = 0; index < offered.rogueliteOptionCount; ++index) {
				const RogueliteStrengtheningType type =
					offered.rogueliteOptions[index].strengthening;
				if (type == wanted) {
					chosen = index;
					found = true;
					break;
				}
				if (rogueliteStrengtheningDefinitionFor(type).category ==
					RogueliteCategory::Exclusive) {
					chosen = index;
				}
			}
			if (chosen < 0 || !takeOption(simulation, chosen)) {
				return false;
			}
			if (found) {
				return true;
			}
		}
		return false;
	}

	GameplayConfig settlementConfig(int health, bool needsStrengthening) {
		GameplayConfig config = fastConfig();
		// All possible centres are within 150px. No fixture wall intersects
		// this row. Spaced shots arrive before the next shot is fired.
		config.worldBounds = Rect{ 0.0f, 650.0f, 160.0f, 16.0f };
		config.playerStartPosition = Vec2{ 0.0f, 650.0f };
		config.playerSpawnSafeMargin = 8.0f;
		config.spawnMaxAttemptsPerEnemy = 512;
		config.enemyHealth = health;
		config.shooterHealth = health;
		config.fireInterval = 0.5f;
		config.maximumWaves = needsStrengthening ? 4 : 2;
		return config;
	}

	void checkArcHealthAndUniqueSettlement(int health, bool concentrated) {
		const char* caseName = concentrated
			? "selected concentrated discharge applies real primary bonus damage"
			: health == 320
				? "arc bonus kills the primary exactly once"
				: health == 30
					? "direct-killed primary still chains and settles secondary kills once"
					: "arc damage agrees with health and is recorded once per target";
		const GameplayConfig config = settlementConfig(health, concentrated);
		Simulation simulation(config);
		const bool ready = prepareExclusiveCombat(simulation, 2,
			concentrated ? RogueliteStrengtheningType::ConcentratedDischarge
				: RogueliteStrengtheningType::None);
		CHECK_TRUE(caseName, ready);
		if (!ready) {
			return;
		}
		const GameSnapshot before = simulation.snapshot();
		CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::ArcLink),
			static_cast<int>(before.selectedCore));
		CHECK_EQ(caseName, 0, before.arcCharge);
		CHECK_NEAR(caseName, 1.0f, before.rogueliteStats.damageMultiplier);
		const float primaryMultiplier = concentrated
			? RogueliteTuning::concentratedDischargePrimaryTargetMultiplier
			: RogueliteTuning::arcLinkPrimaryTargetMultiplier;
		CHECK_NEAR(caseName, primaryMultiplier,
			before.rogueliteStats.arcLink.primaryTargetMultiplier);
		CHECK_TRUE(caseName, before.enemies.size() >= 4u);
		if (before.enemies.size() < 4u) {
			return;
		}
		simulation.consumeEvents();
		simulation.consumePresentationEvents();
		std::vector<GameEvent> events;
		std::vector<PresentationEvent> presentation;
		std::vector<GameEvent> hits;
		int shots = 0;
		for (int step = 0; step < 600; ++step) {
			InputCommand command = aimedCommand(simulation.snapshot());
			command.fireHeld = shots < 3;
			simulation.step(command, fixedStep);
			for (const GameEvent& event : simulation.consumeEvents()) {
				events.push_back(event);
				if (event.type == GameEventType::PlayerShot) {
					++shots;
				}
				if (event.type == GameEventType::ProjectileHit &&
					event.targetKind == GameEntityKind::Enemy) {
					hits.push_back(event);
				}
			}
			const auto framePresentation = simulation.consumePresentationEvents();
			presentation.insert(presentation.end(), framePresentation.begin(),
				framePresentation.end());
			if (hits.size() < 3u) {
				CHECK_EQ(caseName, 0, static_cast<int>(std::count_if(
					events.begin(), events.end(), [](const GameEvent& event) {
						return event.type == GameEventType::ArcDamaged;
					})));
			}
			const GameSnapshot frame = simulation.snapshot();
			const bool noPlayerBullets = std::none_of(frame.projectiles.begin(),
				frame.projectiles.end(), [](const ProjectileSnapshot& projectile) {
					return projectile.faction == ProjectileFaction::Player;
				});
			if ((shots == 3 && noPlayerBullets) || frame.state != GameState::Playing) {
				break;
			}
		}
		CHECK_EQ(caseName, 3, shots);
		CHECK_EQ(caseName, 3u, hits.size());
		if (hits.size() != 3u) {
			return;
		}
		const GameSnapshot after = simulation.snapshot();
		const EntityId primaryId = hits.back().targetId;
		const Vec2 primaryCenter = hits.back().position;
		const auto directDamageOn = [&hits](EntityId id) {
			int damage = 0;
			for (const GameEvent& hit : hits) {
				if (hit.targetId == id) {
					damage += hit.value;
				}
			}
			return damage;
		};
		std::vector<EnemySnapshot> chainTargets;
		for (const EnemySnapshot& enemy : before.enemies) {
			if (enemy.id != primaryId && enemy.health > directDamageOn(enemy.id)) {
				const Vec2 center = boundsCenter(enemy.bounds);
				CHECK_TRUE(caseName, std::hypot(center.x - primaryCenter.x,
					center.y - primaryCenter.y) <= RogueliteTuning::arcLinkChainRadiusPixels);
				chainTargets.push_back(enemy);
			}
		}
		const auto distanceSquared = [&primaryCenter](const EnemySnapshot& enemy) {
			const Vec2 center = boundsCenter(enemy.bounds);
			const float dx = center.x - primaryCenter.x;
			const float dy = center.y - primaryCenter.y;
			return dx * dx + dy * dy;
		};
		std::sort(chainTargets.begin(), chainTargets.end(),
			[&distanceSquared](const EnemySnapshot& left, const EnemySnapshot& right) {
				const float leftDistance = distanceSquared(left);
				const float rightDistance = distanceSquared(right);
				return leftDistance != rightDistance ? leftDistance < rightDistance
					: left.id < right.id;
			});
		const std::size_t limit = std::min(chainTargets.size(),
			static_cast<std::size_t>(before.rogueliteStats.arcLink.maximumChainTargets));
		chainTargets.resize(limit);
		CHECK_TRUE(caseName, !chainTargets.empty());
		const int primaryDamage = static_cast<int>(std::lround(
			static_cast<float>(config.playerProjectileDamage) * primaryMultiplier));
		const int chainDamage = static_cast<int>(std::lround(
			static_cast<float>(config.playerProjectileDamage) *
			RogueliteTuning::arcLinkChainMultiplier));
		int expectedKills = 0;
		int expectedArcEvents = 0;
		int primaryDeaths = 0;
		for (const EnemySnapshot& enemy : before.enemies) {
			const int directDamage = directDamageOn(enemy.id);
			int bonusDamage = 0;
			if (enemy.health > directDamage) {
				if (enemy.id == primaryId) {
					bonusDamage = primaryDamage;
				} else if (std::any_of(chainTargets.begin(), chainTargets.end(),
					[&enemy](const EnemySnapshot& target) { return target.id == enemy.id; })) {
					bonusDamage = chainDamage;
				}
			}
			const int expectedHealth = std::max(0, enemy.health - directDamage - bonusDamage);
			const auto remaining = std::find_if(after.enemies.begin(), after.enemies.end(),
				[&enemy](const EnemySnapshot& target) { return target.id == enemy.id; });
			const int actualHealth = remaining == after.enemies.end() ? 0 : remaining->health;
			CHECK_EQ(caseName, expectedHealth, actualHealth);
			const int arcCount = static_cast<int>(std::count_if(events.begin(), events.end(),
				[&enemy](const GameEvent& event) {
					return event.type == GameEventType::ArcDamaged && event.targetId == enemy.id;
				}));
			CHECK_EQ(caseName, bonusDamage > 0 ? 1 : 0, arcCount);
			for (const GameEvent& event : events) {
				if (event.type == GameEventType::ArcDamaged && event.targetId == enemy.id) {
					CHECK_EQ(caseName, bonusDamage, event.value);
					CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player),
						static_cast<int>(event.sourceKind));
					CHECK_EQ(caseName, playerEntityId, event.sourceId);
				}
			}
			expectedArcEvents += bonusDamage > 0 ? 1 : 0;
			const int deaths = static_cast<int>(std::count_if(events.begin(), events.end(),
				[&enemy](const GameEvent& event) {
					return event.type == GameEventType::EntityDied &&
						event.sourceKind == GameEntityKind::Enemy && event.sourceId == enemy.id;
				}));
			CHECK_EQ(caseName, expectedHealth == 0 ? 1 : 0, deaths);
			CHECK_EQ(caseName, expectedHealth == 0 ? 1 : 0,
				static_cast<int>(std::count_if(presentation.begin(), presentation.end(),
					[&enemy](const PresentationEvent& event) {
						return event.type == PresentationEventType::EnemyDied &&
							event.sourceId == enemy.id;
					})));
			if (enemy.id == primaryId) {
				primaryDeaths = deaths;
			}
			expectedKills += expectedHealth == 0 ? 1 : 0;
		}
		CHECK_EQ(caseName, expectedArcEvents, static_cast<int>(std::count_if(
			events.begin(), events.end(), [](const GameEvent& event) {
				return event.type == GameEventType::ArcDamaged;
			})));
		CHECK_EQ(caseName, before.score + expectedKills * config.scorePerEnemy, after.score);
		CHECK_EQ(caseName, 0, after.arcCharge); // Secondary damage must not recharge.
		CHECK_EQ(caseName, 0, after.focusStacks);
		CHECK_EQ(caseName, static_cast<int>(chainTargets.size()),
			static_cast<int>(std::count_if(presentation.begin(), presentation.end(),
				[](const PresentationEvent& event) {
					return event.type == PresentationEventType::ArcDischarged;
				})));
		if (health == 320 || health == 30) {
			CHECK_EQ(caseName, 1, primaryDeaths);
		} else {
			CHECK_EQ(caseName, 0, expectedKills);
		}
	}

	void checkArcPrimaryAndSecondaryHealth() { checkArcHealthAndUniqueSettlement(1000, false); }
	void checkConcentratedDischargeChangesHealth() { checkArcHealthAndUniqueSettlement(1000, true); }
	void checkArcBonusKillsThePrimaryOnce() { checkArcHealthAndUniqueSettlement(320, false); }
	void checkDirectKillStillChainsAndSettlesOnce() { checkArcHealthAndUniqueSettlement(30, false); }

	void checkLockMomentumSurvivesPauseAndTransfers() {
		const char* caseName = "selected lock momentum retains post-kill stacks through pause";
		Simulation simulation(settlementConfig(180, true));
		const bool ready = prepareExclusiveCombat(simulation, 0,
			RogueliteStrengtheningType::LockMomentum);
		CHECK_TRUE(caseName, ready);
		if (!ready) {
			return;
		}
		simulation.consumeEvents();
		bool killed = false;
		int shots = 0;
		for (int step = 0; step < 600 && !killed; ++step) {
			InputCommand command = aimedCommand(simulation.snapshot());
			command.fireHeld = shots < 2;
			simulation.step(command, fixedStep);
			for (const GameEvent& event : simulation.consumeEvents()) {
				shots += event.type == GameEventType::PlayerShot ? 1 : 0;
				if (event.type == GameEventType::EntityDied &&
					event.sourceKind == GameEntityKind::Enemy) {
					killed = true;
				}
			}
		}
		CHECK_TRUE(caseName, killed);
		CHECK_EQ(caseName, 2, shots);
		if (!killed) {
			return;
		}
		const GameSnapshot retained = simulation.snapshot();
		CHECK_EQ(caseName, 2, retained.focusStacks);
		CHECK_EQ(caseName, invalidEntityId, retained.focusTarget);
		CHECK_NEAR(caseName, RogueliteTuning::lockMomentumRetentionSeconds,
			retained.focusRetentionRemainingSeconds);
		InputCommand pause{};
		pause.pausePressed = true;
		simulation.step(pause, fixedStep);
		CHECK_EQ(caseName, static_cast<int>(GameState::Paused),
			static_cast<int>(simulation.state()));
		for (int step = 0; step < 180; ++step) {
			simulation.step(InputCommand{}, fixedStep);
		}
		const GameSnapshot paused = simulation.snapshot();
		CHECK_EQ(caseName, retained.focusStacks, paused.focusStacks);
		CHECK_NEAR(caseName, retained.focusRetentionRemainingSeconds,
			paused.focusRetentionRemainingSeconds);
		simulation.step(pause, fixedStep);
		CHECK_EQ(caseName, static_cast<int>(GameState::Playing),
			static_cast<int>(simulation.state()));
		simulation.consumeEvents();
		int nextDamage = -1;
		EntityId nextTarget = invalidEntityId;
		for (int step = 0; step < 120 && nextDamage < 0; ++step) {
			InputCommand command = aimedCommand(simulation.snapshot());
			command.fireHeld = shots < 3;
			simulation.step(command, fixedStep);
			for (const GameEvent& event : simulation.consumeEvents()) {
				shots += event.type == GameEventType::PlayerShot ? 1 : 0;
				// ProjectileHit is emitted for every projectile, including
				// enemy shots reaching the player and shots stopped by an
				// obstacle. Only the player's shot landing on an enemy is the
				// next hit whose damage and target this check measures, so the
				// unrelated zero-damage hit on the player must not end the
				// capture loop.
				if (event.type == GameEventType::ProjectileHit &&
					event.targetKind == GameEntityKind::Enemy) {
					nextDamage = event.value;
					nextTarget = event.targetId;
				}
			}
		}
		CHECK_EQ(caseName, 3, shots);
		CHECK_TRUE(caseName, nextDamage >= 0);
		CHECK_NE(caseName, invalidEntityId, nextTarget);
		if (shots != 3 || nextDamage < 0 || nextTarget == invalidEntityId) {
			return;
		}
		const GameSnapshot rebound = simulation.snapshot();
		const float multiplier = 1.0f + retained.rogueliteStats.focusFire.damagePerStack * 2.0f;
		CHECK_EQ(caseName, static_cast<int>(std::lround(100.0f * multiplier)), nextDamage);
		CHECK_NE(caseName, invalidEntityId, nextTarget);
		CHECK_EQ(caseName, nextTarget, rebound.focusTarget);
		CHECK_EQ(caseName, 3, rebound.focusStacks);
		CHECK_NEAR(caseName, 0.0f, rebound.focusRetentionRemainingSeconds);
		CHECK_NEAR(caseName, rebound.rogueliteStats.focusFire.expirySeconds,
			rebound.focusRemainingSeconds);
	}

	// ===== 2B Focus Fire Exclusive Cards & Combos Support =====

	enum class FocusBuildKind {
		CoreOnly,          // A: FocusFire only, no exclusive strengthenings
		DeepFocusOnly,     // B: FocusFire + DeepFocus (no LockMomentum)
		LockMomentumOnly,  // C: FocusFire + LockMomentum (no DeepFocus)
		DeepThenLock,      // D: DeepFocus first, then LockMomentum
		LockThenDeep       // D: LockMomentum first, then DeepFocus
	};

	GameplayConfig focusConfig(int health, int maxWaves, std::uint32_t seed = loopSeed,
		float startX = 0.0f, float arenaWidth = 160.0f) {
		GameplayConfig config = fastConfig();
		config.randomSeed = seed;
		config.worldBounds = Rect{ 0.0f, 650.0f, arenaWidth, 16.0f };
		config.playerStartPosition = Vec2{ startX, 650.0f };
		config.playerSpawnSafeMargin = 8.0f;
		config.spawnMaxAttemptsPerEnemy = 512;
		config.enemyHealth = health;
		config.shooterHealth = health;
		config.fireInterval = 0.5f;
		config.maximumWaves = maxWaves;
		return config;
	}

	int findCoreOptionIndex(const GameSnapshot& snap, RogueliteCoreType targetCore) {
		if (snap.panelKind != UpgradePanelKind::RogueliteCore) {
			return -1;
		}
		const int count = std::max(0, std::min(snap.rogueliteOptionCount, static_cast<int>(snap.rogueliteOptions.size())));
		for (int i = 0; i < count; ++i) {
			const auto& opt = snap.rogueliteOptions[i];
			if (opt.kind == RogueliteOptionKind::Core && opt.core == targetCore) {
				return i;
			}
		}
		return -1;
	}

	int findStrengtheningOptionIndex(const GameSnapshot& snap, RogueliteStrengtheningType targetType) {
		if (snap.panelKind != UpgradePanelKind::RogueliteStrengthening) {
			return -1;
		}
		const int count = std::max(0, std::min(snap.rogueliteOptionCount, static_cast<int>(snap.rogueliteOptions.size())));
		for (int i = 0; i < count; ++i) {
			const auto& opt = snap.rogueliteOptions[i];
			if (opt.kind == RogueliteOptionKind::Strengthening &&
				opt.strengthening == targetType &&
				opt.currentLevel == 0 &&
				opt.maximumLevel == 1) {
				return i;
			}
		}
		return -1;
	}

	std::uint32_t findFocusSeed(RogueliteStrengtheningType firstExclusiveWanted) {
		for (int candidate = 0; candidate < strengtheningSeedCount; ++candidate) {
			const std::uint32_t seed = strengtheningSeed(candidate);
			GameplayConfig config = focusConfig(10, 3, seed);
			Simulation sim(config);
			std::vector<int> ignored;
			if (!runUntil(sim, maximumFrameBudget, true, true, {}, ignored)) {
				continue;
			}
			const int coreIdx = findCoreOptionIndex(sim.snapshot(), RogueliteCoreType::FocusFire);
			if (coreIdx < 0 || !takeOption(sim, coreIdx)) {
				continue;
			}
			if (!runUntil(sim, maximumFrameBudget, true, true, {}, ignored)) {
				continue;
			}
			const int cardIdx = findStrengtheningOptionIndex(sim.snapshot(), firstExclusiveWanted);
			if (cardIdx >= 0) {
				return seed;
			}
		}
		return 0u;
	}

	bool prepareFocusCombat(
		Simulation& simulation,
		FocusBuildKind kind,
		std::vector<GameEvent>& selectionEvents) {

		std::vector<int> ignored;
		// 1. Run Wave 1 until Core selection panel
		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
			return false;
		}
		const GameSnapshot coreOffered = simulation.snapshot();
		const int coreIdx = findCoreOptionIndex(coreOffered, RogueliteCoreType::FocusFire);
		if (coreIdx < 0) {
			return false;
		}
		const std::size_t eventsBeforeCore = selectionEvents.size();
		if (!applyOption(simulation, coreIdx, selectionEvents)) {
			return false;
		}
		bool coreEventFound = false;
		for (std::size_t i = eventsBeforeCore; i < selectionEvents.size(); ++i) {
			const auto& ev = selectionEvents[i];
			if (ev.type == GameEventType::CoreSelected &&
				ev.value == static_cast<int>(RogueliteCoreType::FocusFire) &&
				ev.targetId == static_cast<EntityId>(coreIdx + 1)) {
				coreEventFound = true;
				break;
			}
		}
		if (!coreEventFound) {
			return false;
		}
		if (kind == FocusBuildKind::CoreOnly) {
			return simulation.state() == GameState::Playing;
		}

		// 2. Run Wave 2 until first strengthening panel
		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
			return false;
		}
		const GameSnapshot firstStrengthening = simulation.snapshot();
		const RogueliteStrengtheningType wanted1 =
			(kind == FocusBuildKind::DeepFocusOnly || kind == FocusBuildKind::DeepThenLock)
				? RogueliteStrengtheningType::DeepFocus
				: RogueliteStrengtheningType::LockMomentum;
		const int cardIdx1 = findStrengtheningOptionIndex(firstStrengthening, wanted1);
		if (cardIdx1 < 0) {
			return false;
		}
		const std::size_t eventsBefore1 = selectionEvents.size();
		if (!applyOption(simulation, cardIdx1, selectionEvents)) {
			return false;
		}
		bool eventFound1 = false;
		for (std::size_t i = eventsBefore1; i < selectionEvents.size(); ++i) {
			const auto& ev = selectionEvents[i];
			if (ev.type == GameEventType::StrengtheningSelected &&
				ev.value == static_cast<int>(wanted1) &&
				ev.targetId == static_cast<EntityId>(cardIdx1 + 1)) {
				eventFound1 = true;
				break;
			}
		}
		if (!eventFound1) {
			return false;
		}
		if (kind == FocusBuildKind::DeepFocusOnly || kind == FocusBuildKind::LockMomentumOnly) {
			return simulation.state() == GameState::Playing;
		}

		// 3. For two-card combo, run Wave 3 until second strengthening panel
		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
			return false;
		}
		const GameSnapshot secondStrengthening = simulation.snapshot();
		const RogueliteStrengtheningType wanted2 =
			(kind == FocusBuildKind::DeepThenLock)
				? RogueliteStrengtheningType::LockMomentum
				: RogueliteStrengtheningType::DeepFocus;
		const int cardIdx2 = findStrengtheningOptionIndex(secondStrengthening, wanted2);
		if (cardIdx2 < 0) {
			return false;
		}
		const std::size_t eventsBefore2 = selectionEvents.size();
		if (!applyOption(simulation, cardIdx2, selectionEvents)) {
			return false;
		}
		bool eventFound2 = false;
		for (std::size_t i = eventsBefore2; i < selectionEvents.size(); ++i) {
			const auto& ev = selectionEvents[i];
			if (ev.type == GameEventType::StrengtheningSelected &&
				ev.value == static_cast<int>(wanted2) &&
				ev.targetId == static_cast<EntityId>(cardIdx2 + 1)) {
				eventFound2 = true;
				break;
			}
		}
		if (!eventFound2) {
			return false;
		}
		return simulation.state() == GameState::Playing;
	}

	struct SingleShotResult {
		bool fired = false;
		bool hit = false;
		EntityId hitTargetId = invalidEntityId;
		int damage = -1;
		bool killed = false;
		EntityId killedEntityId = invalidEntityId;
	};

	SingleShotResult fireSingleShotAndWait(
		Simulation& simulation,
		Vec2 aimTarget,
		int maxWaitSteps = 120) {

		SingleShotResult result{};
		for (int step = 0; step < 60 && !result.fired; ++step) {
			InputCommand cmd{};
			cmd.aimPosition = aimTarget;
			cmd.fireHeld = true;
			simulation.step(cmd, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == GameEventType::PlayerShot) {
					result.fired = true;
				}
				if (ev.type == GameEventType::ProjectileHit &&
					ev.targetKind == GameEntityKind::Enemy) {
					result.hit = true;
					result.hitTargetId = ev.targetId;
					result.damage = ev.value;
				}
				if (ev.type == GameEventType::EntityDied &&
					ev.sourceKind == GameEntityKind::Enemy) {
					result.killed = true;
					result.killedEntityId = ev.sourceId;
				}
			}
		}

		if (!result.fired) {
			return result;
		}

		for (int step = 0; step < maxWaitSteps && !result.hit; ++step) {
			InputCommand cmd{};
			cmd.aimPosition = aimTarget;
			cmd.fireHeld = false;
			simulation.step(cmd, fixedStep);
			for (const auto& ev : simulation.consumeEvents()) {
				if (ev.type == GameEventType::ProjectileHit &&
					ev.targetKind == GameEntityKind::Enemy) {
					result.hit = true;
					result.hitTargetId = ev.targetId;
					result.damage = ev.value;
				}
				if (ev.type == GameEventType::EntityDied &&
					ev.sourceKind == GameEntityKind::Enemy) {
					result.killed = true;
					result.killedEntityId = ev.sourceId;
				}
			}
		}

		return result;
	}

	const EnemySnapshot* findUnblockedLivingEnemy(
		const GameSnapshot& snapshot,
		bool toTheRight = true) {

		const Vec2 playerCenter = boundsCenter(snapshot.player.bounds);
		const EnemySnapshot* best = nullptr;
		float bestDist = 1e9f;

		for (const auto& enemy : snapshot.enemies) {
			if (!enemy.alive) {
				continue;
			}
			const Vec2 enemyCenter = boundsCenter(enemy.bounds);
			if (toTheRight) {
				if (enemyCenter.x > playerCenter.x) {
					const float dist = enemyCenter.x - playerCenter.x;
					if (dist < bestDist) {
						bestDist = dist;
						best = &enemy;
					}
				}
			}
			else {
				if (enemyCenter.x < playerCenter.x) {
					const float dist = playerCenter.x - enemyCenter.x;
					if (dist < bestDist) {
						bestDist = dist;
						best = &enemy;
					}
				}
			}
		}
		return best;
	}

	bool executeVerifiedShot(
		const char* caseName,
		Simulation& sim,
		EntityId expectedTargetId,
		Vec2 aimTarget,
		int expectedDamage,
		bool expectKilled,
		int expectedTargetHpBefore,
		int& outHpAfter) {

		const SingleShotResult res = fireSingleShotAndWait(sim, aimTarget);
		CHECK_TRUE(caseName, res.fired);
		CHECK_TRUE(caseName, res.hit);
		CHECK_EQ(caseName, expectedTargetId, res.hitTargetId);
		CHECK_EQ(caseName, expectedDamage, res.damage);
		CHECK_EQ(caseName, expectKilled, res.killed);
		if (expectKilled) {
			CHECK_EQ(caseName, expectedTargetId, res.killedEntityId);
		}

		if (!res.fired || !res.hit || res.hitTargetId != expectedTargetId || res.damage != expectedDamage) {
			return false;
		}
		if (res.killed != expectKilled || (expectKilled && res.killedEntityId != expectedTargetId)) {
			return false;
		}

		const GameSnapshot postSnap = sim.snapshot();
		const EnemySnapshot* foundTarget = nullptr;
		for (const auto& e : postSnap.enemies) {
			if (e.id == expectedTargetId) {
				foundTarget = &e;
				break;
			}
		}

		if (expectKilled) {
			const bool isDead = (foundTarget == nullptr || !foundTarget->alive || foundTarget->health <= 0);
			CHECK_TRUE(caseName, isDead);
			CHECK_TRUE(caseName, expectedTargetHpBefore <= expectedDamage);
			outHpAfter = 0;
			return isDead && (expectedTargetHpBefore <= expectedDamage);
		}
		else {
			CHECK_TRUE(caseName, foundTarget != nullptr);
			if (!foundTarget) {
				return false;
			}
			CHECK_TRUE(caseName, foundTarget->alive);
			const int expectedHpAfter = expectedTargetHpBefore - expectedDamage;
			CHECK_EQ(caseName, expectedHpAfter, foundTarget->health);
			outHpAfter = foundTarget->health;
			return foundTarget->alive && (foundTarget->health == expectedHpAfter);
		}
	}

	void verifyLockMomentumTransfers(
		const char* caseName,
		FocusBuildKind kind,
		std::uint32_t seed) {

		const bool isCombo = (kind == FocusBuildKind::DeepThenLock || kind == FocusBuildKind::LockThenDeep);
		const int maxWaves = isCombo ? 4 : 3;
		const int measuredWave = isCombo ? 4 : 3;
		const float damagePerStack = isCombo ? 0.15f : 0.10f;
		const int transferDmg1 = static_cast<int>(std::lround(100.0f * (1.0f + damagePerStack * 1.0f)));
		const int transferDmg2 = static_cast<int>(std::lround(100.0f * (1.0f + damagePerStack * 2.0f)));
		const int transferDmg3 = static_cast<int>(std::lround(100.0f * (1.0f + damagePerStack * 3.0f)));

		// --- A. 1-hit kill on Target 1 -> retains 1 stack -> transfer hit on Target 2 ---
		{
			std::vector<GameEvent> ignoredEvents;
			// Base health 200: in wave 3/4 (tier 1), scaledEnemyHealth(200, wave) = 220.
			Simulation sim(focusConfig(200, maxWaves, seed));
			const bool ready = prepareFocusCombat(sim, kind, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (!ready) {
				return;
			}
			sim.consumeEvents();

			const GameSnapshot snap1 = sim.snapshot();
			const EnemySnapshot* target1 = findUnblockedLivingEnemy(snap1, true);
			CHECK_TRUE(caseName, target1 != nullptr);
			if (!target1) {
				return;
			}
			const EntityId target1Id = target1->id;
			const Vec2 t1Center = boundsCenter(target1->bounds);
			int t1Hp = target1->health;
			CHECK_EQ(caseName, scaledEnemyHealth(200, measuredWave), t1Hp);

			// Pre-weaken target 1 so remaining health <= 100
			int hpAfter = 0;
			if (!executeVerifiedShot(caseName, sim, target1Id, t1Center, 100, false, t1Hp, hpAfter)) {
				return;
			}
			t1Hp = hpAfter;

			const int secondPreShotDmg = static_cast<int>(std::lround(100.0f * (1.0f + damagePerStack * 1.0f)));
			if (!executeVerifiedShot(caseName, sim, target1Id, t1Center, secondPreShotDmg, false, t1Hp, hpAfter)) {
				return;
			}
			t1Hp = hpAfter;

			for (int s = 0; s < 95; ++s) {
				sim.step(InputCommand{}, fixedStep);
			}
			const GameSnapshot expiredSnap = sim.snapshot();
			CHECK_EQ(caseName, 0, expiredSnap.focusStacks);
			CHECK_EQ(caseName, invalidEntityId, expiredSnap.focusTarget);
			CHECK_NEAR(caseName, 0.0f, expiredSnap.focusRemainingSeconds);
			CHECK_NEAR(caseName, 0.0f, expiredSnap.focusRetentionRemainingSeconds);

			const EnemySnapshot* curTarget1 = nullptr;
			for (const auto& e : expiredSnap.enemies) {
				if (e.id == target1Id) {
					curTarget1 = &e;
					break;
				}
			}
			CHECK_TRUE(caseName, curTarget1 != nullptr && curTarget1->alive);
			if (!curTarget1 || !curTarget1->alive) {
				return;
			}
			CHECK_TRUE(caseName, curTarget1->health <= 100);
			CHECK_TRUE(caseName, curTarget1->health > 0);

			const EnemySnapshot* target2Candidate = nullptr;
			for (const auto& e : expiredSnap.enemies) {
				if (e.alive && e.id != target1Id) {
					target2Candidate = &e;
					break;
				}
			}
			CHECK_TRUE(caseName, target2Candidate != nullptr);
			if (!target2Candidate) {
				return;
			}
			CHECK_TRUE(caseName, target2Candidate->health > transferDmg1);

			if (!executeVerifiedShot(caseName, sim, target1Id, t1Center, 100, true, curTarget1->health, hpAfter)) {
				return;
			}

			const GameSnapshot retainedSnap = sim.snapshot();
			CHECK_EQ(caseName, 1, retainedSnap.focusStacks);
			CHECK_EQ(caseName, invalidEntityId, retainedSnap.focusTarget);
			CHECK_NEAR(caseName, 0.0f, retainedSnap.focusRemainingSeconds);
			CHECK_NEAR(caseName, 1.5f, retainedSnap.focusRetentionRemainingSeconds);

			const EnemySnapshot* target2 = findUnblockedLivingEnemy(retainedSnap, true);
			CHECK_TRUE(caseName, target2 != nullptr && target2->alive);
			if (!target2 || !target2->alive) {
				return;
			}
			const EntityId target2Id = target2->id;
			const Vec2 t2Center = boundsCenter(target2->bounds);
			const int t2Hp = target2->health;
			CHECK_TRUE(caseName, t2Hp > transferDmg1);

			if (!executeVerifiedShot(caseName, sim, target2Id, t2Center, transferDmg1, false, t2Hp, hpAfter)) {
				return;
			}

			const GameSnapshot reboundSnap = sim.snapshot();
			CHECK_EQ(caseName, target2Id, reboundSnap.focusTarget);
			CHECK_EQ(caseName, 2, reboundSnap.focusStacks);
			CHECK_NEAR(caseName, 0.0f, reboundSnap.focusRetentionRemainingSeconds);
			CHECK_NEAR(caseName, 1.5f, reboundSnap.focusRemainingSeconds);
		}

		// --- B. 2-hit kill on Target 1 -> retains 2 stacks -> transfer hit on Target 2 ---
		{
			std::vector<GameEvent> ignoredEvents;
			// Base health 180: in wave 3/4 (tier 1), scaledEnemyHealth(180, wave) = 198.
			Simulation sim(focusConfig(180, maxWaves, seed));
			const bool ready = prepareFocusCombat(sim, kind, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (!ready) {
				return;
			}
			sim.consumeEvents();

			const GameSnapshot snap1 = sim.snapshot();
			const EnemySnapshot* target1 = findUnblockedLivingEnemy(snap1, true);
			CHECK_TRUE(caseName, target1 != nullptr);
			if (!target1) {
				return;
			}
			const EntityId target1Id = target1->id;
			const Vec2 t1Center = boundsCenter(target1->bounds);
			int t1Hp = target1->health;
			CHECK_EQ(caseName, scaledEnemyHealth(180, measuredWave), t1Hp);

			CHECK_TRUE(caseName, t1Hp > 100);
			CHECK_TRUE(caseName, t1Hp <= 100 + transferDmg1);

			int hpAfter = 0;
			if (!executeVerifiedShot(caseName, sim, target1Id, t1Center, 100, false, t1Hp, hpAfter)) {
				return;
			}
			t1Hp = hpAfter;

			for (int s = 0; s < 30; ++s) {
				sim.step(InputCommand{}, fixedStep);
			}
			const GameSnapshot midSnap = sim.snapshot();
			CHECK_NEAR(caseName, 1.0f, midSnap.focusRemainingSeconds);

			if (!executeVerifiedShot(caseName, sim, target1Id, t1Center, transferDmg1, true, t1Hp, hpAfter)) {
				return;
			}

			const GameSnapshot retainedSnap = sim.snapshot();
			CHECK_EQ(caseName, 2, retainedSnap.focusStacks);
			CHECK_EQ(caseName, invalidEntityId, retainedSnap.focusTarget);
			CHECK_NEAR(caseName, 0.0f, retainedSnap.focusRemainingSeconds);
			CHECK_NEAR(caseName, 1.5f, retainedSnap.focusRetentionRemainingSeconds);
			CHECK_TRUE(caseName, retainedSnap.focusRetentionRemainingSeconds > 1.2f);

			const EnemySnapshot* target2 = findUnblockedLivingEnemy(retainedSnap, true);
			CHECK_TRUE(caseName, target2 != nullptr && target2->alive);
			if (!target2 || !target2->alive) {
				return;
			}
			const EntityId target2Id = target2->id;
			const Vec2 t2Center = boundsCenter(target2->bounds);
			const int t2Hp = target2->health;
			CHECK_TRUE(caseName, t2Hp > transferDmg2);

			if (!executeVerifiedShot(caseName, sim, target2Id, t2Center, transferDmg2, false, t2Hp, hpAfter)) {
				return;
			}

			const GameSnapshot reboundSnap = sim.snapshot();
			CHECK_EQ(caseName, target2Id, reboundSnap.focusTarget);
			CHECK_EQ(caseName, 3, reboundSnap.focusStacks);
			CHECK_NEAR(caseName, 0.0f, reboundSnap.focusRetentionRemainingSeconds);
			CHECK_NEAR(caseName, 1.5f, reboundSnap.focusRemainingSeconds);
		}

		// --- C. 3-hit kill on Target 1 -> retains 3 stacks (capped) -> transfer hit on Target 2 ---
		{
			std::vector<GameEvent> ignoredEvents;
			// Base health 280: in wave 3/4 (tier 1), scaledEnemyHealth(280, wave) = 308.
			Simulation sim(focusConfig(280, maxWaves, seed));
			const bool ready = prepareFocusCombat(sim, kind, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (!ready) {
				return;
			}
			sim.consumeEvents();

			const GameSnapshot snap1 = sim.snapshot();
			const EnemySnapshot* target1 = findUnblockedLivingEnemy(snap1, true);
			CHECK_TRUE(caseName, target1 != nullptr);
			if (!target1) {
				return;
			}
			const EntityId target1Id = target1->id;
			const Vec2 t1Center = boundsCenter(target1->bounds);
			int t1Hp = target1->health;
			CHECK_EQ(caseName, scaledEnemyHealth(280, measuredWave), t1Hp);

			CHECK_TRUE(caseName, t1Hp > 100 + transferDmg1);
			CHECK_TRUE(caseName, t1Hp <= 100 + transferDmg1 + transferDmg2);

			int hpAfter = 0;
			if (!executeVerifiedShot(caseName, sim, target1Id, t1Center, 100, false, t1Hp, hpAfter)) {
				return;
			}
			t1Hp = hpAfter;

			if (!executeVerifiedShot(caseName, sim, target1Id, t1Center, transferDmg1, false, t1Hp, hpAfter)) {
				return;
			}
			t1Hp = hpAfter;

			if (!executeVerifiedShot(caseName, sim, target1Id, t1Center, transferDmg2, true, t1Hp, hpAfter)) {
				return;
			}

			const GameSnapshot retainedSnap = sim.snapshot();
			CHECK_EQ(caseName, 3, retainedSnap.focusStacks);
			CHECK_EQ(caseName, invalidEntityId, retainedSnap.focusTarget);
			CHECK_NEAR(caseName, 0.0f, retainedSnap.focusRemainingSeconds);
			CHECK_NEAR(caseName, 1.5f, retainedSnap.focusRetentionRemainingSeconds);

			const EnemySnapshot* target2 = findUnblockedLivingEnemy(retainedSnap, true);
			CHECK_TRUE(caseName, target2 != nullptr && target2->alive);
			if (!target2 || !target2->alive) {
				return;
			}
			const EntityId target2Id = target2->id;
			const Vec2 t2Center = boundsCenter(target2->bounds);
			const int t2Hp = target2->health;
			CHECK_TRUE(caseName, t2Hp > transferDmg3);

			if (!executeVerifiedShot(caseName, sim, target2Id, t2Center, transferDmg3, false, t2Hp, hpAfter)) {
				return;
			}

			const GameSnapshot reboundSnap = sim.snapshot();
			CHECK_EQ(caseName, target2Id, reboundSnap.focusTarget);
			CHECK_EQ(caseName, 3, reboundSnap.focusStacks);
			CHECK_NEAR(caseName, 0.0f, reboundSnap.focusRetentionRemainingSeconds);
			CHECK_NEAR(caseName, 1.5f, reboundSnap.focusRemainingSeconds);
		}
	}

	void checkFocusFireBuildVariantsAndCatalogConsistency() {
		const char* caseName = "focus fire build variants and catalog consistency";

		const std::uint32_t seedDeep = findFocusSeed(RogueliteStrengtheningType::DeepFocus);
		CHECK_NE(caseName, 0u, seedDeep);
		const std::uint32_t seedLock = findFocusSeed(RogueliteStrengtheningType::LockMomentum);
		CHECK_NE(caseName, 0u, seedLock);
		if (seedDeep == 0u || seedLock == 0u) {
			return;
		}

		// A. FocusFire only (no exclusive strengthenings)
		{
			std::vector<GameEvent> eventsA;
			Simulation simA(focusConfig(10, 2, seedDeep));
			const bool ready = prepareFocusCombat(simA, FocusBuildKind::CoreOnly, eventsA);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simA.snapshot();
				CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::FocusFire),
					static_cast<int>(snap.selectedCore));
				CHECK_TRUE(caseName, snap.rogueliteStats.focusFire.enabled);
				CHECK_NEAR(caseName, 0.10f, snap.rogueliteStats.focusFire.damagePerStack);
				CHECK_EQ(caseName, 3, snap.rogueliteStats.focusFire.maximumStacks);
				CHECK_NEAR(caseName, 1.5f, snap.rogueliteStats.focusFire.expirySeconds);
				CHECK_FALSE(caseName, snap.rogueliteStats.focusFire.retainsOnKill);
				CHECK_NEAR(caseName, 0.0f, snap.rogueliteStats.focusFire.retentionSeconds);
				CHECK_EQ(caseName, 1, static_cast<int>(std::count_if(eventsA.begin(), eventsA.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::CoreSelected &&
							ev.value == static_cast<int>(RogueliteCoreType::FocusFire);
					})));
				CHECK_EQ(caseName, 0, static_cast<int>(std::count_if(eventsA.begin(), eventsA.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected;
					})));
			}
		}

		// B. FocusFire + DeepFocus (no LockMomentum)
		{
			std::vector<GameEvent> eventsB;
			Simulation simB(focusConfig(10, 3, seedDeep));
			const bool ready = prepareFocusCombat(simB, FocusBuildKind::DeepFocusOnly, eventsB);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simB.snapshot();
				CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::FocusFire),
					static_cast<int>(snap.selectedCore));
				CHECK_TRUE(caseName, snap.rogueliteStats.focusFire.enabled);
				CHECK_NEAR(caseName, 0.15f, snap.rogueliteStats.focusFire.damagePerStack);
				CHECK_EQ(caseName, 3, snap.rogueliteStats.focusFire.maximumStacks);
				CHECK_FALSE(caseName, snap.rogueliteStats.focusFire.retainsOnKill);
				CHECK_NEAR(caseName, 0.0f, snap.rogueliteStats.focusFire.retentionSeconds);
				CHECK_EQ(caseName, 1, static_cast<int>(std::count_if(eventsB.begin(), eventsB.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected &&
							ev.value == static_cast<int>(RogueliteStrengtheningType::DeepFocus);
					})));
				CHECK_EQ(caseName, 0, static_cast<int>(std::count_if(eventsB.begin(), eventsB.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected &&
							ev.value == static_cast<int>(RogueliteStrengtheningType::LockMomentum);
					})));
			}
		}

		// C. FocusFire + LockMomentum (no DeepFocus)
		{
			std::vector<GameEvent> eventsC;
			Simulation simC(focusConfig(10, 3, seedLock));
			const bool ready = prepareFocusCombat(simC, FocusBuildKind::LockMomentumOnly, eventsC);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simC.snapshot();
				CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::FocusFire),
					static_cast<int>(snap.selectedCore));
				CHECK_TRUE(caseName, snap.rogueliteStats.focusFire.enabled);
				CHECK_NEAR(caseName, 0.10f, snap.rogueliteStats.focusFire.damagePerStack);
				CHECK_EQ(caseName, 3, snap.rogueliteStats.focusFire.maximumStacks);
				CHECK_TRUE(caseName, snap.rogueliteStats.focusFire.retainsOnKill);
				CHECK_NEAR(caseName, 1.5f, snap.rogueliteStats.focusFire.retentionSeconds);
				CHECK_EQ(caseName, 1, static_cast<int>(std::count_if(eventsC.begin(), eventsC.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected &&
							ev.value == static_cast<int>(RogueliteStrengtheningType::LockMomentum);
					})));
				CHECK_EQ(caseName, 0, static_cast<int>(std::count_if(eventsC.begin(), eventsC.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected &&
							ev.value == static_cast<int>(RogueliteStrengtheningType::DeepFocus);
					})));
			}
		}

		// D1. FocusFire + DeepFocus -> LockMomentum
		RogueliteStats statsD1{};
		{
			std::vector<GameEvent> eventsD1;
			Simulation simD1(focusConfig(10, 4, seedDeep));
			const bool ready = prepareFocusCombat(simD1, FocusBuildKind::DeepThenLock, eventsD1);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simD1.snapshot();
				statsD1 = snap.rogueliteStats;
				CHECK_TRUE(caseName, statsD1.focusFire.enabled);
				CHECK_NEAR(caseName, 0.15f, statsD1.focusFire.damagePerStack);
				CHECK_EQ(caseName, 3, statsD1.focusFire.maximumStacks);
				CHECK_TRUE(caseName, statsD1.focusFire.retainsOnKill);
				CHECK_NEAR(caseName, 1.5f, statsD1.focusFire.retentionSeconds);
			}
		}

		// D2. FocusFire + LockMomentum -> DeepFocus
		{
			std::vector<GameEvent> eventsD2;
			Simulation simD2(focusConfig(10, 4, seedLock));
			const bool ready = prepareFocusCombat(simD2, FocusBuildKind::LockThenDeep, eventsD2);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simD2.snapshot();
				const RogueliteStats statsD2 = snap.rogueliteStats;
				CHECK_TRUE(caseName, statsD2.focusFire.enabled);
				CHECK_NEAR(caseName, statsD1.focusFire.damagePerStack, statsD2.focusFire.damagePerStack);
				CHECK_EQ(caseName, statsD1.focusFire.maximumStacks, statsD2.focusFire.maximumStacks);
				CHECK_EQ(caseName, statsD1.focusFire.retainsOnKill, statsD2.focusFire.retainsOnKill);
				CHECK_NEAR(caseName, statsD1.focusFire.retentionSeconds, statsD2.focusFire.retentionSeconds);
			}
		}
	}

	void checkDeepFocusDamageAndStackProgression() {
		const char* caseName = "deep focus damage and stack progression";

		const std::uint32_t seedDeep = findFocusSeed(RogueliteStrengtheningType::DeepFocus);
		CHECK_NE(caseName, 0u, seedDeep);
		if (seedDeep == 0u) {
			return;
		}

		// 1. Without DeepFocus: expected 100, 110, 120, 130, 130
		{
			const std::array<int, 5> expectedDamages{ 100, 110, 120, 130, 130 };
			const std::array<int, 5> expectedStacks{ 1, 2, 3, 3, 3 };

			std::vector<GameEvent> ignoredEvents;
			Simulation simA(focusConfig(2000, 2, seedDeep));
			const bool ready = prepareFocusCombat(simA, FocusBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (!ready) {
				return;
			}
			simA.consumeEvents();

			const GameSnapshot initSnap = simA.snapshot();
			const EnemySnapshot* target = findUnblockedLivingEnemy(initSnap, true);
			CHECK_TRUE(caseName, target != nullptr && target->alive);
			if (!target || !target->alive) {
				return;
			}
			const EntityId targetId = target->id;
			const Vec2 targetCenter = boundsCenter(target->bounds);

			int previousHealth = target->health;
			for (int i = 0; i < 5; ++i) {
				int hpAfter = 0;
				if (!executeVerifiedShot(caseName, simA, targetId, targetCenter, expectedDamages[i], false, previousHealth, hpAfter)) {
					return;
				}
				previousHealth = hpAfter;

				const GameSnapshot postSnap = simA.snapshot();
				CHECK_EQ(caseName, targetId, postSnap.focusTarget);
				CHECK_EQ(caseName, expectedStacks[i], postSnap.focusStacks);
			}
		}

		// 2. With DeepFocus: expected 100, 115, 130, 145, 145
		{
			const std::array<int, 5> expectedDamages{ 100, 115, 130, 145, 145 };
			const std::array<int, 5> expectedStacks{ 1, 2, 3, 3, 3 };

			std::vector<GameEvent> ignoredEvents;
			Simulation simB(focusConfig(2000, 3, seedDeep));
			const bool ready = prepareFocusCombat(simB, FocusBuildKind::DeepFocusOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (!ready) {
				return;
			}
			simB.consumeEvents();

			const GameSnapshot initSnap = simB.snapshot();
			const EnemySnapshot* target = findUnblockedLivingEnemy(initSnap, true);
			CHECK_TRUE(caseName, target != nullptr && target->alive);
			if (!target || !target->alive) {
				return;
			}
			const EntityId targetId = target->id;
			const Vec2 targetCenter = boundsCenter(target->bounds);

			int previousHealth = target->health;
			for (int i = 0; i < 5; ++i) {
				int hpAfter = 0;
				if (!executeVerifiedShot(caseName, simB, targetId, targetCenter, expectedDamages[i], false, previousHealth, hpAfter)) {
					return;
				}
				previousHealth = hpAfter;

				const GameSnapshot postSnap = simB.snapshot();
				CHECK_EQ(caseName, targetId, postSnap.focusTarget);
				CHECK_EQ(caseName, expectedStacks[i], postSnap.focusStacks);
			}

			// 3. DeepFocus does NOT automatically include kill retention
			bool killed = false;
			for (int k = 0; k < 20 && !killed; ++k) {
				const SingleShotResult res = fireSingleShotAndWait(simB, targetCenter);
				if (res.killed) {
					killed = true;
				}
			}
			CHECK_TRUE(caseName, killed);
			const GameSnapshot deadSnap = simB.snapshot();
			CHECK_EQ(caseName, 0, deadSnap.focusStacks);
			CHECK_EQ(caseName, invalidEntityId, deadSnap.focusTarget);
			CHECK_NEAR(caseName, 0.0f, deadSnap.focusRemainingSeconds);
			CHECK_NEAR(caseName, 0.0f, deadSnap.focusRetentionRemainingSeconds);
		}
	}

	void checkLockMomentumRetentionAndComboDamage() {
		const char* caseName = "lock momentum retention and combo damage";

		const std::uint32_t seedLock = findFocusSeed(RogueliteStrengtheningType::LockMomentum);
		const std::uint32_t seedDeep = findFocusSeed(RogueliteStrengtheningType::DeepFocus);
		CHECK_NE(caseName, 0u, seedLock);
		CHECK_NE(caseName, 0u, seedDeep);
		if (seedLock == 0u || seedDeep == 0u) {
			return;
		}

		// 1. Single card LockMomentum: 1-hit (110), 2-hit (120), 3-hit (130) transfers
		verifyLockMomentumTransfers(caseName, FocusBuildKind::LockMomentumOnly, seedLock);

		// 2. Two-card combo (DeepFocus -> LockMomentum): 1-hit (115), 2-hit (130), 3-hit (145) transfers
		verifyLockMomentumTransfers(caseName, FocusBuildKind::DeepThenLock, seedDeep);

		// 3. Two-card combo (LockMomentum -> DeepFocus): 1-hit (115), 2-hit (130), 3-hit (145) transfers
		verifyLockMomentumTransfers(caseName, FocusBuildKind::LockThenDeep, seedLock);
	}

	void checkFocusFireSwitchAndExpiryBoundaries() {
		const char* caseName = "focus fire switch and expiry boundaries";

		const std::uint32_t seedDeep = findFocusSeed(RogueliteStrengtheningType::DeepFocus);
		CHECK_NE(caseName, 0u, seedDeep);
		if (seedDeep == 0u) {
			return;
		}

		// 1. Switching to another living target drops chain, no inheritance
		{
			std::uint32_t arenaSeed = 0u;
			for (int candidate = 0; candidate < strengtheningSeedCount; ++candidate) {
				const std::uint32_t cand = strengtheningSeed(candidate);
				GameplayConfig quickCfg = focusConfig(10, 3, cand, 192.0f, 400.0f);
				Simulation testSim(quickCfg);
				std::vector<GameEvent> evs;
				if (prepareFocusCombat(testSim, FocusBuildKind::LockMomentumOnly, evs)) {
					const GameSnapshot s = testSim.snapshot();
					const Vec2 pCenter = boundsCenter(s.player.bounds);
					bool hasLeft = false;
					bool hasRight = false;
					for (const auto& e : s.enemies) {
						if (!e.alive) continue;
						const Vec2 eCenter = boundsCenter(e.bounds);
						if (eCenter.x < pCenter.x - 20.0f) hasLeft = true;
						if (eCenter.x > pCenter.x + 20.0f) hasRight = true;
					}
					if (hasLeft && hasRight) {
						arenaSeed = cand;
						break;
					}
				}
			}
			CHECK_NE(caseName, 0u, arenaSeed);
			if (arenaSeed != 0u) {
				std::vector<GameEvent> ignoredEvents;
				Simulation sim(focusConfig(500, 3, arenaSeed, 192.0f, 400.0f));
				const bool ready = prepareFocusCombat(sim, FocusBuildKind::LockMomentumOnly, ignoredEvents);
				CHECK_TRUE(caseName, ready);
				if (ready) {
					sim.consumeEvents();
					const GameSnapshot snap = sim.snapshot();
					const Vec2 pCenter = boundsCenter(snap.player.bounds);
					const EnemySnapshot* leftEnemy = nullptr;
					const EnemySnapshot* rightEnemy = nullptr;
					for (const auto& e : snap.enemies) {
						if (!e.alive) continue;
						const Vec2 eCenter = boundsCenter(e.bounds);
						if (eCenter.x < pCenter.x - 20.0f) {
							if (!leftEnemy || eCenter.x > boundsCenter(leftEnemy->bounds).x) {
								leftEnemy = &e;
							}
						}
						if (eCenter.x > pCenter.x + 20.0f) {
							if (!rightEnemy || eCenter.x < boundsCenter(rightEnemy->bounds).x) {
								rightEnemy = &e;
							}
						}
					}
					CHECK_TRUE(caseName, leftEnemy != nullptr);
					CHECK_TRUE(caseName, rightEnemy != nullptr);
					if (leftEnemy && rightEnemy) {
						const EntityId leftId = leftEnemy->id;
						const Vec2 leftCenter = boundsCenter(leftEnemy->bounds);
						const EntityId rightId = rightEnemy->id;
						const Vec2 rightCenter = boundsCenter(rightEnemy->bounds);

						// Hit left enemy twice:
						// Hit 1: 100 damage -> 1 stack
						fireSingleShotAndWait(sim, leftCenter);
						// Hit 2: 110 damage -> 2 stacks
						const SingleShotResult res2 = fireSingleShotAndWait(sim, leftCenter);
						CHECK_TRUE(caseName, res2.hit);
						CHECK_EQ(caseName, leftId, res2.hitTargetId);
						CHECK_EQ(caseName, 110, res2.damage);
						CHECK_FALSE(caseName, res2.killed);

						const GameSnapshot leftSnap = sim.snapshot();
						CHECK_EQ(caseName, leftId, leftSnap.focusTarget);
						CHECK_EQ(caseName, 2, leftSnap.focusStacks);

						// Switch aim and shoot living right enemy:
						// Must NOT inherit stacks! Damage is 100 (base damage), post-hit stack is 1!
						const SingleShotResult resRight = fireSingleShotAndWait(sim, rightCenter);
						CHECK_TRUE(caseName, resRight.hit);
						CHECK_EQ(caseName, rightId, resRight.hitTargetId);
						CHECK_EQ(caseName, 100, resRight.damage);

						const GameSnapshot rightSnap = sim.snapshot();
						CHECK_EQ(caseName, rightId, rightSnap.focusTarget);
						CHECK_EQ(caseName, 1, rightSnap.focusStacks);
					}
				}
			}
		}

		// 2. Normal focus expiry: 1.5s idle clears stacks, next hit returns to base damage 100
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(focusConfig(2000, 2, seedDeep));
			const bool ready = prepareFocusCombat(sim, FocusBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				sim.consumeEvents();
				const GameSnapshot snap = sim.snapshot();
				const EnemySnapshot* target = findUnblockedLivingEnemy(snap, true);
				CHECK_TRUE(caseName, target != nullptr && target->alive);
				if (target && target->alive) {
					const EntityId targetId = target->id;
					const Vec2 targetCenter = boundsCenter(target->bounds);

					// Hit 1: 100 damage -> 1 stack
					int hpAfter = 0;
					if (!executeVerifiedShot(caseName, sim, targetId, targetCenter, 100, false, target->health, hpAfter)) {
						return;
					}
					const GameSnapshot hitSnap = sim.snapshot();
					CHECK_EQ(caseName, 1, hitSnap.focusStacks);
					CHECK_NEAR(caseName, 1.5f, hitSnap.focusRemainingSeconds);
					CHECK_EQ(caseName, 0, playerProjectileCount(hitSnap));

					// Wait 91 frames (91 * 1/60s = 1.5167s > 1.5s) without firing
					for (int step = 0; step < 91; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}

					const GameSnapshot expiredSnap = sim.snapshot();
					CHECK_EQ(caseName, 0, expiredSnap.focusStacks);
					CHECK_EQ(caseName, invalidEntityId, expiredSnap.focusTarget);
					CHECK_NEAR(caseName, 0.0f, expiredSnap.focusRemainingSeconds);

					// Next hit on same target deals base damage 100, resets to 1 stack
					if (!executeVerifiedShot(caseName, sim, targetId, targetCenter, 100, false, hpAfter, hpAfter)) {
						return;
					}

					const GameSnapshot postHitSnap = sim.snapshot();
					CHECK_EQ(caseName, targetId, postHitSnap.focusTarget);
					CHECK_EQ(caseName, 1, postHitSnap.focusStacks);
				}
			}
		}

		// 3. Kill retention expiry: 1.5s idle clears retained stacks, next hit deals base damage 100
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(focusConfig(180, 4, seedDeep));
			const bool ready = prepareFocusCombat(sim, FocusBuildKind::DeepThenLock, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				sim.consumeEvents();
				const GameSnapshot snap = sim.snapshot();
				const EnemySnapshot* target1 = findUnblockedLivingEnemy(snap, true);
				CHECK_TRUE(caseName, target1 != nullptr && target1->alive);
				if (target1 && target1->alive) {
					const EntityId target1Id = target1->id;
					const Vec2 e1Center = boundsCenter(target1->bounds);
					int t1Hp = target1->health;

					// Hit 1: 100, Hit 2: 115 kills enemy 1
					int hpAfter = 0;
					if (!executeVerifiedShot(caseName, sim, target1Id, e1Center, 100, false, t1Hp, hpAfter)) {
						return;
					}
					t1Hp = hpAfter;

					if (!executeVerifiedShot(caseName, sim, target1Id, e1Center, 115, true, t1Hp, hpAfter)) {
						return;
					}

					const GameSnapshot retainedSnap = sim.snapshot();
					CHECK_EQ(caseName, 2, retainedSnap.focusStacks);
					CHECK_EQ(caseName, invalidEntityId, retainedSnap.focusTarget);
					CHECK_NEAR(caseName, 1.5f, retainedSnap.focusRetentionRemainingSeconds);
					CHECK_EQ(caseName, 0, playerProjectileCount(retainedSnap));

					// Step 30 frames (0.5s) -> ~1.0s remaining
					for (int step = 0; step < 30; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}
					const GameSnapshot midSnap = sim.snapshot();
					CHECK_EQ(caseName, 2, midSnap.focusStacks);
					CHECK_NEAR(caseName, 1.0f, midSnap.focusRetentionRemainingSeconds);

					// Step 54 frames (total 84 frames = 1.4s) -> ~0.1s remaining
					for (int step = 0; step < 54; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}
					const GameSnapshot nearExpiry = sim.snapshot();
					CHECK_EQ(caseName, 2, nearExpiry.focusStacks);
					CHECK_NEAR(caseName, 0.1f, nearExpiry.focusRetentionRemainingSeconds);

					// Step 8 frames (total 92 frames = 1.533s > 1.5s) -> expired!
					for (int step = 0; step < 8; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}
					const GameSnapshot expiredSnap = sim.snapshot();
					CHECK_EQ(caseName, 0, expiredSnap.focusStacks);
					CHECK_EQ(caseName, invalidEntityId, expiredSnap.focusTarget);
					CHECK_NEAR(caseName, 0.0f, expiredSnap.focusRetentionRemainingSeconds);

					// Next hit on unblocked living enemy 2 deals base damage 100 (NO old bonus!)
					const EnemySnapshot* target2 = findUnblockedLivingEnemy(expiredSnap, true);
					CHECK_TRUE(caseName, target2 != nullptr && target2->alive);
					if (target2 && target2->alive) {
						const EntityId target2Id = target2->id;
						const Vec2 e2Center = boundsCenter(target2->bounds);
						if (!executeVerifiedShot(caseName, sim, target2Id, e2Center, 100, false, target2->health, hpAfter)) {
							return;
						}

						const GameSnapshot finalSnap = sim.snapshot();
						CHECK_EQ(caseName, target2Id, finalSnap.focusTarget);
						CHECK_EQ(caseName, 1, finalSnap.focusStacks);
					}
				}
			}
		}
	}

	void checkFocusFirePauseAndResetCleanups() {
		const char* caseName = "focus fire pause and reset cleanups";

		const std::uint32_t seedDeep = findFocusSeed(RogueliteStrengtheningType::DeepFocus);
		CHECK_NE(caseName, 0u, seedDeep);
		if (seedDeep == 0u) {
			return;
		}

		// 1. Normal focus timer pause: freezes countdown, unpause resumes
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(focusConfig(2000, 2, seedDeep));
			const bool ready = prepareFocusCombat(sim, FocusBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				sim.consumeEvents();
				const GameSnapshot snap = sim.snapshot();
				const EnemySnapshot* target = findUnblockedLivingEnemy(snap, true);
				CHECK_TRUE(caseName, target != nullptr && target->alive);
				if (target && target->alive) {
					const EntityId targetId = target->id;
					const Vec2 targetCenter = boundsCenter(target->bounds);
					int hpAfter = 0;
					if (!executeVerifiedShot(caseName, sim, targetId, targetCenter, 100, false, target->health, hpAfter)) {
						return;
					}

					// Advance 30 frames (0.5s) -> remaining ~1.0s
					for (int step = 0; step < 30; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}
					const GameSnapshot prePause = sim.snapshot();
					CHECK_EQ(caseName, 1, prePause.focusStacks);
					CHECK_NEAR(caseName, 1.0f, prePause.focusRemainingSeconds);

					// Pause simulation
					InputCommand pauseCmd{};
					pauseCmd.pausePressed = true;
					sim.step(pauseCmd, fixedStep);
					CHECK_EQ(caseName, static_cast<int>(GameState::Paused), static_cast<int>(sim.state()));

					// Advance 60 frames while paused -> timer MUST NOT decrease!
					for (int step = 0; step < 60; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}
					const GameSnapshot pausedSnap = sim.snapshot();
					CHECK_EQ(caseName, prePause.focusStacks, pausedSnap.focusStacks);
					CHECK_NEAR(caseName, prePause.focusRemainingSeconds, pausedSnap.focusRemainingSeconds);

					// Unpause
					sim.step(pauseCmd, fixedStep);
					CHECK_EQ(caseName, static_cast<int>(GameState::Playing), static_cast<int>(sim.state()));

					// Advance 30 frames -> timer decreases to ~0.5s
					for (int step = 0; step < 30; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}
					const GameSnapshot postResume = sim.snapshot();
					CHECK_EQ(caseName, 1, postResume.focusStacks);
					CHECK_NEAR(caseName, 0.5f, postResume.focusRemainingSeconds);
				}
			}
		}

		// 2. Retention timer pause: freezes retention window countdown
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(focusConfig(180, 4, seedDeep));
			const bool ready = prepareFocusCombat(sim, FocusBuildKind::DeepThenLock, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				sim.consumeEvents();
				const GameSnapshot snap = sim.snapshot();
				const EnemySnapshot* target1 = findUnblockedLivingEnemy(snap, true);
				CHECK_TRUE(caseName, target1 != nullptr && target1->alive);
				if (target1 && target1->alive) {
					const EntityId target1Id = target1->id;
					const Vec2 e1Center = boundsCenter(target1->bounds);
					int t1Hp = target1->health;
					int hpAfter = 0;

					if (!executeVerifiedShot(caseName, sim, target1Id, e1Center, 100, false, t1Hp, hpAfter)) {
						return;
					}
					t1Hp = hpAfter;

					if (!executeVerifiedShot(caseName, sim, target1Id, e1Center, 115, true, t1Hp, hpAfter)) {
						return;
					}

					// Advance 30 frames (0.5s) -> retention remaining ~1.0s
					for (int step = 0; step < 30; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}
					const GameSnapshot prePause = sim.snapshot();
					CHECK_EQ(caseName, 2, prePause.focusStacks);
					CHECK_NEAR(caseName, 1.0f, prePause.focusRetentionRemainingSeconds);

					// Pause simulation
					InputCommand pauseCmd{};
					pauseCmd.pausePressed = true;
					sim.step(pauseCmd, fixedStep);
					CHECK_EQ(caseName, static_cast<int>(GameState::Paused), static_cast<int>(sim.state()));

					// Advance 60 frames while paused -> retention timer MUST NOT decrease!
					for (int step = 0; step < 60; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}
					const GameSnapshot pausedSnap = sim.snapshot();
					CHECK_EQ(caseName, prePause.focusStacks, pausedSnap.focusStacks);
					CHECK_NEAR(caseName, prePause.focusRetentionRemainingSeconds,
						pausedSnap.focusRetentionRemainingSeconds);

					// Unpause
					sim.step(pauseCmd, fixedStep);
					CHECK_EQ(caseName, static_cast<int>(GameState::Playing), static_cast<int>(sim.state()));

					// Advance 30 frames -> retention timer decreases to ~0.5s
					for (int step = 0; step < 30; ++step) {
						sim.step(InputCommand{}, fixedStep);
					}
					const GameSnapshot postResume = sim.snapshot();
					CHECK_EQ(caseName, 2, postResume.focusStacks);
					CHECK_NEAR(caseName, 0.5f, postResume.focusRetentionRemainingSeconds);

					// Within remaining 0.5s, hit unblocked living enemy 2 -> transfers with 2 stacks (damage 130)!
					const EnemySnapshot* target2 = findUnblockedLivingEnemy(postResume, true);
					CHECK_TRUE(caseName, target2 != nullptr && target2->alive);
					if (target2 && target2->alive) {
						const EntityId target2Id = target2->id;
						const Vec2 e2Center = boundsCenter(target2->bounds);
						if (!executeVerifiedShot(caseName, sim, target2Id, e2Center, 130, false, target2->health, hpAfter)) {
							return;
						}
					}
				}
			}
		}

		// 3. Wave completion and Simulation::reset() cleanup
		{
			std::vector<GameEvent> ignoredEvents;
			// 3 waves total: Wave 1 (Core), Wave 2 (Strengthening), Wave 3 (final)
			Simulation sim(focusConfig(200, 3, seedDeep));
			const bool ready = prepareFocusCombat(sim, FocusBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				sim.consumeEvents();
				const GameSnapshot snap = sim.snapshot();
				const EnemySnapshot* target = findUnblockedLivingEnemy(snap, true);
				CHECK_TRUE(caseName, target != nullptr && target->alive);
				if (target && target->alive) {
					// In Wave 2: establish combat focus on living enemy (200 HP takes 100 damage -> survives)
					const EntityId targetId = target->id;
					const Vec2 targetCenter = boundsCenter(target->bounds);
					int hpAfter = 0;
					if (!executeVerifiedShot(caseName, sim, targetId, targetCenter, 100, false, target->health, hpAfter)) {
						return;
					}
					const GameSnapshot activeSnap = sim.snapshot();
					CHECK_TRUE(caseName, activeSnap.focusStacks > 0);

					// Finish Wave 2 by eliminating all enemies
					std::vector<int> ignored;
					const bool reachedPanel = runUntil(sim, maximumFrameBudget, true, true, {}, ignored);
					CHECK_TRUE(caseName, reachedPanel);
					CHECK_EQ(caseName, static_cast<int>(GameState::UpgradeSelection),
						static_cast<int>(sim.state()));

					// Check that selection panel cleans combat state
					const GameSnapshot panelSnap = sim.snapshot();
					CHECK_EQ(caseName, 0, panelSnap.focusStacks);
					CHECK_EQ(caseName, invalidEntityId, panelSnap.focusTarget);
					CHECK_NEAR(caseName, 0.0f, panelSnap.focusRemainingSeconds);
					CHECK_NEAR(caseName, 0.0f, panelSnap.focusRetentionRemainingSeconds);
					CHECK_TRUE(caseName, panelSnap.projectiles.empty());

					// Find DeepFocus in the real panel (do NOT assume slot 0)
					const int deepFocusIndex = findStrengtheningOptionIndex(panelSnap, RogueliteStrengtheningType::DeepFocus);
					CHECK_TRUE(caseName, deepFocusIndex >= 0);
					if (deepFocusIndex < 0) {
						return;
					}
					const auto& deepOption = panelSnap.rogueliteOptions[deepFocusIndex];
					CHECK_EQ(caseName, static_cast<int>(RogueliteOptionKind::Strengthening), static_cast<int>(deepOption.kind));
					CHECK_EQ(caseName, static_cast<int>(RogueliteStrengtheningType::DeepFocus), static_cast<int>(deepOption.strengthening));
					CHECK_EQ(caseName, 0, deepOption.currentLevel);
					CHECK_EQ(caseName, 1, deepOption.maximumLevel);

					// Start Wave 3 by selecting DeepFocus
					const bool waveStarted = takeOption(sim, deepFocusIndex);
					CHECK_TRUE(caseName, waveStarted);
					CHECK_EQ(caseName, static_cast<int>(GameState::Playing),
						static_cast<int>(sim.state()));

					// Wave 3 start must have zeroed combat focus and cleaned projectiles,
					// with DeepFocus held (+15% per stack) and damageMultiplier still 1.0 (no general DamageBoost contamination)
					const GameSnapshot wave3Snap = sim.snapshot();
					CHECK_TRUE(caseName, wave3Snap.rogueliteStats.focusFire.enabled);
					CHECK_NEAR(caseName, 0.15f, wave3Snap.rogueliteStats.focusFire.damagePerStack);
					CHECK_NEAR(caseName, 1.0f, wave3Snap.rogueliteStats.damageMultiplier);
					CHECK_EQ(caseName, 0, wave3Snap.focusStacks);
					CHECK_EQ(caseName, invalidEntityId, wave3Snap.focusTarget);
					CHECK_NEAR(caseName, 0.0f, wave3Snap.focusRemainingSeconds);
					CHECK_NEAR(caseName, 0.0f, wave3Snap.focusRetentionRemainingSeconds);
					CHECK_TRUE(caseName, wave3Snap.projectiles.empty());

					// Establish focus again in Wave 3: first hit on new target deals base 100 damage (0 stacks before hit)
					// and establishes 1 focus stack.
					const EnemySnapshot* wave3Target = findUnblockedLivingEnemy(wave3Snap, true);
					CHECK_TRUE(caseName, wave3Target != nullptr && wave3Target->alive);
					if (!wave3Target || !wave3Target->alive) {
						return;
					}
					int wave3HpAfter = 0;
					if (!executeVerifiedShot(caseName, sim, wave3Target->id, boundsCenter(wave3Target->bounds), 100, false, wave3Target->health, wave3HpAfter)) {
						return;
					}

					const GameSnapshot postShotSnap = sim.snapshot();
					CHECK_EQ(caseName, wave3Target->id, postShotSnap.focusTarget);
					CHECK_EQ(caseName, 1, postShotSnap.focusStacks);

					// Call public reset()
					sim.reset();
					const GameSnapshot resetSnap = sim.snapshot();
					CHECK_EQ(caseName, 0, resetSnap.focusStacks);
					CHECK_EQ(caseName, invalidEntityId, resetSnap.focusTarget);
					CHECK_NEAR(caseName, 0.0f, resetSnap.focusRemainingSeconds);
					CHECK_NEAR(caseName, 0.0f, resetSnap.focusRetentionRemainingSeconds);
					CHECK_TRUE(caseName, resetSnap.projectiles.empty());
					CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::None),
						static_cast<int>(resetSnap.selectedCore));
					CHECK_FALSE(caseName, resetSnap.rogueliteStats.focusFire.enabled);
				}
			}
		}
	}

	// ===== 2B Piercing Rounds Exclusive Cards & Combos Support =====

	enum class PiercingBuildKind {
		CoreOnly,                 // A: PiercingRounds only, no exclusive strengthenings
		DeepPenetrationOnly,      // B: PiercingRounds + DeepPenetration (no PenetrationAmplifier)
		PenetrationAmplifierOnly, // C: PiercingRounds + PenetrationAmplifier (no DeepPenetration)
		DeepThenAmp,              // D1: DeepPenetration first, then PenetrationAmplifier
		AmpThenDeep               // D2: PenetrationAmplifier first, then DeepPenetration
	};

	GameplayConfig piercingConfig(int health, int maxWaves, std::uint32_t seed = loopSeed,
		float startX = 0.0f, float arenaWidth = 400.0f) {
		GameplayConfig config = fastConfig();
		config.randomSeed = seed;
		config.worldBounds = Rect{ 0.0f, 650.0f, arenaWidth, 16.0f };
		config.playerStartPosition = Vec2{ startX, 650.0f };
		config.playerSpawnSafeMargin = 8.0f;
		config.spawnMaxAttemptsPerEnemy = 512;
		config.enemyHealth = health;
		config.shooterHealth = health;
		config.fireInterval = 0.5f;
		config.maximumWaves = maxWaves;
		return config;
	}

	std::uint32_t findPiercingSeed(RogueliteStrengtheningType firstExclusiveWanted) {
		for (int candidate = 0; candidate < strengtheningSeedCount; ++candidate) {
			const std::uint32_t seed = strengtheningSeed(candidate);
			GameplayConfig config = piercingConfig(10, 3, seed);
			Simulation sim(config);
			std::vector<int> ignored;
			if (!runUntil(sim, maximumFrameBudget, true, true, {}, ignored)) {
				continue;
			}
			const int coreIdx = findCoreOptionIndex(sim.snapshot(), RogueliteCoreType::PiercingRounds);
			if (coreIdx < 0 || !takeOption(sim, coreIdx)) {
				continue;
			}
			if (!runUntil(sim, maximumFrameBudget, true, true, {}, ignored)) {
				continue;
			}
			const int cardIdx = findStrengtheningOptionIndex(sim.snapshot(), firstExclusiveWanted);
			if (cardIdx >= 0) {
				return seed;
			}
		}
		return 0u;
	}

	bool preparePiercingCombat(
		Simulation& simulation,
		PiercingBuildKind kind,
		std::vector<GameEvent>& selectionEvents) {

		std::vector<int> ignored;
		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
			return false;
		}
		const GameSnapshot coreOffered = simulation.snapshot();
		const int coreIdx = findCoreOptionIndex(coreOffered, RogueliteCoreType::PiercingRounds);
		if (coreIdx < 0) {
			return false;
		}
		const std::size_t eventsBeforeCore = selectionEvents.size();
		if (!applyOption(simulation, coreIdx, selectionEvents)) {
			return false;
		}
		bool coreEventFound = false;
		for (std::size_t i = eventsBeforeCore; i < selectionEvents.size(); ++i) {
			const auto& ev = selectionEvents[i];
			if (ev.type == GameEventType::CoreSelected &&
				ev.value == static_cast<int>(RogueliteCoreType::PiercingRounds) &&
				ev.targetId == static_cast<EntityId>(coreIdx + 1)) {
				coreEventFound = true;
				break;
			}
		}
		if (!coreEventFound) {
			return false;
		}
		if (kind == PiercingBuildKind::CoreOnly) {
			return simulation.state() == GameState::Playing;
		}

		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
			return false;
		}
		const GameSnapshot firstStrengthening = simulation.snapshot();
		const RogueliteStrengtheningType wanted1 =
			(kind == PiercingBuildKind::DeepPenetrationOnly || kind == PiercingBuildKind::DeepThenAmp)
				? RogueliteStrengtheningType::DeepPenetration
				: RogueliteStrengtheningType::PenetrationAmplifier;
		const int cardIdx1 = findStrengtheningOptionIndex(firstStrengthening, wanted1);
		if (cardIdx1 < 0) {
			return false;
		}
		const std::size_t eventsBefore1 = selectionEvents.size();
		if (!applyOption(simulation, cardIdx1, selectionEvents)) {
			return false;
		}
		bool eventFound1 = false;
		for (std::size_t i = eventsBefore1; i < selectionEvents.size(); ++i) {
			const auto& ev = selectionEvents[i];
			if (ev.type == GameEventType::StrengtheningSelected &&
				ev.value == static_cast<int>(wanted1) &&
				ev.targetId == static_cast<EntityId>(cardIdx1 + 1)) {
				eventFound1 = true;
				break;
			}
		}
		if (!eventFound1) {
			return false;
		}
		if (kind == PiercingBuildKind::DeepPenetrationOnly || kind == PiercingBuildKind::PenetrationAmplifierOnly) {
			return simulation.state() == GameState::Playing;
		}

		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
			return false;
		}
		const GameSnapshot secondStrengthening = simulation.snapshot();
		const RogueliteStrengtheningType wanted2 =
			(kind == PiercingBuildKind::DeepThenAmp)
				? RogueliteStrengtheningType::PenetrationAmplifier
				: RogueliteStrengtheningType::DeepPenetration;
		const int cardIdx2 = findStrengtheningOptionIndex(secondStrengthening, wanted2);
		if (cardIdx2 < 0) {
			return false;
		}
		const std::size_t eventsBefore2 = selectionEvents.size();
		if (!applyOption(simulation, cardIdx2, selectionEvents)) {
			return false;
		}
		bool eventFound2 = false;
		for (std::size_t i = eventsBefore2; i < selectionEvents.size(); ++i) {
			const auto& ev = selectionEvents[i];
			if (ev.type == GameEventType::StrengtheningSelected &&
				ev.value == static_cast<int>(wanted2) &&
				ev.targetId == static_cast<EntityId>(cardIdx2 + 1)) {
				eventFound2 = true;
				break;
			}
		}
		if (!eventFound2) {
			return false;
		}
		return simulation.state() == GameState::Playing;
	}

	std::uint32_t findPiercingObstacleSeed() {
		for (int candidate = 0; candidate < 500; ++candidate) {
			const std::uint32_t seed = loopSeed + static_cast<std::uint32_t>(candidate) * 31337u;
			GameplayConfig config = fastConfig();
			config.randomSeed = seed;
			config.worldBounds = Rect{ 0.0f, 120.0f, 500.0f, 28.0f };
			config.playerStartPosition = Vec2{ 0.0f, 120.0f };
			config.playerSpawnSafeMargin = 8.0f;
			config.spawnMaxAttemptsPerEnemy = 512;
			config.enemyHealth = 4;
			config.shooterHealth = 4;
			config.maximumWaves = 2;
			Simulation sim(config);
			std::vector<int> ignored;
			if (!runUntil(sim, 200, true, true, {}, ignored)) {
				continue;
			}
			const int coreIdx = findCoreOptionIndex(sim.snapshot(), RogueliteCoreType::PiercingRounds);
			if (coreIdx < 0 || !takeOption(sim, coreIdx)) {
				continue;
			}
			const GameSnapshot snap = sim.snapshot();
			if (snap.obstacles.empty()) {
				continue;
			}
			const Rect obsBounds = snap.obstacles[0].bounds;
			const Vec2 playerCenter = boundsCenter(snap.player.bounds);
			const Vec2 aimTarget{ 450.0f, playerCenter.y };
			if (!segmentIntersectsRect(playerCenter, aimTarget, obsBounds)) {
				continue;
			}
			int beforeCount = 0;
			int afterCount = 0;
			for (const auto& enemy : snap.enemies) {
				if (!enemy.alive) {
					continue;
				}
				if (segmentIntersectsRect(playerCenter, aimTarget, enemy.bounds)) {
					if (enemy.bounds.x + enemy.bounds.w <= obsBounds.x) {
						++beforeCount;
					}
					else if (enemy.bounds.x >= obsBounds.x + obsBounds.w) {
						++afterCount;
					}
				}
			}
			if (beforeCount == 1 && afterCount >= 1) {
				return seed;
			}
		}
		return 0u;
	}

	std::uint32_t findPiercingSweepSeed() {
		for (int candidate = 0; candidate < strengtheningSeedCount; ++candidate) {
			const std::uint32_t seed = strengtheningSeed(candidate);
			GameplayConfig cfg = piercingConfig(5000, 2, seed);
			Simulation sim(cfg);
			std::vector<int> ignored;
			if (!runUntil(sim, maximumFrameBudget, true, true, {}, ignored)) {
				continue;
			}
			const int coreIdx = findCoreOptionIndex(sim.snapshot(), RogueliteCoreType::PiercingRounds);
			if (coreIdx < 0 || !takeOption(sim, coreIdx)) {
				continue;
			}
			const auto snap = sim.snapshot();
			std::vector<EntityId> cont;
			for (const auto& e : snap.enemies) {
				if (e.alive) {
					cont.push_back(e.id);
				}
			}
			if (cont.size() < 3u) {
				continue;
			}
			std::vector<EnemySnapshot> t;
			for (const auto& e : snap.enemies) {
				if (e.alive) {
					t.push_back(e);
				}
			}
			std::sort(t.begin(), t.end(), [](const EnemySnapshot& a, const EnemySnapshot& b) { return a.bounds.x < b.bounds.x; });
			for (std::size_t i = 0; i < cont.size(); ++i) {
				if (cont[i] != t[i].id) {
					return seed;
				}
			}
		}
		return 0u;
	}

	struct PiercingShotObservation {
		bool fired = false;
		bool completed = false;
		bool budgetExhausted = false;
		int shotsFired = 0;
		EntityId projectileId = invalidEntityId;
		std::vector<GameEvent> shots;
		std::vector<GameEvent> hits;
		std::vector<GameEvent> obstacleHits;
		std::vector<GameEvent> damages;
		std::vector<GameEvent> deaths;
		std::vector<PresentationEvent> presentationEvents;
	};

	PiercingShotObservation firePiercingShotAndObserve(
		Simulation& simulation,
		Vec2 aimTarget,
		int maxFlightSteps = 120) {

		PiercingShotObservation obs{};
		if (playerProjectileCount(simulation.snapshot()) != 0) {
			return obs;
		}

		auto processEvents = [&obs](const std::vector<GameEvent>& events,
			const std::vector<PresentationEvent>& presentations) {
			std::vector<GameEvent> stepDamages;
			std::vector<bool> stepDamageUsed;
			std::vector<GameEvent> stepConfirmedHits;

			for (const auto& ev : events) {
				if (ev.type == GameEventType::PlayerShot) {
					obs.fired = true;
					++obs.shotsFired;
					obs.shots.push_back(ev);
				}
				else if (ev.type == GameEventType::DamageApplied &&
					ev.targetKind == GameEntityKind::Enemy) {
					stepDamages.push_back(ev);
					stepDamageUsed.push_back(false);
				}
				else if (ev.type == GameEventType::ProjectileHit &&
					ev.sourceKind == GameEntityKind::Projectile) {
					if (ev.targetKind == GameEntityKind::Enemy) {
						if (obs.projectileId == invalidEntityId) {
							obs.projectileId = ev.sourceId;
						}
						if (ev.sourceId == obs.projectileId) {
							obs.hits.push_back(ev);
							stepConfirmedHits.push_back(ev);
						}
					}
					else if (ev.targetId == invalidEntityId && ev.value == 0) {
						if (obs.projectileId == invalidEntityId) {
							obs.projectileId = ev.sourceId;
						}
						if (ev.sourceId == obs.projectileId) {
							obs.obstacleHits.push_back(ev);
						}
					}
				}
				else if (ev.type == GameEventType::EntityDied &&
					ev.sourceKind == GameEntityKind::Enemy) {
					obs.deaths.push_back(ev);
				}
			}

			// DamageApplied is emitted prior to ProjectileHit in the same step and does not carry
			// a projectile source ID. Correlate damage events 1:1 with confirmed hits of this projectile.
			for (const auto& hit : stepConfirmedHits) {
				int matchedIdx = -1;
				for (std::size_t i = 0; i < stepDamages.size(); ++i) {
					if (!stepDamageUsed[i] &&
						stepDamages[i].targetId == hit.targetId &&
						stepDamages[i].value == hit.value) {
						matchedIdx = static_cast<int>(i);
						break;
					}
				}
				if (matchedIdx >= 0) {
					stepDamageUsed[matchedIdx] = true;
					obs.damages.push_back(stepDamages[matchedIdx]);
				}
			}

			for (const auto& pev : presentations) {
				obs.presentationEvents.push_back(pev);
			}
		};

		for (int step = 0; step < 60 && !obs.fired; ++step) {
			InputCommand cmd{};
			cmd.aimPosition = aimTarget;
			cmd.fireHeld = true;
			simulation.step(cmd, fixedStep);
			processEvents(simulation.consumeEvents(), simulation.consumePresentationEvents());
		}

		if (!obs.fired) {
			return obs;
		}

		for (int step = 0; step < maxFlightSteps; ++step) {
			if (playerProjectileCount(simulation.snapshot()) == 0) {
				obs.completed = true;
				break;
			}
			InputCommand cmd{};
			cmd.aimPosition = aimTarget;
			cmd.fireHeld = false;
			simulation.step(cmd, fixedStep);
			processEvents(simulation.consumeEvents(), simulation.consumePresentationEvents());
		}

		if (!obs.completed) {
			if (playerProjectileCount(simulation.snapshot()) == 0) {
				obs.completed = true;
			}
			else {
				obs.budgetExhausted = true;
			}
		}

		return obs;
	}

	void checkPiercingRoundsBuildVariantsAndCatalogConsistency() {
		const char* caseName = "piercing rounds build variants and catalog consistency";

		const std::uint32_t seedDeep = findPiercingSeed(RogueliteStrengtheningType::DeepPenetration);
		CHECK_NE(caseName, 0u, seedDeep);
		const std::uint32_t seedAmp = findPiercingSeed(RogueliteStrengtheningType::PenetrationAmplifier);
		CHECK_NE(caseName, 0u, seedAmp);
		if (seedDeep == 0u || seedAmp == 0u) {
			return;
		}

		const auto& deepDef = rogueliteStrengtheningDefinitionFor(RogueliteStrengtheningType::DeepPenetration);
		CHECK_EQ(caseName, static_cast<int>(RogueliteStrengtheningType::DeepPenetration), static_cast<int>(deepDef.type));
		CHECK_TRUE(caseName, deepDef.exclusive);
		CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::PiercingRounds), static_cast<int>(deepDef.attributedCore));
		CHECK_EQ(caseName, 1, deepDef.maximumLevel);
		CHECK_TRUE(caseName, deepDef.chineseName[0] != '\0');
		CHECK_TRUE(caseName, deepDef.englishName[0] != '\0');
		CHECK_TRUE(caseName, deepDef.chineseDescription[0] != '\0');
		CHECK_TRUE(caseName, deepDef.englishDescription[0] != '\0');

		const auto& ampDef = rogueliteStrengtheningDefinitionFor(RogueliteStrengtheningType::PenetrationAmplifier);
		CHECK_EQ(caseName, static_cast<int>(RogueliteStrengtheningType::PenetrationAmplifier), static_cast<int>(ampDef.type));
		CHECK_TRUE(caseName, ampDef.exclusive);
		CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::PiercingRounds), static_cast<int>(ampDef.attributedCore));
		CHECK_EQ(caseName, 1, ampDef.maximumLevel);
		CHECK_TRUE(caseName, ampDef.chineseName[0] != '\0');
		CHECK_TRUE(caseName, ampDef.englishName[0] != '\0');
		CHECK_TRUE(caseName, ampDef.chineseDescription[0] != '\0');
		CHECK_TRUE(caseName, ampDef.englishDescription[0] != '\0');

		const auto& coreDef = rogueliteCoreDefinitionFor(RogueliteCoreType::PiercingRounds);
		CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::PiercingRounds), static_cast<int>(coreDef.type));
		CHECK_TRUE(caseName, coreDef.chineseName[0] != '\0');
		CHECK_TRUE(caseName, coreDef.englishName[0] != '\0');

		// A. PiercingRounds only (no exclusive strengthenings)
		{
			std::vector<GameEvent> eventsA;
			Simulation simA(piercingConfig(10, 2, seedDeep));
			const bool ready = preparePiercingCombat(simA, PiercingBuildKind::CoreOnly, eventsA);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simA.snapshot();
				CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::PiercingRounds), static_cast<int>(snap.selectedCore));
				CHECK_TRUE(caseName, snap.rogueliteStats.piercingRounds.enabled);
				CHECK_EQ(caseName, 1, snap.rogueliteStats.piercingRounds.maximumExtraTargets);
				CHECK_NEAR(caseName, 1.10f, snap.rogueliteStats.piercingRounds.firstTargetMultiplier);
				CHECK_NEAR(caseName, 0.60f, snap.rogueliteStats.piercingRounds.extraTargetMultiplier);
				CHECK_NEAR(caseName, 1.0f, snap.rogueliteStats.damageMultiplier);
				CHECK_EQ(caseName, 1, static_cast<int>(std::count_if(eventsA.begin(), eventsA.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::CoreSelected &&
							ev.value == static_cast<int>(RogueliteCoreType::PiercingRounds);
					})));
				CHECK_EQ(caseName, 0, static_cast<int>(std::count_if(eventsA.begin(), eventsA.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected;
					})));
			}
		}

		// B. PiercingRounds + DeepPenetration (no PenetrationAmplifier)
		{
			std::vector<GameEvent> eventsB;
			Simulation simB(piercingConfig(10, 3, seedDeep));
			const bool ready = preparePiercingCombat(simB, PiercingBuildKind::DeepPenetrationOnly, eventsB);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simB.snapshot();
				CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::PiercingRounds), static_cast<int>(snap.selectedCore));
				CHECK_TRUE(caseName, snap.rogueliteStats.piercingRounds.enabled);
				CHECK_EQ(caseName, 2, snap.rogueliteStats.piercingRounds.maximumExtraTargets);
				CHECK_NEAR(caseName, 1.10f, snap.rogueliteStats.piercingRounds.firstTargetMultiplier);
				CHECK_NEAR(caseName, 0.60f, snap.rogueliteStats.piercingRounds.extraTargetMultiplier);
				CHECK_NEAR(caseName, 1.0f, snap.rogueliteStats.damageMultiplier);
				CHECK_EQ(caseName, 1, static_cast<int>(std::count_if(eventsB.begin(), eventsB.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected &&
							ev.value == static_cast<int>(RogueliteStrengtheningType::DeepPenetration);
					})));
				CHECK_EQ(caseName, 0, static_cast<int>(std::count_if(eventsB.begin(), eventsB.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected &&
							ev.value == static_cast<int>(RogueliteStrengtheningType::PenetrationAmplifier);
					})));
			}
		}

		// C. PiercingRounds + PenetrationAmplifier (no DeepPenetration)
		{
			std::vector<GameEvent> eventsC;
			Simulation simC(piercingConfig(10, 3, seedAmp));
			const bool ready = preparePiercingCombat(simC, PiercingBuildKind::PenetrationAmplifierOnly, eventsC);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simC.snapshot();
				CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::PiercingRounds), static_cast<int>(snap.selectedCore));
				CHECK_TRUE(caseName, snap.rogueliteStats.piercingRounds.enabled);
				CHECK_EQ(caseName, 1, snap.rogueliteStats.piercingRounds.maximumExtraTargets);
				CHECK_NEAR(caseName, 1.10f, snap.rogueliteStats.piercingRounds.firstTargetMultiplier);
				CHECK_NEAR(caseName, 0.85f, snap.rogueliteStats.piercingRounds.extraTargetMultiplier);
				CHECK_NEAR(caseName, 1.0f, snap.rogueliteStats.damageMultiplier);
				CHECK_EQ(caseName, 1, static_cast<int>(std::count_if(eventsC.begin(), eventsC.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected &&
							ev.value == static_cast<int>(RogueliteStrengtheningType::PenetrationAmplifier);
					})));
				CHECK_EQ(caseName, 0, static_cast<int>(std::count_if(eventsC.begin(), eventsC.end(),
					[](const GameEvent& ev) {
						return ev.type == GameEventType::StrengtheningSelected &&
							ev.value == static_cast<int>(RogueliteStrengtheningType::DeepPenetration);
					})));
			}
		}

		// D1. PiercingRounds + DeepPenetration -> PenetrationAmplifier
		RogueliteStats statsD1{};
		{
			std::vector<GameEvent> eventsD1;
			Simulation simD1(piercingConfig(10, 4, seedDeep));
			const bool ready = preparePiercingCombat(simD1, PiercingBuildKind::DeepThenAmp, eventsD1);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simD1.snapshot();
				statsD1 = snap.rogueliteStats;
				CHECK_TRUE(caseName, statsD1.piercingRounds.enabled);
				CHECK_EQ(caseName, 2, statsD1.piercingRounds.maximumExtraTargets);
				CHECK_NEAR(caseName, 1.10f, statsD1.piercingRounds.firstTargetMultiplier);
				CHECK_NEAR(caseName, 0.85f, statsD1.piercingRounds.extraTargetMultiplier);
			}
		}

		// D2. PiercingRounds + PenetrationAmplifier -> DeepPenetration
		{
			std::vector<GameEvent> eventsD2;
			Simulation simD2(piercingConfig(10, 4, seedAmp));
			const bool ready = preparePiercingCombat(simD2, PiercingBuildKind::AmpThenDeep, eventsD2);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = simD2.snapshot();
				const RogueliteStats statsD2 = snap.rogueliteStats;
				CHECK_TRUE(caseName, statsD2.piercingRounds.enabled);
				CHECK_EQ(caseName, statsD1.piercingRounds.maximumExtraTargets, statsD2.piercingRounds.maximumExtraTargets);
				CHECK_NEAR(caseName, statsD1.piercingRounds.firstTargetMultiplier, statsD2.piercingRounds.firstTargetMultiplier);
				CHECK_NEAR(caseName, statsD1.piercingRounds.extraTargetMultiplier, statsD2.piercingRounds.extraTargetMultiplier);
			}
		}
	}

	void checkPiercingRoundsMultiTargetAndSweepOrder() {
		const char* caseName = "piercing rounds multi target and sweep order";

		const std::uint32_t seedDeep = findPiercingSeed(RogueliteStrengtheningType::DeepPenetration);
		CHECK_NE(caseName, 0u, seedDeep);
		const std::uint32_t seedAmp = findPiercingSeed(RogueliteStrengtheningType::PenetrationAmplifier);
		CHECK_NE(caseName, 0u, seedAmp);
		if (seedDeep == 0u || seedAmp == 0u) {
			return;
		}

		auto getSortedTargets = [](const Simulation& sim) {
			std::vector<EnemySnapshot> targets;
			for (const auto& enemy : sim.snapshot().enemies) {
				if (enemy.alive) {
					targets.push_back(enemy);
				}
			}
			std::sort(targets.begin(), targets.end(),
				[](const EnemySnapshot& left, const EnemySnapshot& right) {
					return left.bounds.x < right.bounds.x;
				});
			return targets;
		};

		const float actualProjectileSpeed = piercingConfig(5000, 2, seedDeep).playerProjectileSpeed;
		const float minSeparation = actualProjectileSpeed * fixedStep;

		// 1. Cross-tick multi-target hits with lifetime budget conservation:
		// Build A (CoreOnly): max 2 hits (110, 60), 3rd untouched
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(piercingConfig(5000, 2, seedDeep));
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 3u);
				if (targets.size() >= 3u) {
					for (std::size_t i = 0; i + 1 < targets.size(); ++i) {
						CHECK_TRUE(caseName, targets[i + 1].bounds.x - targets[i].bounds.x > minSeparation);
					}
					const Vec2 aim = boundsCenter(targets.back().bounds);
					const auto obs = firePiercingShotAndObserve(sim, aim, 120);
					CHECK_TRUE(caseName, obs.fired);
					CHECK_EQ(caseName, 1, obs.shotsFired);
					CHECK_TRUE(caseName, obs.completed);
					CHECK_FALSE(caseName, obs.budgetExhausted);

					CHECK_EQ(caseName, 2u, obs.hits.size());
					CHECK_EQ(caseName, obs.hits.size(), obs.damages.size());
					if (obs.hits.size() == 2u) {
						CHECK_EQ(caseName, targets[0].id, obs.hits[0].targetId);
						CHECK_EQ(caseName, 110, obs.hits[0].value);
						CHECK_EQ(caseName, targets[1].id, obs.hits[1].targetId);
						CHECK_EQ(caseName, 60, obs.hits[1].value);
						CHECK_TRUE(caseName, obs.hits[1].tick > obs.hits[0].tick);
						CHECK_EQ(caseName, obs.hits[0].sourceId, obs.hits[1].sourceId);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[0].sourceId);
					}
					const GameSnapshot afterSnap = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 110, t0->health);
					}
					const EnemySnapshot* t1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, t1 != nullptr);
					if (t1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health - 60, t1->health);
					}
					const EnemySnapshot* t2 = findEnemy(afterSnap, targets[2].id);
					CHECK_TRUE(caseName, t2 != nullptr);
					if (t2 != nullptr) {
						CHECK_TRUE(caseName, t2->alive);
						CHECK_EQ(caseName, targets[2].health, t2->health);
					}
				}
			}
		}

		// Build B (DeepPenetration): max 3 hits (110, 60, 60), 4th untouched
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(piercingConfig(5000, 3, seedDeep));
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::DeepPenetrationOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 4u);
				if (targets.size() >= 4u) {
					for (std::size_t i = 0; i + 1 < targets.size(); ++i) {
						CHECK_TRUE(caseName, targets[i + 1].bounds.x - targets[i].bounds.x > minSeparation);
					}
					const Vec2 aim = boundsCenter(targets.back().bounds);
					const auto obs = firePiercingShotAndObserve(sim, aim, 120);
					CHECK_TRUE(caseName, obs.fired);
					CHECK_EQ(caseName, 1, obs.shotsFired);
					CHECK_TRUE(caseName, obs.completed);
					CHECK_FALSE(caseName, obs.budgetExhausted);

					CHECK_EQ(caseName, 3u, obs.hits.size());
					CHECK_EQ(caseName, obs.hits.size(), obs.damages.size());
					if (obs.hits.size() == 3u) {
						CHECK_EQ(caseName, targets[0].id, obs.hits[0].targetId);
						CHECK_EQ(caseName, 110, obs.hits[0].value);
						CHECK_EQ(caseName, targets[1].id, obs.hits[1].targetId);
						CHECK_EQ(caseName, 60, obs.hits[1].value);
						CHECK_EQ(caseName, targets[2].id, obs.hits[2].targetId);
						CHECK_EQ(caseName, 60, obs.hits[2].value);
						CHECK_TRUE(caseName, obs.hits[2].tick > obs.hits[1].tick);
						CHECK_TRUE(caseName, obs.hits[1].tick > obs.hits[0].tick);
						CHECK_EQ(caseName, obs.hits[0].sourceId, obs.hits[1].sourceId);
						CHECK_EQ(caseName, obs.hits[1].sourceId, obs.hits[2].sourceId);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[0].sourceId);
					}
					const GameSnapshot afterSnap = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 110, t0->health);
					}
					const EnemySnapshot* t1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, t1 != nullptr);
					if (t1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health - 60, t1->health);
					}
					const EnemySnapshot* t2 = findEnemy(afterSnap, targets[2].id);
					CHECK_TRUE(caseName, t2 != nullptr);
					if (t2 != nullptr) {
						CHECK_EQ(caseName, targets[2].health - 60, t2->health);
					}
					const EnemySnapshot* t3 = findEnemy(afterSnap, targets[3].id);
					CHECK_TRUE(caseName, t3 != nullptr);
					if (t3 != nullptr) {
						CHECK_TRUE(caseName, t3->alive);
						CHECK_EQ(caseName, targets[3].health, t3->health);
					}
				}
			}
		}

		// Build C (PenetrationAmplifier): max 2 hits (110, 85), 3rd untouched
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(piercingConfig(5000, 3, seedAmp));
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::PenetrationAmplifierOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 3u);
				if (targets.size() >= 3u) {
					for (std::size_t i = 0; i + 1 < targets.size(); ++i) {
						CHECK_TRUE(caseName, targets[i + 1].bounds.x - targets[i].bounds.x > minSeparation);
					}
					const Vec2 aim = boundsCenter(targets.back().bounds);
					const auto obs = firePiercingShotAndObserve(sim, aim, 120);
					CHECK_TRUE(caseName, obs.fired);
					CHECK_EQ(caseName, 1, obs.shotsFired);
					CHECK_TRUE(caseName, obs.completed);
					CHECK_FALSE(caseName, obs.budgetExhausted);

					CHECK_EQ(caseName, 2u, obs.hits.size());
					CHECK_EQ(caseName, obs.hits.size(), obs.damages.size());
					if (obs.hits.size() == 2u) {
						CHECK_EQ(caseName, targets[0].id, obs.hits[0].targetId);
						CHECK_EQ(caseName, 110, obs.hits[0].value);
						CHECK_EQ(caseName, targets[1].id, obs.hits[1].targetId);
						CHECK_EQ(caseName, 85, obs.hits[1].value);
						CHECK_TRUE(caseName, obs.hits[1].tick > obs.hits[0].tick);
						CHECK_EQ(caseName, obs.hits[0].sourceId, obs.hits[1].sourceId);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[0].sourceId);
					}
					const GameSnapshot afterSnap = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 110, t0->health);
					}
					const EnemySnapshot* t1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, t1 != nullptr);
					if (t1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health - 85, t1->health);
					}
					const EnemySnapshot* t2 = findEnemy(afterSnap, targets[2].id);
					CHECK_TRUE(caseName, t2 != nullptr);
					if (t2 != nullptr) {
						CHECK_TRUE(caseName, t2->alive);
						CHECK_EQ(caseName, targets[2].health, t2->health);
					}
				}
			}
		}

		// Build D1 (Combo: DeepThenAmp): max 3 hits (110, 85, 85), 4th untouched
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(piercingConfig(5000, 4, seedDeep));
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::DeepThenAmp, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 4u);
				if (targets.size() >= 4u) {
					for (std::size_t i = 0; i + 1 < targets.size(); ++i) {
						CHECK_TRUE(caseName, targets[i + 1].bounds.x - targets[i].bounds.x > minSeparation);
					}
					const Vec2 aim = boundsCenter(targets.back().bounds);
					const auto obs = firePiercingShotAndObserve(sim, aim, 120);
					CHECK_TRUE(caseName, obs.fired);
					CHECK_EQ(caseName, 1, obs.shotsFired);
					CHECK_TRUE(caseName, obs.completed);
					CHECK_FALSE(caseName, obs.budgetExhausted);

					CHECK_EQ(caseName, 3u, obs.hits.size());
					CHECK_EQ(caseName, obs.hits.size(), obs.damages.size());
					if (obs.hits.size() == 3u) {
						CHECK_EQ(caseName, targets[0].id, obs.hits[0].targetId);
						CHECK_EQ(caseName, 110, obs.hits[0].value);
						CHECK_EQ(caseName, targets[1].id, obs.hits[1].targetId);
						CHECK_EQ(caseName, 85, obs.hits[1].value);
						CHECK_EQ(caseName, targets[2].id, obs.hits[2].targetId);
						CHECK_EQ(caseName, 85, obs.hits[2].value);
						CHECK_TRUE(caseName, obs.hits[2].tick > obs.hits[1].tick);
						CHECK_TRUE(caseName, obs.hits[1].tick > obs.hits[0].tick);
						CHECK_EQ(caseName, obs.hits[0].sourceId, obs.hits[1].sourceId);
						CHECK_EQ(caseName, obs.hits[1].sourceId, obs.hits[2].sourceId);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[0].sourceId);
					}
					const GameSnapshot afterSnap = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 110, t0->health);
					}
					const EnemySnapshot* t1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, t1 != nullptr);
					if (t1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health - 85, t1->health);
					}
					const EnemySnapshot* t2 = findEnemy(afterSnap, targets[2].id);
					CHECK_TRUE(caseName, t2 != nullptr);
					if (t2 != nullptr) {
						CHECK_EQ(caseName, targets[2].health - 85, t2->health);
					}
					const EnemySnapshot* t3 = findEnemy(afterSnap, targets[3].id);
					CHECK_TRUE(caseName, t3 != nullptr);
					if (t3 != nullptr) {
						CHECK_TRUE(caseName, t3->alive);
						CHECK_EQ(caseName, targets[3].health, t3->health);
					}
				}
			}
		}

		// Build D2 (Combo: AmpThenDeep): max 3 hits (110, 85, 85), 4th untouched
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(piercingConfig(5000, 4, seedAmp));
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::AmpThenDeep, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 4u);
				if (targets.size() >= 4u) {
					for (std::size_t i = 0; i + 1 < targets.size(); ++i) {
						CHECK_TRUE(caseName, targets[i + 1].bounds.x - targets[i].bounds.x > minSeparation);
					}
					const Vec2 aim = boundsCenter(targets.back().bounds);
					const auto obs = firePiercingShotAndObserve(sim, aim, 120);
					CHECK_TRUE(caseName, obs.fired);
					CHECK_EQ(caseName, 1, obs.shotsFired);
					CHECK_TRUE(caseName, obs.completed);
					CHECK_FALSE(caseName, obs.budgetExhausted);

					CHECK_EQ(caseName, 3u, obs.hits.size());
					CHECK_EQ(caseName, obs.hits.size(), obs.damages.size());
					if (obs.hits.size() == 3u) {
						CHECK_EQ(caseName, targets[0].id, obs.hits[0].targetId);
						CHECK_EQ(caseName, 110, obs.hits[0].value);
						CHECK_EQ(caseName, targets[1].id, obs.hits[1].targetId);
						CHECK_EQ(caseName, 85, obs.hits[1].value);
						CHECK_EQ(caseName, targets[2].id, obs.hits[2].targetId);
						CHECK_EQ(caseName, 85, obs.hits[2].value);
						CHECK_TRUE(caseName, obs.hits[2].tick > obs.hits[1].tick);
						CHECK_TRUE(caseName, obs.hits[1].tick > obs.hits[0].tick);
						CHECK_EQ(caseName, obs.hits[0].sourceId, obs.hits[1].sourceId);
						CHECK_EQ(caseName, obs.hits[1].sourceId, obs.hits[2].sourceId);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[0].sourceId);
					}
					const GameSnapshot afterSnap = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 110, t0->health);
					}
					const EnemySnapshot* t1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, t1 != nullptr);
					if (t1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health - 85, t1->health);
					}
					const EnemySnapshot* t2 = findEnemy(afterSnap, targets[2].id);
					CHECK_TRUE(caseName, t2 != nullptr);
					if (t2 != nullptr) {
						CHECK_EQ(caseName, targets[2].health - 85, t2->health);
					}
					const EnemySnapshot* t3 = findEnemy(afterSnap, targets[3].id);
					CHECK_TRUE(caseName, t3 != nullptr);
					if (t3 != nullptr) {
						CHECK_TRUE(caseName, t3->alive);
						CHECK_EQ(caseName, targets[3].health, t3->health);
					}
				}
			}
		}

		// 2. Same-tick swept contact ordering:
		{
			const std::uint32_t sweepSeed = findPiercingSweepSeed();
			CHECK_NE(caseName, 0u, sweepSeed);
			if (sweepSeed == 0u) {
				return;
			}
			GameplayConfig fastBulletConfig = piercingConfig(5000, 2, sweepSeed);
			fastBulletConfig.playerProjectileSpeed = 30000.0f;
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(fastBulletConfig);
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot beforeSnap = sim.snapshot();
				std::vector<EntityId> containerLiving;
				for (const auto& e : beforeSnap.enemies) {
					if (e.alive) {
						containerLiving.push_back(e.id);
					}
				}
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 3u);
				CHECK_TRUE(caseName, containerLiving.size() >= 3u);
				if (targets.size() >= 3u && containerLiving.size() >= 3u) {
					bool orderDiffers = false;
					for (std::size_t i = 0; i < std::min(containerLiving.size(), targets.size()); ++i) {
						if (containerLiving[i] != targets[i].id) {
							orderDiffers = true;
							break;
						}
					}
					CHECK_TRUE(caseName, orderDiffers);

					const Vec2 aim = boundsCenter(targets.back().bounds);
					const auto obs = firePiercingShotAndObserve(sim, aim, 10);
					CHECK_TRUE(caseName, obs.fired);
					CHECK_EQ(caseName, 1, obs.shotsFired);
					CHECK_TRUE(caseName, obs.completed);
					CHECK_FALSE(caseName, obs.budgetExhausted);

					CHECK_EQ(caseName, 2u, obs.hits.size());
					CHECK_EQ(caseName, obs.hits.size(), obs.damages.size());
					if (obs.hits.size() == 2u) {
						CHECK_EQ(caseName, obs.hits[0].tick, obs.hits[1].tick);
						CHECK_EQ(caseName, targets[0].id, obs.hits[0].targetId);
						CHECK_EQ(caseName, 110, obs.hits[0].value);
						CHECK_EQ(caseName, targets[1].id, obs.hits[1].targetId);
						CHECK_EQ(caseName, 60, obs.hits[1].value);
						CHECK_EQ(caseName, obs.hits[0].sourceId, obs.hits[1].sourceId);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[0].sourceId);
					}
					const GameSnapshot afterSnap = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 110, t0->health);
					}
					const EnemySnapshot* t1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, t1 != nullptr);
					if (t1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health - 60, t1->health);
					}
					const EnemySnapshot* t2 = findEnemy(afterSnap, targets[2].id);
					CHECK_TRUE(caseName, t2 != nullptr);
					if (t2 != nullptr) {
						CHECK_TRUE(caseName, t2->alive);
						CHECK_EQ(caseName, targets[2].health, t2->health);
					}
				}
			}
		}
	}

	void checkPiercingRoundsOverlapAndKillPenetration() {
		const char* caseName = "piercing rounds overlap and kill penetration";

		const std::uint32_t seedDeep = findPiercingSeed(RogueliteStrengtheningType::DeepPenetration);
		CHECK_NE(caseName, 0u, seedDeep);
		if (seedDeep == 0u) {
			return;
		}

		auto getSortedTargets = [](const Simulation& sim) {
			std::vector<EnemySnapshot> targets;
			for (const auto& enemy : sim.snapshot().enemies) {
				if (enemy.alive) {
					targets.push_back(enemy);
				}
			}
			std::sort(targets.begin(), targets.end(),
				[](const EnemySnapshot& left, const EnemySnapshot& right) {
					return left.bounds.x < right.bounds.x;
				});
			return targets;
		};

		// 1. Multi-frame overlap prevention (hasHit semantics):
		{
			GameplayConfig slowConfig = piercingConfig(5000, 2, seedDeep, 0.0f, 240.0f);
			slowConfig.playerProjectileSpeed = 60.0f;
			slowConfig.playerProjectileLifetime = 15.0f;
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(slowConfig);
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 2u);
				if (targets.size() >= 2u) {
					const float maxReach = slowConfig.playerProjectileSpeed * slowConfig.playerProjectileLifetime;
					CHECK_TRUE(caseName, targets[0].bounds.x < maxReach);
					CHECK_TRUE(caseName, targets[1].bounds.x < maxReach);
					CHECK_EQ(caseName, 0, playerProjectileCount(sim.snapshot()));

					const Vec2 aim = boundsCenter(targets.back().bounds);
					bool shotFired = false;
					for (int step = 0; step < 60 && !shotFired; ++step) {
						InputCommand fireCmd{};
						fireCmd.aimPosition = aim;
						fireCmd.fireHeld = true;
						sim.step(fireCmd, fixedStep);
						for (const auto& ev : sim.consumeEvents()) {
							if (ev.type == GameEventType::PlayerShot) {
								shotFired = true;
							}
						}
					}
					CHECK_TRUE(caseName, shotFired);

					int overlapFrames = 0;
					EntityId bulletId = invalidEntityId;
					std::vector<GameEvent> target0Hits;
					std::vector<GameEvent> target1Hits;
					std::vector<GameEvent> target0Damages;
					std::vector<GameEvent> target1Damages;

					for (int step = 0; step < 400; ++step) {
						const GameSnapshot snap = sim.snapshot();
						const ProjectileSnapshot* proj = firstPlayerProjectile(snap);
						const EnemySnapshot* t0 = findEnemy(snap, targets[0].id);
						if (proj != nullptr && t0 != nullptr && t0->alive) {
							if (neon::intersects(proj->bounds, t0->bounds)) {
								++overlapFrames;
							}
						}

						InputCommand flyCmd{};
						flyCmd.aimPosition = aim;
						flyCmd.fireHeld = false;
						sim.step(flyCmd, fixedStep);
						for (const auto& ev : sim.consumeEvents()) {
							if (ev.type == GameEventType::ProjectileHit &&
								ev.sourceKind == GameEntityKind::Projectile &&
								ev.targetKind == GameEntityKind::Enemy) {
								if (bulletId == invalidEntityId) {
									bulletId = ev.sourceId;
								}
								if (ev.sourceId == bulletId) {
									if (ev.targetId == targets[0].id) {
										target0Hits.push_back(ev);
									}
									else if (ev.targetId == targets[1].id) {
										target1Hits.push_back(ev);
									}
								}
							}
							else if (ev.type == GameEventType::DamageApplied &&
								ev.targetKind == GameEntityKind::Enemy) {
								if (ev.targetId == targets[0].id) {
									target0Damages.push_back(ev);
								}
								else if (ev.targetId == targets[1].id) {
									target1Damages.push_back(ev);
								}
							}
						}
						if (playerProjectileCount(sim.snapshot()) == 0) {
							break;
						}
					}

					CHECK_TRUE(caseName, overlapFrames >= 2);
					CHECK_EQ(caseName, 1u, target0Hits.size());
					CHECK_EQ(caseName, 1u, target0Damages.size());
					if (!target0Damages.empty()) {
						CHECK_EQ(caseName, 110, target0Damages[0].value);
					}
					CHECK_EQ(caseName, 1u, target1Hits.size());
					CHECK_EQ(caseName, 1u, target1Damages.size());
					if (!target1Damages.empty()) {
						CHECK_EQ(caseName, 60, target1Damages[0].value);
					}
					if (!target0Hits.empty() && !target1Hits.empty()) {
						CHECK_EQ(caseName, target0Hits[0].sourceId, target1Hits[0].sourceId);
					}

					const GameSnapshot afterSnap = sim.snapshot();
					const EnemySnapshot* afterT0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, afterT0 != nullptr);
					if (afterT0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 110, afterT0->health);
					}
					const EnemySnapshot* afterT1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, afterT1 != nullptr);
					if (afterT1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health - 60, afterT1->health);
					}
					if (targets.size() >= 3u) {
						const EnemySnapshot* afterT2 = findEnemy(afterSnap, targets[2].id);
						CHECK_TRUE(caseName, afterT2 != nullptr);
						if (afterT2 != nullptr) {
							CHECK_TRUE(caseName, afterT2->alive);
							CHECK_EQ(caseName, targets[2].health, afterT2->health);
						}
					}
				}
			}
		}

		// 2. Kill penetration & single settlement:
		{
			GameplayConfig killConfig = piercingConfig(40, 2, seedDeep);
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(killConfig);
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 3u);
				if (targets.size() >= 3u) {
					const int scoreBefore = sim.snapshot().score;
					const int target0ScaledHp = scaledEnemyHealth(40, 2);
					CHECK_EQ(caseName, target0ScaledHp, targets[0].health);
					CHECK_TRUE(caseName, targets[0].health <= 110);
					CHECK_TRUE(caseName, targets[1].health <= 60);

					const Vec2 aim = boundsCenter(targets.back().bounds);
					const auto obs = firePiercingShotAndObserve(sim, aim, 120);
					CHECK_TRUE(caseName, obs.fired);
					CHECK_EQ(caseName, 1, obs.shotsFired);
					CHECK_TRUE(caseName, obs.completed);
					CHECK_FALSE(caseName, obs.budgetExhausted);

					int target0Hits = 0;
					int target1Hits = 0;
					for (const auto& h : obs.hits) {
						if (h.targetId == targets[0].id) {
							++target0Hits;
						}
						else if (h.targetId == targets[1].id) {
							++target1Hits;
						}
					}
					CHECK_EQ(caseName, 1, target0Hits);
					CHECK_EQ(caseName, 1, target1Hits);

					int target0Deaths = 0;
					int target1Deaths = 0;
					for (const auto& d : obs.deaths) {
						if (d.sourceId == targets[0].id) {
							++target0Deaths;
						}
						else if (d.sourceId == targets[1].id) {
							++target1Deaths;
						}
					}
					CHECK_EQ(caseName, 1, target0Deaths);
					CHECK_EQ(caseName, 1, target1Deaths);

					int target0PresentationDeaths = 0;
					int target1PresentationDeaths = 0;
					for (const auto& pev : obs.presentationEvents) {
						if (pev.type == PresentationEventType::EnemyDied) {
							if (pev.sourceId == targets[0].id) {
								++target0PresentationDeaths;
							}
							else if (pev.sourceId == targets[1].id) {
								++target1PresentationDeaths;
							}
						}
					}
					CHECK_EQ(caseName, 1, target0PresentationDeaths);
					CHECK_EQ(caseName, 1, target1PresentationDeaths);

					const int scoreAfter = sim.snapshot().score;
					CHECK_EQ(caseName, scoreBefore + 2 * killConfig.scorePerEnemy, scoreAfter);

					const auto afterSnap = sim.snapshot();
					const EnemySnapshot* afterT0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, afterT0 == nullptr || !afterT0->alive || afterT0->health <= 0);
					const EnemySnapshot* afterT1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, afterT1 == nullptr || !afterT1->alive || afterT1->health <= 0);

					const EnemySnapshot* afterT2 = findEnemy(afterSnap, targets[2].id);
					CHECK_TRUE(caseName, afterT2 != nullptr);
					if (afterT2 != nullptr) {
						CHECK_TRUE(caseName, afterT2->alive);
						CHECK_EQ(caseName, targets[2].health, afterT2->health);
					}
				}
			}
		}
	}

	void checkPiercingRoundsObstacleBlockingAndRounding() {
		const char* caseName = "piercing rounds obstacle blocking and rounding";

		const std::uint32_t seedDeep = findPiercingSeed(RogueliteStrengtheningType::DeepPenetration);
		CHECK_NE(caseName, 0u, seedDeep);
		const std::uint32_t seedAmp = findPiercingSeed(RogueliteStrengtheningType::PenetrationAmplifier);
		CHECK_NE(caseName, 0u, seedAmp);
		if (seedDeep == 0u || seedAmp == 0u) {
			return;
		}

		// 1. Obstacle blocking verification:
		const std::uint32_t obsSeed = findPiercingObstacleSeed();
		CHECK_NE(caseName, 0u, obsSeed);
		if (obsSeed != 0u) {
			GameplayConfig obsConfig = fastConfig();
			obsConfig.randomSeed = obsSeed;
			obsConfig.worldBounds = Rect{ 0.0f, 120.0f, 500.0f, 28.0f };
			obsConfig.playerStartPosition = Vec2{ 0.0f, 120.0f };
			obsConfig.playerSpawnSafeMargin = 8.0f;
			obsConfig.spawnMaxAttemptsPerEnemy = 512;
			obsConfig.enemyHealth = 4;
			obsConfig.shooterHealth = 4;
			obsConfig.maximumWaves = 2;
			Simulation sim(obsConfig);
			std::vector<int> ignored;
			const bool reached = runUntil(sim, 200, true, true, {}, ignored);
			CHECK_TRUE(caseName, reached);
			if (reached) {
				const int coreIdx = findCoreOptionIndex(sim.snapshot(), RogueliteCoreType::PiercingRounds);
				CHECK_TRUE(caseName, coreIdx >= 0);
				if (coreIdx >= 0) {
					const bool tookCore = takeOption(sim, coreIdx);
					CHECK_TRUE(caseName, tookCore);
					if (tookCore) {
						const GameSnapshot snap = sim.snapshot();
						CHECK_TRUE(caseName, !snap.obstacles.empty());
						if (!snap.obstacles.empty()) {
							const Rect obsBounds = snap.obstacles[0].bounds;
							const Vec2 playerCenter = boundsCenter(snap.player.bounds);
							const Vec2 aimTarget{ 450.0f, playerCenter.y };
							CHECK_TRUE(caseName, segmentIntersectsRect(playerCenter, aimTarget, obsBounds));

							const EnemySnapshot* enemyBefore = nullptr;
							const EnemySnapshot* enemyAfter = nullptr;
							int livingBeforeRay = 0;
							for (const auto& enemy : snap.enemies) {
								if (!enemy.alive) {
									continue;
								}
								if (segmentIntersectsRect(playerCenter, aimTarget, enemy.bounds)) {
									if (enemy.bounds.x + enemy.bounds.w <= obsBounds.x) {
										++livingBeforeRay;
										if (enemyBefore == nullptr || enemy.bounds.x < enemyBefore->bounds.x) {
											enemyBefore = &enemy;
										}
									}
									else if (enemy.bounds.x >= obsBounds.x + obsBounds.w) {
										if (enemyAfter == nullptr || enemy.bounds.x < enemyAfter->bounds.x) {
											enemyAfter = &enemy;
										}
									}
								}
							}
							CHECK_EQ(caseName, 1, livingBeforeRay);
							CHECK_TRUE(caseName, enemyBefore != nullptr);
							CHECK_TRUE(caseName, enemyAfter != nullptr);
							if (enemyBefore != nullptr && enemyAfter != nullptr) {
								const EntityId enemyBeforeId = enemyBefore->id;
								const EntityId enemyAfterId = enemyAfter->id;
								const int enemyAfterInitialHp = enemyAfter->health;

								// Verify geometric order along ray: player -> enemyBefore -> obstacle -> enemyAfter
								CHECK_TRUE(caseName, playerCenter.x < enemyBefore->bounds.x);
								CHECK_TRUE(caseName, enemyBefore->bounds.x + enemyBefore->bounds.w <= obsBounds.x);
								CHECK_TRUE(caseName, obsBounds.x + obsBounds.w <= enemyAfter->bounds.x);

								// Scenario 5b: Obstacle between Enemy 1 and Enemy 2
								CHECK_EQ(caseName, 0, playerProjectileCount(sim.snapshot()));
								const auto obs1 = firePiercingShotAndObserve(sim, aimTarget, 100);
								CHECK_TRUE(caseName, obs1.fired);
								CHECK_EQ(caseName, 1, obs1.shotsFired);
								CHECK_TRUE(caseName, obs1.completed);
								CHECK_FALSE(caseName, obs1.budgetExhausted);
								CHECK_EQ(caseName, 1u, obs1.damages.size());
								if (!obs1.damages.empty()) {
									CHECK_EQ(caseName, enemyBeforeId, obs1.damages[0].targetId);
									CHECK_EQ(caseName, 110, obs1.damages[0].value);
								}

								CHECK_EQ(caseName, 1u, obs1.obstacleHits.size());
								if (!obs1.obstacleHits.empty()) {
									CHECK_EQ(caseName, obs1.projectileId, obs1.obstacleHits[0].sourceId);
									CHECK_TRUE(caseName, obs1.obstacleHits[0].position.x >= obsBounds.x);
								}

								const GameSnapshot midSnap = sim.snapshot();
								const EnemySnapshot* midEnemyAfter = findEnemy(midSnap, enemyAfterId);
								CHECK_TRUE(caseName, midEnemyAfter != nullptr);
								if (midEnemyAfter != nullptr) {
									CHECK_EQ(caseName, enemyAfterInitialHp, midEnemyAfter->health);
									CHECK_TRUE(caseName, midEnemyAfter->alive);
								}

								// Scenario 5a: Obstacle before first enemy (enemyBefore is now dead)
								int livingBeforeAgain = 0;
								for (const auto& e : sim.snapshot().enemies) {
									if (e.alive && e.bounds.x + e.bounds.w <= obsBounds.x &&
										segmentIntersectsRect(playerCenter, aimTarget, e.bounds)) {
										++livingBeforeAgain;
									}
								}
								CHECK_EQ(caseName, 0, livingBeforeAgain);

								CHECK_EQ(caseName, 0, playerProjectileCount(sim.snapshot()));
								const auto obs2 = firePiercingShotAndObserve(sim, aimTarget, 100);
								CHECK_TRUE(caseName, obs2.fired);
								CHECK_EQ(caseName, 1, obs2.shotsFired);
								CHECK_TRUE(caseName, obs2.completed);
								CHECK_FALSE(caseName, obs2.budgetExhausted);
								CHECK_TRUE(caseName, obs2.damages.empty());
								CHECK_TRUE(caseName, obs2.hits.empty());

								CHECK_EQ(caseName, 1u, obs2.obstacleHits.size());
								if (!obs2.obstacleHits.empty()) {
									CHECK_EQ(caseName, obs2.projectileId, obs2.obstacleHits[0].sourceId);
									CHECK_TRUE(caseName, obs2.obstacleHits[0].position.x >= obsBounds.x);
								}

								const GameSnapshot endSnap = sim.snapshot();
								const EnemySnapshot* endEnemyAfter = findEnemy(endSnap, enemyAfterId);
								CHECK_TRUE(caseName, endEnemyAfter != nullptr);
								if (endEnemyAfter != nullptr) {
									CHECK_EQ(caseName, enemyAfterInitialHp, endEnemyAfter->health);
									CHECK_TRUE(caseName, endEnemyAfter->alive);
								}
							}
						}
					}
				}
			}
		}

		auto getSortedTargets = [](const Simulation& sim) {
			std::vector<EnemySnapshot> targets;
			for (const auto& enemy : sim.snapshot().enemies) {
				if (enemy.alive) {
					targets.push_back(enemy);
				}
			}
			std::sort(targets.begin(), targets.end(),
				[](const EnemySnapshot& left, const EnemySnapshot& right) {
					return left.bounds.x < right.bounds.x;
				});
			return targets;
		};

		// 2. Final damage rounding verification with base damage = 11:
		{
			GameplayConfig roundConfig = piercingConfig(500, 2, seedDeep);
			roundConfig.playerProjectileDamage = 11;
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(roundConfig);
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 2u);
				if (targets.size() >= 2u) {
					const Vec2 aim = boundsCenter(targets.back().bounds);
					const auto obs = firePiercingShotAndObserve(sim, aim, 120);
					CHECK_TRUE(caseName, obs.fired);
					CHECK_EQ(caseName, 1, obs.shotsFired);
					CHECK_TRUE(caseName, obs.completed);
					CHECK_FALSE(caseName, obs.budgetExhausted);

					CHECK_EQ(caseName, 2u, obs.hits.size());
					if (obs.hits.size() == 2u) {
						CHECK_EQ(caseName, 12, obs.hits[0].value);
						CHECK_EQ(caseName, 7, obs.hits[1].value);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[0].sourceId);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[1].sourceId);
					}
					const GameSnapshot afterSnap = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 12, t0->health);
					}
					const EnemySnapshot* t1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, t1 != nullptr);
					if (t1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health - 7, t1->health);
					}
				}
			}
		}

		// Amplified rounding: 12 and 9
		{
			GameplayConfig ampRoundConfig = piercingConfig(500, 3, seedAmp);
			ampRoundConfig.playerProjectileDamage = 11;
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(ampRoundConfig);
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::PenetrationAmplifierOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 2u);
				if (targets.size() >= 2u) {
					const Vec2 aim = boundsCenter(targets.back().bounds);
					const auto obs = firePiercingShotAndObserve(sim, aim, 120);
					CHECK_TRUE(caseName, obs.fired);
					CHECK_EQ(caseName, 1, obs.shotsFired);
					CHECK_TRUE(caseName, obs.completed);
					CHECK_FALSE(caseName, obs.budgetExhausted);

					CHECK_EQ(caseName, 2u, obs.hits.size());
					if (obs.hits.size() == 2u) {
						CHECK_EQ(caseName, 12, obs.hits[0].value);
						CHECK_EQ(caseName, 9, obs.hits[1].value);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[0].sourceId);
						CHECK_EQ(caseName, obs.projectileId, obs.hits[1].sourceId);
					}
					const GameSnapshot afterSnap = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(afterSnap, targets[0].id);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 12, t0->health);
					}
					const EnemySnapshot* t1 = findEnemy(afterSnap, targets[1].id);
					CHECK_TRUE(caseName, t1 != nullptr);
					if (t1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health - 9, t1->health);
					}
				}
			}
		}
	}

	void checkPiercingRoundsPauseAndResetCleanups() {
		const char* caseName = "piercing rounds pause and reset cleanups";

		const std::uint32_t seedDeep = findPiercingSeed(RogueliteStrengtheningType::DeepPenetration);
		CHECK_NE(caseName, 0u, seedDeep);
		if (seedDeep == 0u) {
			return;
		}

		auto getSortedTargets = [](const Simulation& sim) {
			std::vector<EnemySnapshot> targets;
			for (const auto& enemy : sim.snapshot().enemies) {
				if (enemy.alive) {
					targets.push_back(enemy);
				}
			}
			std::sort(targets.begin(), targets.end(),
				[](const EnemySnapshot& left, const EnemySnapshot& right) {
					return left.bounds.x < right.bounds.x;
				});
			return targets;
		};

		// 1. In-flight pause after first hit:
		{
			GameplayConfig pauseConfig = piercingConfig(5000, 2, seedDeep);
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(pauseConfig);
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 3u);
				if (targets.size() >= 3u) {
					CHECK_EQ(caseName, 0, playerProjectileCount(sim.snapshot()));
					const Vec2 aim = boundsCenter(targets.back().bounds);

					bool fired = false;
					for (int step = 0; step < 60 && !fired; ++step) {
						InputCommand fireCmd{};
						fireCmd.aimPosition = aim;
						fireCmd.fireHeld = true;
						sim.step(fireCmd, fixedStep);
						for (const auto& ev : sim.consumeEvents()) {
							if (ev.type == GameEventType::PlayerShot) {
								fired = true;
							}
						}
					}
					CHECK_TRUE(caseName, fired);

					bool hitTarget0 = false;
					EntityId bulletId = invalidEntityId;
					for (int step = 0; step < 120; ++step) {
						InputCommand cmd{};
						cmd.aimPosition = aim;
						cmd.fireHeld = false;
						sim.step(cmd, fixedStep);
						for (const auto& ev : sim.consumeEvents()) {
							if (ev.type == GameEventType::ProjectileHit &&
								ev.sourceKind == GameEntityKind::Projectile &&
								ev.targetKind == GameEntityKind::Enemy &&
								ev.targetId == targets[0].id) {
								hitTarget0 = true;
								bulletId = ev.sourceId;
							}
						}
						if (hitTarget0) {
							break;
						}
					}
					CHECK_TRUE(caseName, hitTarget0);
					CHECK_NE(caseName, static_cast<int>(invalidEntityId), static_cast<int>(bulletId));

					const GameSnapshot postHit0Snap = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(postHit0Snap, targets[0].id);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 110, t0->health);
					}
					const EnemySnapshot* t1 = findEnemy(postHit0Snap, targets[1].id);
					CHECK_TRUE(caseName, t1 != nullptr);
					if (t1 != nullptr) {
						CHECK_EQ(caseName, targets[1].health, t1->health);
					}
					CHECK_EQ(caseName, 1, playerProjectileCount(postHit0Snap));

					const ProjectileSnapshot* playerBullet = nullptr;
					for (const auto& p : postHit0Snap.projectiles) {
						if (p.faction == ProjectileFaction::Player) {
							playerBullet = &p;
							break;
						}
					}
					CHECK_TRUE(caseName, playerBullet != nullptr);
					if (playerBullet != nullptr) {
						const Rect bulletBeforePause = playerBullet->bounds;

						InputCommand pauseCmd{};
						pauseCmd.pausePressed = true;
						sim.step(pauseCmd, fixedStep);
						CHECK_EQ(caseName, static_cast<int>(GameState::Paused), static_cast<int>(sim.state()));

						for (int step = 0; step < 30; ++step) {
							sim.step(InputCommand{}, fixedStep);
							const auto events = sim.consumeEvents();
							for (const auto& ev : events) {
								CHECK_NE(caseName, static_cast<int>(GameEventType::ProjectileHit), static_cast<int>(ev.type));
								CHECK_NE(caseName, static_cast<int>(GameEventType::DamageApplied), static_cast<int>(ev.type));
							}
						}

						const GameSnapshot pausedSnap = sim.snapshot();
						CHECK_EQ(caseName, static_cast<int>(GameState::Paused), static_cast<int>(pausedSnap.state));
						CHECK_EQ(caseName, 1, playerProjectileCount(pausedSnap));

						const ProjectileSnapshot* pausedBullet = nullptr;
						for (const auto& p : pausedSnap.projectiles) {
							if (p.faction == ProjectileFaction::Player) {
								pausedBullet = &p;
								break;
							}
						}
						CHECK_TRUE(caseName, pausedBullet != nullptr);
						if (pausedBullet != nullptr) {
							CHECK_NEAR(caseName, bulletBeforePause.x, pausedBullet->bounds.x);
							CHECK_NEAR(caseName, bulletBeforePause.y, pausedBullet->bounds.y);
						}

						const EnemySnapshot* pausedT0 = findEnemy(pausedSnap, targets[0].id);
						CHECK_TRUE(caseName, pausedT0 != nullptr);
						if (pausedT0 != nullptr) {
							CHECK_EQ(caseName, targets[0].health - 110, pausedT0->health);
						}
						const EnemySnapshot* pausedT1 = findEnemy(pausedSnap, targets[1].id);
						CHECK_TRUE(caseName, pausedT1 != nullptr);
						if (pausedT1 != nullptr) {
							CHECK_EQ(caseName, targets[1].health, pausedT1->health);
						}

						sim.step(pauseCmd, fixedStep);
						CHECK_EQ(caseName, static_cast<int>(GameState::Playing), static_cast<int>(sim.state()));

						std::vector<GameEvent> postResumeEnemyHits;
						for (int step = 0; step < 120; ++step) {
							InputCommand flyCmd{};
							flyCmd.aimPosition = aim;
							flyCmd.fireHeld = false;
							sim.step(flyCmd, fixedStep);
							for (const auto& ev : sim.consumeEvents()) {
								if (ev.type == GameEventType::ProjectileHit &&
									ev.sourceKind == GameEntityKind::Projectile &&
									ev.targetKind == GameEntityKind::Enemy) {
									postResumeEnemyHits.push_back(ev);
								}
							}
							if (playerProjectileCount(sim.snapshot()) == 0) {
								break;
							}
						}
						CHECK_EQ(caseName, 1u, postResumeEnemyHits.size());
						if (!postResumeEnemyHits.empty()) {
							CHECK_EQ(caseName, targets[1].id, postResumeEnemyHits[0].targetId);
							CHECK_EQ(caseName, 60, postResumeEnemyHits[0].value);
							CHECK_EQ(caseName, bulletId, postResumeEnemyHits[0].sourceId);
						}

						const GameSnapshot endSnap = sim.snapshot();
						const EnemySnapshot* endT0 = findEnemy(endSnap, targets[0].id);
						CHECK_TRUE(caseName, endT0 != nullptr);
						if (endT0 != nullptr) {
							CHECK_EQ(caseName, targets[0].health - 110, endT0->health);
						}
						const EnemySnapshot* endT1 = findEnemy(endSnap, targets[1].id);
						CHECK_TRUE(caseName, endT1 != nullptr);
						if (endT1 != nullptr) {
							CHECK_EQ(caseName, targets[1].health - 60, endT1->health);
						}
						const EnemySnapshot* endT2 = findEnemy(endSnap, targets[2].id);
						CHECK_TRUE(caseName, endT2 != nullptr);
						if (endT2 != nullptr) {
							CHECK_TRUE(caseName, endT2->alive);
							CHECK_EQ(caseName, targets[2].health, endT2->health);
						}
					}
				}
			}
		}

		// 2. Wave boundary and Simulation::reset() cleanups
		{
			std::vector<GameEvent> ignoredEvents;
			Simulation sim(piercingConfig(10, 3, seedDeep));
			const bool ready = preparePiercingCombat(sim, PiercingBuildKind::CoreOnly, ignoredEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				std::vector<int> ignored;
				const bool reachedPanel = runUntil(sim, maximumFrameBudget, true, true, {}, ignored);
				CHECK_TRUE(caseName, reachedPanel);
				CHECK_EQ(caseName, static_cast<int>(GameState::UpgradeSelection), static_cast<int>(sim.state()));

				const GameSnapshot panelSnap = sim.snapshot();
				CHECK_TRUE(caseName, panelSnap.projectiles.empty());

				const int cardIdx = findStrengtheningOptionIndex(panelSnap, RogueliteStrengtheningType::DeepPenetration);
				CHECK_TRUE(caseName, cardIdx >= 0);
				if (cardIdx >= 0) {
					const auto& opt = panelSnap.rogueliteOptions[cardIdx];
					CHECK_EQ(caseName, static_cast<int>(RogueliteOptionKind::Strengthening), static_cast<int>(opt.kind));
					CHECK_EQ(caseName, static_cast<int>(RogueliteStrengtheningType::DeepPenetration), static_cast<int>(opt.strengthening));
					CHECK_EQ(caseName, 0, opt.currentLevel);
					CHECK_EQ(caseName, 1, opt.maximumLevel);

					const bool waveStarted = takeOption(sim, cardIdx);
					CHECK_TRUE(caseName, waveStarted);
					CHECK_EQ(caseName, static_cast<int>(GameState::Playing), static_cast<int>(sim.state()));

					const GameSnapshot wave3Snap = sim.snapshot();
					CHECK_TRUE(caseName, wave3Snap.rogueliteStats.piercingRounds.enabled);
					CHECK_EQ(caseName, 2, wave3Snap.rogueliteStats.piercingRounds.maximumExtraTargets);
					CHECK_TRUE(caseName, wave3Snap.projectiles.empty());

					// Fire a real player projectile into flight to establish an active bullet before reset
					InputCommand fireCmd{};
					fireCmd.aimPosition = Vec2{ 400.0f, 650.0f };
					fireCmd.fireHeld = true;
					sim.step(fireCmd, fixedStep);
					sim.consumeEvents();
					const GameSnapshot flightSnap = sim.snapshot();
					CHECK_TRUE(caseName, playerProjectileCount(flightSnap) > 0);

					sim.reset();
					const GameSnapshot resetSnap = sim.snapshot();
					CHECK_TRUE(caseName, resetSnap.projectiles.empty());
					CHECK_EQ(caseName, 0, playerProjectileCount(resetSnap));
					CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::None), static_cast<int>(resetSnap.selectedCore));
					CHECK_FALSE(caseName, resetSnap.rogueliteStats.piercingRounds.enabled);
					CHECK_EQ(caseName, 0, resetSnap.rogueliteStats.piercingRounds.maximumExtraTargets);
				}
			}
		}
	}

	// ===== 2B Arc Link Exclusive Cards & Combos Support =====

	enum class ArcBuildKind {
		CoreOnly,                 // A: ArcLink only, no exclusive strengthenings
		ExtendedCircuitOnly,      // B: ArcLink + ExtendedCircuit (no ConcentratedDischarge)
		ConcentratedDischargeOnly,// C: ArcLink + ConcentratedDischarge (no ExtendedCircuit)
		ExtendedThenConcentrated, // D1: ExtendedCircuit first, then ConcentratedDischarge
		ConcentratedThenExtended  // D2: ConcentratedDischarge first, then ExtendedCircuit
	};

	GameplayConfig arcConfig(int health, int maxWaves, std::uint32_t seed = loopSeed,
		float startX = 0.0f, float arenaWidth = 140.0f) {
		GameplayConfig config = fastConfig();
		config.randomSeed = seed;
		config.worldBounds = Rect{ 0.0f, 650.0f, arenaWidth, 16.0f };
		config.playerStartPosition = Vec2{ startX, 650.0f };
		config.playerSpawnSafeMargin = 8.0f;
		config.spawnMaxAttemptsPerEnemy = 512;
		config.enemyHealth = health;
		config.shooterHealth = health;
		config.fireInterval = 0.5f;
		config.maximumWaves = maxWaves;
		return config;
	}

	std::uint32_t findArcSeed(RogueliteStrengtheningType firstExclusiveWanted) {
		for (int candidate = 0; candidate < strengtheningSeedCount; ++candidate) {
			const std::uint32_t seed = strengtheningSeed(candidate);
			GameplayConfig config = arcConfig(10, 3, seed);
			Simulation sim(config);
			std::vector<int> ignored;
			if (!runUntil(sim, maximumFrameBudget, true, true, {}, ignored)) {
				continue;
			}
			const int coreIdx = findCoreOptionIndex(sim.snapshot(), RogueliteCoreType::ArcLink);
			if (coreIdx < 0 || !takeOption(sim, coreIdx)) {
				continue;
			}
			if (!runUntil(sim, maximumFrameBudget, true, true, {}, ignored)) {
				continue;
			}
			const int cardIdx = findStrengtheningOptionIndex(sim.snapshot(), firstExclusiveWanted);
			if (cardIdx >= 0) {
				return seed;
			}
		}
		return 0u;
	}

	bool prepareArcCombat(
		Simulation& simulation,
		ArcBuildKind kind,
		std::vector<GameEvent>& selectionEvents) {

		std::vector<int> ignored;
		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
			return false;
		}
		const GameSnapshot coreOffered = simulation.snapshot();
		const int coreIdx = findCoreOptionIndex(coreOffered, RogueliteCoreType::ArcLink);
		if (coreIdx < 0) {
			return false;
		}
		const std::size_t eventsBeforeCore = selectionEvents.size();
		if (!applyOption(simulation, coreIdx, selectionEvents)) {
			return false;
		}
		bool coreEventFound = false;
		for (std::size_t i = eventsBeforeCore; i < selectionEvents.size(); ++i) {
			const auto& ev = selectionEvents[i];
			if (ev.type == GameEventType::CoreSelected &&
				ev.value == static_cast<int>(RogueliteCoreType::ArcLink) &&
				ev.targetId == static_cast<EntityId>(coreIdx + 1)) {
				coreEventFound = true;
				break;
			}
		}
		if (!coreEventFound) {
			return false;
		}
		if (kind == ArcBuildKind::CoreOnly) {
			return simulation.state() == GameState::Playing;
		}

		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
			return false;
		}
		const GameSnapshot firstStrengthening = simulation.snapshot();
		const RogueliteStrengtheningType wanted1 =
			(kind == ArcBuildKind::ExtendedCircuitOnly || kind == ArcBuildKind::ExtendedThenConcentrated)
				? RogueliteStrengtheningType::ExtendedCircuit
				: RogueliteStrengtheningType::ConcentratedDischarge;
		const int cardIdx1 = findStrengtheningOptionIndex(firstStrengthening, wanted1);
		if (cardIdx1 < 0) {
			return false;
		}
		const std::size_t eventsBefore1 = selectionEvents.size();
		if (!applyOption(simulation, cardIdx1, selectionEvents)) {
			return false;
		}
		bool eventFound1 = false;
		for (std::size_t i = eventsBefore1; i < selectionEvents.size(); ++i) {
			const auto& ev = selectionEvents[i];
			if (ev.type == GameEventType::StrengtheningSelected &&
				ev.value == static_cast<int>(wanted1) &&
				ev.targetId == static_cast<EntityId>(cardIdx1 + 1)) {
				eventFound1 = true;
				break;
			}
		}
		if (!eventFound1) {
			return false;
		}
		if (kind == ArcBuildKind::ExtendedCircuitOnly || kind == ArcBuildKind::ConcentratedDischargeOnly) {
			return simulation.state() == GameState::Playing;
		}

		if (!runUntil(simulation, maximumFrameBudget, true, true, {}, ignored)) {
			return false;
		}
		const GameSnapshot secondStrengthening = simulation.snapshot();
		const RogueliteStrengtheningType wanted2 =
			(kind == ArcBuildKind::ExtendedThenConcentrated)
				? RogueliteStrengtheningType::ConcentratedDischarge
				: RogueliteStrengtheningType::ExtendedCircuit;
		const int cardIdx2 = findStrengtheningOptionIndex(secondStrengthening, wanted2);
		if (cardIdx2 < 0) {
			return false;
		}
		const std::size_t eventsBefore2 = selectionEvents.size();
		if (!applyOption(simulation, cardIdx2, selectionEvents)) {
			return false;
		}
		bool eventFound2 = false;
		for (std::size_t i = eventsBefore2; i < selectionEvents.size(); ++i) {
			const auto& ev = selectionEvents[i];
			if (ev.type == GameEventType::StrengtheningSelected &&
				ev.value == static_cast<int>(wanted2) &&
				ev.targetId == static_cast<EntityId>(cardIdx2 + 1)) {
				eventFound2 = true;
				break;
			}
		}
		if (!eventFound2) {
			return false;
		}
		return simulation.state() == GameState::Playing;
	}

	const EnemySnapshot* findUnblockedArcTarget(
		const GameSnapshot& snap,
		EntityId excludeTargetId = invalidEntityId) {

		const Vec2 playerCenter = boundsCenter(snap.player.bounds);
		std::vector<const EnemySnapshot*> living;
		for (const auto& e : snap.enemies) {
			if (e.alive && e.id != excludeTargetId) {
				living.push_back(&e);
			}
		}
		std::sort(living.begin(), living.end(), [&playerCenter](const EnemySnapshot* a, const EnemySnapshot* b) {
			const Vec2 ca = boundsCenter(a->bounds);
			const Vec2 cb = boundsCenter(b->bounds);
			const float da = (ca.x - playerCenter.x) * (ca.x - playerCenter.x) + (ca.y - playerCenter.y) * (ca.y - playerCenter.y);
			const float db = (cb.x - playerCenter.x) * (cb.x - playerCenter.x) + (cb.y - playerCenter.y) * (cb.y - playerCenter.y);
			return da < db;
		});

		for (const auto* enemy : living) {
			const Vec2 targetCenter = boundsCenter(enemy->bounds);
			bool blocked = false;
			for (const auto& other : snap.enemies) {
				if (!other.alive || other.id == enemy->id) {
					continue;
				}
				const Rect inflated = inflateRect(other.bounds, 2.0f);
				if (segmentIntersectsRect(playerCenter, targetCenter, inflated)) {
					blocked = true;
					break;
				}
			}
			if (!blocked) {
				for (const auto& obs : snap.obstacles) {
					if (segmentIntersectsRect(playerCenter, targetCenter, obs.bounds)) {
						blocked = true;
						break;
					}
				}
			}
			if (!blocked) {
				return enemy;
			}
		}
		return nullptr;
	}

	struct ArcShotObservation {
		bool fired = false;
		bool completed = false;
		bool budgetExhausted = false;
		int shotsFired = 0;
		int stepsObserved = 0;
		EntityId projectileId = invalidEntityId;
		Rect initialProjectileBounds{};
		Rect lastProjectileBounds{};
		bool projectileSeen = false;
		std::vector<GameEvent> allHits;
		std::vector<GameEvent> shots;
		std::vector<GameEvent> directHits;
		std::vector<GameEvent> directDamages;
		std::vector<GameEvent> allDamages;
		std::vector<GameEvent> arcDamages;
		std::vector<GameEvent> deaths;
		std::vector<PresentationEvent> presentationEvents;
		std::vector<PresentationEvent> arcDischarges;
	};

	ArcShotObservation fireArcShotAndObserve(
		Simulation& simulation,
		Vec2 aimTarget,
		int maxFlightSteps = 120) {

		ArcShotObservation obs{};
		if (playerProjectileCount(simulation.snapshot()) != 0) {
			return obs;
		}

		// Establish clean observation window boundary:
		// Events emitted prior to this shot (e.g. during wave progression, card choices,
		// and intermission in runUntil / applyOption) belong strictly to the preparation phase.
		// Consume and discard residual game and presentation events before stepping the simulation,
		// ensuring that this observation window captures strictly events from this specific shot.
		simulation.consumeEvents();
		simulation.consumePresentationEvents();

		auto processEvents = [&obs](const std::vector<GameEvent>& events,
			const std::vector<PresentationEvent>& presentations) {
			std::vector<GameEvent> stepDamages;
			std::vector<bool> stepDamageUsed;
			std::vector<GameEvent> stepConfirmedHits;

			for (const auto& ev : events) {
				if (ev.type == GameEventType::PlayerShot) {
					obs.fired = true;
					++obs.shotsFired;
					obs.shots.push_back(ev);
				}
				else if (ev.type == GameEventType::DamageApplied &&
					ev.targetKind == GameEntityKind::Enemy) {
					obs.allDamages.push_back(ev);
					stepDamages.push_back(ev);
					stepDamageUsed.push_back(false);
				}
				else if (ev.type == GameEventType::ProjectileHit) {
					obs.allHits.push_back(ev);
					if (ev.sourceKind == GameEntityKind::Projectile &&
						ev.targetKind == GameEntityKind::Enemy) {
						if (obs.projectileId == invalidEntityId) {
							obs.projectileId = ev.sourceId;
						}
						if (ev.sourceId == obs.projectileId) {
							obs.directHits.push_back(ev);
							stepConfirmedHits.push_back(ev);
						}
					}
				}
				else if (ev.type == GameEventType::ArcDamaged &&
					ev.targetKind == GameEntityKind::Enemy) {
					obs.arcDamages.push_back(ev);
				}
				else if (ev.type == GameEventType::EntityDied &&
					ev.sourceKind == GameEntityKind::Enemy) {
					obs.deaths.push_back(ev);
				}
			}

			for (const auto& hit : stepConfirmedHits) {
				for (std::size_t i = 0; i < stepDamages.size(); ++i) {
					if (!stepDamageUsed[i] &&
						stepDamages[i].targetId == hit.targetId &&
						stepDamages[i].value == hit.value) {
						stepDamageUsed[i] = true;
						obs.directDamages.push_back(stepDamages[i]);
						break;
					}
				}
			}

			for (const auto& pev : presentations) {
				obs.presentationEvents.push_back(pev);
				if (pev.type == PresentationEventType::ArcDischarged) {
					obs.arcDischarges.push_back(pev);
				}
			}
		};

		for (int step = 0; step < 120 && !obs.fired; ++step) {
			InputCommand cmd{};
			cmd.aimPosition = aimTarget;
			cmd.fireHeld = true;
			simulation.step(cmd, fixedStep);
			processEvents(simulation.consumeEvents(), simulation.consumePresentationEvents());
		}

		if (!obs.fired) {
			return obs;
		}

		for (const auto& p : simulation.snapshot().projectiles) {
			if (p.faction == ProjectileFaction::Player) {
				obs.initialProjectileBounds = p.bounds;
				obs.lastProjectileBounds = p.bounds;
				obs.projectileSeen = true;
				break;
			}
		}

		for (int step = 0; step < maxFlightSteps; ++step) {
			++obs.stepsObserved;
			for (const auto& p : simulation.snapshot().projectiles) {
				if (p.faction == ProjectileFaction::Player) {
					obs.lastProjectileBounds = p.bounds;
					break;
				}
			}
			if (playerProjectileCount(simulation.snapshot()) == 0) {
				obs.completed = true;
				break;
			}
			InputCommand cmd{};
			cmd.aimPosition = aimTarget;
			cmd.fireHeld = false;
			simulation.step(cmd, fixedStep);
			processEvents(simulation.consumeEvents(), simulation.consumePresentationEvents());
		}

		if (!obs.completed && playerProjectileCount(simulation.snapshot()) == 0) {
			obs.completed = true;
		}
		if (!obs.completed) {
			obs.budgetExhausted = true;
		}

		return obs;
	}

	std::vector<EnemySnapshot> getSortedArcTargets(const Simulation& sim) {
		std::vector<EnemySnapshot> targets;
		for (const auto& enemy : sim.snapshot().enemies) {
			if (enemy.alive) {
				targets.push_back(enemy);
			}
		}
		std::sort(targets.begin(), targets.end(),
			[](const EnemySnapshot& left, const EnemySnapshot& right) {
				return left.bounds.x < right.bounds.x;
			});
		return targets;
	}

	void checkArcLinkBuildVariantsAndCatalogConsistency() {
		const char* caseName = "arc link build variants and catalog consistency";

		// 1. Catalog consistency
		const auto& extDef = rogueliteStrengtheningDefinitionFor(RogueliteStrengtheningType::ExtendedCircuit);
		CHECK_EQ(caseName, static_cast<int>(RogueliteStrengtheningType::ExtendedCircuit), static_cast<int>(extDef.type));
		CHECK_EQ(caseName, static_cast<int>(RogueliteCategory::Exclusive), static_cast<int>(extDef.category));
		CHECK_TRUE(caseName, extDef.exclusive);
		CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::ArcLink), static_cast<int>(extDef.attributedCore));
		CHECK_EQ(caseName, 1, extDef.maximumLevel);
		CHECK_TRUE(caseName, extDef.chineseName[0] != '\0');
		CHECK_TRUE(caseName, extDef.englishName[0] != '\0');
		CHECK_TRUE(caseName, extDef.chineseDescription[0] != '\0');
		CHECK_TRUE(caseName, extDef.englishDescription[0] != '\0');

		const auto& concDef = rogueliteStrengtheningDefinitionFor(RogueliteStrengtheningType::ConcentratedDischarge);
		CHECK_EQ(caseName, static_cast<int>(RogueliteStrengtheningType::ConcentratedDischarge), static_cast<int>(concDef.type));
		CHECK_EQ(caseName, static_cast<int>(RogueliteCategory::Exclusive), static_cast<int>(concDef.category));
		CHECK_TRUE(caseName, concDef.exclusive);
		CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::ArcLink), static_cast<int>(concDef.attributedCore));
		CHECK_EQ(caseName, 1, concDef.maximumLevel);
		CHECK_TRUE(caseName, concDef.chineseName[0] != '\0');
		CHECK_TRUE(caseName, concDef.englishName[0] != '\0');
		CHECK_TRUE(caseName, concDef.chineseDescription[0] != '\0');
		CHECK_TRUE(caseName, concDef.englishDescription[0] != '\0');

		const auto& coreDef = rogueliteCoreDefinitionFor(RogueliteCoreType::ArcLink);
		CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::ArcLink), static_cast<int>(coreDef.type));
		CHECK_TRUE(caseName, coreDef.chineseName[0] != '\0');
		CHECK_TRUE(caseName, coreDef.englishName[0] != '\0');

		const std::uint32_t seedExt = findArcSeed(RogueliteStrengtheningType::ExtendedCircuit);
		CHECK_NE(caseName, 0u, seedExt);
		const std::uint32_t seedConc = findArcSeed(RogueliteStrengtheningType::ConcentratedDischarge);
		CHECK_NE(caseName, 0u, seedConc);
		if (seedExt == 0u || seedConc == 0u) {
			return;
		}

		// 2. Build A (CoreOnly)
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 2, seedExt));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = sim.snapshot();
				CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::ArcLink), static_cast<int>(snap.selectedCore));
				CHECK_TRUE(caseName, snap.rogueliteStats.arcLink.enabled);
				CHECK_NEAR(caseName, RogueliteTuning::arcLinkPrimaryTargetMultiplier, snap.rogueliteStats.arcLink.primaryTargetMultiplier);
				CHECK_EQ(caseName, RogueliteTuning::arcLinkMaximumChainTargets, snap.rogueliteStats.arcLink.maximumChainTargets);
				CHECK_NEAR(caseName, RogueliteTuning::arcLinkChainMultiplier, snap.rogueliteStats.arcLink.chainMultiplier);
				CHECK_NEAR(caseName, RogueliteTuning::arcLinkChainRadiusPixels, snap.rogueliteStats.arcLink.chainRadiusPixels);
				CHECK_EQ(caseName, RogueliteTuning::arcLinkHitsPerDischarge, snap.rogueliteStats.arcLink.hitsPerDischarge);
				CHECK_FALSE(caseName, snap.rogueliteStats.focusFire.enabled);
				CHECK_FALSE(caseName, snap.rogueliteStats.piercingRounds.enabled);
			}
		}

		// 3. Build B (ExtendedCircuitOnly)
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 3, seedExt));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::ExtendedCircuitOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = sim.snapshot();
				CHECK_TRUE(caseName, snap.rogueliteStats.arcLink.enabled);
				CHECK_EQ(caseName, RogueliteTuning::extendedCircuitMaximumChainTargets, snap.rogueliteStats.arcLink.maximumChainTargets);
				CHECK_NEAR(caseName, RogueliteTuning::arcLinkPrimaryTargetMultiplier, snap.rogueliteStats.arcLink.primaryTargetMultiplier);
			}
		}

		// 4. Build C (ConcentratedDischargeOnly)
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 3, seedConc));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::ConcentratedDischargeOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const GameSnapshot snap = sim.snapshot();
				CHECK_TRUE(caseName, snap.rogueliteStats.arcLink.enabled);
				CHECK_EQ(caseName, RogueliteTuning::arcLinkMaximumChainTargets, snap.rogueliteStats.arcLink.maximumChainTargets);
				CHECK_NEAR(caseName, RogueliteTuning::concentratedDischargePrimaryTargetMultiplier, snap.rogueliteStats.arcLink.primaryTargetMultiplier);
			}
		}

		// 5. Build D1 (ExtendedThenConcentrated) & Build D2 (ConcentratedThenExtended) dual-order parameter equivalence
		GameSnapshot snapD1{};
		GameSnapshot snapD2{};
		bool readyD1 = false;
		bool readyD2 = false;
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 4, seedExt));
			readyD1 = prepareArcCombat(sim, ArcBuildKind::ExtendedThenConcentrated, selEvents);
			CHECK_TRUE(caseName, readyD1);
			if (readyD1) {
				snapD1 = sim.snapshot();
				CHECK_TRUE(caseName, snapD1.rogueliteStats.arcLink.enabled);
				CHECK_EQ(caseName, RogueliteTuning::extendedCircuitMaximumChainTargets, snapD1.rogueliteStats.arcLink.maximumChainTargets);
				CHECK_NEAR(caseName, RogueliteTuning::concentratedDischargePrimaryTargetMultiplier, snapD1.rogueliteStats.arcLink.primaryTargetMultiplier);
			}
		}
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 4, seedConc));
			readyD2 = prepareArcCombat(sim, ArcBuildKind::ConcentratedThenExtended, selEvents);
			CHECK_TRUE(caseName, readyD2);
			if (readyD2) {
				snapD2 = sim.snapshot();
				CHECK_TRUE(caseName, snapD2.rogueliteStats.arcLink.enabled);
				CHECK_EQ(caseName, RogueliteTuning::extendedCircuitMaximumChainTargets, snapD2.rogueliteStats.arcLink.maximumChainTargets);
				CHECK_NEAR(caseName, RogueliteTuning::concentratedDischargePrimaryTargetMultiplier, snapD2.rogueliteStats.arcLink.primaryTargetMultiplier);
			}
		}

		if (readyD1 && readyD2) {
			CHECK_EQ(caseName, snapD1.rogueliteStats.arcLink.enabled, snapD2.rogueliteStats.arcLink.enabled);
			CHECK_NEAR(caseName, snapD1.rogueliteStats.arcLink.primaryTargetMultiplier, snapD2.rogueliteStats.arcLink.primaryTargetMultiplier);
			CHECK_EQ(caseName, snapD1.rogueliteStats.arcLink.maximumChainTargets, snapD2.rogueliteStats.arcLink.maximumChainTargets);
			CHECK_NEAR(caseName, snapD1.rogueliteStats.arcLink.chainMultiplier, snapD2.rogueliteStats.arcLink.chainMultiplier);
			CHECK_NEAR(caseName, snapD1.rogueliteStats.arcLink.chainRadiusPixels, snapD2.rogueliteStats.arcLink.chainRadiusPixels);
			CHECK_EQ(caseName, snapD1.rogueliteStats.arcLink.hitsPerDischarge, snapD2.rogueliteStats.arcLink.hitsPerDischarge);
		}
	}

	void checkArcLinkChargeCyclesAndSwitchTarget() {
		const char* caseName = "arc link charge cycles and switch target";

		const std::uint32_t seedExt = findArcSeed(RogueliteStrengtheningType::ExtendedCircuit);
		CHECK_NE(caseName, 0u, seedExt);
		if (seedExt == 0u) {
			return;
		}

		std::vector<GameEvent> selEvents;
		GameplayConfig switchConfig = arcConfig(5000, 2, seedExt);
		// Provide vertical space and clear area so targets can be switched without collinear blocking
		switchConfig.worldBounds = Rect{ 0.0f, 600.0f, 260.0f, 80.0f };
		switchConfig.playerStartPosition = Vec2{ 0.0f, 640.0f };
		Simulation sim(switchConfig);
		const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
		CHECK_TRUE(caseName, ready);
		if (!ready) {
			return;
		}

		const GameSnapshot initSnap = sim.snapshot();
		CHECK_EQ(caseName, 0, initSnap.arcCharge);
		CHECK_EQ(caseName, RogueliteTuning::arcLinkHitsPerDischarge, initSnap.arcChargeCapacity);

		const EnemySnapshot* target0 = findUnblockedArcTarget(initSnap);
		CHECK_TRUE(caseName, target0 != nullptr);
		if (target0 == nullptr) {
			return;
		}
		const EntityId target0Id = target0->id;
		const Vec2 aim0 = boundsCenter(target0->bounds);

		// Cycle 1: 3 hits on target0 (charge 0 -> 1 -> 2 -> discharge to 0)
		const auto obs1 = fireArcShotAndObserve(sim, aim0, 120);
		CHECK_TRUE(caseName, obs1.fired);
		CHECK_EQ(caseName, 1, obs1.shotsFired);
		CHECK_TRUE(caseName, obs1.completed);
		CHECK_FALSE(caseName, obs1.budgetExhausted);
		CHECK_TRUE(caseName, !obs1.directHits.empty());
		if (obs1.directHits.empty()) return;
		CHECK_EQ(caseName, target0Id, obs1.directHits[0].targetId);
		CHECK_EQ(caseName, 100, obs1.directHits[0].value);
		CHECK_TRUE(caseName, obs1.arcDamages.empty());
		CHECK_TRUE(caseName, obs1.arcDischarges.empty());
		CHECK_EQ(caseName, 1, sim.snapshot().arcCharge);

		const auto obs2 = fireArcShotAndObserve(sim, aim0, 120);
		CHECK_TRUE(caseName, obs2.fired);
		CHECK_EQ(caseName, 1, obs2.shotsFired);
		CHECK_TRUE(caseName, obs2.completed);
		CHECK_FALSE(caseName, obs2.budgetExhausted);
		CHECK_TRUE(caseName, !obs2.directHits.empty());
		if (obs2.directHits.empty()) return;
		CHECK_EQ(caseName, target0Id, obs2.directHits[0].targetId);
		CHECK_EQ(caseName, 100, obs2.directHits[0].value);
		CHECK_TRUE(caseName, obs2.arcDamages.empty());
		CHECK_TRUE(caseName, obs2.arcDischarges.empty());
		CHECK_EQ(caseName, 2, sim.snapshot().arcCharge);

		const auto obs3 = fireArcShotAndObserve(sim, aim0, 120);
		CHECK_TRUE(caseName, obs3.fired);
		CHECK_EQ(caseName, 1, obs3.shotsFired);
		CHECK_TRUE(caseName, obs3.completed);
		CHECK_FALSE(caseName, obs3.budgetExhausted);
		CHECK_TRUE(caseName, !obs3.directHits.empty());
		if (obs3.directHits.empty()) return;
		CHECK_EQ(caseName, target0Id, obs3.directHits[0].targetId);
		CHECK_EQ(caseName, 100, obs3.directHits[0].value);
		CHECK_FALSE(caseName, obs3.arcDamages.empty());
		CHECK_FALSE(caseName, obs3.arcDischarges.empty());
		CHECK_EQ(caseName, 0, sim.snapshot().arcCharge);

		// Cycle 2: Target switching
		// Shot 4 on unblocked Target A
		GameSnapshot snapAfterCycle1 = sim.snapshot();
		const EnemySnapshot* targetA = findUnblockedArcTarget(snapAfterCycle1);
		CHECK_TRUE(caseName, targetA != nullptr);
		if (targetA == nullptr) return;
		const EntityId targetAId = targetA->id;
		const Vec2 aimA = boundsCenter(targetA->bounds);

		const auto obs4 = fireArcShotAndObserve(sim, aimA, 120);
		CHECK_TRUE(caseName, obs4.fired);
		CHECK_EQ(caseName, 1, obs4.shotsFired);
		CHECK_TRUE(caseName, obs4.completed);
		CHECK_FALSE(caseName, obs4.budgetExhausted);
		CHECK_TRUE(caseName, !obs4.directHits.empty());
		if (obs4.directHits.empty()) return;
		CHECK_EQ(caseName, targetAId, obs4.directHits[0].targetId);
		CHECK_TRUE(caseName, obs4.arcDamages.empty());
		CHECK_EQ(caseName, 1, sim.snapshot().arcCharge);

		// Shot 5 on unblocked Target B (Target B != Target A)
		GameSnapshot snapBeforeShot5 = sim.snapshot();
		const EnemySnapshot* targetB = findUnblockedArcTarget(snapBeforeShot5, targetAId);
		int moveSteps = 0;
		while (targetB == nullptr && moveSteps < 60) {
			InputCommand moveCmd{};
			moveCmd.movement = Vec2{ 0.0f, -1.0f };
			sim.step(moveCmd, fixedStep);
			snapBeforeShot5 = sim.snapshot();
			targetB = findUnblockedArcTarget(snapBeforeShot5, targetAId);
			++moveSteps;
		}
		CHECK_TRUE(caseName, targetB != nullptr);
		if (targetB == nullptr) return;
		CHECK_NE(caseName, static_cast<int>(targetAId), static_cast<int>(targetB->id));
		const EntityId targetBId = targetB->id;
		const Vec2 aimB = boundsCenter(targetB->bounds);

		const auto obs5 = fireArcShotAndObserve(sim, aimB, 120);
		CHECK_TRUE(caseName, obs5.fired);
		CHECK_EQ(caseName, 1, obs5.shotsFired);
		CHECK_TRUE(caseName, obs5.completed);
		CHECK_FALSE(caseName, obs5.budgetExhausted);
		CHECK_TRUE(caseName, !obs5.directHits.empty());
		if (obs5.directHits.empty()) return;
		CHECK_EQ(caseName, targetBId, obs5.directHits[0].targetId);
		CHECK_TRUE(caseName, obs5.arcDamages.empty());
		// Switching target maintains cumulative charge: 1 -> 2!
		CHECK_EQ(caseName, 2, sim.snapshot().arcCharge);

		// Shot 6: on an unblocked target (can be Target A or Target B or another unblocked target)
		GameSnapshot snapBeforeShot6 = sim.snapshot();
		const EnemySnapshot* targetC = findUnblockedArcTarget(snapBeforeShot6);
		CHECK_TRUE(caseName, targetC != nullptr);
		if (targetC == nullptr) return;
		const EntityId targetCId = targetC->id;
		const Vec2 aimC = boundsCenter(targetC->bounds);

		const auto obs6 = fireArcShotAndObserve(sim, aimC, 120);
		CHECK_TRUE(caseName, obs6.fired);
		CHECK_EQ(caseName, 1, obs6.shotsFired);
		CHECK_TRUE(caseName, obs6.completed);
		CHECK_FALSE(caseName, obs6.budgetExhausted);
		CHECK_TRUE(caseName, !obs6.directHits.empty());
		if (obs6.directHits.empty()) return;
		CHECK_EQ(caseName, targetCId, obs6.directHits[0].targetId);
		CHECK_FALSE(caseName, obs6.arcDamages.empty());
		CHECK_FALSE(caseName, obs6.arcDischarges.empty());
		// Discharged again, resets charge to 0. Secondary hits did not add charge.
		CHECK_EQ(caseName, 0, sim.snapshot().arcCharge);

		// Empty shot: firing into empty direction does not hit, deals no damage, and does not add charge
		CHECK_EQ(caseName, 0, playerProjectileCount(sim.snapshot()));
		const GameSnapshot missSnap = sim.snapshot();
		const Vec2 emptyAim{ boundsCenter(missSnap.player.bounds).x + 200.0f, 300.0f };
		bool missFired = false;
		for (int step = 0; step < 120 && !missFired; ++step) {
			InputCommand missCmd{};
			missCmd.aimPosition = emptyAim;
			missCmd.fireHeld = true;
			sim.step(missCmd, fixedStep);
			for (const auto& ev : sim.consumeEvents()) {
				if (ev.type == GameEventType::PlayerShot) {
					missFired = true;
				}
			}
		}
		CHECK_TRUE(caseName, missFired);
		if (missFired) {
			bool missCompleted = false;
			std::vector<GameEvent> missHits;
			std::vector<GameEvent> missDamages;
			for (int step = 0; step < 120; ++step) {
				if (playerProjectileCount(sim.snapshot()) == 0) {
					missCompleted = true;
					break;
				}
				InputCommand stepCmd{};
				stepCmd.aimPosition = emptyAim;
				stepCmd.fireHeld = false;
				sim.step(stepCmd, fixedStep);
				for (const auto& ev : sim.consumeEvents()) {
					if (ev.type == GameEventType::ProjectileHit && ev.targetKind == GameEntityKind::Enemy) {
						missHits.push_back(ev);
					}
					else if (ev.type == GameEventType::DamageApplied || ev.type == GameEventType::ArcDamaged) {
						missDamages.push_back(ev);
					}
				}
			}
			CHECK_TRUE(caseName, missCompleted);
			CHECK_TRUE(caseName, missHits.empty());
			CHECK_TRUE(caseName, missDamages.empty());
			CHECK_EQ(caseName, 0, playerProjectileCount(sim.snapshot()));
			CHECK_EQ(caseName, 0, sim.snapshot().arcCharge);
		}
	}

	struct ThreeShotsResult {
		bool success = false;
		ArcShotObservation shot1;
		ArcShotObservation shot2;
		ArcShotObservation shot3;
	};

	ThreeShotsResult fireThreeShotsAndVerify(
		Simulation& sim,
		const char* caseName,
		EntityId primaryId,
		Vec2 aim,
		int expectedDirectDamage,
		const char* buildTag = "") {

		ThreeShotsResult res{};

		auto dumpDiagnostic = [&](const ArcShotObservation& shotObs, int shotNum) {
			const GameSnapshot failSnap = sim.snapshot();
			const EnemySnapshot* primEnemy = findEnemy(failSnap, primaryId);
			std::fprintf(stderr,
				"[DIAGNOSTIC] Case: %s | Tag: %s | Shot: %d | Seed: %u | Wave: %d\n"
				"  Player bounds: (x=%.2f, y=%.2f, w=%.2f, h=%.2f)\n"
				"  Primary (%d) bounds: (x=%.2f, y=%.2f, w=%.2f, h=%.2f)%s\n"
				"  Aim pos: (x=%.2f, y=%.2f)\n"
				"  Projectile init: (x=%.2f, y=%.2f, w=%.2f, h=%.2f) seen=%d\n"
				"  Projectile last: (x=%.2f, y=%.2f, w=%.2f, h=%.2f)\n"
				"  Obs steps: %d | Budget exhausted: %d | Total ProjectileHits: %zu\n",
				caseName, buildTag, shotNum, failSnap.runSeed, failSnap.currentWave,
				failSnap.player.bounds.x, failSnap.player.bounds.y, failSnap.player.bounds.w, failSnap.player.bounds.h,
				static_cast<int>(primaryId),
				primEnemy ? primEnemy->bounds.x : -1.0f, primEnemy ? primEnemy->bounds.y : -1.0f,
				primEnemy ? primEnemy->bounds.w : -1.0f, primEnemy ? primEnemy->bounds.h : -1.0f,
				primEnemy ? (primEnemy->alive ? " (alive)" : " (dead)") : " (not found)",
				aim.x, aim.y,
				shotObs.initialProjectileBounds.x, shotObs.initialProjectileBounds.y,
				shotObs.initialProjectileBounds.w, shotObs.initialProjectileBounds.h,
				shotObs.projectileSeen ? 1 : 0,
				shotObs.lastProjectileBounds.x, shotObs.lastProjectileBounds.y,
				shotObs.lastProjectileBounds.w, shotObs.lastProjectileBounds.h,
				shotObs.stepsObserved, shotObs.budgetExhausted ? 1 : 0,
				shotObs.allHits.size()
			);
			for (std::size_t h = 0; h < shotObs.allHits.size(); ++h) {
				const auto& hit = shotObs.allHits[h];
				std::fprintf(stderr,
					"    Hit[%zu]: srcKind=%d srcId=%d tgtKind=%d tgtId=%d val=%d pos=(%.2f, %.2f)\n",
					h, static_cast<int>(hit.sourceKind), static_cast<int>(hit.sourceId),
					static_cast<int>(hit.targetKind), static_cast<int>(hit.targetId),
					hit.value, hit.position.x, hit.position.y);
			}
		};

		// Shot 1
		res.shot1 = fireArcShotAndObserve(sim, aim, 120);
		CHECK_TRUE(caseName, res.shot1.fired);
		CHECK_EQ(caseName, 1, res.shot1.shotsFired);
		CHECK_TRUE(caseName, res.shot1.completed);
		CHECK_FALSE(caseName, res.shot1.budgetExhausted);
		CHECK_TRUE(caseName, !res.shot1.directHits.empty());
		if (res.shot1.directHits.empty()) {
			dumpDiagnostic(res.shot1, 1);
			return res;
		}
		CHECK_EQ(caseName, primaryId, res.shot1.directHits[0].targetId);
		CHECK_EQ(caseName, expectedDirectDamage, res.shot1.directHits[0].value);
		CHECK_TRUE(caseName, res.shot1.arcDamages.empty());
		CHECK_TRUE(caseName, res.shot1.arcDischarges.empty());
		CHECK_EQ(caseName, 1, sim.snapshot().arcCharge);

		// Shot 2
		res.shot2 = fireArcShotAndObserve(sim, aim, 120);
		CHECK_TRUE(caseName, res.shot2.fired);
		CHECK_EQ(caseName, 1, res.shot2.shotsFired);
		CHECK_TRUE(caseName, res.shot2.completed);
		CHECK_FALSE(caseName, res.shot2.budgetExhausted);
		CHECK_TRUE(caseName, !res.shot2.directHits.empty());
		if (res.shot2.directHits.empty()) {
			dumpDiagnostic(res.shot2, 2);
			return res;
		}
		CHECK_EQ(caseName, primaryId, res.shot2.directHits[0].targetId);
		CHECK_EQ(caseName, expectedDirectDamage, res.shot2.directHits[0].value);
		CHECK_TRUE(caseName, res.shot2.arcDamages.empty());
		CHECK_TRUE(caseName, res.shot2.arcDischarges.empty());
		CHECK_EQ(caseName, 2, sim.snapshot().arcCharge);

		// Shot 3 (triggers discharge)
		res.shot3 = fireArcShotAndObserve(sim, aim, 120);
		CHECK_TRUE(caseName, res.shot3.fired);
		CHECK_EQ(caseName, 1, res.shot3.shotsFired);
		CHECK_TRUE(caseName, res.shot3.completed);
		CHECK_FALSE(caseName, res.shot3.budgetExhausted);
		CHECK_TRUE(caseName, !res.shot3.directHits.empty());
		if (res.shot3.directHits.empty()) {
			dumpDiagnostic(res.shot3, 3);
			return res;
		}
		CHECK_EQ(caseName, primaryId, res.shot3.directHits[0].targetId);
		CHECK_EQ(caseName, expectedDirectDamage, res.shot3.directHits[0].value);
		CHECK_EQ(caseName, 0, sim.snapshot().arcCharge);

		res.success = true;
		return res;
	}

	void checkArcLinkExclusiveCardsAndChainedGeometry() {
		const char* caseName = "arc link exclusive cards and chained geometry";

		const std::uint32_t seedExt = findArcSeed(RogueliteStrengtheningType::ExtendedCircuit);
		CHECK_NE(caseName, 0u, seedExt);
		const std::uint32_t seedConc = findArcSeed(RogueliteStrengtheningType::ConcentratedDischarge);
		CHECK_NE(caseName, 0u, seedConc);
		if (seedExt == 0u || seedConc == 0u) {
			return;
		}

		auto verifyBuildCombat = [&](const char* buildTag, Simulation& sim, int maxChainTargets, int expectedPrimaryArc) {
			const auto targets = getSortedArcTargets(sim);
			CHECK_TRUE(caseName, targets.size() >= 4u);
			if (targets.size() < 4u) return;

			const EntityId primId = targets[0].id;
			const Vec2 pCenter = boundsCenter(targets[0].bounds);

			struct SecondaryCandidate {
				EntityId id;
				float distSq;
				int initialHp;
			};
			std::vector<SecondaryCandidate> candidates;
			for (std::size_t i = 1; i < targets.size(); ++i) {
				const Vec2 c = boundsCenter(targets[i].bounds);
				const float dx = c.x - pCenter.x;
				const float dy = c.y - pCenter.y;
				const float dSq = dx * dx + dy * dy;
				if (dSq <= 150.0f * 150.0f) {
					candidates.push_back({ targets[i].id, dSq, targets[i].health });
				}
			}
			std::sort(candidates.begin(), candidates.end(), [](const SecondaryCandidate& a, const SecondaryCandidate& b) {
				if (std::fabs(a.distSq - b.distSq) > 0.0001f) {
					return a.distSq < b.distSq;
				}
				return a.id < b.id;
			});

			const std::size_t chainLimit = std::min(candidates.size(), static_cast<std::size_t>(maxChainTargets));
			std::vector<SecondaryCandidate> expectedChain(candidates.begin(), candidates.begin() + chainLimit);

			const auto res = fireThreeShotsAndVerify(sim, caseName, primId, pCenter, 100, buildTag);
			CHECK_TRUE(caseName, res.success);
			if (!res.success) return;

			// Assert discharge presentation events count
			CHECK_EQ(caseName, expectedChain.size(), res.shot3.arcDischarges.size());

			// Primary receives exactly 1 ArcDamaged event with value expectedPrimaryArc
			int primArcCount = 0;
			for (const auto& ev : res.shot3.arcDamages) {
				if (ev.targetId == primId) {
					++primArcCount;
					CHECK_EQ(caseName, expectedPrimaryArc, ev.value);
					CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
				}
			}
			CHECK_EQ(caseName, 1, primArcCount);

			// Each expected chain target receives exactly 1 ArcDamaged event with value 40
			for (const auto& sec : expectedChain) {
				int secArcCount = 0;
				for (const auto& ev : res.shot3.arcDamages) {
					if (ev.targetId == sec.id) {
						++secArcCount;
						CHECK_EQ(caseName, 40, ev.value);
						CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
					}
				}
				CHECK_EQ(caseName, 1, secArcCount);
			}

			// Any excluded target receives 0 ArcDamaged events
			for (std::size_t i = 1; i < targets.size(); ++i) {
				const EntityId tid = targets[i].id;
				const bool isChained = std::any_of(expectedChain.begin(), expectedChain.end(), [tid](const SecondaryCandidate& sc) { return sc.id == tid; });
				if (!isChained) {
					int excCount = 0;
					for (const auto& ev : res.shot3.arcDamages) {
						if (ev.targetId == tid) ++excCount;
					}
					CHECK_EQ(caseName, 0, excCount);
				}
			}

			// Verify health deductions
			const GameSnapshot after = sim.snapshot();
			const EnemySnapshot* t0 = findEnemy(after, primId);
			CHECK_TRUE(caseName, t0 != nullptr);
			if (t0 != nullptr) {
				CHECK_EQ(caseName, targets[0].health - (300 + expectedPrimaryArc), t0->health);
			}
			for (const auto& sec : expectedChain) {
				const EnemySnapshot* ts = findEnemy(after, sec.id);
				CHECK_TRUE(caseName, ts != nullptr);
				if (ts != nullptr) {
					CHECK_EQ(caseName, sec.initialHp - 40, ts->health);
				}
			}
			for (std::size_t i = 1; i < targets.size(); ++i) {
				const EntityId tid = targets[i].id;
				const bool isChained = std::any_of(expectedChain.begin(), expectedChain.end(), [tid](const SecondaryCandidate& sc) { return sc.id == tid; });
				if (!isChained) {
					const EnemySnapshot* te = findEnemy(after, tid);
					CHECK_TRUE(caseName, te != nullptr);
					if (te != nullptr) {
						CHECK_TRUE(caseName, te->alive);
						CHECK_EQ(caseName, targets[i].health, te->health);
					}
				}
			}
		};

		// 1. Build A (CoreOnly): 340 on primary, 40 on each of 2 secondaries
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 2, seedExt));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				verifyBuildCombat("Build A (CoreOnly)", sim, 2, 40);
			}
		}

		// 2. Build B (ExtendedCircuitOnly): 340 on primary, 40 on each of 3 secondaries
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 3, seedExt));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::ExtendedCircuitOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				verifyBuildCombat("Build B (ExtendedCircuitOnly)", sim, 3, 40);
			}
		}

		// 3. Build C (ConcentratedDischargeOnly): 380 on primary, 40 on each of 2 secondaries
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 3, seedConc));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::ConcentratedDischargeOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				verifyBuildCombat("Build C (ConcentratedDischargeOnly)", sim, 2, 80);
			}
		}

		// 4. Build D1 (ExtendedThenConcentrated): 380 on primary, 40 on each of 3 secondaries
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 4, seedExt));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::ExtendedThenConcentrated, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				verifyBuildCombat("Build D1 (ExtendedThenConcentrated)", sim, 3, 80);
			}
		}

		// 5. Build D2 (ConcentratedThenExtended): 380 on primary, 40 on each of 3 secondaries
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 4, seedConc));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::ConcentratedThenExtended, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				verifyBuildCombat("Build D2 (ConcentratedThenExtended)", sim, 3, 80);
			}
		}

		// 6. Out-of-range exclusion (> 150px): arena width = 400
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 2, seedExt, 0.0f, 400.0f));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedArcTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 2u);
				if (targets.size() >= 2u) {
					const Vec2 pCenter = boundsCenter(targets[0].bounds);
					const EnemySnapshot* farEnemy = nullptr;
					for (std::size_t i = 1; i < targets.size(); ++i) {
						const Vec2 eCenter = boundsCenter(targets[i].bounds);
						const float dist = std::hypot(eCenter.x - pCenter.x, eCenter.y - pCenter.y);
						if (dist > RogueliteTuning::arcLinkChainRadiusPixels) {
							farEnemy = &targets[i];
							break;
						}
					}
					CHECK_TRUE(caseName, farEnemy != nullptr);
					if (farEnemy == nullptr) {
						return;
					}
					const EntityId farId = farEnemy->id;
					const int farInitialHp = farEnemy->health;
					const auto res = fireThreeShotsAndVerify(sim, caseName, targets[0].id, pCenter, 100, "Out-of-range (>150px)");
					CHECK_TRUE(caseName, res.success);
					const GameSnapshot after = sim.snapshot();
					const EnemySnapshot* afterFar = findEnemy(after, farId);
					CHECK_TRUE(caseName, afterFar != nullptr);
					if (afterFar != nullptr) {
						CHECK_TRUE(caseName, afterFar->alive);
						CHECK_EQ(caseName, farInitialHp, afterFar->health);
					}
				}
			}
		}
	}

	void checkArcLinkKillsAndUniqueSettlement() {
		const char* caseName = "arc link kills and unique settlement";

		const std::uint32_t seedExt = findArcSeed(RogueliteStrengtheningType::ExtendedCircuit);
		CHECK_NE(caseName, 0u, seedExt);
		const std::uint32_t seedConc = findArcSeed(RogueliteStrengtheningType::ConcentratedDischarge);
		CHECK_NE(caseName, 0u, seedConc);
		if (seedExt == 0u || seedConc == 0u) {
			return;
		}

		// 1. Primary killed by arc bonus: health = 320 (takes 100+100+100 direct, then 40 arc kills it)
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(320, 2, seedExt));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (!ready) {
				return;
			}
			const auto targets = getSortedArcTargets(sim);
			CHECK_TRUE(caseName, targets.size() >= 3u);
			if (targets.size() < 3u) {
				return;
			}
			const EntityId primId = targets[0].id;
			const Vec2 aim = boundsCenter(targets[0].bounds);
			const int scoreBefore = sim.snapshot().score;

			const auto obs1 = fireArcShotAndObserve(sim, aim, 120);
			CHECK_TRUE(caseName, obs1.fired);
			CHECK_TRUE(caseName, obs1.completed);
			CHECK_TRUE(caseName, obs1.deaths.empty());
			CHECK_EQ(caseName, 1, sim.snapshot().arcCharge);

			const auto obs2 = fireArcShotAndObserve(sim, aim, 120);
			CHECK_TRUE(caseName, obs2.fired);
			CHECK_TRUE(caseName, obs2.completed);
			CHECK_TRUE(caseName, obs2.deaths.empty());
			CHECK_EQ(caseName, 2, sim.snapshot().arcCharge);

			const auto obs3 = fireArcShotAndObserve(sim, aim, 120);
			CHECK_TRUE(caseName, obs3.fired);
			CHECK_TRUE(caseName, obs3.completed);
			CHECK_EQ(caseName, 1u, obs3.deaths.size());
			if (!obs3.deaths.empty()) {
				CHECK_EQ(caseName, primId, obs3.deaths[0].sourceId);
			}
			int enemyDiedPresentationCount = 0;
			for (const auto& pev : obs3.presentationEvents) {
				if (pev.type == PresentationEventType::EnemyDied && pev.sourceId == primId) {
					++enemyDiedPresentationCount;
				}
			}
			CHECK_EQ(caseName, 1, enemyDiedPresentationCount);

			const GameSnapshot after = sim.snapshot();
			const EnemySnapshot* afterPrim = findEnemy(after, primId);
			CHECK_TRUE(caseName, afterPrim == nullptr || !afterPrim->alive || afterPrim->health <= 0);

			// Secondaries took 40 damage and stayed alive (320 - 40 = 280)
			const EnemySnapshot* t1 = findEnemy(after, targets[1].id);
			CHECK_TRUE(caseName, t1 != nullptr);
			if (t1 != nullptr) {
				CHECK_TRUE(caseName, t1->alive);
				CHECK_EQ(caseName, targets[1].health - 40, t1->health);
			}
			CHECK_EQ(caseName, scoreBefore + 100, after.score);
			CHECK_EQ(caseName, 0, after.arcCharge);
		}

		// 2. Primary killed by direct hit: health = 250 (Hit 1: 150, Hit 2: 50, Hit 3: dies from direct 100, discharge still chains to secondaries)
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(250, 2, seedExt));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (!ready) {
				return;
			}
			const auto targets = getSortedArcTargets(sim);
			CHECK_TRUE(caseName, targets.size() >= 3u);
			if (targets.size() < 3u) {
				return;
			}
			const EntityId primId = targets[0].id;
			const Vec2 aim = boundsCenter(targets[0].bounds);
			const int scoreBefore = sim.snapshot().score;

			const auto obs1 = fireArcShotAndObserve(sim, aim, 120);
			CHECK_TRUE(caseName, obs1.fired);
			CHECK_TRUE(caseName, obs1.completed);
			CHECK_TRUE(caseName, obs1.deaths.empty());
			CHECK_EQ(caseName, 1, sim.snapshot().arcCharge);

			const auto obs2 = fireArcShotAndObserve(sim, aim, 120);
			CHECK_TRUE(caseName, obs2.fired);
			CHECK_TRUE(caseName, obs2.completed);
			CHECK_TRUE(caseName, obs2.deaths.empty());
			CHECK_EQ(caseName, 2, sim.snapshot().arcCharge);

			const auto obs3 = fireArcShotAndObserve(sim, aim, 120);
			CHECK_TRUE(caseName, obs3.fired);
			CHECK_TRUE(caseName, obs3.completed);
			CHECK_EQ(caseName, 1u, obs3.deaths.size());
			if (!obs3.deaths.empty()) {
				CHECK_EQ(caseName, primId, obs3.deaths[0].sourceId);
			}
			int enemyDiedPresentationCount = 0;
			for (const auto& pev : obs3.presentationEvents) {
				if (pev.type == PresentationEventType::EnemyDied && pev.sourceId == primId) {
					++enemyDiedPresentationCount;
				}
			}
			CHECK_EQ(caseName, 1, enemyDiedPresentationCount);

			// Dead primary does not receive an extra ArcDamaged event
			int primArcDmgCount = 0;
			for (const auto& ev : obs3.arcDamages) {
				if (ev.targetId == primId) {
					++primArcDmgCount;
				}
			}
			CHECK_EQ(caseName, 0, primArcDmgCount);

			// Secondaries still took 40 chain damage from saved primary center
			const GameSnapshot after = sim.snapshot();
			const EnemySnapshot* t1 = findEnemy(after, targets[1].id);
			CHECK_TRUE(caseName, t1 != nullptr);
			if (t1 != nullptr) {
				CHECK_TRUE(caseName, t1->alive);
				CHECK_EQ(caseName, targets[1].health - 40, t1->health);
			}
			CHECK_EQ(caseName, scoreBefore + 100, after.score);
			CHECK_EQ(caseName, 0, after.arcCharge);
		}

		// 3. Secondary killed by chain damage (Wave 4 with 6 enemies, base health 30)
		{
			GameplayConfig w4Config = arcConfig(30, 4, seedConc, 0.0f, 200.0f);
			Simulation sim(w4Config);
			std::vector<int> ignored;
			std::vector<GameEvent> selEvents;

			// Beat wave 1 (panel 1: pick ArcLink)
			const bool reachedP1 = runUntil(sim, maximumFrameBudget, true, true, {}, ignored);
			CHECK_TRUE(caseName, reachedP1);
			if (!reachedP1) return;

			const int coreIdx = findCoreOptionIndex(sim.snapshot(), RogueliteCoreType::ArcLink);
			CHECK_TRUE(caseName, coreIdx >= 0);
			if (coreIdx < 0) return;

			const bool coreApplied = applyOption(sim, coreIdx, selEvents);
			CHECK_TRUE(caseName, coreApplied);
			if (!coreApplied) return;

			bool coreEventFound = false;
			for (const auto& ev : selEvents) {
				if (ev.type == GameEventType::CoreSelected &&
					ev.value == static_cast<int>(RogueliteCoreType::ArcLink)) {
					coreEventFound = true;
					break;
				}
			}
			CHECK_TRUE(caseName, coreEventFound);
			if (!coreEventFound) return;

			// Beat wave 2 (panel 2: pick ConcentratedDischarge)
			const bool reachedP2 = runUntil(sim, maximumFrameBudget, true, true, {}, ignored);
			CHECK_TRUE(caseName, reachedP2);
			if (!reachedP2) return;

			const int concIdx = findStrengtheningOptionIndex(sim.snapshot(), RogueliteStrengtheningType::ConcentratedDischarge);
			CHECK_TRUE(caseName, concIdx >= 0);
			if (concIdx < 0) return;

			const std::size_t eventsBeforeConc = selEvents.size();
			const bool concApplied = applyOption(sim, concIdx, selEvents);
			CHECK_TRUE(caseName, concApplied);
			if (!concApplied) return;

			bool concEventFound = false;
			for (std::size_t i = eventsBeforeConc; i < selEvents.size(); ++i) {
				if (selEvents[i].type == GameEventType::StrengtheningSelected &&
					selEvents[i].value == static_cast<int>(RogueliteStrengtheningType::ConcentratedDischarge)) {
					concEventFound = true;
					break;
				}
			}
			CHECK_TRUE(caseName, concEventFound);
			if (!concEventFound) return;

			// Beat wave 3 (panel 3: dynamically pick a neutral card that does not alter damage or chain targets)
			const bool reachedP3 = runUntil(sim, maximumFrameBudget, true, true, {}, ignored);
			CHECK_TRUE(caseName, reachedP3);
			if (!reachedP3) return;

			const GameSnapshot p3Snap = sim.snapshot();
			int neutralIdx = -1;
			RogueliteStrengtheningType neutralType = RogueliteStrengtheningType::None;
			for (int i = 0; i < p3Snap.rogueliteOptionCount; ++i) {
				const auto st = p3Snap.rogueliteOptions[i].strengthening;
				if (st == RogueliteStrengtheningType::AmmoSystem ||
					st == RogueliteStrengtheningType::ArmorCore ||
					st == RogueliteStrengtheningType::MobilityCalibration ||
					st == RogueliteStrengtheningType::BallisticCalibration ||
					st == RogueliteStrengtheningType::FireRate) {
					neutralIdx = i;
					neutralType = st;
					break;
				}
			}
			CHECK_TRUE(caseName, neutralIdx >= 0);
			if (neutralIdx < 0) return;

			const std::size_t eventsBeforeNeutral = selEvents.size();
			const bool neutralApplied = applyOption(sim, neutralIdx, selEvents);
			CHECK_TRUE(caseName, neutralApplied);
			if (!neutralApplied) return;

			bool neutralEventFound = false;
			for (std::size_t i = eventsBeforeNeutral; i < selEvents.size(); ++i) {
				if (selEvents[i].type == GameEventType::StrengtheningSelected &&
					selEvents[i].value == static_cast<int>(neutralType)) {
					neutralEventFound = true;
					break;
				}
			}
			CHECK_TRUE(caseName, neutralEventFound);
			if (!neutralEventFound) return;

			// Now in Wave 4! Verify build parameters
			const GameSnapshot w4Snap = sim.snapshot();
			CHECK_EQ(caseName, 4, w4Snap.currentWave);
			CHECK_TRUE(caseName, w4Snap.rogueliteStats.arcLink.enabled);
			CHECK_EQ(caseName, 2, w4Snap.rogueliteStats.arcLink.maximumChainTargets);
			CHECK_NEAR(caseName, 0.40f, w4Snap.rogueliteStats.arcLink.chainMultiplier);
			CHECK_NEAR(caseName, 0.80f, w4Snap.rogueliteStats.arcLink.primaryTargetMultiplier);
			CHECK_NEAR(caseName, 1.0f, w4Snap.rogueliteStats.damageMultiplier);

			const auto targets = getSortedArcTargets(sim);
			CHECK_EQ(caseName, 6u, targets.size());
			if (targets.size() < 6u) return;

			// Wave 4 enemy health with wave scaling: base 30 at wave 4 (tier 1) is 30 + (30*1+5)/10 = 33
			const int expectedEnemyHealth = scaledEnemyHealth(30, 4);
			CHECK_EQ(caseName, 33, expectedEnemyHealth);
			for (const auto& t : targets) {
				CHECK_EQ(caseName, expectedEnemyHealth, t.health);
			}

			// Verify chain distance geometry from target 2 to target 3 and target 4
			const Vec2 c2 = boundsCenter(targets[2].bounds);
			const Vec2 c3 = boundsCenter(targets[3].bounds);
			const Vec2 c4 = boundsCenter(targets[4].bounds);
			CHECK_TRUE(caseName, std::hypot(c3.x - c2.x, c3.y - c2.y) <= RogueliteTuning::arcLinkChainRadiusPixels);
			CHECK_TRUE(caseName, std::hypot(c4.x - c2.x, c4.y - c2.y) <= RogueliteTuning::arcLinkChainRadiusPixels);

			const int scoreBefore = w4Snap.score;
			CHECK_EQ(caseName, 0, w4Snap.arcCharge);

			// Shot 1: aimed at targets[0], kills targets[0] with 100 direct damage
			const auto obs1 = fireArcShotAndObserve(sim, boundsCenter(targets[0].bounds), 120);
			CHECK_TRUE(caseName, obs1.fired);
			CHECK_TRUE(caseName, obs1.completed);
			CHECK_EQ(caseName, 1u, obs1.deaths.size());
			if (!obs1.deaths.empty()) {
				CHECK_EQ(caseName, targets[0].id, obs1.deaths[0].sourceId);
			}
			int t0DiedCount = 0;
			for (const auto& pev : obs1.presentationEvents) {
				if (pev.type == PresentationEventType::EnemyDied && pev.sourceId == targets[0].id) {
					++t0DiedCount;
				}
			}
			CHECK_EQ(caseName, 1, t0DiedCount);
			CHECK_TRUE(caseName, obs1.arcDamages.empty());
			CHECK_EQ(caseName, 1, sim.snapshot().arcCharge);

			// Shot 2: aimed at targets[1], kills targets[1] with 100 direct damage
			const auto obs2 = fireArcShotAndObserve(sim, boundsCenter(targets[1].bounds), 120);
			CHECK_TRUE(caseName, obs2.fired);
			CHECK_TRUE(caseName, obs2.completed);
			CHECK_EQ(caseName, 1u, obs2.deaths.size());
			if (!obs2.deaths.empty()) {
				CHECK_EQ(caseName, targets[1].id, obs2.deaths[0].sourceId);
			}
			int t1DiedCount = 0;
			for (const auto& pev : obs2.presentationEvents) {
				if (pev.type == PresentationEventType::EnemyDied && pev.sourceId == targets[1].id) {
					++t1DiedCount;
				}
			}
			CHECK_EQ(caseName, 1, t1DiedCount);
			CHECK_TRUE(caseName, obs2.arcDamages.empty());
			CHECK_EQ(caseName, 2, sim.snapshot().arcCharge);

			// Shot 3: aimed at targets[2], kills targets[2] with 100 direct damage,
			// discharge chains to targets[3] and targets[4] with 40 damage killing both!
			// targets[5] is beyond maxChain (2) and survives untouched!
			const auto obs3 = fireArcShotAndObserve(sim, boundsCenter(targets[2].bounds), 120);
			CHECK_TRUE(caseName, obs3.fired);
			CHECK_TRUE(caseName, obs3.completed);
			CHECK_EQ(caseName, 1u, obs3.directHits.size());
			if (!obs3.directHits.empty()) {
				CHECK_EQ(caseName, targets[2].id, obs3.directHits[0].targetId);
				CHECK_EQ(caseName, 100, obs3.directHits[0].value);
			}
			CHECK_EQ(caseName, 2u, obs3.arcDischarges.size());
			CHECK_EQ(caseName, 2u, obs3.arcDamages.size());
			for (const auto& ev : obs3.arcDamages) {
				CHECK_EQ(caseName, 40, ev.value);
				CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
				CHECK_TRUE(caseName, ev.targetId == targets[3].id || ev.targetId == targets[4].id);
			}
			CHECK_EQ(caseName, 3u, obs3.deaths.size());
			std::vector<EntityId> shot3DeadIds;
			for (const auto& d : obs3.deaths) {
				shot3DeadIds.push_back(d.sourceId);
			}
			std::sort(shot3DeadIds.begin(), shot3DeadIds.end());
			std::vector<EntityId> expectedDeadIds{ targets[2].id, targets[3].id, targets[4].id };
			std::sort(expectedDeadIds.begin(), expectedDeadIds.end());
			CHECK_EQ(caseName, expectedDeadIds.size(), shot3DeadIds.size());
			if (expectedDeadIds.size() == shot3DeadIds.size()) {
				for (std::size_t i = 0; i < expectedDeadIds.size(); ++i) {
					CHECK_EQ(caseName, expectedDeadIds[i], shot3DeadIds[i]);
				}
			}

			// Presentation events in shot 3: exactly 1 EnemyDied for each of the 3 dead entities
			int t2DiedCount = 0, t3DiedCount = 0, t4DiedCount = 0;
			for (const auto& pev : obs3.presentationEvents) {
				if (pev.type == PresentationEventType::EnemyDied) {
					if (pev.sourceId == targets[2].id) ++t2DiedCount;
					else if (pev.sourceId == targets[3].id) ++t3DiedCount;
					else if (pev.sourceId == targets[4].id) ++t4DiedCount;
				}
			}
			CHECK_EQ(caseName, 1, t2DiedCount);
			CHECK_EQ(caseName, 1, t3DiedCount);
			CHECK_EQ(caseName, 1, t4DiedCount);

			// targets[5] survives untouched with full wave-scaled health!
			const GameSnapshot after = sim.snapshot();
			const EnemySnapshot* t5 = findEnemy(after, targets[5].id);
			CHECK_TRUE(caseName, t5 != nullptr);
			if (t5 != nullptr) {
				CHECK_TRUE(caseName, t5->alive);
				CHECK_EQ(caseName, expectedEnemyHealth, t5->health);
			}

			// 5 total enemies killed, score +500
			CHECK_EQ(caseName, scoreBefore + 5 * 100, after.score);
			CHECK_EQ(caseName, 0, after.arcCharge);
		}
	}

	void checkArcLinkRoundingPauseAndResetCleanups() {
		const char* caseName = "arc link rounding pause and reset cleanups";

		const std::uint32_t seedExt = findArcSeed(RogueliteStrengtheningType::ExtendedCircuit);
		CHECK_NE(caseName, 0u, seedExt);
		const std::uint32_t seedConc = findArcSeed(RogueliteStrengtheningType::ConcentratedDischarge);
		CHECK_NE(caseName, 0u, seedConc);
		if (seedExt == 0u || seedConc == 0u) {
			return;
		}

		// 1. Damage rounding with base damage = 11:
		// Normal (Build A): direct 11, primary arc 4, chain 4.
		// Primary total after 3 hits: 11*3 + 4 = 37. Secondaries: 4.
		{
			GameplayConfig roundCfg = arcConfig(500, 2, seedExt);
			roundCfg.playerProjectileDamage = 11;
			std::vector<GameEvent> selEvents;
			Simulation sim(roundCfg);
			const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedArcTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 3u);
				if (targets.size() >= 3u) {
					const EntityId primId = targets[0].id;
					const Vec2 pCenter = boundsCenter(targets[0].bounds);

					struct SecondaryCandidate {
						EntityId id;
						float distSq;
						int initialHp;
					};
					std::vector<SecondaryCandidate> candidates;
					for (std::size_t i = 1; i < targets.size(); ++i) {
						const Vec2 c = boundsCenter(targets[i].bounds);
						const float dx = c.x - pCenter.x;
						const float dy = c.y - pCenter.y;
						const float dSq = dx * dx + dy * dy;
						if (dSq <= RogueliteTuning::arcLinkChainRadiusPixels * RogueliteTuning::arcLinkChainRadiusPixels) {
							candidates.push_back({ targets[i].id, dSq, targets[i].health });
						}
					}
					std::sort(candidates.begin(), candidates.end(), [](const SecondaryCandidate& a, const SecondaryCandidate& b) {
						if (std::fabs(a.distSq - b.distSq) > 0.0001f) {
							return a.distSq < b.distSq;
						}
						return a.id < b.id;
					});

					const std::size_t chainLimit = std::min(candidates.size(), static_cast<std::size_t>(RogueliteTuning::arcLinkMaximumChainTargets));
					std::vector<SecondaryCandidate> expectedChain(candidates.begin(), candidates.begin() + chainLimit);

					const auto obs1 = fireArcShotAndObserve(sim, pCenter, 120);
					CHECK_TRUE(caseName, obs1.fired && obs1.completed);
					CHECK_EQ(caseName, 1u, obs1.directHits.size());
					if (!obs1.directHits.empty()) {
						CHECK_EQ(caseName, 11, obs1.directHits[0].value);
					}
					CHECK_TRUE(caseName, obs1.arcDamages.empty());

					const auto obs2 = fireArcShotAndObserve(sim, pCenter, 120);
					CHECK_TRUE(caseName, obs2.fired && obs2.completed);
					CHECK_EQ(caseName, 1u, obs2.directHits.size());
					if (!obs2.directHits.empty()) {
						CHECK_EQ(caseName, 11, obs2.directHits[0].value);
					}
					CHECK_TRUE(caseName, obs2.arcDamages.empty());

					const auto obs3 = fireArcShotAndObserve(sim, pCenter, 120);
					CHECK_TRUE(caseName, obs3.fired && obs3.completed);
					CHECK_EQ(caseName, 1u, obs3.directHits.size());
					if (!obs3.directHits.empty()) {
						CHECK_EQ(caseName, 11, obs3.directHits[0].value);
					}
					CHECK_EQ(caseName, 1u + expectedChain.size(), obs3.arcDamages.size());

					int primArcCount = 0;
					for (const auto& ev : obs3.arcDamages) {
						if (ev.targetId == primId) {
							++primArcCount;
							CHECK_EQ(caseName, 4, ev.value);
							CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
						}
					}
					CHECK_EQ(caseName, 1, primArcCount);

					for (const auto& sec : expectedChain) {
						int secArcCount = 0;
						for (const auto& ev : obs3.arcDamages) {
							if (ev.targetId == sec.id) {
								++secArcCount;
								CHECK_EQ(caseName, 4, ev.value);
								CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
							}
						}
						CHECK_EQ(caseName, 1, secArcCount);
					}

					const GameSnapshot after = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(after, primId);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 37, t0->health);
					}
					for (const auto& sec : expectedChain) {
						const EnemySnapshot* ts = findEnemy(after, sec.id);
						CHECK_TRUE(caseName, ts != nullptr);
						if (ts != nullptr) {
							CHECK_EQ(caseName, sec.initialHp - 4, ts->health);
						}
					}
					for (std::size_t i = 1; i < targets.size(); ++i) {
						const EntityId tid = targets[i].id;
						const bool isChained = std::any_of(expectedChain.begin(), expectedChain.end(), [tid](const SecondaryCandidate& sc) { return sc.id == tid; });
						if (!isChained) {
							const EnemySnapshot* te = findEnemy(after, tid);
							CHECK_TRUE(caseName, te != nullptr);
							if (te != nullptr) {
								CHECK_TRUE(caseName, te->alive);
								CHECK_EQ(caseName, targets[i].health, te->health);
							}
						}
					}
				}
			}
		}

		// Concentrated (Build C): direct 11, primary arc 9 (11 * 0.80 = 8.8 -> 9), chain 4.
		// Primary total after 3 hits: 11*3 + 9 = 42. Secondaries: 4.
		{
			GameplayConfig concRoundCfg = arcConfig(500, 3, seedConc);
			concRoundCfg.playerProjectileDamage = 11;
			std::vector<GameEvent> selEvents;
			Simulation sim(concRoundCfg);
			const bool ready = prepareArcCombat(sim, ArcBuildKind::ConcentratedDischargeOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedArcTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 3u);
				if (targets.size() >= 3u) {
					const EntityId primId = targets[0].id;
					const Vec2 pCenter = boundsCenter(targets[0].bounds);

					struct SecondaryCandidate {
						EntityId id;
						float distSq;
						int initialHp;
					};
					std::vector<SecondaryCandidate> candidates;
					for (std::size_t i = 1; i < targets.size(); ++i) {
						const Vec2 c = boundsCenter(targets[i].bounds);
						const float dx = c.x - pCenter.x;
						const float dy = c.y - pCenter.y;
						const float dSq = dx * dx + dy * dy;
						if (dSq <= RogueliteTuning::arcLinkChainRadiusPixels * RogueliteTuning::arcLinkChainRadiusPixels) {
							candidates.push_back({ targets[i].id, dSq, targets[i].health });
						}
					}
					std::sort(candidates.begin(), candidates.end(), [](const SecondaryCandidate& a, const SecondaryCandidate& b) {
						if (std::fabs(a.distSq - b.distSq) > 0.0001f) {
							return a.distSq < b.distSq;
						}
						return a.id < b.id;
					});

					const std::size_t chainLimit = std::min(candidates.size(), static_cast<std::size_t>(RogueliteTuning::arcLinkMaximumChainTargets));
					std::vector<SecondaryCandidate> expectedChain(candidates.begin(), candidates.begin() + chainLimit);

					const auto obs1 = fireArcShotAndObserve(sim, pCenter, 120);
					CHECK_TRUE(caseName, obs1.fired && obs1.completed);
					CHECK_EQ(caseName, 1u, obs1.directHits.size());
					if (!obs1.directHits.empty()) {
						CHECK_EQ(caseName, 11, obs1.directHits[0].value);
					}
					CHECK_TRUE(caseName, obs1.arcDamages.empty());

					const auto obs2 = fireArcShotAndObserve(sim, pCenter, 120);
					CHECK_TRUE(caseName, obs2.fired && obs2.completed);
					CHECK_EQ(caseName, 1u, obs2.directHits.size());
					if (!obs2.directHits.empty()) {
						CHECK_EQ(caseName, 11, obs2.directHits[0].value);
					}
					CHECK_TRUE(caseName, obs2.arcDamages.empty());

					const auto obs3 = fireArcShotAndObserve(sim, pCenter, 120);
					CHECK_TRUE(caseName, obs3.fired && obs3.completed);
					CHECK_EQ(caseName, 1u, obs3.directHits.size());
					if (!obs3.directHits.empty()) {
						CHECK_EQ(caseName, 11, obs3.directHits[0].value);
					}
					CHECK_EQ(caseName, 1u + expectedChain.size(), obs3.arcDamages.size());

					int primArcCount = 0;
					for (const auto& ev : obs3.arcDamages) {
						if (ev.targetId == primId) {
							++primArcCount;
							CHECK_EQ(caseName, 9, ev.value);
							CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
						}
					}
					CHECK_EQ(caseName, 1, primArcCount);

					for (const auto& sec : expectedChain) {
						int secArcCount = 0;
						for (const auto& ev : obs3.arcDamages) {
							if (ev.targetId == sec.id) {
								++secArcCount;
								CHECK_EQ(caseName, 4, ev.value);
								CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
							}
						}
						CHECK_EQ(caseName, 1, secArcCount);
					}

					const GameSnapshot after = sim.snapshot();
					const EnemySnapshot* t0 = findEnemy(after, primId);
					CHECK_TRUE(caseName, t0 != nullptr);
					if (t0 != nullptr) {
						CHECK_EQ(caseName, targets[0].health - 42, t0->health);
					}
					for (const auto& sec : expectedChain) {
						const EnemySnapshot* ts = findEnemy(after, sec.id);
						CHECK_TRUE(caseName, ts != nullptr);
						if (ts != nullptr) {
							CHECK_EQ(caseName, sec.initialHp - 4, ts->health);
						}
					}
					for (std::size_t i = 1; i < targets.size(); ++i) {
						const EntityId tid = targets[i].id;
						const bool isChained = std::any_of(expectedChain.begin(), expectedChain.end(), [tid](const SecondaryCandidate& sc) { return sc.id == tid; });
						if (!isChained) {
							const EnemySnapshot* te = findEnemy(after, tid);
							CHECK_TRUE(caseName, te != nullptr);
							if (te != nullptr) {
								CHECK_TRUE(caseName, te->alive);
								CHECK_EQ(caseName, targets[i].health, te->health);
							}
						}
					}
				}
			}
		}

		// 2. Pause freezes charge and health
		{
			std::vector<GameEvent> selEvents;
			Simulation sim(arcConfig(5000, 2, seedExt));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (ready) {
				const auto targets = getSortedArcTargets(sim);
				CHECK_TRUE(caseName, targets.size() >= 3u);
				if (targets.size() >= 3u) {
					const Vec2 aim = boundsCenter(targets[0].bounds);
					// Hit 1: charge becomes 1
					fireArcShotAndObserve(sim, aim, 120);
					CHECK_EQ(caseName, 1, sim.snapshot().arcCharge);

					const GameSnapshot snapBeforePause = sim.snapshot();
					const EnemySnapshot* t0Before = findEnemy(snapBeforePause, targets[0].id);
					CHECK_TRUE(caseName, t0Before != nullptr);
					const int t0HpBeforePause = (t0Before != nullptr) ? t0Before->health : 0;

					// Pause
					InputCommand pauseCmd{};
					pauseCmd.pausePressed = true;
					sim.step(pauseCmd, fixedStep);
					CHECK_EQ(caseName, static_cast<int>(GameState::Paused), static_cast<int>(sim.state()));

					// Step 30 frames
					for (int step = 0; step < 30; ++step) {
						sim.step(InputCommand{}, fixedStep);
						const auto events = sim.consumeEvents();
						for (const auto& ev : events) {
							CHECK_NE(caseName, static_cast<int>(GameEventType::ProjectileHit), static_cast<int>(ev.type));
							CHECK_NE(caseName, static_cast<int>(GameEventType::DamageApplied), static_cast<int>(ev.type));
							CHECK_NE(caseName, static_cast<int>(GameEventType::ArcDamaged), static_cast<int>(ev.type));
						}
					}
					const GameSnapshot pausedSnap = sim.snapshot();
					CHECK_EQ(caseName, 1, pausedSnap.arcCharge);
					const EnemySnapshot* pausedT0 = findEnemy(pausedSnap, targets[0].id);
					CHECK_TRUE(caseName, pausedT0 != nullptr);
					if (pausedT0 != nullptr) {
						CHECK_EQ(caseName, t0HpBeforePause, pausedT0->health);
					}

					// Resume
					sim.step(pauseCmd, fixedStep);
					CHECK_EQ(caseName, static_cast<int>(GameState::Playing), static_cast<int>(sim.state()));

					// Hit 2: charge becomes 2
					fireArcShotAndObserve(sim, aim, 120);
					CHECK_EQ(caseName, 2, sim.snapshot().arcCharge);

					// Hit 3: discharge fires, charge becomes 0
					fireArcShotAndObserve(sim, aim, 120);
					CHECK_EQ(caseName, 0, sim.snapshot().arcCharge);
				}
			}
		}

		// 3. Wave boundary clears charge and Simulation::reset() cleanups
		{
			std::vector<GameEvent> selEvents;
			// Use base health 50:
			// In wave 2 (tier 0), enemy health is 50.
			// Direct hit is 100 (kills 50 hp in 1 shot).
			// Chain discharge damage is round(100 * 0.40) = 40.
			// With 4 enemies:
			// Shot 1 kills Target 0 (charge: 0 -> 1). Target 1, 2, 3 alive.
			// Shot 2 kills Target 1 (charge: 1 -> 2). Target 2, 3 alive.
			// Shot 3 kills Target 2 (charge: 2 -> 0 via discharge). Discharge chains to Target 3 with 40 damage.
			// Target 3 survives with 50 - 40 = 10 health! (Wave not cleared yet, charge is 0).
			// Shot 4 kills Target 3! Hit lands -> charge increments from 0 to 1, and Target 3 dies!
			// Without wave boundary cleanup, charge WOULD be 1.
			// Wave completion triggers UpgradeSelection and clears charge back to 0!
			Simulation sim(arcConfig(50, 3, seedExt));
			const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
			CHECK_TRUE(caseName, ready);
			if (!ready) {
				return;
			}

			// We are in Wave 2. There are 4 enemies: wave2Targets[0..3].
			const auto wave2Targets = getSortedArcTargets(sim);
			CHECK_EQ(caseName, 4u, wave2Targets.size());
			if (wave2Targets.size() < 4u) {
				return;
			}

			// Shot 1: kills wave2Targets[0], charge becomes 1
			const auto obs1 = fireArcShotAndObserve(sim, boundsCenter(wave2Targets[0].bounds), 120);
			CHECK_TRUE(caseName, obs1.fired && obs1.completed);
			CHECK_EQ(caseName, 1u, obs1.deaths.size());
			CHECK_EQ(caseName, 1, sim.snapshot().arcCharge);

			// Shot 2: kills wave2Targets[1], charge becomes 2
			const auto obs2 = fireArcShotAndObserve(sim, boundsCenter(wave2Targets[1].bounds), 120);
			CHECK_TRUE(caseName, obs2.fired && obs2.completed);
			CHECK_EQ(caseName, 1u, obs2.deaths.size());
			CHECK_EQ(caseName, 2, sim.snapshot().arcCharge);

			// Shot 3: kills wave2Targets[2], discharge fires and hits wave2Targets[3] for 40 damage
			// wave2Targets[3] has 50 hp -> 50 - 40 = 10 hp left, SURVIVES!
			// Charge is reset to 0 by the discharge
			const auto obs3 = fireArcShotAndObserve(sim, boundsCenter(wave2Targets[2].bounds), 120);
			CHECK_TRUE(caseName, obs3.fired && obs3.completed);
			CHECK_EQ(caseName, 1u, obs3.deaths.size());
			if (obs3.deaths.empty()) {
				return;
			}
			CHECK_EQ(caseName, wave2Targets[2].id, obs3.deaths[0].sourceId);
			CHECK_EQ(caseName, 1u, obs3.arcDamages.size());
			if (obs3.arcDamages.empty()) {
				return;
			}
			CHECK_EQ(caseName, 40, obs3.arcDamages[0].value);
			CHECK_EQ(caseName, wave2Targets[3].id, obs3.arcDamages[0].targetId);

			const GameSnapshot snapAfterShot3 = sim.snapshot();
			const EnemySnapshot* t3AfterShot3 = findEnemy(snapAfterShot3, wave2Targets[3].id);
			CHECK_TRUE(caseName, t3AfterShot3 != nullptr && t3AfterShot3->alive);
			if (t3AfterShot3 != nullptr) {
				CHECK_EQ(caseName, 10, t3AfterShot3->health);
			}
			CHECK_EQ(caseName, 0, snapAfterShot3.arcCharge);

			// Shot 4: kills wave2Targets[3]. This is hit #1 of a new cycle, which advances charge from 0 to 1!
			// Because wave2Targets[3] is the last living enemy, this frame simultaneously ends Wave 2.
			// Without wave boundary cleanup, charge WOULD be 1.
			const auto obs4 = fireArcShotAndObserve(sim, boundsCenter(wave2Targets[3].bounds), 120);
			CHECK_TRUE(caseName, obs4.fired && obs4.completed);
			CHECK_EQ(caseName, 1u, obs4.directHits.size());
			CHECK_EQ(caseName, 1u, obs4.deaths.size());
			if (obs4.deaths.empty()) {
				return;
			}
			CHECK_EQ(caseName, wave2Targets[3].id, obs4.deaths[0].sourceId);

			// Wave 2 is cleared and entered UpgradeSelection
			CHECK_EQ(caseName, static_cast<int>(GameState::UpgradeSelection), static_cast<int>(sim.state()));

			const GameSnapshot panelSnap = sim.snapshot();
			CHECK_TRUE(caseName, panelSnap.projectiles.empty());
			CHECK_EQ(caseName, 0, playerProjectileCount(panelSnap));
			// Wave boundary cleared arc charge from 1 back to 0!
			CHECK_EQ(caseName, 0, panelSnap.arcCharge);

			const int cardIdx = findStrengtheningOptionIndex(panelSnap, RogueliteStrengtheningType::ExtendedCircuit);
			CHECK_TRUE(caseName, cardIdx >= 0);
			if (cardIdx < 0) {
				return;
			}

			const bool waveStarted = takeOption(sim, cardIdx);
			CHECK_TRUE(caseName, waveStarted);
			CHECK_EQ(caseName, static_cast<int>(GameState::Playing), static_cast<int>(sim.state()));

			const GameSnapshot wave3Snap = sim.snapshot();
			CHECK_TRUE(caseName, wave3Snap.rogueliteStats.arcLink.enabled);
			CHECK_EQ(caseName, RogueliteTuning::extendedCircuitMaximumChainTargets, wave3Snap.rogueliteStats.arcLink.maximumChainTargets);
			CHECK_TRUE(caseName, wave3Snap.projectiles.empty());
			CHECK_EQ(caseName, 0, wave3Snap.arcCharge);

			// In Wave 3, establish non-zero charge (charge == 1)
			const auto wave3Targets = getSortedArcTargets(sim);
			CHECK_TRUE(caseName, !wave3Targets.empty());
			if (wave3Targets.empty()) {
				return;
			}
			const Vec2 aimW3 = boundsCenter(wave3Targets[0].bounds);
			const auto obsW3 = fireArcShotAndObserve(sim, aimW3, 120);
			CHECK_TRUE(caseName, obsW3.fired && obsW3.completed);
			CHECK_EQ(caseName, 1, sim.snapshot().arcCharge);

			// Fire a real player projectile into flight away from enemies (aiming up at y=300)
			// Using a bounded waiting loop to capture real PlayerShot without risking extra hits
			bool inFlightCreated = false;
			for (int step = 0; step < 120 && !inFlightCreated; ++step) {
				InputCommand fireCmd{};
				fireCmd.aimPosition = Vec2{ boundsCenter(sim.snapshot().player.bounds).x, 300.0f };
				fireCmd.fireHeld = true;
				sim.step(fireCmd, fixedStep);
				for (const auto& ev : sim.consumeEvents()) {
					if (ev.type == GameEventType::PlayerShot) {
						inFlightCreated = true;
						break;
					}
				}
			}
			CHECK_TRUE(caseName, inFlightCreated);
			if (!inFlightCreated) {
				return;
			}

			// Verify non-zero charge, player in-flight projectile, and core build in the SAME snapshot before reset
			const GameSnapshot flightSnap = sim.snapshot();
			CHECK_TRUE(caseName, playerProjectileCount(flightSnap) > 0);
			CHECK_EQ(caseName, 1, flightSnap.arcCharge);
			CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::ArcLink), static_cast<int>(flightSnap.selectedCore));
			CHECK_TRUE(caseName, flightSnap.rogueliteStats.arcLink.enabled);
			CHECK_EQ(caseName, RogueliteTuning::extendedCircuitMaximumChainTargets, flightSnap.rogueliteStats.arcLink.maximumChainTargets);

			// Perform reset and verify total cleanup
			sim.reset();
			const GameSnapshot resetSnap = sim.snapshot();
			CHECK_TRUE(caseName, resetSnap.projectiles.empty());
			CHECK_EQ(caseName, 0, playerProjectileCount(resetSnap));
			CHECK_EQ(caseName, 0, resetSnap.arcCharge);
			CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::None), static_cast<int>(resetSnap.selectedCore));
			CHECK_FALSE(caseName, resetSnap.rogueliteStats.arcLink.enabled);
			CHECK_EQ(caseName, 0, resetSnap.rogueliteStats.arcLink.maximumChainTargets);
		}
	}

	GameplayConfig arcObstacleConfig(
		int health,
		int maxWaves,
		std::uint32_t seed) {

		GameplayConfig config = fastConfig();
		config.randomSeed = seed;
		config.worldBounds = Rect{ 120.0f, 60.0f, 260.0f, 150.0f };
		config.playerStartPosition = Vec2{ 130.0f, 165.0f };
		config.playerSpawnSafeMargin = 8.0f;
		config.spawnMaxAttemptsPerEnemy = 512;
		config.enemyHealth = health;
		config.shooterHealth = health;
		config.fireInterval = 0.5f;
		config.maximumWaves = maxWaves;
		return config;
	}

	struct ArcObstacleTargets {
		EntityId primaryId = invalidEntityId;
		EntityId blockedSecondaryId = invalidEntityId;
		std::vector<EntityId> unblockedSecondaryIds;
		float blockedDistSq = 0.0f;
		std::vector<float> unblockedDistSq;
		bool valid = false;
	};

	struct ArcObstacleSetup {
		std::uint32_t seed = 0u;
		ArcObstacleTargets targets{};
		bool valid = false;
	};

	ArcObstacleTargets evaluateArcObstacleGeometry(const GameSnapshot& snap, const GameplayConfig& config) {
		ArcObstacleTargets result{};
		if (snap.obstacles.empty()) {
			return result;
		}

		const float projectileHalfSize = config.playerProjectileSize * 0.5f;
		const Vec2 playerCenter = boundsCenter(snap.player.bounds);
		const Vec2 projStartCenter{
			playerCenter.x + projectileHalfSize,
			playerCenter.y + projectileHalfSize
		};

		std::vector<const EnemySnapshot*> living;
		for (const auto& e : snap.enemies) {
			if (e.alive) {
				living.push_back(&e);
			}
		}
		if (living.size() < 4u) {
			return result;
		}

		const float maxRadius = RogueliteTuning::arcLinkChainRadiusPixels;
		const float maxRadiusSq = maxRadius * maxRadius;

		for (const auto* primCandidate : living) {
			const Vec2 aimTarget = boundsCenter(primCandidate->bounds);
			const Vec2 aimDelta{ aimTarget.x - playerCenter.x, aimTarget.y - playerCenter.y };
			const float aimDistance = std::hypot(aimDelta.x, aimDelta.y);
			if (aimDistance <= 0.0001f) {
				continue;
			}
			const Vec2 aimDir{ aimDelta.x / aimDistance, aimDelta.y / aimDistance };
			const float sweepDistance = aimDistance + 400.0f;
			const Vec2 projEndCenter{
				projStartCenter.x + aimDir.x * sweepDistance,
				projStartCenter.y + aimDir.y * sweepDistance
			};

			const float primContact = sweptPointContact(
				projStartCenter,
				projEndCenter,
				inflateRect(primCandidate->bounds, projectileHalfSize)
			);
			if (primContact < 0.0f) {
				continue;
			}

			// Verify no obstacle is touched earlier than or at same contact as primary along projectile path
			bool primBlocked = false;
			for (const auto& obs : snap.obstacles) {
				const float obsContact = sweptPointContact(
					projStartCenter,
					projEndCenter,
					inflateRect(obs.bounds, projectileHalfSize)
				);
				if (obsContact >= 0.0f && obsContact <= primContact) {
					primBlocked = true;
					break;
				}
			}
			if (primBlocked) {
				continue;
			}

			// Verify no other enemy is touched earlier than or at same contact as primary along projectile path
			for (const auto* other : living) {
				if (other->id == primCandidate->id) {
					continue;
				}
				const float otherContact = sweptPointContact(
					projStartCenter,
					projEndCenter,
					inflateRect(other->bounds, projectileHalfSize)
				);
				if (otherContact >= 0.0f && otherContact <= primContact) {
					primBlocked = true;
					break;
				}
			}
			if (primBlocked) {
				continue;
			}

			// Primary candidate confirmed directly hittable as earliest contact.
			// Now evaluate secondary candidates relative to primary center.
			const Vec2 primCenter = boundsCenter(primCandidate->bounds);

			struct CandidateTarget {
				EntityId id = invalidEntityId;
				float distSq = 0.0f;
			};
			std::vector<CandidateTarget> blockedCandidates;
			std::vector<CandidateTarget> unblockedCandidates;

			for (const auto* secCandidate : living) {
				if (secCandidate->id == primCandidate->id) {
					continue;
				}
				const Vec2 secCenter = boundsCenter(secCandidate->bounds);
				const float dx = secCenter.x - primCenter.x;
				const float dy = secCenter.y - primCenter.y;
				const float distSq = dx * dx + dy * dy;
				if (distSq > maxRadiusSq) {
					continue;
				}

				bool rayHitsObstacle = false;
				for (const auto& obs : snap.obstacles) {
					if (segmentIntersectsRect(primCenter, secCenter, obs.bounds)) {
						rayHitsObstacle = true;
						break;
					}
				}

				if (rayHitsObstacle) {
					blockedCandidates.push_back({ secCandidate->id, distSq });
				} else {
					unblockedCandidates.push_back({ secCandidate->id, distSq });
				}
			}

			// Requirement: at least 1 blocked secondary and at least 2 unblocked secondaries
			if (blockedCandidates.empty() || unblockedCandidates.size() < 2u) {
				continue;
			}

			auto compareCandidate = [](const CandidateTarget& a, const CandidateTarget& b) {
				if (a.distSq != b.distSq) {
					return a.distSq < b.distSq;
				}
				return a.id < b.id;
			};

			std::sort(blockedCandidates.begin(), blockedCandidates.end(), compareCandidate);
			std::sort(unblockedCandidates.begin(), unblockedCandidates.end(), compareCandidate);

			const auto& bestBlocked = blockedCandidates[0];
			const auto& unblocked0 = unblockedCandidates[0];
			const auto& unblocked1 = unblockedCandidates[1];

			// Strict distance quota constraint: blocked target must be strictly closer than BOTH expected chain targets!
			if (bestBlocked.distSq < unblocked0.distSq && bestBlocked.distSq < unblocked1.distSq) {
				result.primaryId = primCandidate->id;
				result.blockedSecondaryId = bestBlocked.id;
				result.blockedDistSq = bestBlocked.distSq;

				const std::size_t chainLimit = std::min(
					unblockedCandidates.size(),
					static_cast<std::size_t>(RogueliteTuning::arcLinkMaximumChainTargets)
				);
				for (std::size_t i = 0; i < chainLimit; ++i) {
					result.unblockedSecondaryIds.push_back(unblockedCandidates[i].id);
					result.unblockedDistSq.push_back(unblockedCandidates[i].distSq);
				}
				result.valid = true;
				return result;
			}
		}

		return result;
	}

	ArcObstacleSetup findArcObstacleBlockingSeed() {
		const int candidateOrder[] = { 39 };
		for (int candidate : candidateOrder) {
			const std::uint32_t seed = strengtheningSeed(candidate);
			const GameplayConfig cfg = arcObstacleConfig(5000, 3, seed);
			Simulation sim(cfg);
			std::vector<GameEvent> selEvents;
			if (!prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents)) {
				continue;
			}
			const auto targets = evaluateArcObstacleGeometry(sim.snapshot(), cfg);
			if (targets.valid) {
				return { seed, targets, true };
			}
		}

		for (int candidate = 0; candidate < strengtheningSeedCount; ++candidate) {
			if (candidate == 39) {
				continue;
			}
			const std::uint32_t seed = strengtheningSeed(candidate);
			const GameplayConfig cfg = arcObstacleConfig(5000, 3, seed);
			Simulation sim(cfg);
			std::vector<GameEvent> selEvents;
			if (!prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents)) {
				continue;
			}
			const auto targets = evaluateArcObstacleGeometry(sim.snapshot(), cfg);
			if (targets.valid) {
				return { seed, targets, true };
			}
		}

		return ArcObstacleSetup{};
	}

	void checkArcLinkObstacleBlockingThroughSimulation() {
		const char* caseName = "arc link obstacle blocking through simulation";

		// 1. Locate deterministic obstacle seed & candidate geometry
		const ArcObstacleSetup setup = findArcObstacleBlockingSeed();
		CHECK_TRUE(caseName, setup.valid);
		if (!setup.valid) {
			return;
		}

		// 2. Prepare real ArcLink core combat in fresh Simulation with identical config and preparation path
		const GameplayConfig runConfig = arcObstacleConfig(5000, 3, setup.seed);
		std::vector<GameEvent> selEvents;
		Simulation sim(runConfig);
		const bool ready = prepareArcCombat(sim, ArcBuildKind::CoreOnly, selEvents);
		CHECK_TRUE(caseName, ready);
		if (!ready) {
			return;
		}

		// 3. Re-evaluate geometry directly on named initSnap
		const GameSnapshot initSnap = sim.snapshot();
		CHECK_FALSE(caseName, initSnap.obstacles.empty());
		if (initSnap.obstacles.empty()) {
			return;
		}

		const auto liveTargets = evaluateArcObstacleGeometry(initSnap, runConfig);
		CHECK_TRUE(caseName, liveTargets.valid);
		if (!liveTargets.valid) {
			return;
		}

		// Verify re-evaluated entity IDs match the setup
		CHECK_EQ(caseName, setup.targets.primaryId, liveTargets.primaryId);
		CHECK_EQ(caseName, setup.targets.blockedSecondaryId, liveTargets.blockedSecondaryId);
		CHECK_TRUE(caseName, liveTargets.unblockedSecondaryIds.size() >= 2u);
		if (liveTargets.unblockedSecondaryIds.size() < 2u) {
			return;
		}
		CHECK_EQ(caseName, setup.targets.unblockedSecondaryIds[0], liveTargets.unblockedSecondaryIds[0]);
		CHECK_EQ(caseName, setup.targets.unblockedSecondaryIds[1], liveTargets.unblockedSecondaryIds[1]);

		// Entity resolution in initSnap
		const EnemySnapshot* primInit = findEnemy(initSnap, liveTargets.primaryId);
		const EnemySnapshot* blockedInit = findEnemy(initSnap, liveTargets.blockedSecondaryId);
		const EnemySnapshot* unblockedInit0 = findEnemy(initSnap, liveTargets.unblockedSecondaryIds[0]);
		const EnemySnapshot* unblockedInit1 = findEnemy(initSnap, liveTargets.unblockedSecondaryIds[1]);

		CHECK_TRUE(caseName, primInit != nullptr && primInit->alive);
		CHECK_TRUE(caseName, blockedInit != nullptr && blockedInit->alive);
		CHECK_TRUE(caseName, unblockedInit0 != nullptr && unblockedInit0->alive);
		CHECK_TRUE(caseName, unblockedInit1 != nullptr && unblockedInit1->alive);
		if (!primInit || !blockedInit || !unblockedInit0 || !unblockedInit1) {
			return;
		}

		// Re-calculate live centers and distance squared on initSnap
		const Vec2 primCenter = boundsCenter(primInit->bounds);
		const Vec2 blockedCenter = boundsCenter(blockedInit->bounds);
		const Vec2 unblockedCenter0 = boundsCenter(unblockedInit0->bounds);
		const Vec2 unblockedCenter1 = boundsCenter(unblockedInit1->bounds);

		const float maxRadiusSq = RogueliteTuning::arcLinkChainRadiusPixels * RogueliteTuning::arcLinkChainRadiusPixels;
		const float liveBlockedDistSq = (blockedCenter.x - primCenter.x) * (blockedCenter.x - primCenter.x) +
			(blockedCenter.y - primCenter.y) * (blockedCenter.y - primCenter.y);
		const float liveUnblockedDistSq0 = (unblockedCenter0.x - primCenter.x) * (unblockedCenter0.x - primCenter.x) +
			(unblockedCenter0.y - primCenter.y) * (unblockedCenter0.y - primCenter.y);
		const float liveUnblockedDistSq1 = (unblockedCenter1.x - primCenter.x) * (unblockedCenter1.x - primCenter.x) +
			(unblockedCenter1.y - primCenter.y) * (unblockedCenter1.y - primCenter.y);

		CHECK_TRUE(caseName, liveBlockedDistSq <= maxRadiusSq);
		CHECK_TRUE(caseName, liveUnblockedDistSq0 <= maxRadiusSq);
		CHECK_TRUE(caseName, liveUnblockedDistSq1 <= maxRadiusSq);

		// Distance relationship: blocked target is strictly closer than both unblocked targets!
		CHECK_TRUE(caseName, liveBlockedDistSq < liveUnblockedDistSq0);
		CHECK_TRUE(caseName, liveBlockedDistSq < liveUnblockedDistSq1);

		// Tie-breaking order check between the two unblocked targets
		if (liveUnblockedDistSq0 == liveUnblockedDistSq1) {
			CHECK_TRUE(caseName, liveTargets.unblockedSecondaryIds[0] < liveTargets.unblockedSecondaryIds[1]);
		} else {
			CHECK_TRUE(caseName, liveUnblockedDistSq0 < liveUnblockedDistSq1);
		}

		// Obstacle line of sight check on initSnap:
		// 1. Ray between primary and blocked secondary intersects at least one obstacle
		bool blockedRayHitsObs = false;
		for (const auto& obs : initSnap.obstacles) {
			if (segmentIntersectsRect(primCenter, blockedCenter, obs.bounds)) {
				blockedRayHitsObs = true;
				break;
			}
		}
		CHECK_TRUE(caseName, blockedRayHitsObs);

		// 2. Rays between primary and both unblocked secondaries do NOT intersect any obstacle
		for (const auto& obs : initSnap.obstacles) {
			CHECK_FALSE(caseName, segmentIntersectsRect(primCenter, unblockedCenter0, obs.bounds));
			CHECK_FALSE(caseName, segmentIntersectsRect(primCenter, unblockedCenter1, obs.bounds));
		}

		// 4. Pre-shot build and tuning verification (Requirement 4)
		CHECK_EQ(caseName, static_cast<int>(RogueliteCoreType::ArcLink), static_cast<int>(initSnap.selectedCore));
		CHECK_TRUE(caseName, initSnap.rogueliteStats.arcLink.enabled);
		CHECK_NEAR(caseName, 1.0f, initSnap.rogueliteStats.damageMultiplier);
		CHECK_EQ(caseName, 100, runConfig.playerProjectileDamage);
		CHECK_NEAR(caseName, RogueliteTuning::arcLinkPrimaryTargetMultiplier, initSnap.rogueliteStats.arcLink.primaryTargetMultiplier);
		CHECK_NEAR(caseName, RogueliteTuning::arcLinkChainMultiplier, initSnap.rogueliteStats.arcLink.chainMultiplier);
		CHECK_NEAR(caseName, RogueliteTuning::arcLinkChainRadiusPixels, initSnap.rogueliteStats.arcLink.chainRadiusPixels);
		CHECK_EQ(caseName, RogueliteTuning::arcLinkMaximumChainTargets, initSnap.rogueliteStats.arcLink.maximumChainTargets);
		CHECK_EQ(caseName, 0, initSnap.arcCharge);

		// Target health check: ensure sufficient health to survive all shots without deaths
		const int primInitialHp = primInit->health;
		const int blockedInitialHp = blockedInit->health;
		const int unblockedInitialHp0 = unblockedInit0->health;
		const int unblockedInitialHp1 = unblockedInit1->health;

		CHECK_TRUE(caseName, primInitialHp > 340);
		CHECK_TRUE(caseName, blockedInitialHp > 0);
		CHECK_TRUE(caseName, unblockedInitialHp0 > 40);
		CHECK_TRUE(caseName, unblockedInitialHp1 > 40);

		// 5. Fire 3 shots: verify 0 -> 1 -> 2 -> 0 charge cycle and direct hits
		const auto res = fireThreeShotsAndVerify(sim, caseName, liveTargets.primaryId, primCenter, 100, "obstacle-blocked-chain");
		CHECK_TRUE(caseName, res.success);
		if (!res.success) {
			return;
		}

		// 6. Across all three shots, verify blocked target never received any event
		const EntityId blockedId = liveTargets.blockedSecondaryId;
		auto verifyTargetUntouched = [&](const ArcShotObservation& shotObs) {
			for (const auto& ev : shotObs.allHits) {
				CHECK_NE(caseName, blockedId, ev.targetId);
			}
			for (const auto& ev : shotObs.directHits) {
				CHECK_NE(caseName, blockedId, ev.targetId);
			}
			for (const auto& ev : shotObs.allDamages) {
				CHECK_NE(caseName, blockedId, ev.targetId);
			}
			for (const auto& ev : shotObs.arcDamages) {
				CHECK_NE(caseName, blockedId, ev.targetId);
			}
			for (const auto& pev : shotObs.arcDischarges) {
				CHECK_NE(caseName, blockedId, pev.targetId);
			}
		};

		verifyTargetUntouched(res.shot1);
		verifyTargetUntouched(res.shot2);
		verifyTargetUntouched(res.shot3);

		// 7. Shot 3 specific verification (Requirement 4):
		// ArcDamaged total count must be exactly 3 (1 primary + 2 unblocked secondaries)
		CHECK_EQ(caseName, 3u, res.shot3.arcDamages.size());

		// Primary ArcDamaged
		int primArcCount = 0;
		for (const auto& ev : res.shot3.arcDamages) {
			if (ev.targetId == liveTargets.primaryId) {
				++primArcCount;
				CHECK_EQ(caseName, 40, ev.value);
				CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
			}
		}
		CHECK_EQ(caseName, 1, primArcCount);

		// Unblocked secondary 0 ArcDamaged
		int sec0ArcCount = 0;
		for (const auto& ev : res.shot3.arcDamages) {
			if (ev.targetId == liveTargets.unblockedSecondaryIds[0]) {
				++sec0ArcCount;
				CHECK_EQ(caseName, 40, ev.value);
				CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
			}
		}
		CHECK_EQ(caseName, 1, sec0ArcCount);

		// Unblocked secondary 1 ArcDamaged
		int sec1ArcCount = 0;
		for (const auto& ev : res.shot3.arcDamages) {
			if (ev.targetId == liveTargets.unblockedSecondaryIds[1]) {
				++sec1ArcCount;
				CHECK_EQ(caseName, 40, ev.value);
				CHECK_EQ(caseName, static_cast<int>(GameEntityKind::Player), static_cast<int>(ev.sourceKind));
			}
		}
		CHECK_EQ(caseName, 1, sec1ArcCount);

		// ArcDischarged presentation events: exactly 2, corresponding to the two unblocked secondaries
		CHECK_EQ(caseName, 2u, res.shot3.arcDischarges.size());
		if (res.shot3.arcDischarges.size() == 2u) {
			for (std::size_t i = 0; i < 2u; ++i) {
				const auto& pev = res.shot3.arcDischarges[i];
				const EntityId expectedTargetId = liveTargets.unblockedSecondaryIds[i];
				CHECK_EQ(caseName, expectedTargetId, pev.targetId);
				CHECK_EQ(caseName, playerEntityId, pev.sourceId);
				CHECK_EQ(caseName, 40, pev.value);
				CHECK_TRUE(caseName, pev.hasEndPosition);

				CHECK_NEAR(caseName, primCenter.x, pev.position.x);
				CHECK_NEAR(caseName, primCenter.y, pev.position.y);

				const Vec2 expEnd = (i == 0) ? unblockedCenter0 : unblockedCenter1;
				CHECK_NEAR(caseName, expEnd.x, pev.endPosition.x);
				CHECK_NEAR(caseName, expEnd.y, pev.endPosition.y);
			}
		}

		// 8. Final snapshot verification: health, survivability, score, and shooting end state
		const GameSnapshot finalSnap = sim.snapshot();

		// Primary took 3 direct hits of 100 + 1 arc bonus of 40 = 340
		const EnemySnapshot* primFinal = findEnemy(finalSnap, liveTargets.primaryId);
		CHECK_TRUE(caseName, primFinal != nullptr && primFinal->alive);
		if (primFinal) {
			CHECK_EQ(caseName, primInitialHp - 340, primFinal->health);
		}

		// Blocked target: 100% untouched!
		const EnemySnapshot* blockedFinal = findEnemy(finalSnap, liveTargets.blockedSecondaryId);
		CHECK_TRUE(caseName, blockedFinal != nullptr && blockedFinal->alive);
		if (blockedFinal) {
			CHECK_EQ(caseName, blockedInitialHp, blockedFinal->health);
		}

		// Unblocked secondaries: each took 40 arc damage
		const EnemySnapshot* unblockedFinal0 = findEnemy(finalSnap, liveTargets.unblockedSecondaryIds[0]);
		CHECK_TRUE(caseName, unblockedFinal0 != nullptr && unblockedFinal0->alive);
		if (unblockedFinal0) {
			CHECK_EQ(caseName, unblockedInitialHp0 - 40, unblockedFinal0->health);
		}

		const EnemySnapshot* unblockedFinal1 = findEnemy(finalSnap, liveTargets.unblockedSecondaryIds[1]);
		CHECK_TRUE(caseName, unblockedFinal1 != nullptr && unblockedFinal1->alive);
		if (unblockedFinal1) {
			CHECK_EQ(caseName, unblockedInitialHp1 - 40, unblockedFinal1->health);
		}

		// Any other enemies in the scene must also be untouched
		for (const auto& e : finalSnap.enemies) {
			if (e.id != liveTargets.primaryId &&
				e.id != liveTargets.blockedSecondaryId &&
				e.id != liveTargets.unblockedSecondaryIds[0] &&
				e.id != liveTargets.unblockedSecondaryIds[1]) {
				const EnemySnapshot* initOther = findEnemy(initSnap, e.id);
				if (initOther) {
					CHECK_TRUE(caseName, e.alive);
					CHECK_EQ(caseName, initOther->health, e.health);
				}
			}
		}

		// Score unchanged, no deaths in any shot
		CHECK_EQ(caseName, initSnap.score, finalSnap.score);
		CHECK_TRUE(caseName, res.shot1.deaths.empty());
		CHECK_TRUE(caseName, res.shot2.deaths.empty());
		CHECK_TRUE(caseName, res.shot3.deaths.empty());

		// Clean shooting end state (shooting complete, no hanging projectiles, 0 charge):
		CHECK_EQ(caseName, 0, finalSnap.arcCharge);
		CHECK_EQ(caseName, 0, playerProjectileCount(finalSnap));
	}

	void checkEachCoreChangesCombat() {
		const char* caseName = "each core changes combat";
		checkPiercingProjectileLifetimeHits(false);
		checkPiercingProjectileLifetimeHits(true);

		std::vector<int> focusDamages;
		std::vector<int> piercingDamages;
		std::vector<int> arcSecondaryDamages;

		for (int coreIndex = 0; coreIndex < 3; ++coreIndex) {
			GameplayConfig config = sceneConfig();
			config.maximumWaves = 2;
			Simulation simulation(config);

			std::vector<int> ignored;
			const bool reachedCorePanel = runUntil(
				simulation,
				maximumFrameBudget,
				true,
				true,
				{},
				ignored
			);
			CHECK_TRUE(caseName, reachedCorePanel);
			if (!reachedCorePanel) {
				return;
			}
			const bool selectedCore = takeOption(simulation, coreIndex);
			CHECK_TRUE(caseName, selectedCore);
			if (!selectedCore) {
				return;
			}

			const GameSnapshot snapshot = simulation.snapshot();
			CHECK_EQ(
				caseName,
				coreIndex,
				static_cast<int>(snapshot.selectedCore) - 1
			);

			std::vector<int> damages;
			collectDamages(
				simulation,
				80,
				damages,
				{ GameEventType::DamageApplied }
			);
			CHECK_TRUE(caseName, !damages.empty());

			if (coreIndex == 0) {
				focusDamages = damages;
			}
			else if (coreIndex == 1) {
				piercingDamages = damages;
			}
			else {
				// The arc hits a second enemy, which is appended damage and
				// never a second settlement of the primary target.
				std::vector<int> arcDamages;
				collectDamages(
					simulation,
					80,
					arcDamages,
					{ GameEventType::ArcDamaged }
				);
				arcSecondaryDamages = arcDamages;
			}
		}

		// Focus fire: the first shot carries no bonus and every following hit
		// on the same target adds one authored stack, capped by the table.
		CHECK_TRUE(caseName, focusDamages.size() >= 5);
		if (focusDamages.size() >= 5u) {
			CHECK_EQ(caseName, 100, focusDamages[0]);
			CHECK_EQ(caseName, 110, focusDamages[1]);
			CHECK_EQ(caseName, 120, focusDamages[2]);
			CHECK_EQ(caseName, 130, focusDamages[3]);
			CHECK_EQ(caseName, 130, focusDamages[4]);
		}

		// Piercing rounds: the first target takes the authored bonus and the
		// extra target takes the reduced share. The wave spawns three enemies,
		// so a legal shot can reach the extra target and the reduced share must
		// be observed.
		CHECK_TRUE(caseName, !piercingDamages.empty());
		const auto piercingMaximum = std::max_element(
			piercingDamages.begin(),
			piercingDamages.end()
		);
		if (piercingMaximum != piercingDamages.end()) {
			CHECK_EQ(caseName, 110, *piercingMaximum);
		}
		CHECK_TRUE(
			caseName,
			std::find(
				piercingDamages.begin(),
				piercingDamages.end(),
				60
			) != piercingDamages.end()
		);

		// Arc link: a discharge is appended damage with its own event, and it
		// never exceeds the authored primary multiplier of a base shot.
		CHECK_TRUE(caseName, !arcSecondaryDamages.empty());
		const auto arcMaximum = std::max_element(
			arcSecondaryDamages.begin(),
			arcSecondaryDamages.end()
		);
		if (arcMaximum != arcSecondaryDamages.end()) {
			CHECK_EQ(caseName, 40, *arcMaximum);
		}
	}

	void checkLegacyRunsStayLegacy() {
		const char* caseName = "legacy runs stay legacy";

		GameplayConfig config = fastConfig();
		config.ruleset = GameplayRuleset::Legacy;
		config.maximumWaves = 6;
		config.enemyHealth = 4;
		config.shooterHealth = 4;
		config.enemyContactDamage = 0;
		config.enemyBaseSpeed = 0.0f;
		config.enemySpeedStep = 0.0f;
		config.playerProjectileDamage = 100;
		config.magazineCapacity = 60;
		config.fireInterval = 0.05f;
		config.waveIntermissionDuration = 0.0f;
		Simulation simulation(config);
		int legacyPanels = 0;

		for (int wave = 0; wave < 4; ++wave) {
			std::vector<int> ignored;
			const bool reached = runUntil(
				simulation,
				maximumFrameBudget,
				true,
				true,
				{},
				ignored
			);
			if (!reached) {
				break;
			}

			const GameSnapshot snapshot = simulation.snapshot();
			++legacyPanels;
			CHECK_EQ(
				caseName,
				static_cast<int>(UpgradePanelKind::Legacy),
				static_cast<int>(snapshot.panelKind)
			);
			CHECK_EQ(caseName, 0, snapshot.rogueliteOptionCount);
			CHECK_EQ(
				caseName,
				static_cast<int>(RogueliteCoreType::None),
				static_cast<int>(snapshot.selectedCore)
			);
			CHECK_TRUE(caseName, snapshot.upgradeOptionCount > 0);
			CHECK_TRUE(
				caseName,
				!gameplayRulesetIsRoguelite(snapshot.ruleset)
			);

			for (int index = 0;
				index < snapshot.rogueliteOptionCount;
				++index) {
				CHECK_EQ(
					caseName,
					static_cast<int>(
						RogueliteOptionKind::None),
					static_cast<int>(
						snapshot.rogueliteOptions[index]
							.kind)
				);
			}

			const bool selected = takeOption(simulation, 0);
			CHECK_TRUE(caseName, selected);
			if (!selected) {
				break;
			}
		}
		CHECK_EQ(caseName, 2, legacyPanels);
		CHECK_EQ(caseName, static_cast<int>(GameState::Victory),
			static_cast<int>(simulation.state()));
	}

	void checkReplayTapeCarriesTheRuleset() {
		const char* caseName = "replay tape carries the ruleset";

		ReplayTape tape{};
		tape.randomSeed = loopSeed;
		tape.mapId = MapId::SplitCorridors;
		tape.ruleset = GameplayRuleset::Roguelite;
		tape.fixedDt = fixedStep;
		tape.frames.push_back(ReplayFrame{ 1, InputCommand{} });

		InputCommand selection{};
		selection.upgradeSelection = 2;
		tape.frames.push_back(ReplayFrame{ 2, selection });

		std::ostringstream output;
		std::string error;
		CHECK_TRUE(caseName, writeReplay(output, tape, error));
		const std::string text = output.str();
		CHECK_TRUE(
			caseName,
			text.find("RULESET 1") != std::string::npos
		);

		ReplayTape restored{};
		std::istringstream input{ text };
		CHECK_TRUE(caseName, readReplay(input, restored, error));
		CHECK_EQ(caseName, ReplayTape::currentVersion, restored.version);
		CHECK_EQ(caseName, loopSeed, restored.randomSeed);
		CHECK_EQ(
			caseName,
			static_cast<int>(MapId::SplitCorridors),
			static_cast<int>(restored.mapId)
		);
		CHECK_EQ(
			caseName,
			static_cast<int>(GameplayRuleset::Roguelite),
			static_cast<int>(restored.ruleset)
		);
		CHECK_NEAR(caseName, fixedStep, restored.fixedDt);
		CHECK_EQ(caseName, 2, restored.frames.size());
		if (restored.frames.size() != 2u) {
			return;
		}
		CHECK_EQ(
			caseName,
			2,
			restored.frames[1].command.upgradeSelection
		);

		// A legacy tape keeps working and is restored as a legacy run.
		ReplayTape legacy = tape;
		legacy.ruleset = GameplayRuleset::Legacy;
		std::ostringstream legacyOutput;
		CHECK_TRUE(
			caseName,
			writeReplay(legacyOutput, legacy, error)
		);
		CHECK_TRUE(
			caseName,
			legacyOutput.str().find("RULESET 0") !=
				std::string::npos
		);

		ReplayTape legacyRestored{};
		std::istringstream legacyInput{ legacyOutput.str() };
		CHECK_TRUE(
			caseName,
			readReplay(legacyInput, legacyRestored, error)
		);
		CHECK_EQ(
			caseName,
			static_cast<int>(GameplayRuleset::Legacy),
			static_cast<int>(legacyRestored.ruleset)
		);
	}

	void checkOldTapeVersionsRestoreLegacy() {
		const char* caseName = "old tape versions restore legacy";

		// A version 3 tape has no RULESET field at all.
		const std::string versionThree =
			"NEON_REPLAY 3\n"
			"SEED 4242\n"
			"MAP 2\n"
			"FIXED_DT 0.016666668\n"
			"FRAMES 1\n"
			"FRAME 1 0 0 0 0 1 0 0 0 1\n"
			"END\n";

		ReplayTape restored{};
		std::string error;
		std::istringstream input{ versionThree };
		CHECK_TRUE(caseName, readReplay(input, restored, error));
		CHECK_EQ(caseName, 3u, restored.version);
		CHECK_EQ(
			caseName,
			static_cast<int>(MapId::SplitCorridors),
			static_cast<int>(restored.mapId)
		);
		CHECK_EQ(
			caseName,
			static_cast<int>(GameplayRuleset::Legacy),
			static_cast<int>(restored.ruleset)
		);
		CHECK_EQ(caseName, 1u, restored.frames.size());
	}

	void checkBrokenRulesetHeaderFails() {
		const char* caseName = "broken ruleset header fails";

		const std::string missingRuleset =
			"NEON_REPLAY 4\n"
			"SEED 4242\n"
			"MAP 2\n"
			"FIXED_DT 0.016666668\n"
			"FRAMES 0\n"
			"END\n";

		const std::string unknownRuleset =
			"NEON_REPLAY 4\n"
			"SEED 4242\n"
			"MAP 2\n"
			"RULESET 7\n"
			"FIXED_DT 0.016666668\n"
			"FRAMES 0\n"
			"END\n";

		for (int pass = 0; pass < 2; ++pass) {
			const std::string& text =
				pass == 0 ? missingRuleset : unknownRuleset;

			ReplayTape tape{};
			tape.randomSeed = 777u;
			tape.mapId = MapId::Crossfire;
			tape.ruleset = GameplayRuleset::Roguelite;
			tape.fixedDt = 0.5f;

			std::string error;
			std::istringstream input{ text };
			CHECK_FALSE(caseName, readReplay(input, tape, error));

			// A rejected tape must not have polluted the output object.
			CHECK_EQ(caseName, 777u, tape.randomSeed);
			CHECK_EQ(
				caseName,
				static_cast<int>(MapId::Crossfire),
				static_cast<int>(tape.mapId)
			);
			CHECK_EQ(
				caseName,
				static_cast<int>(GameplayRuleset::Roguelite),
				static_cast<int>(tape.ruleset)
			);
			CHECK_NEAR(caseName, 0.5f, tape.fixedDt);
			CHECK_EQ(caseName, 0u, tape.frames.size());
		}
	}

	void checkPreviewMatchesTheAppliedBuild() {
		const char* caseName = "preview matches the applied build";

		GameplayConfig config = sceneConfig();
		Simulation simulation(config);

		std::vector<int> ignored;
		const bool reachedCorePanel = runUntil(
			simulation,
			maximumFrameBudget,
			true,
			true,
			{},
			ignored
		);
		CHECK_TRUE(caseName, reachedCorePanel);
		if (!reachedCorePanel) {
			return;
		}
		const bool selectedCore = takeOption(simulation, 1);
		CHECK_TRUE(caseName, selectedCore);
		if (!selectedCore) {
			return;
		}

		const GameSnapshot panel = simulation.snapshot();
		CHECK_TRUE(
			caseName,
			panel.panelKind ==
				UpgradePanelKind::RogueliteStrengthening ||
			panel.panelKind ==
				UpgradePanelKind::None
		);

		// Wait through the same bounded, diagnosed path as other panel tests.
		const bool reachedNext = runUntil(simulation, maximumFrameBudget,
			true, true, {}, ignored);
		CHECK_TRUE(caseName, reachedNext);
		if (!reachedNext) {
			return;
		}

		const GameSnapshot offered = simulation.snapshot();
		CHECK_EQ(caseName,
			static_cast<int>(UpgradePanelKind::RogueliteStrengthening),
			static_cast<int>(offered.panelKind));
		if (offered.panelKind != UpgradePanelKind::RogueliteStrengthening) {
			return;
		}
		CHECK_TRUE(caseName, offered.rogueliteOptionCount > 0);
		if (offered.rogueliteOptionCount <= 0) {
			return;
		}

		int chosen = 0;
		for (int index = 0;
			index < offered.rogueliteOptionCount;
			++index) {
			if (offered.rogueliteOptions[index].strengthening !=
				RogueliteStrengtheningType::None) {
				chosen = index;
				break;
			}
		}

		const RogueliteOptionSnapshot& option =
			offered.rogueliteOptions[chosen];
		const RogueliteStats preview = option.nextStats;
		const float previewDamage = preview.damageMultiplier;
		const int previewMagazine = preview.magazineCapacity;
		const int previewMaximumHealth = preview.maximumHealth;
		const float previewMoveSpeed = preview.moveSpeed;

		const bool selectedPreview = takeOption(simulation, chosen);
		CHECK_TRUE(caseName, selectedPreview);
		if (!selectedPreview) {
			return;
		}

		const GameSnapshot applied = simulation.snapshot();
		CHECK_NEAR(
			caseName,
			previewDamage,
			applied.rogueliteStats.damageMultiplier
		);
		CHECK_EQ(
			caseName,
			previewMagazine,
			applied.rogueliteStats.magazineCapacity
		);
		CHECK_EQ(
			caseName,
			previewMaximumHealth,
			applied.rogueliteStats.maximumHealth
		);
		CHECK_NEAR(
			caseName,
			previewMoveSpeed,
			applied.rogueliteStats.moveSpeed
		);
	}

	// Armor Core. The heal is the part of this card that is visible in the
	// player snapshot, and it happens exactly once, in the frame that applies
	// the selection. The wound is real contact damage, and it cannot change
	// while a panel is open, because the panel freezes the world.
	void checkArmorCoreHealsOnlyOnSelection() {
		const char* caseName = "armor core heals only on selection";

		// Enemies that walk into the player wound it for real, without any
		// private setter, and the player is healthy enough to survive every
		// wave the plan has to walk through.
		GameplayConfig config = generalCardConfig();
		config.playerInitialHealth = 1000;
		config.enemyHealth = 8;
		config.shooterHealth = 8;
		config.magazineCapacity = 200;
		config.enemyBaseSpeed = 200.0f;
		config.enemySpeedStep = 0.0f;
		config.enemyContactDamage = 1;

		const StrengtheningPlan plan = planStrengthening(
			RogueliteStrengtheningType::ArmorCore,
			2
		);
		CHECK_TRUE(caseName, plan.valid);
		if (!plan.valid) {
			return;
		}

		for (int level = 1; level <= 2; ++level) {
			GameplayConfig runConfig = config;
			runConfig.randomSeed = plan.seed;
			Simulation simulation(runConfig);

			const int nodesToVisit = level == 1
				? plan.firstLevelNode + 1
				: plan.secondLevelNode + 1;

			int targetLevel = 0;
			std::vector<NodeObservation> observed;
			const bool replayed = replayStrengtheningPlan(
				simulation,
				plan,
				RogueliteStrengtheningType::ArmorCore,
				nodesToVisit,
				caseName,
				targetLevel,
				observed
			);
			CHECK_TRUE(caseName, replayed);
			if (!replayed) {
				return;
			}
			CHECK_EQ(caseName, level, targetLevel);

			int takenNode = -1;
			for (int node = 0;
				node < static_cast<int>(observed.size());
				++node) {
				if (observed[node].targetTaken) {
					takenNode = node;
				}
			}
			CHECK_TRUE(caseName, takenNode >= 0);
			if (takenNode < 0 ||
				takenNode >= static_cast<int>(observed.size())) {
				return;
			}
			const NodeObservation& taken =
				observed[takenNode];
			CHECK_TRUE(
				caseName,
				taken.offered ==
					RogueliteStrengtheningType::ArmorCore
			);
			CHECK_EQ(caseName, level - 1, taken.levelBefore);
			CHECK_EQ(caseName, 2, taken.maximumLevel);

			// The real maximum health is the authored base plus fifteen per
			// level, and it is the maximum the player snapshot reports.
			const int expectedMaximum =
				config.playerInitialHealth +
				RogueliteTuning::armorCoreHealthPerLevel *
					level;
			CHECK_EQ(caseName, expectedMaximum,
				taken.maximumHealthAfter);
			CHECK_EQ(
				caseName,
				taken.maximumHealthBefore +
					RogueliteTuning::armorCoreHealthPerLevel,
				taken.maximumHealthAfter
			);

			// The wound came from real contact damage, and it is still there
			// when the card is offered.
			CHECK_TRUE(caseName,
				taken.healthBefore <
					taken.maximumHealthBefore);

			// One heal, in the selection frame itself, and never more than the
			// new maximum allows.
			CHECK_EQ(
				caseName,
				RogueliteTuning::armorCoreRestoredHealth,
				taken.healthAfter - taken.healthBefore
			);
			CHECK_EQ(
				caseName,
				std::min(
					taken.maximumHealthAfter,
					taken.healthBefore +
						RogueliteTuning::
							armorCoreRestoredHealth
				),
				taken.healthAfter
			);
			CHECK_TRUE(caseName,
				taken.healthAfter <=
					taken.maximumHealthAfter);

			// A repeated confirmation and the frames after the selection may
			// not heal again: contact may still lower the health, but it may
			// never rise.
			const GameSnapshot healed = simulation.snapshot();
			InputCommand repeat{};
			repeat.upgradeSelection = taken.optionIndex;
			simulation.step(repeat, fixedStep);
			simulation.consumeEvents();

			int highest = healed.player.health;
			for (int step = 0; step < 60; ++step) {
				simulation.step(InputCommand{}, fixedStep);
				simulation.consumeEvents();
				const GameSnapshot later =
					simulation.snapshot();
				CHECK_EQ(caseName,
					healed.player.maxHealth,
					later.player.maxHealth);
				highest = std::max(
					highest,
					later.player.health
				);
			}
			CHECK_EQ(caseName, healed.player.health,
				highest);
		}

		// A run that is never wounded is the only way the heal can run into
		// the new maximum instead of restoring fifteen: the player is already
		// at its old maximum, so the restore must stop there.
		GameplayConfig untouchedConfig = generalCardConfig();
		untouchedConfig.playerInitialHealth = 1000;
		untouchedConfig.playerProjectileDamage = 100;
		untouchedConfig.enemyHealth = 4;
		untouchedConfig.shooterHealth = 4;
		untouchedConfig.randomSeed = plan.seed;
		Simulation untouched(untouchedConfig);

		int untouchedLevel = 0;
		std::vector<NodeObservation> untouchedObserved;
		const bool untouchedReplayed = replayStrengtheningPlan(
			untouched,
			plan,
			RogueliteStrengtheningType::ArmorCore,
			plan.firstLevelNode + 1,
			caseName,
			untouchedLevel,
			untouchedObserved
		);
		CHECK_TRUE(caseName, untouchedReplayed);
		if (!untouchedReplayed) {
			return;
		}
		CHECK_EQ(caseName, 1, untouchedLevel);

		int untouchedNode = -1;
		for (int node = 0;
			node < static_cast<int>(untouchedObserved.size());
			++node) {
			if (untouchedObserved[node].targetTaken) {
				untouchedNode = node;
			}
		}
		CHECK_TRUE(caseName, untouchedNode >= 0);
		if (untouchedNode < 0 ||
			untouchedNode >= static_cast<int>(untouchedObserved.size())) {
			return;
		}
		const NodeObservation& full =
			untouchedObserved[untouchedNode];

		// No hit landed, so the panel opens at full health.
		CHECK_EQ(caseName,
			untouchedConfig.playerInitialHealth,
			full.healthBefore);
		CHECK_EQ(caseName, full.maximumHealthBefore,
			full.healthBefore);

		// The restore stops at the new maximum instead of overhealing.
		CHECK_EQ(
			caseName,
			full.maximumHealthBefore +
				RogueliteTuning::armorCoreHealthPerLevel,
			full.maximumHealthAfter
		);
		CHECK_EQ(caseName, full.maximumHealthAfter,
			full.healthAfter);
		CHECK_EQ(
			caseName,
			RogueliteTuning::armorCoreRestoredHealth,
			full.healthAfter - full.healthBefore
		);
	}

	void runAll() {
		// Preserve assertion output even if a later case terminates abnormally.
		std::setvbuf(stdout, nullptr, _IONBF, 0);
		NEON_TEST_CASE(checkRulesetReachesTheSimulation);
		NEON_TEST_CASE(checkMapResetKeepsSeedAndRejectsInvalidMap);
		NEON_TEST_CASE(checkPanelSequence);
		NEON_TEST_CASE(checkFinalWaveHasNoPanel);
		NEON_TEST_CASE(checkShortRunHasNoCorePanel);
		NEON_TEST_CASE(checkCoreOfferPanelIsLegal);
		NEON_TEST_CASE(checkIllegalSelectionKeepsThePanel);
		NEON_TEST_CASE(checkRejectedSelectionLeavesTheBuildAlone);
		NEON_TEST_CASE(checkCoreOffersNeverDependOnTheSeed);
		NEON_TEST_CASE(checkSameSeedIsDeterministic);
		NEON_TEST_CASE(checkDifferentSeedsChangeTheOffering);
		NEON_TEST_CASE(checkGeneralStrengtheningsTakeEffect);
		NEON_TEST_CASE(checkFireRateChangesTheRealShotCount);
		NEON_TEST_CASE(checkMobilityCalibrationMovesTheRealPlayer);
		NEON_TEST_CASE(checkAmmoSystemChangesTheRealMagazine);
		NEON_TEST_CASE(checkBallisticCalibrationChangesTheRealProjectile);
		NEON_TEST_CASE(checkEachCoreChangesCombat);
		NEON_TEST_CASE(checkArcPrimaryAndSecondaryHealth);
		NEON_TEST_CASE(checkConcentratedDischargeChangesHealth);
		NEON_TEST_CASE(checkArcBonusKillsThePrimaryOnce);
		NEON_TEST_CASE(checkDirectKillStillChainsAndSettlesOnce);
		NEON_TEST_CASE(checkLockMomentumSurvivesPauseAndTransfers);
		NEON_TEST_CASE(checkFocusFireBuildVariantsAndCatalogConsistency);
		NEON_TEST_CASE(checkDeepFocusDamageAndStackProgression);
		NEON_TEST_CASE(checkLockMomentumRetentionAndComboDamage);
		NEON_TEST_CASE(checkFocusFireSwitchAndExpiryBoundaries);
		NEON_TEST_CASE(checkFocusFirePauseAndResetCleanups);
		NEON_TEST_CASE(checkPiercingRoundsBuildVariantsAndCatalogConsistency);
		NEON_TEST_CASE(checkPiercingRoundsMultiTargetAndSweepOrder);
		NEON_TEST_CASE(checkPiercingRoundsOverlapAndKillPenetration);
		NEON_TEST_CASE(checkPiercingRoundsObstacleBlockingAndRounding);
		NEON_TEST_CASE(checkPiercingRoundsPauseAndResetCleanups);
		NEON_TEST_CASE(checkArcLinkBuildVariantsAndCatalogConsistency);
		NEON_TEST_CASE(checkArcLinkChargeCyclesAndSwitchTarget);
		NEON_TEST_CASE(checkArcLinkExclusiveCardsAndChainedGeometry);
		NEON_TEST_CASE(checkArcLinkKillsAndUniqueSettlement);
		NEON_TEST_CASE(checkArcLinkRoundingPauseAndResetCleanups);
		NEON_TEST_CASE(checkArcLinkObstacleBlockingThroughSimulation);
		NEON_TEST_CASE(checkLegacyRunsStayLegacy);
		NEON_TEST_CASE(checkReplayTapeCarriesTheRuleset);
		NEON_TEST_CASE(checkOldTapeVersionsRestoreLegacy);
		NEON_TEST_CASE(checkBrokenRulesetHeaderFails);
		NEON_TEST_CASE(checkPreviewMatchesTheAppliedBuild);
		NEON_TEST_CASE(checkArmorCoreHealsOnlyOnSelection);
	}

}//namespace

NEON_TEST_MAIN()
