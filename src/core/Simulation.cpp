#include <algorithm>
#include <cmath>
#include <random>

#include "core/Simulation.h"
#include "core/Collision.h"
#include "core/AimSpread.h"
#include "core/LineOfSight.h"
#include "core/MapCatalog.h"
#include "core/RogueliteUpgradeCatalog.h"
#include "core/WaveDifficulty.h"

namespace neon {

	namespace {

		// Wave numbers that open a roguelite selection node. The first wave
		// offers the three cores once; the other nodes offer one strengthening
		// card each, for six strengthening choices per run. Waves 5 and 9 go
		// straight to the intermission and the final wave ends the run.
		bool isRogueliteCoreWave(int wave) noexcept {
			return wave == 1;
		}

		bool isRogueliteStrengtheningWave(int wave) noexcept {
			return wave == 2 ||
				wave == 3 ||
				wave == 4 ||
				wave == 6 ||
				wave == 7 ||
				wave == 8;
		}

		// One contact along a swept player projectile path. Enemies and
		// obstacles share the same list so the earliest contact wins and the
		// container order of enemies_ never decides the outcome.
		struct SweepCandidate {
			double contact = 0.0;
			bool isObstacle = false;
			EntityId enemyId = invalidEntityId;
			Vec2 center{};
		};

		// One primary bonus or secondary link queued behind a direct hit. The
		// shared damage entry point prevents repeated death/score settlement.
		struct ArcHitDamage {
			EntityId enemyId = invalidEntityId;
			int damage = 0;
		};

	}//namespace

	Simulation::Simulation(GameplayConfig config)
		: config_(config),
		player_(
			config_.playerStartPosition,
			config_.playerSize,
			config_.playerSpeed,
			config_.playerInitialHealth,
			config_.playerInvulnerabilityDuration,
			playerEntityId
		),
		weapon_(
			config_.magazineCapacity,
			config_.fireInterval,
			config_.reloadDuration
		),
		randomEngine_(config_.randomSeed),
		upgradeRandomEngine_(
			config_.randomSeed ^ 0x9E3779B9u),
		rogueliteRandomEngine_(
			config_.randomSeed ^ 0x2545F491u),
		runSeed_(config_.randomSeed) {
		config_.maximumWaves =
			std::max(1, config_.maximumWaves);
		config_.waveIntermissionDuration =
			std::max(0.0f, config_.waveIntermissionDuration);
		reset();
	}

	void Simulation::reset() {
		const MapDefinition* selectedMap =
			findPresetMap(currentMapId_);
		const Vec2 playerStartPosition =
			selectedMap != nullptr
			? selectedMap->playerStartPosition
			: config_.playerStartPosition;

		events_.clear();
		presentationEvents_.clear();
		recorderInputs_.clear();
		tick_ = 0;
		nextEntityId_ = playerEntityId + 1;
		state_ = GameState::Playing;
		pausedFromState_ = GameState::Playing;
		intermissionRemaining_ = 0.0f;
		score_ = 0;

		randomEngine_.seed(runSeed_);
		std::seed_seq upgradeSeed{
			runSeed_,
			0x9E3779B9u,
			0x85EBCA6Bu
		};
		upgradeRandomEngine_.seed(upgradeSeed);

		// A separate stream for the build offers, derived from the same run
		// seed but with different mixing constants.
		std::seed_seq rogueliteSeed{
			runSeed_,
			0x2545F491u,
			0x6C078965u
		};
		rogueliteRandomEngine_.seed(rogueliteSeed);
		upgradeSystem_.reset();

		// The roguelite build and its combat state are always cleared together,
		// so a retry, a new run or a map change can never inherit a core, a
		// level, a pending panel, focus stacks or arc progress.
		rogueliteSystem_.reset();
		rogueliteCombat_.reset();
		meleeAttackSystem_.reset();
		lancerSystem_.reset();
		bossEncounter_.reset();
		bossDeathPending_ = false;

		// A reset, a restart, a new run and a map change all start a new run:
		// the reinforcement scheduler is reseeded from the run seed and every
		// wave-local and run-wide value, including the degraded flag, clears.
		if (usesExtendedRogueliteContent()) {
			reinforcementSystem_.resetRun(runSeed_);
		}
		panelKind_ = UpgradePanelKind::None;

		player_.reset(
			playerStartPosition,
			config_.playerInitialHealth
		);

		weapon_.reset();
		applyCurrentUpgradeStats(true);

		aimPosition_ = player_.center();

		enemies_.clear();
		projectiles_.clear();

		obstacles_.clear();

		if (selectedMap != nullptr) {
			obstacles_.reserve(
				selectedMap->obstacleBounds.size()
			);
			for (const Rect& bounds :
				selectedMap->obstacleBounds) {
				obstacles_.emplace_back(bounds);
			}
		}
		else {
			obstacles_.emplace_back(
				Rect{ 180.0f, 120.0f, 140.0f, 28.0f }
			);

			obstacles_.emplace_back(
				Rect{ 640.0f, 120.0f, 140.0f, 28.0f }
			);

			obstacles_.emplace_back(
				Rect{ 390.0f, 360.0f, 180.0f, 30.0f }
			);

			obstacles_.emplace_back(
				Rect{ 90.0f, 370.0f, 90.0f, 26.0f }
			);

			obstacles_.emplace_back(
				Rect{ 780.0f, 370.0f, 90.0f, 26.0f }
			);
		}

		waveManager_.reset();
		startNextWave();
	}

	bool Simulation::reset(
		MapId mapId) {
		if (findPresetMap(mapId) == nullptr) {
			return false;
		}

		currentMapId_ = mapId;
		reset();
		return true;
	}

	bool Simulation::reset(
		MapId mapId,
		std::uint32_t runSeed) {
		// The map is validated before the seed or any run state is touched, so
		// a rejected call leaves the previous run exactly as it was.
		if (findPresetMap(mapId) == nullptr) {
			return false;
		}

		currentMapId_ = mapId;
		runSeed_ = runSeed;
		reset();
		return true;
	}

	void Simulation::resetWithSeed(
		std::uint32_t runSeed) {
		runSeed_ = runSeed;
		reset();
	}

