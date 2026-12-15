#pragma once

#include <cstddef>
#include <vector>

#include "core/GameSnapshot.h"
#include "core/PresentationEvent.h"
#include "sdl/RogueliteVisuals.h"

struct SDL_Renderer;

namespace neon::sdl {

	class SdlTextRenderer;

	// Read-only visual context for one update. It only gates the extended-v2
	// arc visuals: whether they apply, whether the game is paused (they freeze
	// then), and the obstacles a decorated link must not cross. The obstacle
	// pointer is only read during the update call and never kept.
	struct PresentationVisualContext {
		bool extendedVisuals = false;
		bool paused = false;
		const std::vector<ObstacleSnapshot>* obstacles = nullptr;
	};

	// Read-only view of one live extended-v2 discharge link.
	struct ExtendedArcLinkView {
		LightningBolt bolt{};
		float remaining = 0.0f;
		float duration = 0.0f;
		float intensity = 0.0f;
	};

	class SdlPresentationEffects {
	public:
		void reset();

		// Original behaviour: no extended visuals.
		void update(
			float frameDt,
			const std::vector<PresentationEvent>& events
		);

		void update(
			float frameDt,
			const std::vector<PresentationEvent>& events,
			const PresentationVisualContext& context
		);

		void render(
			SDL_Renderer* renderer,
			const SdlTextRenderer& textRenderer
		) const;

		// Read-only inspection, used by the renderer tests. Nothing here can
		// change an effect.
		std::size_t effectCount() const noexcept;
		std::vector<ExtendedArcLinkView> extendedArcLinks() const;

	private:
		struct TimedEffect {
			PresentationEventType type =
				PresentationEventType::None;
			Vec2 position{};
			int value = 0;
			float remaining = 0.0f;
			float duration = 0.0f;

			// Only an arc discharge carries a second point. The line is drawn
			// from position to endPosition and is never guessed from screen
			// distance.
			Vec2 endPosition{};
			bool hasEndPosition = false;

			// Extended-v2 discharge: the jagged link, fixed once at creation.
			// It freezes while paused; every other effect keeps its timing.
			bool extendedArc = false;
			LightningBolt bolt{};
		};

		static float extendedArcIntensity(
			const TimedEffect& effect) noexcept;

		static constexpr std::size_t maximumEffects = 32;

		float playerFlashRemaining_ = 0.0f;
		std::vector<TimedEffect> effects_{};
	};

}//namespace neon::sdl
