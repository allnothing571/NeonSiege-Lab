#pragma once

#include <array>
#include <cstddef>
#include <string>

struct SDL_Renderer;
struct SDL_Texture;

namespace neon::sdl {

	enum class TextureId : std::size_t {
		BackgroundCrossfire,
		BackgroundSplitCorridors,
		BackgroundBrokenDistrict,
		ObstacleCrossfire,
		ObstacleSplitCorridors,
		ObstacleBrokenDistrict,
		EnemyChaser,
		EnemyShooter,
		Player,
		PlayerProjectile,
		EnemyProjectile,
		// Extended-content Lancer elite, appended so every earlier id keeps
		// its value.
		EnemyLancer,
		EnemyBoss,
		Count
	};

	class AssetManager {
	public:
		AssetManager() = default;
		~AssetManager();

		AssetManager(const AssetManager&) = delete;
		AssetManager& operator=(
			const AssetManager&) = delete;

		void storeTexture(
			TextureId id,
			SDL_Texture* texture
		);

		bool loadTexture(
			SDL_Renderer* renderer,
			TextureId id,
			const std::string& path
		);

		SDL_Texture* texture(
			TextureId id
		) const;

		bool hasTexture(
			TextureId id
		) const;

		void clear();

		// Lowest alpha counted as visible when a loaded image is cropped to
		// its visible content. Obstacles use 24, Lancer and Boss use 17 (their reviewed
		// content box is alpha > 16, without the faint stray pixels that
		// reach the frame edges), everything else 1 as before.
		static unsigned char visibleAlphaThreshold(TextureId id) noexcept;

		// The Lancer and Boss are filtered linearly; every other texture keeps
		// nearest-neighbour scaling.
		static bool usesLinearFiltering(TextureId id) noexcept;

	private:
		static std::size_t toIndex(
			TextureId id
		);

		std::array<
			SDL_Texture*,
			static_cast<std::size_t>(
				TextureId::Count
				)
		> textures_{};
	};

}//namespace neon::sdl