	void Simulation::step(
		const InputCommand& command,
		float fixedDt) {

		if (command.restartPressed &&
			(state_ == GameState::Gameover ||
				state_ == GameState::Victory || state_ == GameState::EncounterFault)) {
			reset();
			return;
		}

		if (fixedDt <= 0.0f) {
			return;
		}

		++tick_;

		recorderInputs_.push_back(
			ReplayFrame{
				tick_,
				command
			}
		);

		if (command.pausePressed) {
			const GameState previousState =
				state_;

			if (state_ == GameState::Playing ||
				state_ == GameState::Intermission ||
				state_ == GameState::UpgradeSelection) {
				pausedFromState_ = state_;
				state_ = GameState::Paused;
			}

			else if (state_ == GameState::Paused) {
				state_ = pausedFromState_;
			}

			if (state_ != previousState) {
				GameEvent event{};
				event.type =
					GameEventType::GameStateChanged;
				event.value =
					static_cast<int>(state_);

				recordEvent(event);
			}

			return;
		}

		if (state_ == GameState::UpgradeSelection) {
			if (command.upgradeSelection >= 0) {
				if (panelKind_ ==
					UpgradePanelKind::RogueliteCore ||
					panelKind_ ==
					UpgradePanelKind::RogueliteStrengthening) {
					applyRogueliteSelection(
						command.upgradeSelection
					);
				}
				else {
					applyUpgradeSelection(
						command.upgradeSelection
					);
				}
			}
			return;
		}

		if (state_ == GameState::Intermission) {
			intermissionRemaining_ =
				std::max(
					0.0f,
					intermissionRemaining_ - fixedDt
				);

			if (intermissionRemaining_ <= 0.0f) {
				if (startNextWave()) {
					state_ = GameState::Playing;
					GameEvent stateEvent{};
					stateEvent.type =
						GameEventType::GameStateChanged;
					stateEvent.value =
						static_cast<int>(state_);
					recordEvent(stateEvent);
				}
				else if (config_.waveIntermissionDuration > 0.0f) {
					intermissionRemaining_ =
						config_.waveIntermissionDuration;
				}
			}

			return;
		}

		if (state_ != GameState::Playing) {
			return;
		}

		const int ammoBeforeReload =
			weapon_.ammoInMagazine();

		weapon_.update(
			fixedDt,
			command.fireHeld,
			command.reloadPressed
		);

		if (weapon_.reloadStartedThisUpdate()) {
			recordReloadStarted(ammoBeforeReload);
		}

		if (weapon_.reloadCompletedThisUpdate()) {
			recordReloadCompleted();
		}

		// Focus timers and the lock-on retention window only advance while the
		// run is actually playing. A pause or a pending selection panel freezes
		// them instead of letting them expire behind the overlay.
		rogueliteCombat_.update(fixedDt);

		aimPosition_ = command.aimPosition;

		Vec2 desiredDirection = command.movement;
		const float movementDirectionLength = std::sqrt(
			desiredDirection.x * desiredDirection.x +
			desiredDirection.y * desiredDirection.y
		);

		if (movementDirectionLength > 0.0f) {
			desiredDirection.x /= movementDirectionLength;
			desiredDirection.y /= movementDirectionLength;
		}

		const Vec2 desiredDisplacement{
			desiredDirection.x *
				playerMovementSpeed() *
				fixedDt,
			desiredDirection.y *
				playerMovementSpeed() *
				fixedDt
		};
		Vec2 resolvedDisplacement{};

		const auto collidesWithObstacle =
			[this](const Rect& candidate) {
			return std::any_of(
				obstacles_.begin(),
				obstacles_.end(),
				[&candidate](const Obstacle& obstacle) {
					return intersects(
						candidate,
						obstacle.bounds()
					);
				}
			);
			};

		if (desiredDisplacement.x != 0.0f) {
			Rect horizontalCandidate =
				player_.movementHitbox();

			horizontalCandidate.x +=
				desiredDisplacement.x;

			if (!collidesWithObstacle(
				horizontalCandidate)) {

				resolvedDisplacement.x =
					desiredDisplacement.x;
			}
		}

		if (desiredDisplacement.y != 0.0f) {
			Rect verticalCandidate =
				player_.movementHitbox();

			verticalCandidate.x +=
				resolvedDisplacement.x;
			verticalCandidate.y +=
				desiredDisplacement.y;

			if (!collidesWithObstacle(
				verticalCandidate)) {

				resolvedDisplacement.y =
					desiredDisplacement.y;
			}
		}

		player_.updateResolvedMovement(
			resolvedDisplacement,
			fixedDt,
			config_.worldBounds
		);

		int activeEnemyProjectileCount =
			static_cast<int>(
				std::count_if(
					projectiles_.begin(),
					projectiles_.end(),
					[](const Projectile& projectile) {
						return !projectile.isConsumed() &&
							projectile.faction() ==
							ProjectileFaction::Enemy;
					}
				)
				);

		for (Enemy& enemy : enemies_) {
			if (!enemy.isAlive()) {
				continue;
			}

// An extended-content chaser attacks actively and no longer dies on
		// contact. A shooter, and every original-content or legacy run, keeps
		// the original passive contact behaviour untouched.
		const bool meleeEnemy = usesActiveMeleeAttack(enemy);

		// A Lancer moves only through its own attack step below (chase,
		// stationary phases, committed dash), never through this generic move.
		const bool lancerEnemy = usesLancerAttack(enemy);
		const bool bossEnemy = bossEncounterEnabled(config_) && enemy.kind() == EnemyKind::Boss;

		if (!meleeEnemy && !lancerEnemy && !bossEnemy) {
				enemy.update(
					player_.center(),
					fixedDt,
					config_.worldBounds,
					obstacles_
				);
			}

			if (enemy.kind() == EnemyKind::Shooter) {
				const bool visible =
					hasLineOfSight(
						enemy.center(),
						player_.center(),
						obstacles_
					);

				const bool fireRequested =
					enemy.updateShooterAttack(
						visible,
						fixedDt
					);

				if (fireRequested && activeEnemyProjectileCount >= config_.maximumEnemyProjectiles)
					bossEncounter_.countOrdinarySkip();
				if (fireRequested &&
					activeEnemyProjectileCount <
					config_.maximumEnemyProjectiles) {

					const Vec2 enemyCenter =
						enemy.center();

					const Vec2 playerCenter =
						player_.center();

					Vec2 direction{
						playerCenter.x - enemyCenter.x,
						playerCenter.y - enemyCenter.y
					};

					const float directionLength =
						std::sqrt(
							direction.x * direction.x +
							direction.y * direction.y
						);
					if (directionLength > 0.0f) {
						direction.x /= directionLength;
						direction.y /= directionLength;

						projectiles_.emplace_back(
							enemyCenter,
							direction,
							config_.enemyProjectileSize,
							config_.enemyProjectileSpeed,
							ProjectileFaction::Enemy,
							scaledEnemyDamage(
								config_.enemyProjectileDamage,
								waveManager_.currentWave()),
							config_.enemyProjectileLifetime,
							nextEntityId_++
						);

						GameEvent event{};
						event.type =
							GameEventType::EnemyShot;
						event.sourceId =
							enemy.id();
						event.sourceKind =
							GameEntityKind::Enemy;
						event.position =
							enemyCenter;

						recordEvent(event);

						PresentationEvent presentationEvent{};
						presentationEvent.type =
							PresentationEventType::EnemyShot;
						presentationEvent.sourceId = enemy.id();
						presentationEvent.position = enemyCenter;
						recordPresentationEvent(presentationEvent);

						++activeEnemyProjectileCount;
					}
				}
			}

		if (bossEnemy) {
			bossEncounter_.advanceActor(enemy, fixedDt, player_.bounds(), player_.hitbox(), config_.worldBounds, obstacles_);
			applyBossAttempts();
		}
		else if (meleeEnemy) {
			// The active attack replaces the passive contact entirely: the
			// melee step below advances the windup and resolves at most one
			// strike, and no contact damage or self-destruction happens here.
			updateMeleeAttack(enemy, fixedDt);
		}
		else if (lancerEnemy) {
			// Routed before the legacy contact fallback: a Lancer's body is
			// harmless and never self-destructs; only its dash can hurt.
			updateLancerAttack(enemy, fixedDt);
		}
		else if (ignoresShooterContact(enemy)) {
			// An extended-content shooter cancels body contact damage and
			// contact self-destruction entirely. The shooter remains alive,
			// deals no passive damage to the player, pushes neither body,
			// and generates no collision events or build breaks.
		}
		else if (intersects(
			player_.hitbox(),
			enemy.hitbox())) {

			const int contactDamage =
				scaledEnemyDamage(
					config_.enemyContactDamage,
					waveManager_.currentWave()
				);
				const bool damageApplied =
					player_.takeDamage(contactDamage);

				if (damageApplied) {
					GameEvent damageEvent{};
					damageEvent.type =
						GameEventType::DamageApplied;
					damageEvent.sourceId =
						enemy.id();
					damageEvent.sourceKind =
						GameEntityKind::Enemy;
					damageEvent.targetId =
						player_.id();
					damageEvent.targetKind =
						GameEntityKind::Player;
					damageEvent.value =
						contactDamage;
					damageEvent.position =
						player_.center();

					recordEvent(damageEvent);

					PresentationEvent presentationEvent{};
					presentationEvent.type =
						PresentationEventType::PlayerDamaged;
					presentationEvent.sourceId =
						enemy.id();
					presentationEvent.targetId =
						player_.id();
					presentationEvent.value =
						contactDamage;
					presentationEvent.position =
						player_.center();
					recordPresentationEvent(presentationEvent);

					// A non player damage source breaks the focus chain: only a
					// player projectile direct hit may keep it alive.
					rogueliteCombat_.recordBreak();
				}

				enemy.defeat();

				GameEvent deathEvent{};
				deathEvent.type =
					GameEventType::EntityDied;
				deathEvent.sourceId =
					enemy.id();
				deathEvent.sourceKind =
					GameEntityKind::Enemy;
				deathEvent.position =
					enemy.center();

				recordEvent(deathEvent);

				PresentationEvent presentationEvent{};
				presentationEvent.type =
					PresentationEventType::EnemyDied;
				presentationEvent.sourceId =
					enemy.id();
				presentationEvent.position =
					enemy.center();
				recordPresentationEvent(presentationEvent);
			}
		}

		if (bossEncounter_.started()) {
			bossEncounter_.advanceBullets(fixedDt, config_.worldBounds, obstacles_, player_.hitbox());
			applyBossAttempts();
		}
		for (Projectile& projectile : projectiles_) {
			projectile.update(fixedDt);
		}

		if (gameplayRulesetIsRoguelite(config_.ruleset)) {
			// The roguelite resolver walks the whole path of a player projectile
			// once, ordering obstacle and enemy contacts, so it also owns the
			// obstacle hit that the legacy loop below reports.
			resolveRoguelitePlayerProjectiles();
		}
		else {
			for (Projectile& projectile : projectiles_) {
				if (projectile.isConsumed()) {
					continue;
				}
				const bool hitObstacle =
					std::any_of(
						obstacles_.begin(),
						obstacles_.end(),
						[&projectile](
							const Obstacle& obstacle) {

								return intersects(
									projectile.bounds(),
									obstacle.bounds()
								);
						}
					);

				if (hitObstacle) {
					PresentationEvent presentationEvent{};
					presentationEvent.type =
						PresentationEventType::ProjectileHit;
					presentationEvent.sourceId =
						projectile.id();
					presentationEvent.position = Vec2{
						projectile.bounds().x +
							projectile.bounds().w / 2.0f,
						projectile.bounds().y +
							projectile.bounds().h / 2.0f
					};
					recordPresentationEvent(presentationEvent);
					projectile.consume();
				}
			}
		}

		for (Projectile& projectile : projectiles_) {
			if (projectile.isConsumed() ||
				projectile.faction() !=
				ProjectileFaction::Enemy) {

				continue;
			}

			if (intersects(
				projectile.bounds(),
				player_.hitbox())) {

				const bool wasAlive =
					player_.isAlive();

				GameEvent hitEvent{};
				hitEvent.type =
					GameEventType::ProjectileHit;
				hitEvent.sourceId =
					projectile.id();
				hitEvent.sourceKind =
					GameEntityKind::Projectile;
				hitEvent.targetId =
					player_.id();
				hitEvent.targetKind =
					GameEntityKind::Player;
				hitEvent.value =
					projectile.damage();
				hitEvent.position =
					player_.center();

				projectile.consume();
				recordEvent(hitEvent);

				PresentationEvent hitPresentation{};
				hitPresentation.type =
					PresentationEventType::ProjectileHit;
				hitPresentation.sourceId =
					projectile.id();
				hitPresentation.targetId =
					player_.id();
				hitPresentation.value =
					projectile.damage();
				hitPresentation.position =
					player_.center();
				recordPresentationEvent(hitPresentation);

				const bool damageApplied =
					player_.takeDamage(
						projectile.damage()
					);

				if (damageApplied) {
					GameEvent damageEvent{};
					damageEvent.type =
						GameEventType::DamageApplied;
					damageEvent.sourceKind =
						GameEntityKind::Projectile;
					damageEvent.sourceId =
						projectile.id();
					damageEvent.targetKind =
						GameEntityKind::Player;
					damageEvent.targetKind =
						GameEntityKind::Player;
					damageEvent.value =
						projectile.damage();
					damageEvent.position =
						player_.center();

					recordEvent(damageEvent);

					PresentationEvent damagePresentation{};
					damagePresentation.type =
						PresentationEventType::PlayerDamaged;
					damagePresentation.sourceId =
						projectile.id();
					damagePresentation.targetId =
						player_.id();
					damagePresentation.value =
						projectile.damage();
					damagePresentation.position =
						player_.center();
					recordPresentationEvent(damagePresentation);

					// A non player damage source breaks the focus chain: only a
					// player projectile direct hit may keep it alive.
					rogueliteCombat_.recordBreak();
				}

				if (wasAlive &&
					!player_.isAlive()) {

					GameEvent deathEvent{};
					deathEvent.type =
						GameEventType::EntityDied;
					deathEvent.sourceId =
						player_.id();
					deathEvent.sourceKind =
						GameEntityKind::Player;
					deathEvent.position =
						player_.center();

					recordEvent(deathEvent);
				}
			}
		}

		if (!gameplayRulesetIsRoguelite(config_.ruleset)) {
			resolveLegacyPlayerProjectiles();
		}

		if (!player_.isAlive() &&
			state_ != GameState::Gameover) {

			state_ = GameState::Gameover;

			GameEvent event{};
			event.type =
				GameEventType::GameStateChanged;
			event.value =
				static_cast<int>(state_);

			recordEvent(event);

			PresentationEvent presentationEvent{};
			presentationEvent.type =
				PresentationEventType::GameOver;
			presentationEvent.sourceId = player_.id();
			presentationEvent.position = player_.center();
			recordPresentationEvent(presentationEvent);
		}

		if (bossEncounter_.started()) {
			if (state_ == GameState::Gameover) bossEncounter_.abandon();
			else if (state_ == GameState::Playing) {
				const Enemy* boss = nullptr;
				for (const Enemy& enemy : enemies_) if (enemy.kind() == EnemyKind::Boss) boss = &enemy;
				bossEncounter_.checkRage(boss);
				if (bossDeathPending_) {
					bossEncounter_.bossDied();
					for (Projectile& p : projectiles_) if (p.faction() == ProjectileFaction::Enemy) p.consume();
				}
			}
			bossDeathPending_ = false;
			flushBossEvents();
		}
		enemies_.erase(
			std::remove_if(
				enemies_.begin(),
				enemies_.end(),
				[](const Enemy& enemy) {
					return !enemy.isAlive();
				}
			),
			enemies_.end()
		);

		if (bossEncounter_.started() && state_ == GameState::Playing) updateBossSafe(fixedDt);
		if (usesExtendedRogueliteContent() && !bossEncounter_.started()) {
			if (state_ == GameState::Playing) {
				// Genuine Playing path only: after dead-enemy removal and
				// before completion, so a release is already committed when
				// completion is evaluated.
				updateReinforcements(fixedDt);
			}
			else if (state_ == GameState::Gameover) {
				// The run ended this step. Pending groups and warning markers
				// are dropped; this is not a forfeit and records nothing.
				reinforcementSystem_.abandonWave();
			}
		}

		// A wave is complete only when nothing is alive and no reinforcement
		// member is queued, placing or warning. Outside extended content the
		// scheduler never has anything outstanding.
		if (state_ == GameState::Playing && !bossEncounter_.started() &&
			waveManager_.currentWave() > 0 &&
			enemies_.empty() &&
			!reinforcementSystem_.hasOutstanding()) {

			// Close the completed wave's scheduler state before any transition
			// below, because a zero-length intermission starts the next wave
			// synchronously and that new wave must not be cleared afterwards.
			if (usesExtendedRogueliteContent()) {
				reinforcementSystem_.closeWave();
			}

			GameEvent completedEvent{};
			completedEvent.type =
				GameEventType::WaveCompleted;
			completedEvent.value =
				waveManager_.currentWave();
			recordEvent(completedEvent);

			if (bossEncounterEnabled(config_) && waveManager_.currentWave() == 10) {
				projectiles_.clear(); meleeAttackSystem_.reset(); lancerSystem_.reset();
				rogueliteCombat_.recordBreak();
				bossEncounter_.begin(config_.worldBounds, player_.bounds(), obstacles_, enemies_, config_);
				flushBossEvents();
			}
			else if (waveManager_.currentWave() >=
				config_.maximumWaves) {

				state_ = GameState::Victory;
				GameEvent stateEvent{};
				stateEvent.type =
					GameEventType::GameStateChanged;
				stateEvent.value =
					static_cast<int>(state_);
				recordEvent(stateEvent);

				PresentationEvent presentationEvent{};
				presentationEvent.type =
					PresentationEventType::Victory;
				presentationEvent.sourceId = player_.id();
				presentationEvent.position = player_.center();
				recordPresentationEvent(presentationEvent);
			}
			else if (
				gameplayRulesetIsRoguelite(config_.ruleset)) {
				// The roguelite start wave. Only the authored node waves open a
				// panel; every other wave goes to the intermission, including
				// waves 5 and 9, and the final wave was already settled above.
				const int completedWave =
					waveManager_.currentWave();
				if (isRogueliteCoreWave(completedWave) &&
					rogueliteSelectionExpectedAtWave(
						completedWave)) {
					beginRogueliteCoreSelection();
				}
				else if (
					isRogueliteStrengtheningWave(
						completedWave) &&
					rogueliteSelectionExpectedAtWave(
						completedWave)) {
					beginRogueliteStrengtheningSelection();
				}
				else {
					beginIntermission();
				}
			}
			else if (
				waveManager_.currentWave() % 2 == 0) {
				beginUpgradeSelection();
			}
			else {
				beginIntermission();
			}
		}

		// A wave boundary clears leftover projectiles so no bullet survives into
		// the next wave. The roguelite run additionally drops focus and arc
		// progress, which must never carry across a wave. The wave must also
		// contain no enemy at all, so a run that died on the last enemy keeps
		// its projectiles and its effects exactly as before.
		const bool waveIsOver =
			waveManager_.currentWave() > 0 &&
			enemies_.empty() &&
			state_ != GameState::Playing;

		if (waveIsOver) {
			projectiles_.clear();

			// Every melee state belongs to an enemy from the wave that just
			// ended, so all of it is dropped together with the wave.
			meleeAttackSystem_.reset();

			if (gameplayRulesetIsRoguelite(config_.ruleset)) {
				rogueliteCombat_.recordBreak();
			}
		}

		projectiles_.erase(
			std::remove_if(
				projectiles_.begin(),
				projectiles_.end(),
				[this](const Projectile& projectile) {
					return projectile.isConsumed() ||
						projectile.isOutside(
							config_.worldBounds
						);
				}
			),
			projectiles_.end()
		);

		if (state_ == GameState::Playing &&
			weapon_.fireRequested()) {
			const bool roguelite =
				gameplayRulesetIsRoguelite(config_.ruleset);
			const UpgradeStats legacyStats =
				upgradeSystem_.stats(config_);
			const RogueliteStats rogueliteStats =
				currentRogueliteStats();

			const float projectileSpeed = roguelite
				? rogueliteStats.projectileSpeed
				: legacyStats.projectileSpeed;
			const float spreadDegrees = roguelite
				? rogueliteStats.projectileSpreadDegrees
				: legacyStats.projectileSpreadDegrees;
			const int shotDamage = roguelite
				? config_.playerProjectileDamage
				: legacyStats.projectileDamage;
			// The unrounded derived damage of this shot. It is what every core
			// multiplier is applied to, so no effect multiplies an already
			// rounded value.
			const float shotBaseDamage = roguelite
				? static_cast<float>(
					config_.playerProjectileDamage) *
					rogueliteStats.damageMultiplier
				: static_cast<float>(shotDamage);

			const Vec2 playerCenter =
				player_.center();

			Vec2 direction{
				aimPosition_.x - playerCenter.x,
				aimPosition_.y - playerCenter.y
			};

			const float directionLength =
				std::sqrt(
					direction.x * direction.x +
					direction.y * direction.y
				);

			if (directionLength > 0.0f) {
				direction.x /= directionLength;
				direction.y /= directionLength;

				const int ammoBeforeShot =
					weapon_.ammoInMagazine();

				if (weapon_.consumeShot()) {
					constexpr float pi =
						3.14159265358979323846f;

					const float maximumSpreadRadians =
						std::max(
							0.0f,
							spreadDegrees
						) * pi / 180.0f;

					std::uniform_real_distribution<float>
						spreadDistribution(
							-maximumSpreadRadians,
							maximumSpreadRadians
						);

					const float spreadAngle =
						spreadDistribution(randomEngine_);

					direction =
						rotateDirection(
							direction,
							spreadAngle
						);

					projectiles_.emplace_back(
						playerCenter,
						direction,
						config_.playerProjectileSize,
						projectileSpeed,
						ProjectileFaction::Player,
						shotDamage,
						config_.playerProjectileLifetime,
						nextEntityId_++,
						shotBaseDamage
					);

					GameEvent event{};
					event.type =
						GameEventType::PlayerShot;
					event.sourceKind =
						GameEntityKind::Player;
					event.sourceId = player_.id();
					event.position =
						playerCenter;

					recordEvent(event);

					PresentationEvent presentationEvent{};
					presentationEvent.type =
						PresentationEventType::PlayerShot;
					presentationEvent.sourceId = player_.id();
					presentationEvent.position = playerCenter;
					recordPresentationEvent(presentationEvent);

					if (weapon_.reloadStartedThisUpdate()) {
						recordReloadStarted(
							ammoBeforeShot - 1
						);
					}

					if (weapon_.reloadCompletedThisUpdate()) {
						recordReloadCompleted();
					}
				}
			}
		}
	}

