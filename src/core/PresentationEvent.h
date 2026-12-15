#pragma once

#include <cstdint>

#include "core/EntityId.h"
#include "core/Types.h"

namespace neon {

	enum class PresentationEventType {
		None,
		PlayerDamaged,
		EnemyDamaged,
		ProjectileHit,
		EnemyDied,
		PlayerShot,
		EnemyShot,
		ReloadStarted,
		ReloadCompleted,
		WaveStarted,
		UpgradeSelected,
		Victory,
		GameOver,

		// Roguelite additions. They are appended at the end on purpose so every
		// pre-existing value keeps its number and old recordings stay valid.
		// There is deliberately no separate sound for an arc discharge: the
		// audio manager handles it explicitly as silent so a chain never
		// replays a whole shot or death cue per secondary target.
		ArcDischarged,
		CoreOffered,
		CoreSelected,
		StrengtheningOffered,
		StrengtheningSelected
	};

	struct PresentationEvent
	{
		std::uint64_t tick = 0;
		PresentationEventType type = PresentationEventType::None;
		EntityId sourceId = invalidEntityId;
		EntityId targetId = invalidEntityId;
		Vec2 position{};
		int value = 0;

		// End point of an effect that is drawn as a segment, currently the arc
		// discharge line. It stays at the origin for every other event, so the
		// field is additive and nothing else has to read it.
		Vec2 endPosition{};

		bool hasEndPosition = false;
	};

}//namespace neon
