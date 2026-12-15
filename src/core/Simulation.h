#pragma once

#include <cstdint>
#include <random>
#include <vector>

#include "core/Enemy.h"
#include "core/GameState.h"
#include "core/GameplayConfig.h"
#include "core/InputCommand.h"
#include "core/MapDefinition.h"
#include "core/Player.h"
#include "core/Projectile.h"
#include "core/RogueliteCombatSystem.h"
#include "core/RogueliteContentVersion.h"
#include "core/RogueliteLancerAttackSystem.h"
#include "core/RogueliteMeleeAttackSystem.h"
#include "core/RogueliteReinforcementSystem.h"
#include "core/RogueliteBossEncounter.h"
#include "core/RogueliteUpgradeSystem.h"
#include "core/WaveManager.h"
#include "core/Weapon.h"
#include "core/GameSnapshot.h"
#include "core/Obstacle.h"
#include "core/GameEvent.h"
#include "core/PresentationEvent.h"
#include "core/ReplayFrame.h"
#include "core/UpgradeSystem.h"

namespace neon {

	class Simulation {
	public:
		explicit Simulation(
			GameplayConfig config = GameplayConfig{}
		);

		void reset();

		bool reset(MapId mapId);

		// Starts a fresh run with an explicit seed. The map RNG and the build
		// RNG are derived from this single value in the core layer, so the
		// application never has to hand two engines around. An invalid map is
		// rejected before the seed or any run state is touched.
		bool reset(
			MapId mapId,
			std::uint32_t runSeed
		);

		// Same, but keeps the current map. Used by the terminal restart, which
		// is a same-map, same-seed retry.
		void resetWithSeed(std::uint32_t runSeed);

		void step(
			const InputCommand& command,
			float fixedDt
		);

		GameSnapshot snapshot() const;

		GameState state() const;

		std::vector<GameEvent> consumeEvents();
		std::vector<PresentationEvent> consumePresentationEvents();

		std::uint64_t tick() const;
		std::vector<ReplayFrame> consumeRecordedInputs();

		GameplayRuleset ruleset() const noexcept;

		// The normalized content generation this run actually plays. Legacy
		// always reports Original, so a caller never has to re-derive the gate.
		RogueliteContentVersion rogueliteContentVersion() const noexcept;

		// The seed the current run was built from. A retry reuses it; a new run
		// from the main menu receives a fresh one from the application layer.
		std::uint32_t runSeed() const noexcept;

	private:
		GameplayConfig config_;
		Player player_;
		PlayerWeapon weapon_;
		std::vector<Enemy> enemies_;
		std::vector<Projectile> projectiles_;
		std::vector<Obstacle> obstacles_;
		MapId currentMapId_ = MapId::Legacy;
		Vec2 aimPosition_{};
		WaveManager waveManager_;
		std::mt19937 randomEngine_;
		std::mt19937 upgradeRandomEngine_;

		// Build offers are drawn from their own engine so a run's map choice
		// and its build choice can never be correlated through shared draws.
		std::mt19937 rogueliteRandomEngine_;

		UpgradeSystem upgradeSystem_;

		// Extended-content ordinary melee state machine. Only consulted when the
		// run is roguelite on the extended content version and the enemy is an
		// ordinary chaser, so a legacy run and an original-content run never
		// branch into it.
		RogueliteMeleeAttackSystem meleeAttackSystem_;

		// Extended-content reinforcement scheduler. Only touched when the run
		// is roguelite on the extended content version; it owns its own random
		// engine, so legacy and original-content runs consume no extra draws
		// and no extra entity ids.
		RogueliteReinforcementSystem reinforcementSystem_;

		// Extended-content Lancer elite attack state. Only Lancers, which only
		// extended roguelite runs spawn, ever reach it.
		RogueliteLancerAttackSystem lancerSystem_;
		RogueliteBossEncounter bossEncounter_;
		bool bossDeathPending_ = false;
		void applyBossAttempts();
		void flushBossEvents();
		void updateBossSafe(float dt);
		void finishVictory();

		// Roguelite state. Unused while the ruleset is Legacy, so a legacy run
		// never branches into the new systems.
		RogueliteUpgradeSystem rogueliteSystem_;
		RogueliteCombatSystem rogueliteCombat_;
		std::uint32_t runSeed_ = 0u;
		UpgradePanelKind panelKind_ = UpgradePanelKind::None;