	GameSnapshot Simulation::snapshot() const {
		GameSnapshot result{};

		result.state = state_;
		result.mapId = currentMapId_;
		result.player.bounds = player_.bounds();
		result.player.health = player_.health();
		result.player.maxHealth = player_.maxHealth();
		result.player.alive = player_.isAlive();

		result.player.invulnerable =
			player_.isInvulnerable();

		result.player.ammoInMagazine =
			weapon_.ammoInMagazine();

		result.player.magazineCapacity =
			weapon_.magazineCapacity();

		result.player.reloading =
			weapon_.isReloading();

		result.player.reloadProgress =
			weapon_.reloadProgress();

		result.aimPosition = aimPosition_;
		result.score = score_;
		result.currentWave = waveManager_.currentWave();
		result.maximumWaves = config_.maximumWaves;
		result.intermissionRemaining =
			intermissionRemaining_;
		result.upgradeStats =
			upgradeSystem_.stats(config_);
		result.upgradeOptionCount =
			upgradeSystem_.offerCount();

		for (int optionIndex = 0;
			optionIndex < result.upgradeOptionCount;
			++optionIndex) {
			const UpgradeType type =
				upgradeSystem_.offerAt(optionIndex);
			result.upgradeOptions[optionIndex] =
				UpgradeOptionSnapshot{
					type,
					upgradeSystem_.level(type),
					UpgradeSystem::maximumLevel(type),
					upgradeSystem_.statsAfter(
						config_,
						type
					)
				};
		}

		// Roguelite read-only state. The panel kind is reported explicitly
		// instead of being inferred from a count, and the identifiers stay in
		// their own types: nothing is cast to a legacy UpgradeType.
		result.ruleset = config_.ruleset;
		result.rogueliteContentVersion =
			rogueliteContentVersion();
		result.runSeed = runSeed_;
		result.bossEncounter = bossEncounter_.snapshot();
		if (result.bossEncounter.bossId != invalidEntityId) {
			result.bossEncounter.health = 0;
			for (const Enemy& enemy : enemies_) if (enemy.id() == result.bossEncounter.bossId)
				result.bossEncounter.health = enemy.health();
		}
		result.panelKind = panelKind_;
		result.selectedCore = rogueliteSystem_.selectedCore();
		result.rogueliteStats = currentRogueliteStats();
		result.rogueliteOptionCount =
			gameplayRulesetIsRoguelite(config_.ruleset)
			? rogueliteSystem_.offerCount()
			: 0;

		for (int optionIndex = 0;
			optionIndex < result.rogueliteOptionCount;
			++optionIndex) {
			const RogueliteOffer offer =
				rogueliteSystem_.offerAt(optionIndex);
			RogueliteOptionSnapshot option{};
			option.kind = offer.kind;
			option.core = offer.core;
			option.strengthening = offer.strengthening;

			if (offer.kind ==
				RogueliteOptionKind::Core) {
				option.currentLevel = 0;
				option.maximumLevel = 1;
			}
			else {
				option.currentLevel =
					rogueliteSystem_.level(
						offer.strengthening);
				option.maximumLevel =
					rogueliteMaximumLevel(
						offer.strengthening);
			}

			// Complete preview of the build this card would produce. The
			// preview never writes to the build or consumes randomness.
			RogueliteStats preview{};
			if (rogueliteSystem_.statsAfter(
				config_,
				optionIndex,
				preview)) {
				option.nextStats = preview;
			}
			else {
				option.nextStats = result.rogueliteStats;
			}

			result.rogueliteOptions[optionIndex] = option;
		}

		result.focusTarget = rogueliteCombat_.focusTarget();
		result.focusStacks = rogueliteCombat_.focusStacks();
		result.focusRemainingSeconds =
			rogueliteCombat_.focusRemainingSeconds();
		result.focusRetentionRemainingSeconds =
			rogueliteCombat_.
				focusRetentionRemainingSeconds();

		result.arcCharge = rogueliteCombat_.arcCharge();
		result.arcChargeCapacity =
			result.rogueliteStats.arcLink.enabled
			? result.rogueliteStats.arcLink.hitsPerDischarge
			: 0;

		// Reinforcement readout stays at its neutral default outside extended
		// roguelite content.
		if (usesExtendedRogueliteContent()) {
			reinforcementSystem_.fillSnapshot(result.reinforcements);
		}

		result.obstacles.reserve(
			obstacles_.size()
		);

		for (const Obstacle& obstacle : obstacles_) {
			result.obstacles.push_back(
				ObstacleSnapshot{
					obstacle.bounds()
				}
			);
		}

		result.enemies.reserve(enemies_.size());

		for (const Enemy& enemy : enemies_) {
			EnemySnapshot enemySnapshot{};
			enemySnapshot.id = enemy.id();
			enemySnapshot.bounds = enemy.bounds();
			enemySnapshot.health = enemy.health();
			enemySnapshot.kind = enemy.kind();
			enemySnapshot.alive = enemy.isAlive();
			enemySnapshot.warningActive = enemy.isWarning();
			enemySnapshot.warningProgress = enemy.warningProgress();

			// Only an extended-content chaser ever leaves Pursuing, so an
			// original-content or legacy run reports the neutral default for
			// every enemy and the renderer draws nothing new.
			if (usesActiveMeleeAttack(enemy)) {
				enemySnapshot.meleeAttackPhase =
					meleeAttackSystem_.phaseOf(enemy.id());
				enemySnapshot.meleeLockedDirection =
					meleeAttackSystem_.lockedDirectionOf(enemy.id());
				enemySnapshot.meleePhaseProgress =
					meleeAttackSystem_.phaseProgressOf(enemy.id());
			}

			// Lancer readout, neutral for every other enemy. The danger
			// half-extents come from the actual Lancer and player hitboxes.
			if (usesLancerAttack(enemy)) {
				const Rect lancerHitbox = enemy.hitbox();
				const Rect playerHitbox = player_.hitbox();
				enemySnapshot.lancerPhase = lancerSystem_.phaseOf(enemy.id());
				enemySnapshot.lancerLockedDirection =
					lancerSystem_.lockedDirectionOf(enemy.id());
				enemySnapshot.lancerPhaseProgress =
					lancerSystem_.phaseProgressOf(enemy.id());
				enemySnapshot.lancerObstructed =
					lancerSystem_.obstructedOf(enemy.id());
				enemySnapshot.lancerPredictedDistance =
					lancerSystem_.predictedDistanceOf(enemy.id());
				enemySnapshot.lancerDashOrigin =
					lancerSystem_.dashOriginOf(enemy.id());
				enemySnapshot.lancerDangerHalfExtents = Vec2{
					lancerHitbox.w * 0.5f + playerHitbox.w * 0.5f,
					lancerHitbox.h * 0.5f + playerHitbox.h * 0.5f };
				enemySnapshot.lancerMaximumHealth =
					lancerHealth(config_, waveManager_.currentWave());
			}

			result.enemies.push_back(enemySnapshot);
		}

		result.projectiles.reserve(projectiles_.size());

		for (const Projectile& projectile : projectiles_) {
			ProjectileSnapshot projectileSnapshot{};
			projectileSnapshot.bounds = projectile.bounds();
			projectileSnapshot.faction = projectile.faction();
			projectileSnapshot.direction = projectile.direction();

			// A player projectile only reads as piercing once the build
			// actually lets it reach more than one target.
			projectileSnapshot.piercing =
				projectile.faction() ==
					ProjectileFaction::Player &&
				result.rogueliteStats.piercingRounds.enabled &&
				result.rogueliteStats.piercingRounds.
					maximumExtraTargets > 0;

			result.projectiles.push_back(projectileSnapshot);
		}

		return result;
	}

