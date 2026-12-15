#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "core/EntityId.h"
#include "core/GameState.h"
#include "core/Types.h"
#include "core/EnemyKind.h"
#include "core/ProjectileFaction.h"
#include "core/MapDefinition.h"
#include "core/GameplayRuleset.h"
#include "core/RogueliteContentVersion.h"
#include "core/RogueliteLancerAttackSystem.h"
#include "core/RogueliteMeleeAttackSystem.h"
#include "core/RogueliteUpgradeTypes.h"
#include "core/RogueliteBossEncounter.h"
#include "core/UpgradeSystem.h"

namespace neon {

	// Which kind of panel is currently on screen. The legacy upgrade panel and
	// the two roguelite panels all reuse GameState::UpgradeSelection, so the
	// kind is stored explicitly instead of being inferred from a counter.
	enum class UpgradePanelKind {
		None,
		Legacy,
		RogueliteCore,
		RogueliteStrengthening
	};


	struct PlayerSnapshot
	{
		Rect bounds{};
		int health = 0;
		int maxHealth = 0;
		bool alive = false;

		bool invulnerable = false;

		int ammoInMagazine = 0;
		int magazineCapacity = 0;
		bool reloading = false;
		float reloadProgress = 0.0f;
	};

	struct EnemySnapshot
	{
		// Read-only identity and health. The id is what the focus marker and
		// the focus snapshot refer to; nothing writes through it.
		EntityId id = invalidEntityId;
		Rect bounds{};
		int health = 0;
		EnemyKind kind = EnemyKind::Chaser;
		bool alive = false;
		bool warningActive = false;
		float warningProgress = 0.0f;

		// Extended-content melee readout. Under the original content, and for
		// every shooter, the phase stays Pursuing and the direction stays at its
		// fixed default, so the renderer draws nothing new.
		MeleeAttackPhase meleeAttackPhase = MeleeAttackPhase::Pursuing;
		Vec2 meleeLockedDirection{ 1.0f, 0.0f };
		float meleePhaseProgress = 0.0f;

		// Extended-content Lancer readout. Every other enemy keeps these
		// neutral defaults. The danger region of a dash is the Minkowski sum
		// of the segment origin -> origin + direction * predictedDistance with
		// the open box of lancerDangerHalfExtents (dashDangerPolygon).
		LancerAttackPhase lancerPhase = LancerAttackPhase::Approach;
		Vec2 lancerLockedDirection{ 1.0f, 0.0f };
		float lancerPhaseProgress = 0.0f;
		bool lancerObstructed = false;
		float lancerPredictedDistance = 0.0f;
		Vec2 lancerDashOrigin{};
		Vec2 lancerDangerHalfExtents{};
		int lancerMaximumHealth = 0;
	};

	struct ProjectileSnapshot
	{
		Rect bounds{};
		ProjectileFaction faction =
			ProjectileFaction::Player;
		// True when this projectile carries a piercing core, so the renderer can
		// make it visually distinct without guessing from geometry.
		bool piercing = false;
		// Actual per-projectile direction, including its firing-time spread.
		Vec2 direction{};
	};

	struct ObstacleSnapshot {
		Rect bounds{};
	};

	struct UpgradeOptionSnapshot {
		UpgradeType type = UpgradeType::Count;
		int currentLevel = 0;
		int maximumLevel = 0;
		UpgradeStats nextStats{};
	};

	// One core or strengthening card offered by the roguelite build. Roguelite
	// identifiers are never cast to UpgradeType for display: the kind plus the
	// concrete identifier is what the renderer switches on.
	struct RogueliteOptionSnapshot {
		RogueliteOptionKind kind = RogueliteOptionKind::None;
		RogueliteCoreType core = RogueliteCoreType::None;
		RogueliteStrengtheningType strengthening =
			RogueliteStrengtheningType::None;
		int currentLevel = 0;
		int maximumLevel = 0;
		RogueliteStats nextStats{};
	};

	// One extended-content reinforcement member that is currently showing its
	// spawn warning. A marker is not an entity: it has no collision, deals no
	// damage and cannot be targeted. memberKey is the logical member key
	// (wave * 100 + member ordinal), never an entity id.
	struct ReinforcementMarkerSnapshot {
		int memberKey = 0;
		Rect bounds{};
		// Progress of the current 1.0 s warning, from 0 to 1.
		float progress = 0.0f;
		// 1 for the first warning of this member, up to the warning limit.
		int warningNumber = 0;
	};

	// Read-only reinforcement state. Every field keeps its neutral default
	// outside extended roguelite content, so legacy and original-content runs
	// report nothing new.
	struct ReinforcementSnapshot {
		// Wave-local values. They describe the current wave (or, between waves,
		// the wave that just completed) and are replaced when the next wave
		// begins. For a planned wave: queued + placing + warning + spawned +
		// forfeited == budget, and reserved == placing + warning.
		bool planned = false;
		int wave = 0;
		int budget = 0;
		int queued = 0;
		int placing = 0;
		int warning = 0;
		int spawned = 0;
		int forfeited = 0;
		int reserved = 0;
		int livingCap = 0;
		int groupCount = 0;
		int groupsResolved = 0;
		int activeGroup = -1;
		// The next group is eligible but the living cap has no room for it.
		bool holding = false;
		// A member of the active group is still looking for a safe position.
		bool deploying = false;
		std::vector<ReinforcementMarkerSnapshot> markers{};

		// Run-wide values. They survive every wave boundary, terminal state and
		// overlay, and are cleared only by reset, restart, a new run or a map
		// change. runDegraded becomes true on the first forfeit.
		int runSpawned = 0;
		int runForfeited = 0;
		bool runDegraded = false;
	};

	struct GameSnapshot
	{
		GameState state = GameState::Playing;
		MapId mapId = MapId::Legacy;

		PlayerSnapshot player{};
		std::vector<EnemySnapshot> enemies{};
		std::vector<ProjectileSnapshot> projectiles{};
		std::vector<ObstacleSnapshot> obstacles;

		Vec2 aimPosition{};

		int score = 0;
		int currentWave = 0;
		int maximumWaves = 1;
		float intermissionRemaining = 0.0f;
		UpgradeStats upgradeStats{};
		std::array<UpgradeOptionSnapshot, 3> upgradeOptions{};
		int upgradeOptionCount = 0;

		// Roguelite additions. The legacy fields above stay in place so the old
		// panel and the old tests keep working unchanged.
		GameplayRuleset ruleset = GameplayRuleset::Legacy;

		// Normalized content generation. Legacy always reports Original, even if
		// the config asked for Extended, so no reader has to re-derive the gate.
		RogueliteContentVersion rogueliteContentVersion =
			RogueliteContentVersion::Original;

		std::uint32_t runSeed = 0u;
		UpgradePanelKind panelKind = UpgradePanelKind::None;
		RogueliteCoreType selectedCore = RogueliteCoreType::None;
		RogueliteStats rogueliteStats{};
		std::array<RogueliteOptionSnapshot, 3> rogueliteOptions{};
		int rogueliteOptionCount = 0;

		EntityId focusTarget = invalidEntityId;
		int focusStacks = 0;
		float focusRemainingSeconds = 0.0f;
		float focusRetentionRemainingSeconds = 0.0f;
		int arcCharge = 0;
		int arcChargeCapacity = 0;

		// Extended-content reinforcements. Neutral for every other run.
		ReinforcementSnapshot reinforcements{};
		BossEncounterSnapshot bossEncounter{};
	};

}//namespace neon
