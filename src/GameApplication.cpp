#define SDL_MAIN_HANDLED

#include "GameApplication.h"

#include <SDL.h>
#include <SDL_image.h>

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <optional>
#include <random>
#include <string>

#include "SaveData.h"
#include "core/GameSnapshot.h"
#include "core/GameplayConfig.h"
#include "core/GameplayProfile.h"
#include "core/InputCommand.h"
#include "core/MapCatalog.h"
#include "core/Simulation.h"
#include "sdl/AssetManager.h"
#include "sdl/RogueliteVisuals.h"
#include "sdl/SdlAssetCatalog.h"
#include "sdl/SdlAppSettings.h"
#include "sdl/SdlAppIcon.h"
#include "sdl/SdlAudioCatalog.h"
#include "sdl/SdlAudioManager.h"
#include "sdl/SdlGameRenderer.h"
#include "sdl/SdlInput.h"
#include "sdl/SdlPaths.h"

namespace {

	enum class AppScreen {
		MainMenu,
		HowToPlay,
		Settings,
		Gameplay
	};

	bool isTerminalState(
		neon::GameState state) {
		return state == neon::GameState::Gameover ||
			state == neon::GameState::Victory || state == neon::GameState::EncounterFault;
	}

	int wrappedSelection(
		int selection,
		int delta,
		int itemCount) {
		return (selection + delta + itemCount) % itemCount;
	}

	void adjustSettingsValue(
		neon::sdl::AppSettings& settings,
		int selectedItem,
		int delta) {
		if (selectedItem == 0) {
			settings.language =
				settings.language == neon::sdl::UiLanguage::Chinese
				? neon::sdl::UiLanguage::English
				: neon::sdl::UiLanguage::Chinese;
		}
		else if (selectedItem == 1) {
			settings.windowSizeIndex = wrappedSelection(
				settings.windowSizeIndex,
				delta,
				static_cast<int>(
					neon::sdl::windowSizePresets().size()
				)
			);
		}
		else if (selectedItem == 2) {
			settings.windowMode =
				settings.windowMode ==
					neon::sdl::WindowMode::Windowed
				? neon::sdl::WindowMode::BorderlessFullscreen
				: neon::sdl::WindowMode::Windowed;
		}
		else if (selectedItem == 3) {
			settings.masterVolume = std::clamp(
				settings.masterVolume + delta * 10,
				0,
				100
			);
		}
		else if (selectedItem == 4) {
			settings.effectsVolume = std::clamp(
				settings.effectsVolume + delta * 10,
				0,
				100
			);
		}
	}

}//namespace

