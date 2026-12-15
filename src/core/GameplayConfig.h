#pragma once

#include <cstdint>

#include "core/GameplayRuleset.h"
#include "core/RogueliteContentVersion.h"
#include "core/Types.h"

namespace neon {

	struct GameplayConfig {
		static constexpr float defaultWorldWidth =
			1280.0f;

		static constexpr float defaultWorldHeight =
			720.0f;

		static constexpr float defaultPlayerSize =
			48.0f;

		// Defaults to the original rules so every existing caller, replay and
		// regression test keeps its behaviour. The shipped game configuration
		// opts into Roguelite explicitly in the application layer.
		GameplayRuleset ruleset = GameplayRuleset::Legacy;

		// Which generation of roguelite content a run plays. The default is the
		// original content, so every existing caller, replay and regression test
		// keeps its behaviour. Only the shipped game opts into the extended
		// content explicitly, and even then only under the roguelite ruleset.
		RogueliteContentVersion rogueliteContentVersion =
			RogueliteContentVersion::Original;

		Rect worldBounds{
			0.0f,
			0.0f,
			defaultWorldWidth,
			defaultWorldHeight
		};

		Vec2 playerStartPosition{
			(defaultWorldWidth - defaultPlayerSize) /
				2.0f,
			(defaultWorldHeight - defaultPlayerSize) /
				2.0f
		};

		float playerSize = defaultPlayerSize;
		float playerSpeed = 240.0f;
		int playerInitialHealth = 100;
		float playerInvulnerabilityDuration = 0.5f;

		int enemyContactDamage = 10;
		float enemySize = 32.0f;
		float enemyBaseSpeed = 70.0f;
		float enemySpeedStep = 10.0f;
		int enemyHealth = 30;

		float shooterRetreatDistance = 180.0f;
		float shooterApproachDistance = 320.0f;
		int shooterHealth = 20;
		float shooterWarningDuration = 0.3f;
		float shooterFireInterval = 1.2f;

		int maximumEnemiesPerWave = 12;
		int maximumWaves = 10;
		float waveIntermissionDuration = 2.0f;
		int spawnMaxAttemptsPerEnemy = 64;
		float playerSpawnSafeMargin = 96.0f;

		std::uint32_t randomSeed = 1337u;

		int magazineCapacity = 12;
		float fireInterval = 0.2f;
		float reloadDuration = 1.2f;

		float playerProjectileSize = 8.0f;
		float playerProjectileSpeed = 600.0f;
		float playerProjectileSpreadDegrees = 3.0f;
		int playerProjectileDamage = 10;
		float playerProjectileLifetime = 5.0f;

		float enemyProjectileSize = 10.0f;
		float enemyProjectileSpeed = 240.0f;
		int enemyProjectileDamage = 10;
		float enemyProjectileLifetime = 5.0f;
		int maximumEnemyProjectiles = 64;

		int scorePerEnemy = 100;
	};

}//namespace neon
