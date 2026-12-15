#pragma once

namespace neon {

	enum class EnemyKind{
		Chaser,
		Shooter,
		// Extended-content elite, appended so existing values keep their
		// numbers. Only spawned by roguelite runs on the extended content.
		Lancer,
		Boss
	};

}//namespace neon