	GameState Simulation::state() const {
		return state_;
	}

	std::vector<GameEvent> Simulation::consumeEvents() {
		std::vector<GameEvent> result;
		result.swap(events_);
		return result;
	}

	std::vector<PresentationEvent>
		Simulation::consumePresentationEvents() {

		std::vector<PresentationEvent> result;
		result.swap(presentationEvents_);
		return result;
	}

	std::vector<ReplayFrame> Simulation::consumeRecordedInputs() {
		std::vector<ReplayFrame> result;
		result.swap(recorderInputs_);
		return result;
	}

	std::uint64_t Simulation::tick() const {
		return tick_;
	}

	void Simulation::recordReloadStarted(
		int ammoBeforeReload) {
		GameEvent event{};
		event.type =
			GameEventType::ReloadStarted;
		event.sourceId =
			player_.id();
		event.sourceKind =
			GameEntityKind::Player;
		event.value =
			ammoBeforeReload;
		event.position =
			player_.center();

		recordEvent(event);

		if (weapon_.reloadDuration() > 0.0f) {
			PresentationEvent presentationEvent{};
			presentationEvent.type =
				PresentationEventType::ReloadStarted;
			presentationEvent.sourceId = player_.id();
			presentationEvent.value = ammoBeforeReload;
			presentationEvent.position = player_.center();
			recordPresentationEvent(presentationEvent);
		}
	}

	void Simulation::recordReloadCompleted() {
		GameEvent event{};
		event.type =
			GameEventType::ReloadCompleted;
		event.sourceId =
			player_.id();
		event.sourceKind =
			GameEntityKind::Player;
		event.value =
			weapon_.ammoInMagazine();
		event.position =
			player_.center();

		recordEvent(event);

		PresentationEvent presentationEvent{};
		presentationEvent.type =
			PresentationEventType::ReloadCompleted;
		presentationEvent.sourceId = player_.id();
		presentationEvent.value = weapon_.ammoInMagazine();
		presentationEvent.position = player_.center();
		recordPresentationEvent(presentationEvent);
	}

	void Simulation::recordPresentationEvent(
		PresentationEvent event) {

		event.tick = tick_;
		presentationEvents_.push_back(event);
	}

	void Simulation::beginIntermission() {
		const GameState previousState = state_;
		intermissionRemaining_ =
			config_.waveIntermissionDuration;

		if (intermissionRemaining_ <= 0.0f &&
			startNextWave()) {
			state_ = GameState::Playing;
		}
		else {
			state_ = GameState::Intermission;
		}

		if (state_ != previousState) {
			GameEvent stateEvent{};
			stateEvent.type =
				GameEventType::GameStateChanged;
			stateEvent.value =
				static_cast<int>(state_);
			recordEvent(stateEvent);
		}
	}

	void Simulation::beginUpgradeSelection() {
		if (!upgradeSystem_.generateOffers(
			upgradeRandomEngine_)) {
			beginIntermission();
			return;
		}

		intermissionRemaining_ = 0.0f;
		state_ = GameState::UpgradeSelection;
		panelKind_ = UpgradePanelKind::Legacy;

		for (int optionIndex = 0;
			optionIndex < upgradeSystem_.offerCount();
			++optionIndex) {
			GameEvent offeredEvent{};
			offeredEvent.type =
				GameEventType::UpgradeOffered;
			offeredEvent.sourceId =
				static_cast<EntityId>(optionIndex + 1);
			offeredEvent.value = static_cast<int>(
				upgradeSystem_.offerAt(optionIndex)
			);
			recordEvent(offeredEvent);
		}

		GameEvent stateEvent{};
		stateEvent.type =
			GameEventType::GameStateChanged;
		stateEvent.value =
			static_cast<int>(state_);
		recordEvent(stateEvent);
	}

	void Simulation::beginRogueliteCoreSelection() {
		if (!gameplayRulesetIsRoguelite(config_.ruleset)) {
			beginIntermission();
			return;
		}

		if (!rogueliteSystem_.generateCoreOffers(
			rogueliteRandomEngine_)) {
			beginIntermission();
			return;
		}

		panelKind_ = UpgradePanelKind::RogueliteCore;
		beginSelectionPanel(GameEventType::CoreOffered);
	}