int runNeonSiege(
	bool smokeTest,
	neon::RogueliteContentVersion contentVersion) {
	// The shipped game runs the roguelite ruleset explicitly, so the play mode
	// is never decided by a test configuration or by a default that happens to
	// be flipped later. The legacy ruleset stays available for the existing
	// replay and regression suites.
	//
	// The default entry plays original content unless an explicit trial
	// version is passed from the command line. The shared core profile is the
	// one place that defines the production values of each content version,
	// so code that rebuilds a run from a replay tape builds the same config.
	const neon::GameplayConfig config =
		neon::makeProductionGameplayConfig(
			neon::GameplayRuleset::Roguelite,
			contentVersion);

	SDL_SetMainReady();
	if (SDL_Init(SDL_INIT_VIDEO) != 0) {
		std::cerr << "SDL_Init failed: " << SDL_GetError() << '\n';
		return 1;
	}

	const std::string settingsPath = smokeTest
		? std::string{}
		: neon::sdl::preferenceFilePath("settings.txt");
	const bool settingsPersistenceEnabled =
		!settingsPath.empty();
	neon::sdl::AppSettings settings = smokeTest
		? neon::sdl::AppSettings{}
		: neon::sdl::loadAppSettings(settingsPath);
	neon::sdl::AppSettings pendingSettings = settings;
	const auto initialSize =
		neon::sdl::windowSizePresets()[settings.windowSizeIndex];

	Uint32 windowFlags = SDL_WINDOW_RESIZABLE;
	windowFlags |= smokeTest
		? SDL_WINDOW_HIDDEN
		: SDL_WINDOW_SHOWN;
	SDL_Window* window = SDL_CreateWindow(
		"Neon Siege",
		SDL_WINDOWPOS_CENTERED,
		SDL_WINDOWPOS_CENTERED,
		initialSize.width,
		initialSize.height,
		windowFlags
	);
	if (window == nullptr) {
		std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << '\n';
		SDL_Quit();
		return 1;
	}

	if (!smokeTest &&
		!neon::sdl::applyAppSettings(window, settings)) {
		std::cerr << "无法应用窗口设置: " << SDL_GetError() << '\n';
	}

	SDL_Renderer* renderer = SDL_CreateRenderer(
		window,
		-1,
		SDL_RENDERER_ACCELERATED |
			SDL_RENDERER_PRESENTVSYNC
	);
	if (renderer == nullptr) {
		renderer = SDL_CreateRenderer(
			window,
			-1,
			SDL_RENDERER_SOFTWARE
		);
	}
	if (renderer == nullptr) {
		std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << '\n';
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 1;
	}

	if (SDL_RenderSetLogicalSize(
		renderer,
		static_cast<int>(config.worldBounds.w),
		static_cast<int>(config.worldBounds.h)) != 0) {
		std::cerr << "无法设置逻辑画布: " << SDL_GetError() << '\n';
	}

	const int requestedImageFlags = IMG_INIT_PNG;
	const int initializedImageFlags =
		IMG_Init(requestedImageFlags);
	if ((initializedImageFlags & requestedImageFlags) !=
		requestedImageFlags) {
		std::cerr << "SDL_image PNG 初始化警告: "
			<< IMG_GetError() << '\n';
	}

	neon::sdl::AssetManager assetManager{};
	// Both shell and SDL window icons are embedded in the Windows executable.
	// Icon failure is non-fatal and must not change gameplay/startup behavior.
	if (!neon::sdl::applyAppWindowIcon(window)) {
		std::cerr << "Window icon warning: " << SDL_GetError() << '\n';
	}
	const neon::sdl::AssetLoadReport assetLoadReport =
		neon::sdl::loadGameAssets(
			renderer,
			assetManager
		);
	for (const neon::sdl::AssetLoadIssue& issue :
		assetLoadReport.issues) {
		std::cerr << "素材加载失败，使用图形回退: "
			<< issue.relativePath
			<< " (" << issue.message << ")\n";
	}

	neon::sdl::SdlAudioManager audioManager{};
	audioManager.setVolumes(
		settings.masterVolume,
		settings.effectsVolume
	);
	if (!smokeTest && audioManager.initialize()) {
		const neon::sdl::AudioLoadReport audioLoadReport =
			audioManager.loadAssets();
		for (const neon::sdl::AudioLoadIssue& issue :
			audioLoadReport.issues) {

			std::cerr << "音效加载失败，继续静音运行: "
				<< issue.relativePath
				<< " (" << issue.message << ")\n";
		}
	}
	neon::sdl::SdlGameRenderer gameRenderer(
		renderer,
		assetManager
	);
	gameRenderer.setLanguage(settings.language);
	gameRenderer.setPauseMenuReturnEnabled(true);
	neon::sdl::SdlInput sdlInput(renderer);
	neon::Simulation simulation(config);

	const double frequency =
		static_cast<double>(SDL_GetPerformanceFrequency());
	Uint64 previousCounter = SDL_GetPerformanceCounter();
	constexpr double fixedDt = 1.0 / 60.0;
	double accumulator = 0.0;
	bool pendingReloadPressed = false;
	bool running = true;

	AppScreen screen = smokeTest
		? AppScreen::Gameplay
		: AppScreen::MainMenu;
	int mainMenuSelection = 0;
	int settingsSelection = 0;
	int upgradeSelection = 1;
	bool upgradeScreenActive = false;
	constexpr double upgradeInputLockDuration = 0.30;
	double upgradeInputLockRemaining = 0.0;
	bool upgradeInputArmed = false;
	int upgradePointerPressedOption = -1;
	bool howToPlayBackHovered = false;
	std::mt19937 mapSelectionEngine{
		std::random_device{}()
	};
	std::optional<neon::MapId> previousMapId;

	// The run seed is drawn in the application layer. The simulation never
	// reads a clock or a random_device, so a run stays reproducible once the
	// seed is handed over. A retry keeps the seed it already has; only a new
	// run from the main menu draws a fresh one.
	std::mt19937 runSeedEngine{
		std::random_device{}()
	};
	std::uint32_t runSeed = 0u;

	SaveData saveData;
	const std::string highScorePath = smokeTest
		? std::string{}
		: neon::sdl::preferenceFilePath("high_score.txt");
	const bool persistenceEnabled = !highScorePath.empty();
	int highScore = persistenceEnabled
		? saveData.loadHighScore(highScorePath)
		: 0;

	// Native cursor policy for the extended-v2 reticle. The arrow is hidden
	// only during actual extended-v2 Playing, while this window has mouse
	// focus and the pointer is inside the letterboxed game viewport; every
	// other screen, state and exit path shows it again. Legacy and Original
	// never hide it, so no SDL cursor call is ever made for them.
	const bool extendedVisualsEnabled =
		neon::rogueliteContentVersionIsExtended(
			config.ruleset,
			config.rogueliteContentVersion);
	bool nativeCursorHidden = false;

	auto applyCursorPolicy = [&](bool hide) {
		if (hide == nativeCursorHidden) {
			return;
		}
		SDL_ShowCursor(hide ? SDL_DISABLE : SDL_ENABLE);
		nativeCursorHidden = hide;
	};

	auto desiredCursorHidden = [&](
		bool gameplayScreen,
		neon::GameState state) {
		// Menus, pause, panels, intermission, terminal screens and every
		// non-extended run never query the mouse at all.
		if (!gameplayScreen ||
			!extendedVisualsEnabled ||
			state != neon::GameState::Playing) {
			return false;
		}

		neon::sdl::CursorPolicyInput policy{};
		policy.gameplayScreen = gameplayScreen;
		policy.extendedVisuals = extendedVisualsEnabled;
		policy.state = state;
		policy.windowHasMouseFocus = SDL_GetMouseFocus() == window;
		int pointerX = 0;
		int pointerY = 0;
		SDL_GetMouseState(&pointerX, &pointerY);
		int windowWidth = 0;
		int windowHeight = 0;
		SDL_GetWindowSize(window, &windowWidth, &windowHeight);
		int outputWidth = 0;
		int outputHeight = 0;
		SDL_GetRendererOutputSize(renderer, &outputWidth, &outputHeight);
		int logicalWidth = 0;
		int logicalHeight = 0;
		SDL_RenderGetLogicalSize(renderer, &logicalWidth, &logicalHeight);
		policy.pointerInsideViewport =
			neon::sdl::windowPointToLogical(
				neon::Vec2{
					static_cast<float>(pointerX),
					static_cast<float>(pointerY) },
				windowWidth,
				windowHeight,
				outputWidth,
				outputHeight,
				logicalWidth,
				logicalHeight).inside;
		return neon::sdl::shouldHideNativeCursor(policy);
	};

	auto returnToMainMenu = [&]() {
		applyCursorPolicy(false);
		audioManager.stopAll();
		screen = AppScreen::MainMenu;
		mainMenuSelection = 0;
		pendingReloadPressed = false;
		upgradeSelection = 1;
		upgradeScreenActive = false;
		upgradeInputLockRemaining = 0.0;
		upgradeInputArmed = false;
		upgradePointerPressedOption = -1;
		accumulator = 0.0;
		simulation.consumePresentationEvents();
		gameRenderer.resetPresentationEffects();
		SDL_SetWindowTitle(window, "Neon Siege");
	};

	auto startGame = [&]() {
		audioManager.stopAll();
		const neon::MapId selectedMap =
			neon::chooseRandomPresetMap(
				mapSelectionEngine,
				previousMapId
			);

		// A brand new run draws a fresh seed. A rejected map (which cannot
		// happen with chooseRandomPresetMap, but is still handled) falls back
		// to the current map and seed instead of leaving a half-built run.
		const std::uint32_t nextRunSeed =
			static_cast<std::uint32_t>(runSeedEngine());
		if (simulation.reset(selectedMap, nextRunSeed)) {
			previousMapId = selectedMap;
			runSeed = nextRunSeed;
		}
		else {
			simulation.resetWithSeed(runSeed);
		}
		const auto initialPresentationEvents =
			simulation.consumePresentationEvents();
		audioManager.processPresentationEvents(
			initialPresentationEvents
		);
		gameRenderer.resetPresentationEffects();
		pendingReloadPressed = false;
		upgradeSelection = 1;
		upgradeScreenActive = false;
		upgradeInputLockRemaining = 0.0;
		upgradeInputArmed = false;
		upgradePointerPressedOption = -1;
		accumulator = 0.0;
		previousCounter = SDL_GetPerformanceCounter();
		screen = AppScreen::Gameplay;
	};

	while (running) {
		const Uint64 currentCounter = SDL_GetPerformanceCounter();
		constexpr double maxFrameTime = 0.25;
		const double rawFrameTime =
			(currentCounter - previousCounter) / frequency;
		const double frameTime =
			std::min(rawFrameTime, maxFrameTime);
		previousCounter = currentCounter;

		SDL_Event event{};
		while (SDL_PollEvent(&event) != 0) {
			sdlInput.handleEvent(event);
		}
		if (sdlInput.quitRequested()) {
			break;
		}

		applyCursorPolicy(desiredCursorHidden(
			screen == AppScreen::Gameplay,
			simulation.state()));

		neon::InputCommand command =
			sdlInput.consumeCommand();
		const neon::sdl::UiCommand uiCommand =
			sdlInput.consumeUiCommand();

		if (screen == AppScreen::MainMenu) {
			const int previousSelection = mainMenuSelection;
			if (uiCommand.pointerMoved) {
				const int hoveredItem = gameRenderer.mainMenuItemAt(
					uiCommand.pointerX,
					uiCommand.pointerY
				);
				if (hoveredItem >= 0) {
					mainMenuSelection = hoveredItem;
				}
			}
			if (uiCommand.upPressed) {
				mainMenuSelection =
					wrappedSelection(mainMenuSelection, -1, 4);
			}
			if (uiCommand.downPressed) {
				mainMenuSelection =
					wrappedSelection(mainMenuSelection, 1, 4);
			}

			bool activate = uiCommand.confirmPressed;
			if (uiCommand.pointerPressed) {
				const int clickedItem = gameRenderer.mainMenuItemAt(
					uiCommand.pointerX,
					uiCommand.pointerY
				);
				if (clickedItem >= 0) {
					mainMenuSelection = clickedItem;
					activate = true;
				}
			}
			if (mainMenuSelection != previousSelection) {
				audioManager.play(neon::sdl::SoundId::UiSelect);
			}

			if (activate) {
				if (mainMenuSelection == 0) {
					startGame();
					audioManager.play(neon::sdl::SoundId::UiConfirm);
				}
				else if (mainMenuSelection == 1) {
					audioManager.play(neon::sdl::SoundId::UiConfirm);
					howToPlayBackHovered = false;
					screen = AppScreen::HowToPlay;
				}
				else if (mainMenuSelection == 2) {
					audioManager.play(neon::sdl::SoundId::UiConfirm);
					pendingSettings = settings;
					settingsSelection = 0;
					screen = AppScreen::Settings;
				}
				else {
					audioManager.play(neon::sdl::SoundId::UiConfirm);
					running = false;
				}
			}

			if (screen == AppScreen::MainMenu && running) {
				gameRenderer.renderMainMenu(mainMenuSelection);
			}
			continue;
		}

		if (screen == AppScreen::HowToPlay) {
			const bool wasBackHovered = howToPlayBackHovered;
			if (uiCommand.pointerMoved) {
				howToPlayBackHovered =
					gameRenderer.howToPlayBackAt(
						uiCommand.pointerX,
						uiCommand.pointerY
					);
			}
			if (!wasBackHovered && howToPlayBackHovered) {
				audioManager.play(neon::sdl::SoundId::UiSelect);
			}

			if (uiCommand.backPressed ||
				uiCommand.confirmPressed ||
				(uiCommand.pointerPressed &&
					gameRenderer.howToPlayBackAt(
						uiCommand.pointerX,
						uiCommand.pointerY))) {
				audioManager.play(neon::sdl::SoundId::UiBack);
				screen = AppScreen::MainMenu;
				gameRenderer.renderMainMenu(mainMenuSelection);
			}
			else {
				gameRenderer.renderHowToPlay(
					howToPlayBackHovered
				);
			}
			continue;
		}

		if (screen == AppScreen::Settings) {
			if (uiCommand.backPressed) {
				pendingSettings = settings;
				audioManager.setVolumes(
					settings.masterVolume,
					settings.effectsVolume
				);
				audioManager.play(neon::sdl::SoundId::UiBack);
				gameRenderer.setLanguage(settings.language);
				screen = AppScreen::MainMenu;
				gameRenderer.renderMainMenu(mainMenuSelection);
				continue;
			}

			const int previousSelection = settingsSelection;
			if (uiCommand.pointerMoved) {
				const int hoveredItem = gameRenderer.settingsItemAt(
					uiCommand.pointerX,
					uiCommand.pointerY
				);
				if (hoveredItem >= 0) {
					settingsSelection = hoveredItem;
				}
			}

			if (uiCommand.downPressed) {
				settingsSelection =
					wrappedSelection(settingsSelection, 1, 7);
			}
			if (uiCommand.upPressed) {
				settingsSelection =
					wrappedSelection(settingsSelection, -1, 7);
			}
			if (settingsSelection != previousSelection) {
				audioManager.play(neon::sdl::SoundId::UiSelect);
			}

			const int previousMasterVolume =
				pendingSettings.masterVolume;
			const int previousEffectsVolume =
				pendingSettings.effectsVolume;
			if (uiCommand.leftPressed) {
				adjustSettingsValue(
					pendingSettings,
					settingsSelection,
					-1
				);
			}
			if (uiCommand.rightPressed) {
				adjustSettingsValue(
					pendingSettings,
					settingsSelection,
					1
				);
			}
			if (pendingSettings.masterVolume !=
					previousMasterVolume ||
				pendingSettings.effectsVolume !=
					previousEffectsVolume) {

				audioManager.setVolumes(
					pendingSettings.masterVolume,
					pendingSettings.effectsVolume
				);
				audioManager.play(neon::sdl::SoundId::UiConfirm);
			}

			bool activate = uiCommand.confirmPressed;
			if (uiCommand.pointerPressed) {
				const int clickedItem = gameRenderer.settingsItemAt(
					uiCommand.pointerX,
					uiCommand.pointerY
				);
				if (clickedItem >= 0) {
					settingsSelection = clickedItem;
					activate = true;
				}
			}

			if (activate && settingsSelection < 5) {
				const int masterBeforeActivation =
					pendingSettings.masterVolume;
				const int effectsBeforeActivation =
					pendingSettings.effectsVolume;
				adjustSettingsValue(
					pendingSettings,
					settingsSelection,
					1
				);
				if (pendingSettings.masterVolume !=
						masterBeforeActivation ||
					pendingSettings.effectsVolume !=
						effectsBeforeActivation) {

					audioManager.setVolumes(
						pendingSettings.masterVolume,
						pendingSettings.effectsVolume
					);
				}
				audioManager.play(neon::sdl::SoundId::UiConfirm);
			}
			else if (activate && settingsSelection == 5) {
				settings = pendingSettings;
				audioManager.setVolumes(
					settings.masterVolume,
					settings.effectsVolume
				);
				audioManager.play(neon::sdl::SoundId::UiConfirm);
				gameRenderer.setLanguage(settings.language);
				if (!neon::sdl::applyAppSettings(window, settings)) {
					std::cerr << "无法应用窗口设置: "
						<< SDL_GetError() << '\n';
				}
				if (settingsPersistenceEnabled &&
					!neon::sdl::saveAppSettings(
						settingsPath,
						settings)) {
					std::cerr << "无法保存设置\n";
				}
				screen = AppScreen::MainMenu;
				gameRenderer.renderMainMenu(mainMenuSelection);
				continue;
			}
			else if (activate && settingsSelection == 6) {
				pendingSettings = settings;
				audioManager.setVolumes(
					settings.masterVolume,
					settings.effectsVolume
				);
				audioManager.play(neon::sdl::SoundId::UiBack);
				gameRenderer.setLanguage(settings.language);
				screen = AppScreen::MainMenu;
				gameRenderer.renderMainMenu(mainMenuSelection);
				continue;
			}

			gameRenderer.setLanguage(pendingSettings.language);
			gameRenderer.renderSettings(
				pendingSettings,
				settingsSelection
			);
			continue;
		}

		const neon::GameState stateBeforeInput =
			simulation.state();
		if ((stateBeforeInput == neon::GameState::Paused &&
				uiCommand.confirmPressed) ||
			(isTerminalState(stateBeforeInput) &&
				uiCommand.backPressed)) {
			returnToMainMenu();
			audioManager.play(
				stateBeforeInput == neon::GameState::Paused
				? neon::sdl::SoundId::UiConfirm
				: neon::sdl::SoundId::UiBack
			);
			gameRenderer.renderMainMenu(mainMenuSelection);
			continue;
		}

		if (stateBeforeInput ==
			neon::GameState::UpgradeSelection) {
			const neon::GameSnapshot upgradeSnapshot =
				simulation.snapshot();

			// The panel kind decides which count is authoritative. A legacy
			// panel and a roguelite panel never borrow each other's numbers,
			// and neither of them is inferred from the other's members.
			const bool roguelitePanel =
				upgradeSnapshot.panelKind ==
					neon::UpgradePanelKind::RogueliteCore ||
				upgradeSnapshot.panelKind ==
					neon::UpgradePanelKind::RogueliteStrengthening;

			const int realOptionCount = roguelitePanel
				? upgradeSnapshot.rogueliteOptionCount
				: upgradeSnapshot.upgradeOptionCount;

			// Only real candidates are selectable. `selectableCount` bounds
			// every hit test so an empty slot or an out of range index can
			// never confirm a card; `navigableCount` keeps the keyboard
			// cursor on a real position even in a short panel.
			const int selectableCount = std::min(
				realOptionCount,
				3
			);
			const int navigableCount =
				realOptionCount > 0
				? realOptionCount
				: 1;

			if (!upgradeScreenActive) {
				upgradeSelection =
					std::min(1, navigableCount - 1);
				upgradeScreenActive = true;
				upgradeInputLockRemaining =
					upgradeInputLockDuration;
				upgradeInputArmed = false;
				upgradePointerPressedOption = -1;
			}
			const int previousUpgradeSelection =
				upgradeSelection;

			if (upgradeInputLockRemaining > 0.0) {
				upgradeInputLockRemaining = std::max(
					0.0,
					upgradeInputLockRemaining - frameTime
				);
				upgradePointerPressedOption = -1;
			}
			else if (!command.fireHeld) {
				upgradeInputArmed = true;
			}

			if (uiCommand.pointerMoved) {
				const int hoveredOption =
					gameRenderer.upgradeOptionAt(
						uiCommand.pointerX,
						uiCommand.pointerY
					);
				if (hoveredOption >= 0 &&
					hoveredOption < selectableCount) {
					upgradeSelection = hoveredOption;
				}
			}

			if (uiCommand.leftPressed) {
				upgradeSelection = wrappedSelection(
					upgradeSelection,
					-1,
					navigableCount
				);
			}
			if (uiCommand.rightPressed) {
				upgradeSelection = wrappedSelection(
					upgradeSelection,
					1,
					navigableCount
				);
			}

			bool confirmUpgrade =
				upgradeInputArmed &&
				selectableCount > 0 &&
				uiCommand.confirmPressed;
			if (upgradeInputArmed &&
				uiCommand.pointerPressed) {
				const int pressedOption =
					gameRenderer.upgradeOptionAt(
						uiCommand.pointerPressedX,
						uiCommand.pointerPressedY
					);
				if (pressedOption >= 0 &&
					pressedOption < selectableCount) {
					upgradeSelection = pressedOption;
					upgradePointerPressedOption =
						pressedOption;
				}
				else {
					upgradePointerPressedOption = -1;
				}
			}

			if (upgradeInputArmed &&
				uiCommand.pointerReleased) {
				const int releasedOption =
					gameRenderer.upgradeOptionAt(
						uiCommand.pointerReleasedX,
						uiCommand.pointerReleasedY
					);
				confirmUpgrade =
					upgradePointerPressedOption >= 0 &&
					releasedOption ==
						upgradePointerPressedOption;
				if (confirmUpgrade) {
					upgradeSelection = releasedOption;
				}
				upgradePointerPressedOption = -1;
			}
			// A short panel keeps the cursor inside the real candidates; an
			// empty one parks it at zero, where confirmation is already
			// refused because selectableCount is zero.
			if (upgradeSelection >= navigableCount) {
				upgradeSelection = 0;
			}

			if (upgradeSelection != previousUpgradeSelection) {
				audioManager.play(neon::sdl::SoundId::UiSelect);
			}

			if (confirmUpgrade) {
				command.upgradeSelection =
					upgradeSelection;
				upgradeInputArmed = false;
			}
			pendingReloadPressed = false;
		}
		else if (stateBeforeInput !=
			neon::GameState::Paused) {
			upgradeScreenActive = false;
			upgradeInputLockRemaining = 0.0;
			upgradeInputArmed = false;
			upgradePointerPressedOption = -1;
		}

		gameRenderer.setUpgradeSelection(
			upgradeSelection
		);

		pendingReloadPressed =
			pendingReloadPressed ||
			(stateBeforeInput == neon::GameState::Playing &&
				command.reloadPressed);
		command.reloadPressed = pendingReloadPressed;

		const bool stateCommand =
			command.pausePressed ||
			command.upgradeSelection >= 0 ||
			(command.restartPressed &&
				isTerminalState(simulation.state()));
		if (stateCommand) {
			simulation.step(
				command,
				static_cast<float>(fixedDt)
			);
			pendingReloadPressed = false;
			command.pausePressed = false;
			command.restartPressed = false;
			command.reloadPressed = false;
			command.upgradeSelection = -1;
			accumulator = 0.0;
		}
		else if (
			simulation.state() == neon::GameState::Playing ||
			simulation.state() == neon::GameState::Intermission) {
			accumulator += frameTime;
		}

		while ((simulation.state() == neon::GameState::Playing ||
			simulation.state() == neon::GameState::Intermission) &&
			accumulator >= fixedDt) {
			simulation.step(
				command,
				static_cast<float>(fixedDt)
			);
			pendingReloadPressed = false;
			command.pausePressed = false;
			command.restartPressed = false;
			command.reloadPressed = false;
			accumulator -= fixedDt;
		}

		const neon::GameSnapshot snapshot =
			simulation.snapshot();
		const auto presentationEvents =
			simulation.consumePresentationEvents();
		audioManager.processPresentationEvents(
			presentationEvents
		);

		if ((snapshot.state == neon::GameState::Gameover || snapshot.state == neon::GameState::Victory) &&
			snapshot.score > highScore) {
			highScore = snapshot.score;
			if (persistenceEnabled &&
				!saveData.saveHighScore(
					highScorePath,
					highScore)) {
				std::cerr << "无法保存最高分\n";
			}
		}

		const int displayedHighScore =
			std::max(highScore, snapshot.score);
		const std::string title =
			"Neon Siege | Wave " +
			std::to_string(snapshot.currentWave) +
			" | HP: " +
			std::to_string(snapshot.player.health) +
			" | Ammo: " +
			std::to_string(snapshot.player.ammoInMagazine) +
			"/" +
			std::to_string(snapshot.player.magazineCapacity) +
			" | Score: " +
			std::to_string(snapshot.score) +
			" | High: " +
			std::to_string(displayedHighScore);
		SDL_SetWindowTitle(window, title.c_str());

		// Re-evaluated with the state this frame actually renders, so a pause,
		// panel or terminal reached during this frame restores the arrow now.
		applyCursorPolicy(desiredCursorHidden(true, snapshot.state));

		gameRenderer.render(
			snapshot,
			presentationEvents,
			static_cast<float>(frameTime)
		);

		if (smokeTest) {
			running = false;
		}
	}

	// Every way out of the loop (quit request, smoke test, menu exit) shows
	// the arrow again before the window goes away.
	applyCursorPolicy(false);

	if (persistenceEnabled &&
		!saveData.saveHighScore(highScorePath, highScore)) {
		std::cerr << "无法保存最高分\n";
	}

	audioManager.shutdown();
	assetManager.clear();
	IMG_Quit();
	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