		GameState state_ = GameState::Playing;
		GameState pausedFromState_ = GameState::Playing;
		int score_ = 0;
		float intermissionRemaining_ = 0.0f;

		void recordEvent(GameEvent event);

		std::uint64_t tick_ = 0;
		std::vector<GameEvent> events_{};
		std::vector<PresentationEvent> presentationEvents_{};
		EntityId nextEntityId_ = 2;

		std::vector<ReplayFrame> recorderInputs_{};

		void recordReloadStarted(int ammoBeforeReload);
		void recordReloadCompleted();
		void recordPresentationEvent(PresentationEvent event);
		bool startNextWave();
		void beginIntermission();
		void beginUpgradeSelection();
		void beginRogueliteCoreSelection();
		void beginRogueliteStrengtheningSelection();

		// Shared panel transition for both roguelite panels: it clears the
		// intermission countdown, records the offered events and reports the
		// state change exactly once.
		void beginSelectionPanel(GameEventType offeredEventType);

		// Stable catalogue identifier recorded with an offered card, so a
		// replay never has to infer the card from its panel position.
		int rogueliteOptionEventValue(int optionIndex) const;

		bool applyRogueliteSelection(int optionIndex);
		bool applyUpgradeSelection(int optionIndex);
		void applyCurrentUpgradeStats(bool refillMagazine);

		RogueliteStats currentRogueliteStats() const;

		// Movement speed actually used this step. The roguelite path reads the
		// calibrated speed from the current build; the legacy path keeps reading
		// the configured player speed.
		float playerMovementSpeed() const;

		// A panel is only legal when the wave actually has a selection node. A
		// run with fewer waves than the core node simply has no core panel.
		bool rogueliteSelectionExpectedAtWave(int wave) const noexcept;

		// Single damage and death entry point. Every source of enemy damage —
		// direct hit, pierce, arc — goes through it so a death and the score
		// for it can only ever be settled once.
		void applyEnemyDamage(
			Enemy& enemy,
			int damage,
			GameEventType eventType
		);

		// Roguelite projectile resolution: swept collision, ordered obstacle and
		// enemy contacts, piercing and arc discharge.
		void resolveRoguelitePlayerProjectiles();
		void resolveLegacyPlayerProjectiles();

		// The one gate for the newer content. Everything extended hangs off
		// this single predicate.
		bool usesExtendedRogueliteContent() const noexcept;

		// True only for the ordinary chasers this run actually attacks with.
		bool usesActiveMeleeAttack(
			const Enemy& enemy) const noexcept;

		// True for shooters under extended roguelite runs whose body contact
		// deals no damage and causes no self-destruction.
		bool ignoresShooterContact(
			const Enemy& enemy) const noexcept;

		// Advances one chaser's melee attack and applies at most one strike
		// resolution. Called in place of the passive contact damage for an
		// extended-content chaser.
		void updateMeleeAttack(
			Enemy& enemy,
			float fixedDt);

		// True only for a Lancer in an extended roguelite run.
		bool usesLancerAttack(
			const Enemy& enemy) const noexcept;

		// One Playing step of a Lancer: chase, windup, the committed dash
		// sweep with its single damage attempt, recovery and cooldown. It
		// replaces both the generic movement and the passive contact path.
		void updateLancerAttack(
			Enemy& enemy,
			float fixedDt);

		// Advances the reinforcement scheduler by one genuine Playing step.
		// Called after dead enemies are removed and before the wave completion
		// check, so a release is committed before completion is evaluated.
		void updateReinforcements(float fixedDt);

		// Instantiates one released reinforcement chaser after the enemy update
		// loop of the step, so it cannot move, attack or deal damage before the
		// next step. Returns the real entity id of the inserted enemy.
		EntityId spawnReinforcement(
			const ReinforcementRelease& release);

		void recordReinforcementForfeit(
			const ReinforcementForfeit& forfeit);

		// Pushes one chaser out of the player's body without ever pushing the
		// player. Only runs while the chaser is free to move, so a committed
		// attack position can never be relocated by separation.
		void resolveMeleeSeparation(Enemy& enemy);

		RogueliteArcDischarge dischargeArc(
			const ArcLinkBonus& bonus,
			const Vec2& primaryCenter,
			EntityId primaryId,
			float baseDamage
		);
	};

}