	void Simulation::beginRogueliteStrengtheningSelection() {
		if (!gameplayRulesetIsRoguelite(config_.ruleset)) {
			beginIntermission();
			return;
		}

		if (!rogueliteSystem_.generateStrengtheningOffers(
			rogueliteRandomEngine_)) {
			beginIntermission();
			return;
		}

		panelKind_ =
			UpgradePanelKind::RogueliteStrengthening;
		beginSelectionPanel(
			GameEventType::StrengtheningOffered
		);
	}

	void Simulation::beginSelectionPanel(
		GameEventType offeredEventType) {

		intermissionRemaining_ = 0.0f;
		state_ = GameState::UpgradeSelection;

		const int optionCount =
			rogueliteSystem_.offerCount();

		for (int optionIndex = 0;
			optionIndex < optionCount;
			++optionIndex) {
			GameEvent offeredEvent{};
			offeredEvent.type = offeredEventType;
			offeredEvent.sourceId =
				static_cast<EntityId>(optionIndex + 1);
			offeredEvent.value =
				rogueliteOptionEventValue(optionIndex);
			recordEvent(offeredEvent);
		}

		GameEvent stateEvent{};
		stateEvent.type =
			GameEventType::GameStateChanged;
		stateEvent.value =
			static_cast<int>(state_);
		recordEvent(stateEvent);
	}

	int Simulation::rogueliteOptionEventValue(
		int optionIndex) const {

		const RogueliteOffer offer =
			rogueliteSystem_.offerAt(optionIndex);

		// The stable catalogue identifier travels in the event so a replay
		// never has to guess the card from its panel position.
		return offer.kind == RogueliteOptionKind::Core
			? static_cast<int>(offer.core)
			: static_cast<int>(offer.strengthening);
	}

	bool Simulation::applyRogueliteSelection(
		int optionIndex) {

		if (optionIndex < 0 ||
			optionIndex >= rogueliteSystem_.offerCount()) {

			// A rejected selection must leave the panel, the build, the
			// counters and the random engines exactly as they were.
			return false;
		}

		const RogueliteOffer offered =
			rogueliteSystem_.offerAt(optionIndex);

		const RogueliteApplyResult applied =
			rogueliteSystem_.applyOffer(optionIndex);

		if (!applied.accepted) {
			return false;
		}

		const bool wasCore =
			offered.kind == RogueliteOptionKind::Core;

		// The weapon stats and the health ceiling both follow from the new
		// build, and the magazine refills as part of the confirmation.
		applyCurrentUpgradeStats(true);

		// Armor Core is the only card that heals: the cap went up above
		// without healing, so the 15 points are restored here, once, and are
		// capped by the new maximum. Every other path (preview, duplicate or
		// illegal input) leaves health untouched.
		if (applied.restoredHealth > 0) {
			player_.restoreHealth(applied.restoredHealth);
		}

		projectiles_.clear();
		rogueliteCombat_.recordBreak();

		GameEvent selectedEvent{};
		selectedEvent.type = wasCore
			? GameEventType::CoreSelected
			: GameEventType::StrengtheningSelected;
		selectedEvent.sourceKind = GameEntityKind::Player;
		selectedEvent.sourceId = player_.id();
		selectedEvent.targetId =
			static_cast<EntityId>(optionIndex + 1);
		selectedEvent.value = wasCore
			? static_cast<int>(offered.core)
			: static_cast<int>(offered.strengthening);
		selectedEvent.position = player_.center();
		recordEvent(selectedEvent);

		PresentationEvent presentationEvent{};
		presentationEvent.type = wasCore
			? PresentationEventType::CoreSelected
			: PresentationEventType::StrengtheningSelected;
		presentationEvent.sourceId = player_.id();
		presentationEvent.targetId =
			static_cast<EntityId>(optionIndex + 1);
		presentationEvent.value = selectedEvent.value;
		presentationEvent.position = player_.center();
		recordPresentationEvent(presentationEvent);

		// Core and strengthening confirmations reuse the existing upgrade
		// confirmation sound, so no new audio event is introduced.
		PresentationEvent soundEvent{};
		soundEvent.type =
			PresentationEventType::UpgradeSelected;
		soundEvent.sourceId = player_.id();
		soundEvent.targetId =
			static_cast<EntityId>(optionIndex + 1);
		soundEvent.value = selectedEvent.value;
		soundEvent.position = player_.center();
		recordPresentationEvent(soundEvent);

		panelKind_ = UpgradePanelKind::None;
		beginIntermission();
		return true;
	}

	bool Simulation::applyUpgradeSelection(
		int optionIndex) {
		const UpgradeType selectedType =
			upgradeSystem_.offerAt(optionIndex);
		if (selectedType == UpgradeType::Count ||
			!upgradeSystem_.applyOffer(optionIndex)) {
			return false;
		}

		applyCurrentUpgradeStats(true);
		projectiles_.clear();

		GameEvent selectedEvent{};
		selectedEvent.type =
			GameEventType::UpgradeSelected;
		selectedEvent.sourceKind =
			GameEntityKind::Player;
		selectedEvent.sourceId = player_.id();
		selectedEvent.targetId =
			static_cast<EntityId>(optionIndex + 1);
		selectedEvent.value =
			static_cast<int>(selectedType);
		selectedEvent.position =
			player_.center();
		recordEvent(selectedEvent);

		PresentationEvent presentationEvent{};
		presentationEvent.type =
			PresentationEventType::UpgradeSelected;
		presentationEvent.sourceId = player_.id();
		presentationEvent.targetId =
			static_cast<EntityId>(optionIndex + 1);
		presentationEvent.value =
			static_cast<int>(selectedType);
		presentationEvent.position = player_.center();
		recordPresentationEvent(presentationEvent);

		panelKind_ = UpgradePanelKind::None;
		beginIntermission();
		return true;
	}

	void Simulation::applyCurrentUpgradeStats(
		bool refillMagazine) {
		const bool roguelite =
			gameplayRulesetIsRoguelite(config_.ruleset);

		// Health is handled differently per ruleset. The legacy upgrade path
		// keeps the original "raise the cap and heal by the same amount"
		// semantics, while a roguelite run only raises the cap here: the one
		// time 15 point restore is granted explicitly by the Armor Core
		// selection, so a preview or a rejected input can never heal.
		const int maximumHealth = roguelite
			? currentRogueliteStats().maximumHealth
			: upgradeSystem_.stats(config_).maximumHealth;

		const int healthIncrease =
			maximumHealth - player_.maxHealth();

		if (roguelite) {
			player_.setMaximumHealthWithoutHealing(
				maximumHealth
			);
		}
		else if (healthIncrease > 0) {
			player_.increaseMaximumHealth(
				healthIncrease
			);
		}

		if (roguelite) {
			const RogueliteStats stats =
				currentRogueliteStats();
			weapon_.configure(
				stats.magazineCapacity,
				stats.fireInterval,
				stats.reloadDuration,
				refillMagazine
			);
			return;
		}

		const UpgradeStats stats =
			upgradeSystem_.stats(config_);

		weapon_.configure(
			stats.magazineCapacity,
			stats.fireInterval,
			stats.reloadDuration,
			refillMagazine
		);
	}

	// ----- Roguelite ruleset helpers -----

	GameplayRuleset Simulation::ruleset() const noexcept {
		return config_.ruleset;
	}

	std::uint32_t Simulation::runSeed() const noexcept {
		return runSeed_;
	}

	bool Simulation::rogueliteSelectionExpectedAtWave(
		int wave) const noexcept {

		if (!gameplayRulesetIsRoguelite(config_.ruleset)) {
			return false;
		}

		// The final wave wins instead of offering a card, and a run that ends
		// before wave ten only fires the nodes that actually exist.
		if (wave >= config_.maximumWaves) {
			return false;
		}

		return isRogueliteCoreWave(wave) ||
			isRogueliteStrengtheningWave(wave);
	}

	RogueliteContentVersion Simulation::rogueliteContentVersion()
		const noexcept {

		return effectiveRogueliteContentVersion(
			config_.ruleset,
			config_.rogueliteContentVersion);
	}

	bool Simulation::usesExtendedRogueliteContent() const noexcept {
		return rogueliteContentVersionIsExtended(
			config_.ruleset,
			config_.rogueliteContentVersion);
	}

	bool Simulation::usesActiveMeleeAttack(
		const Enemy& enemy) const noexcept {

		// Only the ordinary chaser attacks actively in this batch.
		return usesExtendedRogueliteContent() &&
			enemy.kind() == EnemyKind::Chaser;
	}

	bool Simulation::ignoresShooterContact(
		const Enemy& enemy) const noexcept {

		return usesExtendedRogueliteContent() &&
			enemy.kind() == EnemyKind::Shooter;
	}

	bool Simulation::usesLancerAttack(
		const Enemy& enemy) const noexcept {

		return usesExtendedRogueliteContent() &&
			enemy.kind() == EnemyKind::Lancer;
	}

