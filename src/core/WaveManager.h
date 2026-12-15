#pragma once

#include <algorithm>
#include <random>
#include <vector>

#include "core/Enemy.h"
#include "core/GameplayConfig.h"
#include "core/Obstacle.h"
#include "core/RogueliteContentVersion.h"
#include "core/RogueliteLancerAttackSystem.h"
#include "core/SpawnPlacement.h"
#include "core/WaveDifficulty.h"

namespace neon {

	class WaveManager {
	public:
		// Planned initial enemy count of a wave: the authored "wave + 2"
		// capped by the configured per-wave maximum. Shared with the
		// extended-content reinforcement planner so the formula exists once.
		static int plannedInitialEnemyCount(
			int wave,
			const GameplayConfig& config) noexcept {

			return std::max(
				0,
				std::min(
					wave + 2,
					config.maximumEnemiesPerWave
				)
			);
		}

		// Movement speed of the enemy at a given spawn index within its wave.
		static float enemySpeedForSpawnIndex(
			int index,
			const GameplayConfig& config) noexcept {

			return config.enemyBaseSpeed +
				static_cast<float>(
					index % 3
					) * config.enemySpeedStep;
		}

		void reset() {
			currentWave_ = 0;
		}

		int spawnNextWave(
			std::vector<Enemy>& enemies,
			std::mt19937& randomEngine,
			const GameplayConfig& config,
			const Rect& playerBounds,
			const std::vector<Obstacle>& obstacles,
			EntityId& nextEntityId) {

			const int nextWave = currentWave_ + 1;

			const int enemyCount =
				plannedInitialEnemyCount(
					nextWave,
					config
				);

			const int shooterCount =
				nextWave == 1
				? 0
				: std::min(
					3,
					enemyCount / 3
				);

			int spawnedCount = 0;

			// Extended content plans one initial Lancer in waves 6, 8 and 10.
			// Legacy and Original never enter this path, so their placement
			// calls, random draws and entity ids are exactly as before.
			bool lancerPending =
				rogueliteContentVersionIsExtended(
					config.ruleset,
					config.rogueliteContentVersion) &&
				isLancerWave(nextWave);

			for (int index = 0;
				index < enemyCount;
				++index) {

				// The first successful placements still become Shooters. Once
				// the next success would be a non-Shooter, the planned Lancer
				// first tries its own, larger body with the same bounded
				// random search and every existing safety check.
				if (lancerPending && spawnedCount >= shooterCount) {
					const float lancerSize = lancerBodySize(config);
					const auto lancerPosition =
						findRandomSpawnPosition(
							randomEngine,
							config.worldBounds,
							lancerSize,
							playerBounds,
							obstacles,
							enemies,
							config.spawnMaxAttemptsPerEnemy,
							config.playerSpawnSafeMargin
						);

					if (lancerPosition.has_value()) {
						enemies.emplace_back(
							*lancerPosition,
							lancerSize,
							LancerTuning::approachSpeed,
							lancerHealth(config, nextWave),
							EnemyKind::Lancer,
							config.shooterRetreatDistance,
							config.shooterApproachDistance,
							ShooterAttackTuning::extendedWarningDuration,
							config.shooterFireInterval,
							nextEntityId++
						);
						++spawnedCount;
						lancerPending = false;
						continue;
					}

					// No legal Lancer position: this slot falls back to an
					// ordinary chaser below, and the Lancer designation carries
					// over to the next eligible slot.
				}

				const auto position =
					findRandomSpawnPosition(
						randomEngine,
						config.worldBounds,
						config.enemySize,
						playerBounds,
						obstacles,
						enemies,
						config.spawnMaxAttemptsPerEnemy,
						config.playerSpawnSafeMargin
					);

				if (!position.has_value()) {
					continue;
				}

				const float speed =
					enemySpeedForSpawnIndex(
						index,
						config
					);

				const EnemyKind kind =
					spawnedCount < shooterCount
					? EnemyKind::Shooter
					: EnemyKind::Chaser;

				const int health =
					kind == EnemyKind::Shooter
					? scaledEnemyHealth(
						config.shooterHealth,
						nextWave)
					: scaledEnemyHealth(
						config.enemyHealth,
						nextWave);

				enemies.emplace_back(
					*position,
					config.enemySize,
					speed,
					health,
					kind,
					config.shooterRetreatDistance,
					config.shooterApproachDistance,
					rogueliteContentVersionIsExtended(
						config.ruleset,
						config.rogueliteContentVersion)
					? ShooterAttackTuning::extendedWarningDuration
					: config.shooterWarningDuration,
					config.shooterFireInterval,
					nextEntityId++
				);

				++spawnedCount;
			}

			if (spawnedCount > 0) {
				currentWave_ = nextWave;
			}

			return spawnedCount;
		}

		int currentWave() const {
			return currentWave_;
		}

	private:
		int currentWave_ = 0;
	};
}
