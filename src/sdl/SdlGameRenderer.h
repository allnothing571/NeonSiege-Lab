#pragma once

#include <string_view>
#include <vector>

#include "core/GameState.h"
#include "core/PresentationEvent.h"
#include "sdl/RogueliteVisuals.h"
#include "sdl/SdlAppSettings.h"
#include "sdl/SdlTextRenderer.h"
#include "sdl/SdlPresentationEffects.h"

struct SDL_Renderer;

namespace neon {
	struct GameSnapshot;
}

namespace neon::sdl {
	class AssetManager;

	class SdlGameRenderer {
	public:
		SdlGameRenderer(SDL_Renderer* renderer,
			const AssetManager& assetManager
		);

		void render(
			const GameSnapshot& snapshot,
			const std::vector<PresentationEvent>& presentationEvents,
			float frameDt
		);

		void setLanguage(
			UiLanguage language
		) noexcept;

		void setPauseMenuReturnEnabled(
			bool enabled
		) noexcept;

		void setUpgradeSelection(
			int selectedOption
		) noexcept;

		void resetPresentationEffects();

		void renderMainMenu(
			int selectedItem
		) const;

		void renderHowToPlay(
			bool backHovered
		) const;

		void renderSettings(
			const AppSettings& settings,
			int selectedItem
		) const;

		int mainMenuItemAt(
			int x,
			int y
		) const;

		int settingsItemAt(
			int x,
			int y
		) const;

		bool howToPlayBackAt(
			int x,
			int y
		) const;

		int upgradeOptionAt(
			int x,
			int y
		) const;

	private:
		bool chineseText() const noexcept;
		void renderFrontendBackground() const;
		void renderFrontendButton(
			std::string_view text,
			int centerY,
			int width,
			bool selected
		) const;
		void renderHud(const GameSnapshot& snapshot) const;
		void renderRogueliteOverlay(
			const GameSnapshot& snapshot
		) const;
		void renderStateOverlay(const GameSnapshot& snapshot) const;
		void renderUpgradeOverlay(
			const GameSnapshot& snapshot
		) const;

		SDL_Renderer* renderer_;
		const AssetManager& assetManager_;
		SdlTextRenderer textRenderer_;
		SdlPresentationEffects presentationEffects_;
		// Render-only Lancer dash history; cleared with the presentation
		// effects and on restart.
		LancerAfterimageTracker lancerAfterimages_;
		BossVisualTracker bossVisuals_;
		UiLanguage language_ = UiLanguage::Chinese;
		bool pauseMenuReturnEnabled_ = false;
		int selectedUpgradeOption_ = 1;
		GameState lastRenderedState_ = GameState::Playing;
	};
}//namespace neon::sdl