	void Simulation::updateLancerAttack(
		Enemy& enemy,
		float fixedDt) {

		const EntityId id = enemy.id();
		const LancerStepPlan plan = lancerSystem_.advance(id, fixedDt);

		// Approach and Cooldown chase with the ordinary steering; Windup and
		// Recover stand still; the dash never steers.
		if (plan.chase) {
			enemy.update(
				player_.center(),
				fixedDt,
				config_.worldBounds,
				obstacles_);
		}

		if (plan.mayActivate) {
			const Vec2 enemyCenter = enemy.center();
			const Vec2 playerCenter = player_.center();
			const bool visible = hasLineOfSight(
				enemyCenter,
				playerCenter,
				obstacles_);
			const Rect body = enemy.bounds();
			lancerSystem_.tryBeginWindup(
				id,
				enemyCenter,
				playerCenter,
				visible,
				[this, body](Vec2 direction) {
					// The warning shows the obstruction-clipped committed path.
					const SweepPlan prediction = planSweep(
						body,
						direction,
						LancerTuning::dashDistance,
						config_.worldBounds,
						obstacles_);
					return prediction.valid
						? static_cast<float>(prediction.committed)
						: 0.0f;
				});
		}

		if (!plan.dashMove) {
			return;
		}

		const SweepMoveResult moved = enemy.sweepMove(
			lancerSystem_.lockedDirectionOf(id),
			plan.dashRequest,
			config_.worldBounds,
			obstacles_);

		// Damage is evaluated only on the final committed segment, using the
		// actual hitboxes. A start overlap counts even when nothing moved.
		const Rect lancerHitbox = enemy.hitbox();
		const Rect playerHitbox = player_.hitbox();
		const Vec2 playerHitboxCenter{
			playerHitbox.x + playerHitbox.w * 0.5f,
			playerHitbox.y + playerHitbox.h * 0.5f };
		const double contact = segmentOpenBoxContact(
			moved.startCenter,
			moved.endCenter,
			playerHitboxCenter,
			static_cast<double>(lancerHitbox.w) * 0.5 +
				static_cast<double>(playerHitbox.w) * 0.5,
			static_cast<double>(lancerHitbox.h) * 0.5 +
				static_cast<double>(playerHitbox.h) * 0.5);

		// The first contact spends this dash's only attempt, whether or not
		// invulnerability rejects the damage. There is never a retry.
		if (contact >= 0.0 && lancerSystem_.spendDamageAttempt(id)) {
			const int damage = lancerDashDamage(
				config_,
				waveManager_.currentWave());
			if (player_.takeDamage(damage)) {
				GameEvent damageEvent{};
				damageEvent.type = GameEventType::DamageApplied;
				damageEvent.sourceId = id;
				damageEvent.sourceKind = GameEntityKind::Enemy;
				damageEvent.targetId = player_.id();
				damageEvent.targetKind = GameEntityKind::Player;
				damageEvent.value = damage;
				damageEvent.position = player_.center();
				recordEvent(damageEvent);

				PresentationEvent presentationEvent{};
				presentationEvent.type =
					PresentationEventType::PlayerDamaged;
				presentationEvent.sourceId = id;
				presentationEvent.targetId = player_.id();
				presentationEvent.value = damage;
				presentationEvent.position = player_.center();
				recordPresentationEvent(presentationEvent);

				rogueliteCombat_.recordBreak();
			}
		}

		lancerSystem_.recordDashStep(
			id,
			moved.committedDistance,
			moved.obstructed || moved.rejected);
	}

	void Simulation::updateMeleeAttack(
		Enemy& enemy,
		float fixedDt) {

		const Vec2 enemyCenter = enemy.center();
		const Vec2 playerCenter = player_.center();

		const bool visible = hasLineOfSight(
			enemyCenter,
			playerCenter,
			obstacles_);

		// The strike geometry is evaluated against the locked direction at the
		// moment the windup ends, so a player who stepped out, stepped behind
		// or broke line of sight during the windup is genuinely safe.
		const Vec2 locked =
			meleeAttackSystem_.lockedDirectionOf(enemy.id());

		const MeleeAttackStep step = meleeAttackSystem_.step(
			enemy.id(),
			enemyCenter,
			playerCenter,
			visible,
			RogueliteMeleeAttackSystem::withinStrikeRange(
				enemyCenter,
				playerCenter),
			RogueliteMeleeAttackSystem::withinStrikeArc(
				enemyCenter,
				playerCenter,
				locked),
			fixedDt);

		// A committed chaser stands still. Its own steering never runs while it
		// winds up, swings or recovers, so the locked direction stays honest.
		if (!step.holdsPosition) {
			enemy.update(
				playerCenter,
				fixedDt,
				config_.worldBounds,
				obstacles_);

			// Separation only happens while the chaser is free to move. Once a
			// windup has begun the attack position is already fixed and must not
			// be relocated by a separation step.
			resolveMeleeSeparation(enemy);
		}

		if (!step.strikeResolved) {
			return;
		}

		// One attempt only. Every condition is re-checked here, and the strike
		// is spent inside the state machine regardless of the outcome.
		const Vec2 strikeCenter = enemy.center();

		if (!RogueliteMeleeAttackSystem::withinStrikeRange(
				strikeCenter,
				playerCenter) ||
			!RogueliteMeleeAttackSystem::withinStrikeArc(
				strikeCenter,
				playerCenter,
				locked) ||
			!hasLineOfSight(
				strikeCenter,
				playerCenter,
				obstacles_)) {

			return;
		}

		// Damage reuses the existing contact damage and its existing wave
		// scaling. No extra multiplier and no new value is introduced.
		const int strikeDamage = scaledEnemyDamage(
			config_.enemyContactDamage,
			waveManager_.currentWave());

		const bool damageApplied =
			player_.takeDamage(strikeDamage);

		if (!damageApplied) {
			// Rejected by the invulnerability window. The strike stays spent, so
			// no later frame re-attempts it, and no build state is disturbed.
			return;
		}

		GameEvent damageEvent{};
		damageEvent.type = GameEventType::DamageApplied;
		damageEvent.sourceId = enemy.id();
		damageEvent.sourceKind = GameEntityKind::Enemy;
		damageEvent.targetId = player_.id();
		damageEvent.targetKind = GameEntityKind::Player;
		damageEvent.value = strikeDamage;
		damageEvent.position = playerCenter;
		recordEvent(damageEvent);

		PresentationEvent presentationEvent{};
		presentationEvent.type =
			PresentationEventType::PlayerDamaged;
		presentationEvent.sourceId = enemy.id();
		presentationEvent.targetId = player_.id();
		presentationEvent.value = strikeDamage;
		presentationEvent.position = playerCenter;
		recordPresentationEvent(presentationEvent);

		// A real melee hit is a non player damage source for the roguelite
		// combat state, exactly like the original contact damage was.
		rogueliteCombat_.recordBreak();
	}

	void Simulation::resolveMeleeSeparation(Enemy& enemy) {
		const Rect playerBounds = player_.bounds();
		const Rect enemyBounds = enemy.bounds();

		// If player and enemy do not intersect in AABB, there is no collision to resolve.
		if (!intersects(playerBounds, enemyBounds)) {
			return;
		}

		// Overlap distances along the four cardinal directions:
		// Left: move enemy to the left of the player (delta.x < 0)
		const float overlapLeft = (enemyBounds.x + enemyBounds.w) - playerBounds.x;
		// Right: move enemy to the right of the player (delta.x > 0)
		const float overlapRight = (playerBounds.x + playerBounds.w) - enemyBounds.x;
		// Up: move enemy above the player (delta.y < 0)
		const float overlapUp = (enemyBounds.y + enemyBounds.h) - playerBounds.y;
		// Down: move enemy below the player (delta.y > 0)
		const float overlapDown = (playerBounds.y + playerBounds.h) - enemyBounds.y;

		// Deterministic candidate structure.
		// Priority for equal displacement lengths: Up (0), Right (1), Down (2), Left (3).
		struct SeparationCandidate {
			Vec2 delta;
			float distance;
			int priority;
		};

		SeparationCandidate candidates[4] = {
			{ Vec2{ 0.0f, -overlapUp }, overlapUp, 0 },
			{ Vec2{ overlapRight, 0.0f }, overlapRight, 1 },
			{ Vec2{ 0.0f, overlapDown }, overlapDown, 2 },
			{ Vec2{ -overlapLeft, 0.0f }, overlapLeft, 3 }
		};

		// Sort ascending by distance (smallest displacement / MTV first).
		// Equal lengths break ties deterministically by priority.
		std::sort(
			std::begin(candidates),
			std::end(candidates),
			[](const SeparationCandidate& a, const SeparationCandidate& b) {
				if (a.distance != b.distance) {
					return a.distance < b.distance;
				}
				return a.priority < b.priority;
			}
		);

		for (const auto& candidate : candidates) {
			if (enemy.trySeparate(
					candidate.delta,
					playerBounds,
					config_.worldBounds,
					obstacles_,
					enemies_)) {
				return;
			}
		}

		// If no candidate was legal, the temporary overlap is tolerated;
		// contact itself deals no damage on this path.
	}

	void Simulation::applyBossAttempts() {
		for (const BossDamageAttempt& attempt : bossEncounter_.takeAttempts()) {
			if (attempt.projectileHit) {
				GameEvent hit{}; hit.type = GameEventType::ProjectileHit;
				hit.sourceKind = GameEntityKind::Projectile; hit.sourceId = attempt.source;
				hit.targetKind = GameEntityKind::Player; hit.targetId = player_.id();
				hit.value = attempt.damage; hit.position = attempt.position; recordEvent(hit);
				PresentationEvent shown{}; shown.type = PresentationEventType::ProjectileHit;
				shown.sourceId = attempt.source; shown.targetId = player_.id();
				shown.value = attempt.damage; shown.position = attempt.position; recordPresentationEvent(shown);
			}
			const bool alive = player_.isAlive();
			if (!player_.takeDamage(attempt.damage)) continue;
			GameEvent damage{}; damage.type = GameEventType::DamageApplied;
			damage.sourceKind = attempt.sourceKind; damage.sourceId = attempt.source;
			damage.targetKind = GameEntityKind::Player; damage.targetId = player_.id();
			damage.value = attempt.damage; damage.position = player_.center(); recordEvent(damage);
			PresentationEvent shown{}; shown.type = PresentationEventType::PlayerDamaged;
			shown.sourceId = attempt.source; shown.targetId = player_.id(); shown.value = attempt.damage;
			shown.position = player_.center(); recordPresentationEvent(shown);
			rogueliteCombat_.recordBreak();
			if (alive && !player_.isAlive()) {
				GameEvent death{}; death.type = GameEventType::EntityDied;
				death.sourceKind = GameEntityKind::Player; death.sourceId = player_.id();
				death.position = player_.center(); recordEvent(death);
			}
		}
	}
	void Simulation::flushBossEvents() {
		bool shotSound = false;
		for (GameEvent event : bossEncounter_.takeEvents()) {
			recordEvent(event);
			if (event.type == GameEventType::EnemyShot && !shotSound) {
				PresentationEvent shown{}; shown.type = PresentationEventType::EnemyShot;
				shown.sourceId = event.sourceId; shown.position = event.position; recordPresentationEvent(shown);
				shotSound = true;
			}
		}
	}
	void Simulation::finishVictory() {
		state_ = GameState::Victory; projectiles_.clear();
		meleeAttackSystem_.reset(); lancerSystem_.reset(); rogueliteCombat_.recordBreak();
		GameEvent change{}; change.type = GameEventType::GameStateChanged;
		change.value = static_cast<int>(state_); recordEvent(change);
		PresentationEvent shown{}; shown.type = PresentationEventType::Victory;
		shown.sourceId = player_.id(); shown.position = player_.center(); recordPresentationEvent(shown);
	}
	void Simulation::updateBossSafe(float dt) {
		bossEncounter_.commitVolley(nextEntityId_);
		flushBossEvents();
		bossEncounter_.advanceSafe(dt, config_.worldBounds, player_.bounds(), obstacles_, enemies_, config_,
			[this](const BossSpawnRequest& request) {
				const EntityId id = nextEntityId_++;
				const int health = request.boss ? bastionHealth(config_) : scaledEnemyHealth(
					request.kind == EnemyKind::Shooter ? config_.shooterHealth : config_.enemyHealth, 10);
				const float speed = request.boss ? BossTuning::stalkSpeed :
					WaveManager::enemySpeedForSpawnIndex(request.key, config_);
				enemies_.emplace_back(Vec2{request.bounds.x, request.bounds.y}, request.bounds.w, speed, health,
					request.kind, config_.shooterRetreatDistance, config_.shooterApproachDistance,
					ShooterAttackTuning::extendedWarningDuration, config_.shooterFireInterval, id);
				return id;
			});
		flushBossEvents();
		if (bossEncounter_.snapshot().phase == BossEncounterPhase::Fault) {
			state_ = GameState::EncounterFault;
			GameEvent change{}; change.type = GameEventType::GameStateChanged;
			change.value = static_cast<int>(state_); recordEvent(change);
		}
		else if (bossEncounter_.completeIfReady(static_cast<int>(enemies_.size()))) {
			flushBossEvents(); finishVictory();
		}
	}
	RogueliteStats Simulation::currentRogueliteStats() const {
		// Before the core is picked the run still needs the untouched base
		// parameters, and the system already converts an unselected core into
		// exactly that, so no separate baseline table is needed here.
		return rogueliteSystem_.stats(config_);
	}

