#pragma once

#include "core/Types.h"
#include "core/EntityId.h"

namespace neon {

	enum class GameEntityKind {
		None,
		Player,
		Enemy,
		Projectile,
		Obstacle
	};

	enum class GameEventType {
		None,
		PlayerShot,
		EnemyShot,
		ProjectileHit,
		DamageApplied,
		EntityDied,
		ReloadStarted,
		ReloadCompleted,
		WaveStarted,
		WaveCompleted,
		UpgradeOffered,
		UpgradeSelected,
		GameStateChanged,

		// Roguelite additions, appended so the legacy numbering is untouched.
		// A core offer and a strengthening offer are separate event kinds: the
		// new identifiers are never reported as a legacy upgrade event.
		CoreOffered,
		CoreSelected,
		StrengtheningOffered,
		StrengtheningSelected,

		// Damage delivered by an arc discharge, kept apart from an ordinary
		// projectile hit so appended damage can never be mistaken for a bullet
		// that hit again.
		ArcDamaged,

		// Extended-content reinforcements, appended so every earlier value
		// keeps its number. A reinforcement group is never a new wave.
		//
		// ReinforcementSpawned: one per reinforcement enemy actually
		// instantiated. sourceKind = Enemy and sourceId = the real entity id of
		// the new enemy; value = the logical member key (see
		// RogueliteReinforcementSystem.h: wave * 100 + member ordinal);
		// position = the new enemy's centre.
		//
		// ReinforcementForfeited: one per member whose bounded placement or
		// warning allowance ran out. No enemy exists for it, so sourceKind
		// stays None and sourceId stays invalidEntityId; value = the logical
		// member key; position = the centre of the last position the member
		// was warned at, or the origin when no position was ever found. A
		// forfeit awards no score and is never reported as a death or damage.
		ReinforcementSpawned,
		ReinforcementForfeited,
		BossEncounterStarted,
		BossSpawned,
		BossPlacementFailed,
		BossMinionSpawned,
		BossMinionForfeited,
		BossMinionCancelled,
		BossRageTriggered,
		BossEncounterCompleted
	};

	struct GameEvent
	{
		std::uint64_t tick = 0;

		GameEventType type =
			GameEventType::None;

		GameEntityKind sourceKind =
			GameEntityKind::None;

		EntityId sourceId =
			invalidEntityId;

		GameEntityKind targetKind =
			GameEntityKind::None;

		EntityId targetId =
			invalidEntityId;

		int value = 0;
		Vec2 position{};
	};

}//namespace neon