	float Simulation::playerMovementSpeed() const {
		if (!gameplayRulesetIsRoguelite(config_.ruleset)) {
			return config_.playerSpeed;
		}

		return currentRogueliteStats().moveSpeed;
	}

	void Simulation::applyEnemyDamage(
		Enemy& enemy,
		int damage,
		GameEventType eventType) {

		if (!enemy.isAlive()) {
			return;
		}

		enemy.takeDamage(damage);

		// The reported value is the final integer that reached takeDamage,
		// not the unrounded base damage of the projectile.
		if (damage > 0) {
			GameEvent damageEvent{};
			damageEvent.type = eventType;
			if (eventType == GameEventType::ArcDamaged) {
				// This is the only recorded damage event for an applied arc hit.
				damageEvent.sourceKind = GameEntityKind::Player;
				damageEvent.sourceId = player_.id();
			}
			damageEvent.targetKind = GameEntityKind::Enemy;
			damageEvent.targetId = enemy.id();
			damageEvent.value = damage;
			damageEvent.position = enemy.center();
			recordEvent(damageEvent);
		}

		if (enemy.isAlive()) {
			return;
		}

		// A single enemy settles its death and its score exactly once, no
		// matter how many hits, pierces or arc links landed on it beforehand.
		score_ += config_.scorePerEnemy;

		// The melee state belongs to this entity only. Dropping it here means a
		// dead chaser leaves no phase, no locked direction and no spent strike
		// behind, whichever source actually killed it.
		meleeAttackSystem_.forget(enemy.id());
		lancerSystem_.forget(enemy.id());
		if (enemy.kind() == EnemyKind::Boss) bossDeathPending_ = true;

		GameEvent deathEvent{};
		deathEvent.type = GameEventType::EntityDied;
		deathEvent.sourceId = enemy.id();
		deathEvent.sourceKind = GameEntityKind::Enemy;
		deathEvent.position = enemy.center();
		recordEvent(deathEvent);

		PresentationEvent deathPresentation{};
		deathPresentation.type =
			PresentationEventType::EnemyDied;
		deathPresentation.sourceId = enemy.id();
		deathPresentation.value = config_.scorePerEnemy;
		deathPresentation.position = enemy.center();
		recordPresentationEvent(deathPresentation);
	}

	// ----- Player projectile resolution -----

	void Simulation::resolveLegacyPlayerProjectiles() {
		for (Projectile& projectile : projectiles_) {
			if (projectile.isConsumed() ||
				projectile.faction() !=
				ProjectileFaction::Player) {

				continue;
			}

			for (Enemy& enemy : enemies_) {
				if (!enemy.isAlive()) {
					continue;
				}

				if (projectile.faction() !=
					ProjectileFaction::Player) {

					continue;
				}

				if (intersects(
					projectile.bounds(),
					enemy.bounds())) {

					enemy.takeDamage(
						projectile.damage()
					);

					GameEvent hitEvent{};
					hitEvent.type =
						GameEventType::ProjectileHit;
					hitEvent.sourceId =
						projectile.id();
					hitEvent.sourceKind =
						GameEntityKind::Projectile;
					hitEvent.targetId =
						enemy.id();
					hitEvent.targetKind =
						GameEntityKind::Enemy;
					hitEvent.value =
						projectile.damage();
					hitEvent.position =
						enemy.center();

					recordEvent(hitEvent);

					PresentationEvent hitPresentation{};
					hitPresentation.type =
						PresentationEventType::ProjectileHit;
					hitPresentation.sourceId =
						projectile.id();
					hitPresentation.targetId =
						enemy.id();
					hitPresentation.value =
						projectile.damage();
					hitPresentation.position =
						enemy.center();
					recordPresentationEvent(hitPresentation);

					if (projectile.damage() > 0) {
						GameEvent damageEvent{};
						damageEvent.type =
							GameEventType::DamageApplied;
						damageEvent.sourceKind =
							GameEntityKind::Projectile;
						damageEvent.sourceId =
							projectile.id();
						damageEvent.targetKind =
							GameEntityKind::Enemy;
						damageEvent.targetId =
							enemy.id();
						damageEvent.value =
							projectile.damage();
						damageEvent.position =
							enemy.center();

						recordEvent(damageEvent);

						PresentationEvent damagePresentation{};
						damagePresentation.type =
							PresentationEventType::EnemyDamaged;
						damagePresentation.sourceId =
							projectile.id();
						damagePresentation.targetId =
							enemy.id();
						damagePresentation.value =
							projectile.damage();
						damagePresentation.position =
							enemy.center();
						recordPresentationEvent(damagePresentation);
					}

					projectile.consume();
					if (!enemy.isAlive()) {
						score_ +=
							config_.scorePerEnemy;

						GameEvent deathEvent{};
						deathEvent.type =
							GameEventType::EntityDied;
						deathEvent.sourceId =
							enemy.id();
						deathEvent.sourceKind =
							GameEntityKind::Enemy;
						deathEvent.position =
							enemy.center();

						recordEvent(deathEvent);

						PresentationEvent deathPresentation{};
						deathPresentation.type =
							PresentationEventType::EnemyDied;
						deathPresentation.sourceId =
							enemy.id();
						deathPresentation.value =
							config_.scorePerEnemy;
						deathPresentation.position =
							enemy.center();
						recordPresentationEvent(deathPresentation);
					}

					break;
				}
			}
		}
	}

	void Simulation::resolveRoguelitePlayerProjectiles() {
		const RogueliteStats stats =
			currentRogueliteStats();

		for (Projectile& projectile : projectiles_) {
			if (projectile.isConsumed() ||
				projectile.faction() !=
				ProjectileFaction::Player) {

				continue;
			}

			if (projectile.damage() < 0) {
				continue;
			}

			const float baseDamage =
				projectile.baseDamage();

			if (baseDamage <= 0.0f) {
				// A zero damage shot may still hit, but it must not build
				// focus, arc charge or any kill.
				continue;
			}

			const Vec2 previousCenter =
				projectile.previousCenter();
			const Vec2 center = projectile.center();
			const float radius = projectile.size() * 0.5f;

			const int maximumTargets = 1 +
				stats.piercingRounds.
					maximumExtraTargets;

			std::vector<SweepCandidate> candidates;
			candidates.reserve(
				std::min(
					enemies_.size(),
					static_cast<std::size_t>(
						maximumTargets
					)
				)
			);

			// Every enemy is reduced to its earliest contact along the
			// traveled path. The container order of enemies_ never decides
			// which enemy is hit first.
			for (const Enemy& enemy : enemies_) {
				if (!enemy.isAlive()) {
					continue;
				}

				const double contact =
					sweptPointContact(
						previousCenter,
						center,
						inflateRect(
							enemy.bounds(),
							radius
						)
					);

				if (contact < 0.0) {
					continue;
				}

				SweepCandidate candidate{};
				candidate.contact = contact;
				candidate.isObstacle = false;
				candidate.enemyId = enemy.id();
				candidate.center = enemy.center();
				candidates.push_back(candidate);
			}

			for (const Obstacle& obstacle : obstacles_) {
				const double contact =
					sweptPointContact(
						previousCenter,
						center,
						inflateRect(
							obstacle.bounds(),
							radius
						)
					);

				if (contact < 0.0) {
					continue;
				}

				SweepCandidate candidate{};
				candidate.contact = contact;
				candidate.isObstacle = true;
				candidate.center = center;
				candidates.push_back(candidate);
			}

			std::sort(
				candidates.begin(),
				candidates.end(),
				[](const SweepCandidate& lhs,
					const SweepCandidate& rhs) {

					if (lhs.contact != rhs.contact) {
						return lhs.contact < rhs.contact;
					}

					if (lhs.isObstacle != rhs.isObstacle) {
						return lhs.isObstacle;
					}

					return lhs.enemyId < rhs.enemyId;
				}
			);

			std::vector<ArcHitDamage> arcHits;
			// The target budget and first-hit multiplier belong to the whole
			// projectile lifetime, not just this frame's sweep candidates.
			int hitTargets = static_cast<int>(projectile.hitCount());
			bool consumed = false;

			for (const SweepCandidate& candidate : candidates) {
				if (candidate.isObstacle) {
					// An obstacle always stops the projectile: nothing
					// behind it can be reached, and it never passes through.
					GameEvent hitEvent{};
					hitEvent.type =
						GameEventType::ProjectileHit;
					hitEvent.sourceId = projectile.id();
					hitEvent.sourceKind =
						GameEntityKind::Projectile;
					hitEvent.position = center;
					recordEvent(hitEvent);

					PresentationEvent hitPresentation{};
					hitPresentation.type =
						PresentationEventType::ProjectileHit;
					hitPresentation.sourceId =
						projectile.id();
					hitPresentation.position = center;
					recordPresentationEvent(
						hitPresentation
					);

					projectile.consume();
					consumed = true;
					break;
				}

				if (hitTargets >= maximumTargets) {
					break;
				}

				if (projectile.hasHit(candidate.enemyId)) {
					continue;
				}

				Enemy* enemy = nullptr;
				for (Enemy& candidateEnemy : enemies_) {
					if (candidateEnemy.id() ==
						candidate.enemyId) {

						enemy = &candidateEnemy;
						break;
					}
				}

				if (enemy == nullptr || !enemy->isAlive()) {
					// It may have been killed earlier along this very path.
					continue;
				}

				projectile.recordHit(candidate.enemyId);

				float multiplier =
					stats.piercingRounds.enabled
					? stats.piercingRounds.
						extraTargetMultiplier
					: 1.0f;

				if (hitTargets == 0) {
					multiplier =
						stats.piercingRounds.enabled
						? stats.piercingRounds.
							firstTargetMultiplier
						: 1.0f;
				}

				const float focusMultiplier =
					rogueliteCombat_.directHitMultiplier(
						candidate.enemyId,
						stats.focusFire
					);

				const int directDamage =
					RogueliteCombatSystem::
						roundFinalDamage(
							baseDamage *
							multiplier *
							focusMultiplier
						);

				applyEnemyDamage(
					*enemy,
					directDamage,
					GameEventType::DamageApplied
				);

				GameEvent hitEvent{};
				hitEvent.type =
					GameEventType::ProjectileHit;
				hitEvent.sourceId = projectile.id();
				hitEvent.sourceKind =
					GameEntityKind::Projectile;
				hitEvent.targetId = enemy->id();
				hitEvent.targetKind =
					GameEntityKind::Enemy;
				hitEvent.value = directDamage;
				hitEvent.position = enemy->center();
				recordEvent(hitEvent);

				PresentationEvent hitPresentation{};
				hitPresentation.type =
					PresentationEventType::ProjectileHit;
				hitPresentation.sourceId =
					projectile.id();
				hitPresentation.targetId = enemy->id();
				hitPresentation.value = directDamage;
				hitPresentation.position =
					enemy->center();
				recordPresentationEvent(hitPresentation);

				const bool killed = !enemy->isAlive();

				// Focus only advances on a direct hit with positive damage,
				// and only the direct hit advances the arc charge.
				rogueliteCombat_.recordDirectHit(
					enemy->id(),
					killed,
					stats.focusFire
				);
				rogueliteCombat_.recordArcCharge();

				if (hitTargets == 0 &&
					stats.arcLink.enabled) {
					const RogueliteArcDischarge discharge =
						dischargeArc(
							stats.arcLink,
							enemy->center(),
							enemy->id(),
							baseDamage
						);

					if (discharge.fired) {
						// The primary bonus must reach takeDamage, not just telemetry.
						// A direct-killed primary is skipped by the common alive guard,
						// while the saved centre still permits secondary chains.
						arcHits.push_back(ArcHitDamage{
							discharge.primaryId, discharge.primaryDamage
						});
						for (const RogueliteArcHit& arcHit :
							discharge.hits) {

							ArcHitDamage arcDamage{};
							arcDamage.enemyId = arcHit.id;
							arcDamage.damage =
								arcHit.damage;
							arcHits.push_back(arcDamage);
						}
					}
				}

				++hitTargets;

				// A kill settles this enemy, not the projectile. Piercing can
				// continue until its lifetime target budget is exhausted; an
				// ordinary shot still stops after its single allowed target.
				if (hitTargets >= maximumTargets) {
					projectile.consume();
					consumed = true;
					break;
				}
			}

			(void)consumed;

			// Apply the primary bonus first, then each accepted secondary once.
			// Alive guards preserve one death/score settlement per enemy.
			for (const ArcHitDamage& arcHit : arcHits) {
				Enemy* enemy = nullptr;
				for (Enemy& candidateEnemy : enemies_) {
					if (candidateEnemy.id() ==
						arcHit.enemyId) {

						enemy = &candidateEnemy;
						break;
					}
				}

				if (enemy == nullptr || !enemy->isAlive()) {
					continue;
				}

				const bool wasAlive = enemy->isAlive();
				applyEnemyDamage(
					*enemy,
					arcHit.damage,
					GameEventType::ArcDamaged
				);

				if (wasAlive && !enemy->isAlive()) {
					rogueliteCombat_.recordNonPlayerHit(
						arcHit.enemyId
					);
				}
			}
		}
	}

	RogueliteArcDischarge Simulation::dischargeArc(
		const ArcLinkBonus& arcLink,
		const Vec2& primaryCenter,
		EntityId primaryId,
		float baseDamage) {

		RogueliteArcRequest request{};
		request.enabled = arcLink.enabled;
		request.hasPrimary = primaryId != invalidEntityId;
		request.primaryId = primaryId;
		request.primaryCenter = primaryCenter;
		request.baseDamage = baseDamage;

		// The request carries plain rectangles while the simulation owns
		// Obstacle objects, so the wall geometry is copied across explicitly.
		// An empty pool is legal and means the chain is never blocked.
		request.obstacles.reserve(obstacles_.size());
		for (const Obstacle& obstacle : obstacles_) {
			request.obstacles.push_back(obstacle.bounds());
		}

		// Only living enemies other than the primary can be chained to; a
		// primary that just died still discharges, but is never hit again.
		for (const Enemy& enemy : enemies_) {
			if (!enemy.isAlive() ||
				enemy.id() == primaryId) {

				continue;
			}

			RogueliteArcTarget target{};
			target.id = enemy.id();
			target.center = enemy.center();
			request.targets.push_back(target);
		}

		const RogueliteArcDischarge discharge =
			rogueliteCombat_.dischargeArc(
				arcLink,
				request
			);

		if (!discharge.fired) {
			return discharge;
		}

		for (const RogueliteArcHit& arcHit :
			discharge.hits) {

			PresentationEvent arcPresentation{};
			arcPresentation.type =
				PresentationEventType::ArcDischarged;
			arcPresentation.sourceId = player_.id();
			arcPresentation.targetId = arcHit.id;
			arcPresentation.value = arcHit.damage;
			arcPresentation.position = arcHit.origin;
			arcPresentation.endPosition = arcHit.center;
			arcPresentation.hasEndPosition = true;
			recordPresentationEvent(arcPresentation);
		}

		return discharge;
	}

	bool Simulation::startNextWave() {

		// No Lancer attack state survives into a new wave, including the
		// synchronous wave start of a zero-length intermission. Only Lancers
		// ever have state here, so other runs are unaffected.
		lancerSystem_.reset();

		const int spawned =
			waveManager_.spawnNextWave(
				enemies_,
				randomEngine_,
				config_,
				player_.bounds(),
				obstacles_,
				nextEntityId_
			);

		if (spawned <= 0) {
			return false;
		}

		// Every enemy alive now belongs to the wave that just started, because
		// a wave only completes with no enemy left. Their positions become the
		// first deterministic fallback candidates of its reinforcements.
		if (usesExtendedRogueliteContent()) {
			reinforcementSystem_.beginWave(
				waveManager_.currentWave(),
				config_,
				enemies_);
		}

		GameEvent event{};
		event.type =
			GameEventType::WaveStarted;
		event.value =
			waveManager_.currentWave();
		recordEvent(event);

		PresentationEvent presentationEvent{};
		presentationEvent.type =
			PresentationEventType::WaveStarted;
		presentationEvent.value =
			waveManager_.currentWave();
		recordPresentationEvent(presentationEvent);
		return true;
	}

	void Simulation::updateReinforcements(float fixedDt) {
		ReinforcementWorld world{};
		world.playerBounds = player_.bounds();
		world.obstacles = &obstacles_;
		world.enemies = &enemies_;

		reinforcementSystem_.update(
			fixedDt,
			world,
			[this](const ReinforcementRelease& release) {
				return spawnReinforcement(release);
			},
			[this](const ReinforcementForfeit& forfeit) {
				recordReinforcementForfeit(forfeit);
			});
	}

	EntityId Simulation::spawnReinforcement(
		const ReinforcementRelease& release) {

		const int wave = waveManager_.currentWave();
		const EntityId id = nextEntityId_;

		// An ordinary chaser built exactly like an initial one: same size,
		// health scaling, speed formula and attack values. Only the spawn
		// index continues after the wave's planned initial enemies.
		enemies_.emplace_back(
			release.position,
			config_.enemySize,
			WaveManager::enemySpeedForSpawnIndex(
				release.speedIndex,
				config_),
			scaledEnemyHealth(
				config_.enemyHealth,
				wave),
			EnemyKind::Chaser,
			config_.shooterRetreatDistance,
			config_.shooterApproachDistance,
			ShooterAttackTuning::extendedWarningDuration,
			config_.shooterFireInterval,
			id
		);

		// The shared id counter only advances for an enemy that now exists.
		++nextEntityId_;

		GameEvent event{};
		event.type = GameEventType::ReinforcementSpawned;
		event.sourceKind = GameEntityKind::Enemy;
		event.sourceId = id;
		event.value = release.memberKey;
		event.position = enemies_.back().center();
		recordEvent(event);

		return id;
	}

	void Simulation::recordReinforcementForfeit(
		const ReinforcementForfeit& forfeit) {

		// No enemy exists for a forfeited member, so the event carries no
		// entity id, no score and no death or damage presentation.
		GameEvent event{};
		event.type = GameEventType::ReinforcementForfeited;
		event.value = forfeit.memberKey;
		event.position = forfeit.position;
		recordEvent(event);
	}

	void Simulation::recordEvent(
		GameEvent event) {

		event.tick = tick_;
		events_.push_back(event);
	}

}//namespace neon
