#include "sdl/SdlGameRenderer.h"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

#include "core/GameSnapshot.h"
#include "core/RogueliteUpgradeCatalog.h"
#include "sdl/AssetManager.h"
#include "sdl/RogueliteVisuals.h"
#include "sdl/SdlAssetCatalog.h"

namespace neon::sdl {

	namespace {
		constexpr int settingsItemCount = 7;
		constexpr int settingsFirstItemY = 145;
		constexpr int settingsItemSpacing = 72;

		void drawPiercingProjectile(
			SDL_Renderer* renderer,
			const ProjectileSnapshot& projectile) {
			Vec2 direction = projectile.direction;
			const float length = std::hypot(direction.x, direction.y);
			if (!std::isfinite(length) || length <= 0.0001f) {
				return; // No invented horizontal direction for a stationary shot.
			}
			direction.x /= length;
			direction.y /= length;
			const Vec2 center{
				projectile.bounds.x + projectile.bounds.w * 0.5f,
				projectile.bounds.y + projectile.bounds.h * 0.5f
			};
			const auto point = [&center, &direction](float along, float across) {
				return SDL_FPoint{
					center.x + direction.x * along - direction.y * across,
					center.y + direction.y * along + direction.x * across
				};
			};

			SDL_BlendMode previousBlend = SDL_BLENDMODE_NONE;
			SDL_GetRenderDrawBlendMode(renderer, &previousBlend);
			Uint8 red = 0, green = 0, blue = 0, alpha = 0;
			SDL_GetRenderDrawColor(renderer, &red, &green, &blue, &alpha);
			SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
			bool rendered = true;
			const auto tail = [&](float halfWidth, float reach, Uint8 opacity) {
				const SDL_Color bright{ 75, 245, 255, opacity };
				const SDL_Color faded{ 40, 195, 225, 0 };
				const std::array<SDL_Vertex, 3> vertices{{
					{ point(-3.0f, halfWidth), bright, { 0.0f, 0.0f } },
					{ point(-3.0f, -halfWidth), bright, { 0.0f, 0.0f } },
					{ point(-reach, 0.0f), faded, { 0.0f, 0.0f } }
				}};
				if (SDL_RenderGeometry(renderer, nullptr, vertices.data(),
					static_cast<int>(vertices.size()), nullptr, 0) != 0) {
					rendered = false;
				}
			};
			// A short feathered trail, not a beam. Vertex alpha fades to zero.
			tail(3.2f, 31.0f, 35);
			tail(1.6f, 28.0f, 150);
			tail(0.55f, 23.0f, 210);

			const auto head = [&](float scale, SDL_Color color) {
				const std::array<SDL_Vertex, 5> vertices{{
					{ point(6.0f * scale, 0.0f), color, { 0.0f, 0.0f } },
					{ point(2.0f * scale, 1.8f * scale), color, { 0.0f, 0.0f } },
					{ point(-4.0f * scale, 1.2f * scale), color, { 0.0f, 0.0f } },
					{ point(-4.0f * scale, -1.2f * scale), color, { 0.0f, 0.0f } },
					{ point(2.0f * scale, -1.8f * scale), color, { 0.0f, 0.0f } }
				}};
				constexpr std::array<int, 9> indices{{ 0, 1, 2, 0, 2, 3, 0, 3, 4 }};
				if (SDL_RenderGeometry(renderer, nullptr, vertices.data(),
					static_cast<int>(vertices.size()), indices.data(),
					static_cast<int>(indices.size())) != 0) {
					rendered = false;
				}
			};
			// Restrained cyan halos and a compact white-hot tapered core.
			head(1.9f, SDL_Color{ 40, 210, 245, 30 });
			head(1.35f, SDL_Color{ 80, 245, 255, 100 });
			head(1.0f, SDL_Color{ 235, 255, 255, 255 });
			if (!rendered) {
				// Keep shots visible on renderers without geometry support.
				const SDL_FPoint back = point(-24.0f, 0.0f);
				const SDL_FPoint front = point(6.0f, 0.0f);
				SDL_SetRenderDrawColor(renderer, 110, 245, 255, 220);
				SDL_RenderDrawLineF(renderer, back.x, back.y, front.x, front.y);
			}
			SDL_SetRenderDrawColor(renderer, red, green, blue, alpha);
			SDL_SetRenderDrawBlendMode(renderer, previousBlend);
		}

		struct CanvasSize {
			int width = 1280;
			int height = 720;
		};

		CanvasSize canvasSize(
			SDL_Renderer* renderer) {
			CanvasSize size{};
			int logicalWidth = 0;
			int logicalHeight = 0;
			SDL_RenderGetLogicalSize(
				renderer,
				&logicalWidth,
				&logicalHeight
			);
			if (logicalWidth > 0 && logicalHeight > 0) {
				size.width = logicalWidth;
				size.height = logicalHeight;
				return size;
			}

			SDL_GetRendererOutputSize(
				renderer,
				&size.width,
				&size.height
			);
			return size;
		}

		SDL_Rect centeredButtonRect(
			SDL_Renderer* renderer,
			int centerY,
			int width) {
			const CanvasSize size = canvasSize(renderer);
			return SDL_Rect{
				(size.width - width) / 2,
				centerY - 26,
				width,
				52
			};
		}

		std::array<SDL_Rect, 3> upgradeCardRects(
			SDL_Renderer* renderer) {
			const CanvasSize size = canvasSize(renderer);
			constexpr int gap = 24;
			const int availableWidth =
				std::max(720, size.width - 80);
			const int cardWidth =
				std::min(340, (availableWidth - gap * 2) / 3);
			const int totalWidth =
				cardWidth * 3 + gap * 2;
			const int startX =
				(size.width - totalWidth) / 2;
			const int cardHeight =
				std::min(360, std::max(300, size.height - 300));
			const int top =
				std::max(150, (size.height - cardHeight) / 2);

			return {
				SDL_Rect{ startX, top, cardWidth, cardHeight },
				SDL_Rect{
					startX + cardWidth + gap,
					top,
					cardWidth,
					cardHeight
				},
				SDL_Rect{
					startX + (cardWidth + gap) * 2,
					top,
					cardWidth,
					cardHeight
				}
			};
		}

		std::string formatSeconds(float value) {
			std::ostringstream stream;
			stream << std::fixed << std::setprecision(2) << value;
			return stream.str();
		}

		std::string formatOneDecimal(float value) {
			std::ostringstream stream;
			stream << std::fixed << std::setprecision(1) << value;
			return stream.str();
		}

		// Preview lines for one strengthening card. They are derived from the
		// same RogueliteStats the simulation resolves, so the card can never
		// advertise a number the battle does not use.
		std::vector<std::string> rogueliteStepLines(
			const RogueliteStrengtheningType type,
			const RogueliteStats& current,
			const RogueliteStats& next,
			bool chinese) {

			std::vector<std::string> lines;
			const std::string arrow = " -> ";
			switch (type) {
			case RogueliteStrengtheningType::DamageBoost:
				lines.push_back(
					(chinese ? "伤害 " : "DAMAGE ") +
					formatOneDecimal(
						current.damageMultiplier * 100.0f) +
					"% -> " +
					formatOneDecimal(
						next.damageMultiplier * 100.0f) +
					"%"
				);
				break;
			case RogueliteStrengtheningType::FireRate:
				lines.push_back(
					(chinese ? "射击间隔 " : "FIRE INTERVAL ") +
					formatSeconds(current.fireInterval) +
					"s" +
					arrow +
					formatSeconds(next.fireInterval) +
					"s"
				);
				break;
			case RogueliteStrengtheningType::AmmoSystem:
				lines.push_back(
					(chinese ? "弹匣 " : "MAGAZINE ") +
					std::to_string(current.magazineCapacity) +
					arrow +
					std::to_string(next.magazineCapacity)
				);
				lines.push_back(
					(chinese ? "换弹 " : "RELOAD ") +
					formatSeconds(current.reloadDuration) +
					"s" +
					arrow +
					formatSeconds(next.reloadDuration) +
					"s"
				);
				break;
			case RogueliteStrengtheningType::ArmorCore:
				lines.push_back(
					(chinese ? "生命上限 " : "MAX HEALTH ") +
					std::to_string(current.maximumHealth) +
					arrow +
					std::to_string(next.maximumHealth)
				);
				lines.push_back(
					chinese ? "立即恢复 15" : "HEAL 15 NOW"
				);
				break;
			case RogueliteStrengtheningType::MobilityCalibration:
				lines.push_back(
					(chinese ? "移动速度 " : "MOVE SPEED ") +
					formatOneDecimal(current.moveSpeed) +
					arrow +
					formatOneDecimal(next.moveSpeed)
				);
				break;
			case RogueliteStrengtheningType::BallisticCalibration:
				lines.push_back(
					(chinese ? "散布 " : "SPREAD ") +
					formatOneDecimal(
						current.projectileSpreadDegrees) +
					arrow +
					formatOneDecimal(
						next.projectileSpreadDegrees)
				);
				lines.push_back(
					(chinese ? "弹速 " : "SHOT SPEED ") +
					formatOneDecimal(current.projectileSpeed) +
					arrow +
					formatOneDecimal(next.projectileSpeed)
				);
				break;
			case RogueliteStrengtheningType::DeepFocus:
				lines.push_back(
					(chinese ? "每层 " : "PER STACK ") +
					formatOneDecimal(
						current.focusFire.damagePerStack *
						100.0f) +
					"% -> " +
					formatOneDecimal(
						next.focusFire.damagePerStack *
						100.0f) +
					"%"
				);
				lines.push_back(
					(chinese ? "伤害上限 " : "DAMAGE CAP ") +
					formatOneDecimal(
						(1.0f +
							current.focusFire.damagePerStack *
							static_cast<float>(
								current.focusFire.maximumStacks)) *
						100.0f) +
					"% -> " +
					formatOneDecimal(
						(1.0f +
							next.focusFire.damagePerStack *
							static_cast<float>(
								next.focusFire.maximumStacks)) *
						100.0f) +
					"%"
				);
				break;
			case RogueliteStrengtheningType::LockMomentum:
				lines.push_back(
					chinese
						? "击杀后保留聚焦 1.5 秒"
						: "KEEP FOCUS 1.5s AFTER A KILL"
				);
				lines.push_back(
					chinese
						? "保留期内下一目标直接享用"
						: "NEXT TARGET KEEPS THE BONUS"
				);
				break;
			case RogueliteStrengtheningType::DeepPenetration:
				lines.push_back(
					(chinese ? "额外目标 " : "EXTRA TARGETS ") +
					std::to_string(
						current.piercingRounds.maximumExtraTargets) +
					arrow +
					std::to_string(
						next.piercingRounds.maximumExtraTargets)
				);
				lines.push_back(
					chinese
						? "总命中目标数随之提升"
						: "RAISES THE TOTAL HIT COUNT"
				);
				break;
			case RogueliteStrengtheningType::PenetrationAmplifier:
				lines.push_back(
					(chinese ? "额外目标倍率 " : "EXTRA MULTIPLIER ") +
					formatOneDecimal(
						current.piercingRounds.extraTargetMultiplier *
						100.0f) +
					"% -> " +
					formatOneDecimal(
						next.piercingRounds.extraTargetMultiplier *
						100.0f) +
					"%"
				);
				break;
			case RogueliteStrengtheningType::ExtendedCircuit:
				lines.push_back(
					(chinese ? "连锁目标 " : "CHAIN TARGETS ") +
					std::to_string(
						current.arcLink.maximumChainTargets) +
					arrow +
					std::to_string(
						next.arcLink.maximumChainTargets)
				);
				break;
			case RogueliteStrengtheningType::ConcentratedDischarge:
				lines.push_back(
					(chinese ? "主目标倍率 " : "PRIMARY MULTIPLIER ") +
					formatOneDecimal(
						current.arcLink.primaryTargetMultiplier *
						100.0f) +
					"% -> " +
					formatOneDecimal(
						next.arcLink.primaryTargetMultiplier *
						100.0f) +
					"%"
				);
				lines.push_back(
					chinese
						? "连锁伤害保持 40%"
						: "CHAIN DAMAGE STAYS 40%"
				);
				break;
			default:
				break;
			}
			return lines;
		}

		bool contains(
			const SDL_Rect& rectangle,
			int x,
			int y) {
			return x >= rectangle.x &&
				x < rectangle.x + rectangle.w &&
				y >= rectangle.y &&
				y < rectangle.y + rectangle.h;
		}

	}//namespace

	SdlGameRenderer::SdlGameRenderer(
		SDL_Renderer* renderer,
		const AssetManager& assetManager)
		: renderer_(renderer),
		assetManager_(assetManager),
		textRenderer_() {
	}

	void SdlGameRenderer::setLanguage(
		UiLanguage language) noexcept {
		language_ = language;
	}

	void SdlGameRenderer::setPauseMenuReturnEnabled(
		bool enabled) noexcept {
		pauseMenuReturnEnabled_ = enabled;
	}

	void SdlGameRenderer::setUpgradeSelection(
		int selectedOption) noexcept {
		selectedUpgradeOption_ =
			std::clamp(selectedOption, 0, 2);
	}

	void SdlGameRenderer::resetPresentationEffects() {
		presentationEffects_.reset();
		lancerAfterimages_.clear();
		bossVisuals_.clear();
		lastRenderedState_ = GameState::Playing;
	}

	bool SdlGameRenderer::chineseText() const noexcept {
		return language_ == UiLanguage::Chinese &&
			textRenderer_.supportsChinese();
	}

	void SdlGameRenderer::renderFrontendBackground() const {
		const CanvasSize size = canvasSize(renderer_);
		SDL_SetRenderDrawColor(renderer_, 7, 9, 18, 255);
		SDL_RenderClear(renderer_);

		SDL_SetRenderDrawColor(renderer_, 18, 32, 55, 255);
		for (int x = 0; x < size.width; x += 64) {
			SDL_RenderDrawLine(
				renderer_,
				x,
				0,
				x,
				size.height
			);
		}
		for (int y = 0; y < size.height; y += 64) {
			SDL_RenderDrawLine(
				renderer_,
				0,
				y,
				size.width,
				y
			);
		}
	}

	void SdlGameRenderer::renderFrontendButton(
		std::string_view text,
		int centerY,
		int width,
		bool selected) const {
		const CanvasSize size = canvasSize(renderer_);
		const SDL_Rect button =
			centeredButtonRect(renderer_, centerY, width);

		SDL_SetRenderDrawColor(
			renderer_,
			selected ? 42 : 18,
			selected ? 55 : 25,
			selected ? 82 : 42,
			245
		);
		SDL_RenderFillRect(renderer_, &button);
		SDL_SetRenderDrawColor(
			renderer_,
			selected ? 255 : 75,
			selected ? 80 : 120,
			selected ? 150 : 170,
			255
		);
		SDL_RenderDrawRect(renderer_, &button);

		const SDL_Color textColor = selected
			? SDL_Color{ 255, 230, 240, 255 }
			: SDL_Color{ 210, 220, 235, 255 };
		textRenderer_.drawCentered(
			renderer_,
			text,
			TextStyle::Body,
			size.width / 2,
			centerY,
			textColor
		);
	}

	void SdlGameRenderer::renderMainMenu(
		int selectedItem) const {
		const CanvasSize size = canvasSize(renderer_);
		renderFrontendBackground();
		const bool chinese = chineseText();

		textRenderer_.drawCentered(
			renderer_,
			chinese ? "霓虹防线" : "NEON SIEGE",
			TextStyle::Title,
			size.width / 2,
			120,
			SDL_Color{ 255, 75, 145, 255 }
		);
		textRenderer_.drawCentered(
			renderer_,
			chinese ? "守住防线，迎战十波敌人" :
				"HOLD THE LINE THROUGH TEN WAVES",
			TextStyle::Body,
			size.width / 2,
			178,
			SDL_Color{ 125, 205, 255, 255 }
		);

		const std::array<std::string_view, 4> chineseItems{
			"开始游戏", "游玩指南", "设置", "退出游戏"
		};
		const std::array<std::string_view, 4> englishItems{
			"START GAME", "HOW TO PLAY", "SETTINGS", "EXIT"
		};
		for (int index = 0; index < 4; ++index) {
			renderFrontendButton(
				chinese ? chineseItems[index] : englishItems[index],
				300 + index * 72,
				420,
				selectedItem == index
			);
		}

		textRenderer_.drawCentered(
			renderer_,
			chinese ? "方向键选择  Enter 确认" :
				"ARROW KEYS TO SELECT  ENTER TO CONFIRM",
			TextStyle::Body,
			size.width / 2,
			size.height - 38,
			SDL_Color{ 125, 135, 155, 255 }
		);
		SDL_RenderPresent(renderer_);
	}

	void SdlGameRenderer::renderHowToPlay(
		bool backHovered) const {
		const CanvasSize size = canvasSize(renderer_);
		renderFrontendBackground();
		const bool chinese = chineseText();

		textRenderer_.drawCentered(
			renderer_,
			chinese ? "游玩指南" : "HOW TO PLAY",
			TextStyle::Title,
			size.width / 2,
			105,
			SDL_Color{ 255, 90, 150, 255 }
		);

		const std::array<std::string_view, 5> chineseLines{
			"WASD 移动    鼠标瞄准    左键开火",
			"R 键换弹    Esc 暂停游戏",
			"利用障碍物躲避敌人和远程子弹",
			"清除全部敌人进入下一波，共十波",
			"第 2、4、6、8 波后必须选择一项升级"
		};
		const std::array<std::string_view, 5> englishLines{
			"WASD MOVE    MOUSE AIM    LEFT CLICK FIRE",
			"R RELOAD    ESC PAUSE",
			"USE COVER TO AVOID ENEMIES AND PROJECTILES",
			"CLEAR ALL ENEMIES TO ADVANCE THROUGH TEN WAVES",
			"CHOOSE AN UPGRADE AFTER WAVES 2, 4, 6 AND 8"
		};
		for (int index = 0; index < 5; ++index) {
			textRenderer_.drawCentered(
				renderer_,
				chinese ? chineseLines[index] : englishLines[index],
				TextStyle::Body,
				size.width / 2,
				205 + index * 54,
				SDL_Color{ 220, 225, 238, 255 }
			);
		}

		renderFrontendButton(
			chinese ? "[Esc / Enter] 返回主菜单" :
				"[ESC / ENTER] BACK TO MAIN MENU",
			size.height - 82,
			520,
			backHovered
		);
		SDL_RenderPresent(renderer_);
	}

	void SdlGameRenderer::renderSettings(
		const AppSettings& settings,
		int selectedItem) const {
		const CanvasSize size = canvasSize(renderer_);
		renderFrontendBackground();
		const bool chinese = chineseText();
		const WindowSizePreset windowSize =
			windowSizePresets()[std::clamp(
				settings.windowSizeIndex,
				0,
				static_cast<int>(windowSizePresets().size()) - 1
			)];

		textRenderer_.drawCentered(
			renderer_,
			chinese ? "设置" : "SETTINGS",
			TextStyle::Title,
			size.width / 2,
			62,
			SDL_Color{ 255, 90, 150, 255 }
		);

		const std::array<std::string, settingsItemCount> items{
			chinese
				? "语言：" + std::string(
					settings.language == UiLanguage::Chinese
						? "简体中文" : "English")
				: "LANGUAGE: " + std::string(
					settings.language == UiLanguage::Chinese
						? "CHINESE" : "ENGLISH"),
			(chinese ? "窗口大小：" : "WINDOW SIZE: ") +
				std::to_string(windowSize.width) + " x " +
				std::to_string(windowSize.height),
			chinese
				? "窗口模式：" + std::string(
					settings.windowMode == WindowMode::Windowed
						? "窗口化" : "无边框全屏")
				: "WINDOW MODE: " + std::string(
					settings.windowMode == WindowMode::Windowed
						? "WINDOWED" : "BORDERLESS FULLSCREEN"),
			(chinese ? "主音量：" : "MASTER VOLUME: ") +
				std::to_string(settings.masterVolume) + "%",
			(chinese ? "音效音量：" : "EFFECTS VOLUME: ") +
				std::to_string(settings.effectsVolume) + "%",
			chinese ? "应用并返回" : "APPLY AND RETURN",
			chinese ? "取消" : "CANCEL"
		};

		for (int index = 0;
			index < settingsItemCount;
			++index) {
			renderFrontendButton(
				items[index],
				settingsFirstItemY +
					index * settingsItemSpacing,
				680,
				selectedItem == index
			);
		}

		textRenderer_.drawCentered(
			renderer_,
			chinese ? "左右方向键调整选项" :
				"USE LEFT AND RIGHT TO CHANGE VALUES",
			TextStyle::Body,
			size.width / 2,
			size.height - 40,
			SDL_Color{ 125, 135, 155, 255 }
		);
		SDL_RenderPresent(renderer_);
	}

	int SdlGameRenderer::mainMenuItemAt(
		int x,
		int y) const {
		for (int index = 0; index < 4; ++index) {
			if (contains(
				centeredButtonRect(
					renderer_,
					300 + index * 72,
					420
				),
				x,
				y)) {
				return index;
			}
		}
		return -1;
	}

	int SdlGameRenderer::settingsItemAt(
		int x,
		int y) const {
		for (int index = 0;
			index < settingsItemCount;
			++index) {
			if (contains(
				centeredButtonRect(
					renderer_,
					settingsFirstItemY +
						index * settingsItemSpacing,
					680
				),
				x,
				y)) {
				return index;
			}
		}
		return -1;
	}

	bool SdlGameRenderer::howToPlayBackAt(
		int x,
		int y) const {
		const CanvasSize size = canvasSize(renderer_);
		return contains(
			centeredButtonRect(
				renderer_,
				size.height - 82,
				520
			),
			x,
			y
		);
	}

	int SdlGameRenderer::upgradeOptionAt(
		int x,
		int y) const {
		const auto rectangles =
			upgradeCardRects(renderer_);
		for (int index = 0;
			index < static_cast<int>(rectangles.size());
			++index) {
			if (contains(rectangles[index], x, y)) {
				return index;
			}
		}
		return -1;
	}


	void SdlGameRenderer::renderHud(
		const GameSnapshot& snapshot) const {

		const CanvasSize size = canvasSize(renderer_);
		const int outputWidth = size.width;
		if (outputWidth <= 0 || size.height <= 0) {
			return;
		}

		const int barHeight = 48;
		SDL_BlendMode previousBlendMode =
			SDL_BLENDMODE_NONE;
		SDL_GetRenderDrawBlendMode(
			renderer_,
			&previousBlendMode
		);
		SDL_SetRenderDrawBlendMode(
			renderer_,
			SDL_BLENDMODE_BLEND
		);

		SDL_SetRenderDrawColor(
			renderer_,
			8,
			8,
			16,
			220
		);
		const SDL_Rect bar{
			0,
			0,
			outputWidth,
			barHeight
		};
		SDL_RenderFillRect(renderer_, &bar);

		const int maxHealth =
			std::max(1, snapshot.player.maxHealth);
		const int health =
			std::clamp(
				snapshot.player.health,
				0,
				maxHealth
			);
		const int healthWidth = 156;
		const SDL_Rect healthBackground{
			16,
			22,
			healthWidth,
			12
		};
		SDL_SetRenderDrawColor(
			renderer_,
			70,
			70,
			80,
			255
		);
		SDL_RenderFillRect(renderer_, &healthBackground);

		const SDL_Rect healthFill{
			16,
			22,
			healthWidth * health / maxHealth,
			12
		};
		SDL_SetRenderDrawColor(
			renderer_,
			health > maxHealth / 3 ? 60 : 240,
			health > maxHealth / 3 ? 220 : 70,
			90,
			255
		);
		SDL_RenderFillRect(renderer_, &healthFill);

		const bool useChinese = chineseText();
		const std::string healthText =
			(useChinese ? "生命 " : "HP ") +
			std::to_string(health) +
			"/" +
			std::to_string(maxHealth);
		const std::string waveText =
			"Wave " +
			std::to_string(snapshot.currentWave) +
			"/" +
			std::to_string(std::max(1, snapshot.maximumWaves));
		std::string ammoText =
			(useChinese ? "弹药 " : "Ammo ") +
			std::to_string(snapshot.player.ammoInMagazine) +
			"/" +
			std::to_string(snapshot.player.magazineCapacity);
		if (snapshot.player.reloading) {
			ammoText +=
				"  Reload " +
				std::to_string(static_cast<int>(
					snapshot.player.reloadProgress * 100.0f
				)) +
				"%";
		}
		const std::string scoreText =
			"Score " + std::to_string(snapshot.score);

		const SDL_Color healthColor{ 240, 240, 250, 255 };
		const SDL_Color waveColor{ 150, 220, 255, 255 };
		const SDL_Color ammoColor{ 255, 220, 120, 255 };
		const SDL_Color scoreColor{ 220, 220, 230, 255 };

		textRenderer_.drawLeft(
			renderer_,
			healthText,
			TextStyle::Body,
			16,
			10,
			healthColor
		);
		textRenderer_.drawCentered(
			renderer_,
			waveText,
			TextStyle::Body,
			outputWidth / 2,
			24,
			waveColor
		);
		textRenderer_.drawRight(
			renderer_,
			ammoText,
			TextStyle::Body,
			outputWidth - 140,
			10,
			ammoColor
		);
		textRenderer_.drawRight(
			renderer_,
			scoreText,
			TextStyle::Body,
			outputWidth - 16,
			34,
			scoreColor
		);

		// ---- Roguelite readability -------------------------------------
		// Everything below is derived from snapshot fields that the simulation
		// fills from real combat state, never from screen distance.
		const bool roguelite =
			snapshot.ruleset == GameplayRuleset::Roguelite;
		if (roguelite) {
			const bool hasCore =
				snapshot.selectedCore != RogueliteCoreType::None;

			// Focus target. The ring is drawn first so a missing enemy simply
			// means no ring, without leaving a half-drawn frame behind.
			if (snapshot.focusTarget != invalidEntityId) {
				for (const EnemySnapshot& enemy : snapshot.enemies) {
					if (enemy.id != snapshot.focusTarget ||
						!enemy.alive) {
						continue;
					}
					// SDL rectangles are integral while the snapshot bounds are
					// floating point, so every field is rounded explicitly and
					// the marker keeps the same inset and inner outline.
					const SDL_Rect ring{
						static_cast<int>(
							std::lround(enemy.bounds.x - 5.0f)),
						static_cast<int>(
							std::lround(enemy.bounds.y - 5.0f)),
						static_cast<int>(
							std::lround(enemy.bounds.w + 10.0f)),
						static_cast<int>(
							std::lround(enemy.bounds.h + 10.0f))
					};
					SDL_SetRenderDrawColor(
						renderer_,
						255,
						120,
						90,
						255
					);
					SDL_RenderDrawRect(renderer_, &ring);
					if (ring.w > 8 && ring.h > 8) {
						const SDL_Rect inner{
							ring.x + 3,
							ring.y + 3,
							ring.w - 6,
							ring.h - 6
						};
						SDL_RenderDrawRect(renderer_, &inner);
					}
					break;
				}
			}

			// Core and arc progress, or the explicit "not chosen yet" state.
			// The readout advances by whole text lines, matching the integral
			// coordinates the text renderer takes.
			int readoutY = 54;
			if (hasCore) {
				const RogueliteCoreDefinition& core =
					rogueliteCoreDefinitionFor(
						snapshot.selectedCore);
				textRenderer_.drawLeft(
					renderer_,
					(useChinese ? "核心 " : "CORE ") +
						std::string(useChinese
							? core.chineseName
							: core.englishName),
					TextStyle::Body,
					16,
					readoutY,
					SDL_Color{ 255, 160, 200, 255 }
				);
				readoutY += 24;
			} else {
				textRenderer_.drawLeft(
					renderer_,
					useChinese
						? "核心 尚未选择"
						: "CORE NOT SELECTED",
					TextStyle::Body,
					16,
					readoutY,
					SDL_Color{ 175, 185, 200, 255 }
				);
				readoutY += 24;
			}

			const FocusFireBonus& focus =
				snapshot.rogueliteStats.focusFire;
			if (hasCore && focus.enabled) {
				std::string focusText =
					(useChinese ? "聚焦 " : "FOCUS ") +
					std::to_string(snapshot.focusStacks) +
					"/" +
					std::to_string(focus.maximumStacks);
				if (snapshot.focusRetentionRemainingSeconds > 0.0f) {
					focusText +=
						(useChinese ? "  保留 " : "  KEPT ") +
						formatOneDecimal(
							snapshot.focusRetentionRemainingSeconds) +
						"s";
				}
				textRenderer_.drawLeft(
					renderer_,
					focusText,
					TextStyle::Body,
					16,
					readoutY,
					SDL_Color{ 255, 130, 150, 255 }
				);
				readoutY += 24;
			}

			if (hasCore &&
				snapshot.rogueliteStats.arcLink.enabled &&
				snapshot.arcChargeCapacity > 0) {
				std::string arcText =
					(useChinese ? "电弧 " : "ARC ") +
					std::to_string(snapshot.arcCharge) +
					"/" +
					std::to_string(snapshot.arcChargeCapacity);
				textRenderer_.drawLeft(
					renderer_,
					arcText,
					TextStyle::Body,
					16,
					readoutY,
					SDL_Color{ 120, 240, 255, 255 }
				);
			}
		}

		// ---- Extended-content reinforcements ---------------------------
		// Wave-local progress on the right below the bar, plus the run-wide
		// loss record, which stays visible after every later wave until the
		// run is reset.
		const ReinforcementSnapshot& reinforcements =
			snapshot.reinforcements;
		if (rogueliteContentVersionIsExtended(
				snapshot.ruleset,
				snapshot.rogueliteContentVersion) &&
			(reinforcements.planned || reinforcements.runDegraded)) {

			const SDL_Color reinforcementColor{ 200, 150, 255, 255 };
			const SDL_Color lossColor{ 255, 150, 70, 255 };
			int lineY = 54;

			if (reinforcements.planned) {
				std::string reinforcementText =
					(useChinese ? "增援 " : "REINFORCEMENTS ") +
					std::to_string(reinforcements.spawned) +
					"/" +
					std::to_string(reinforcements.budget);
				if (reinforcements.holding) {
					reinforcementText +=
						useChinese ? "  等待空位" : "  HOLD";
				}
				else if (reinforcements.deploying) {
					reinforcementText +=
						useChinese ? "  部署中" : "  DEPLOYING";
				}
				else if (reinforcements.warning > 0) {
					reinforcementText +=
						useChinese ? "  即将出现" : "  INCOMING";
				}
				textRenderer_.drawRight(
					renderer_,
					reinforcementText,
					TextStyle::Body,
					outputWidth - 16,
					lineY,
					reinforcementColor
				);
				lineY += 24;

				if (reinforcements.forfeited > 0) {
					textRenderer_.drawRight(
						renderer_,
						(useChinese ? "本波增援损失 " : "LOST THIS WAVE ") +
							std::to_string(reinforcements.forfeited),
						TextStyle::Body,
						outputWidth - 16,
						lineY,
						lossColor
					);
					lineY += 24;
				}
			}

			if (reinforcements.runDegraded) {
				textRenderer_.drawRight(
					renderer_,
					(useChinese ? "本局已降级 共损失 " : "RUN DEGRADED  LOST ") +
						std::to_string(reinforcements.runForfeited),
					TextStyle::Body,
					outputWidth - 16,
					lineY,
					lossColor
				);
			}
		}

		SDL_SetRenderDrawBlendMode(
			renderer_,
			previousBlendMode
		);
	}

	void SdlGameRenderer::renderUpgradeOverlay(
		const GameSnapshot& snapshot) const {
		const bool roguelitePanel =
			snapshot.panelKind == UpgradePanelKind::RogueliteCore ||
			snapshot.panelKind ==
				UpgradePanelKind::RogueliteStrengthening;
		if (roguelitePanel) {
			renderRogueliteOverlay(snapshot);
			return;
		}

		const CanvasSize size = canvasSize(renderer_);
		const bool chinese = chineseText();
		const auto cardRectangles =
			upgradeCardRects(renderer_);

		SDL_BlendMode previousBlendMode =
			SDL_BLENDMODE_NONE;
		SDL_GetRenderDrawBlendMode(
			renderer_,
			&previousBlendMode
		);
		SDL_SetRenderDrawBlendMode(
			renderer_,
			SDL_BLENDMODE_BLEND
		);

		const SDL_Rect screen{
			0,
			0,
			size.width,
			size.height
		};
		SDL_SetRenderDrawColor(
			renderer_,
			4,
			5,
			14,
			220
		);
		SDL_RenderFillRect(renderer_, &screen);

		textRenderer_.drawCentered(
			renderer_,
			chinese
				? "第 " + std::to_string(snapshot.currentWave) + " 波完成"
				: "WAVE " + std::to_string(snapshot.currentWave) + " COMPLETE",
			TextStyle::Title,
			size.width / 2,
			70,
			SDL_Color{ 255, 105, 165, 255 }
		);
		textRenderer_.drawCentered(
			renderer_,
			chinese ? "选择一项升级" : "CHOOSE ONE UPGRADE",
			TextStyle::Body,
			size.width / 2,
			116,
			SDL_Color{ 170, 225, 255, 255 }
		);

		for (int optionIndex = 0;
			optionIndex < snapshot.upgradeOptionCount &&
			optionIndex < static_cast<int>(cardRectangles.size());
			++optionIndex) {
			const UpgradeOptionSnapshot& option =
				snapshot.upgradeOptions[optionIndex];
			const SDL_Rect card =
				cardRectangles[optionIndex];
			const bool selected =
				optionIndex == selectedUpgradeOption_;

			SDL_SetRenderDrawColor(
				renderer_,
				selected ? 31 : 13,
				selected ? 45 : 23,
				selected ? 70 : 42,
				selected ? 248 : 238
			);
			SDL_RenderFillRect(renderer_, &card);
			SDL_SetRenderDrawColor(
				renderer_,
				selected ? 255 : 65,
				selected ? 85 : 170,
				selected ? 165 : 220,
				255
			);
			SDL_RenderDrawRect(renderer_, &card);
			if (selected) {
				const SDL_Rect inner{
					card.x + 3,
					card.y + 3,
					card.w - 6,
					card.h - 6
				};
				SDL_RenderDrawRect(renderer_, &inner);
			}

			std::string name;
			std::string description;
			std::vector<std::string> valueLines;
			std::ostringstream values;
			values << std::fixed << std::setprecision(2);

			switch (option.type) {
			case UpgradeType::HighVoltageRounds:
				name = chinese ? "高压弹药" : "HIGH-VOLTAGE ROUNDS";
				description = chinese
					? "强化弹头，提高单发伤害"
					: "INCREASE DAMAGE PER SHOT";
				valueLines.push_back(
					(chinese ? "伤害 " : "DAMAGE ") +
					std::to_string(snapshot.upgradeStats.projectileDamage) +
					" -> " +
					std::to_string(option.nextStats.projectileDamage)
				);
				break;
			case UpgradeType::FireRate:
				name = chinese ? "射速升级" : "FIRE RATE";
				description = chinese
					? "缩短射击间隔"
					: "REDUCE TIME BETWEEN SHOTS";
				valueLines.push_back(
					(chinese ? "射速加成 " : "RATE BONUS ") +
					std::to_string(option.currentLevel * 10) +
					"% -> " +
					std::to_string((option.currentLevel + 1) * 10) +
					"%"
				);
				break;
			case UpgradeType::AmmoSystem:
				name = chinese ? "弹药系统" : "AMMO SYSTEM";
				description = chinese
					? "扩大弹匣并加快换弹"
					: "MORE AMMO, FASTER RELOAD";
				valueLines.push_back(
					(chinese ? "弹匣 " : "MAGAZINE ") +
					std::to_string(snapshot.upgradeStats.magazineCapacity) +
					" -> " +
					std::to_string(option.nextStats.magazineCapacity)
				);
				values.str(std::string{});
				values.clear();
				values << std::fixed << std::setprecision(2)
					<< snapshot.upgradeStats.reloadDuration
					<< "s -> " << option.nextStats.reloadDuration << "s";
				valueLines.push_back(
					(chinese ? "换弹 " : "RELOAD ") + values.str()
				);
				break;
			case UpgradeType::ArmorCore:
				name = chinese ? "装甲核心" : "ARMOR CORE";
				description = chinese
					? "提升生命上限并恢复生命"
					: "GAIN MAX HEALTH AND HEAL";
				valueLines.push_back(
					(chinese ? "生命上限 " : "MAX HEALTH ") +
					std::to_string(snapshot.upgradeStats.maximumHealth) +
					" -> " +
					std::to_string(option.nextStats.maximumHealth)
				);
				valueLines.push_back(
					chinese ? "立即恢复 15" : "HEAL 15 NOW"
				);
				break;
			case UpgradeType::BallisticCalibration:
				name = chinese ? "弹道校准" : "BALLISTIC CALIBRATION";
				description = chinese
					? "降低散布并提高弹速"
					: "TIGHTER SPREAD, FASTER SHOTS";
				values.str(std::string{});
				values.clear();
				values << std::fixed << std::setprecision(1)
					<< snapshot.upgradeStats.projectileSpreadDegrees
					<< " -> " << option.nextStats.projectileSpreadDegrees;
				valueLines.push_back(
					(chinese ? "散布 " : "SPREAD ") + values.str()
				);
				valueLines.push_back(
					(chinese ? "弹速 " : "SHOT SPEED ") +
					std::to_string(static_cast<int>(
						snapshot.upgradeStats.projectileSpeed)) +
					" -> " +
					std::to_string(static_cast<int>(
						option.nextStats.projectileSpeed))
				);
				break;
			default:
				continue;
			}

			const int centerX = card.x + card.w / 2;
			const SDL_Color primaryColor = selected
				? SDL_Color{ 255, 225, 240, 255 }
				: SDL_Color{ 215, 230, 245, 255 };
			textRenderer_.drawCentered(
				renderer_,
				name,
				TextStyle::Body,
				centerX,
				card.y + 48,
				primaryColor
			);
			textRenderer_.drawCentered(
				renderer_,
				(chinese ? "等级 " : "LEVEL ") +
					std::to_string(option.currentLevel + 1) +
					" / " +
					std::to_string(option.maximumLevel),
				TextStyle::Body,
				centerX,
				card.y + 92,
				SDL_Color{ 110, 205, 255, 255 }
			);

			int lineY = card.y + 154;
			for (const std::string& line : valueLines) {
				textRenderer_.drawCentered(
					renderer_,
					line,
					TextStyle::Body,
					centerX,
					lineY,
					SDL_Color{ 255, 220, 125, 255 }
				);
				lineY += 42;
			}
			textRenderer_.drawCentered(
				renderer_,
				description,
				TextStyle::Body,
				centerX,
				card.y + card.h - 48,
				SDL_Color{ 190, 205, 220, 255 }
			);
		}

		textRenderer_.drawCentered(
			renderer_,
			chinese
				? "[A/D 或方向键] 选择       [Enter] 确认"
				: "[A/D OR ARROWS] SELECT       [ENTER] CONFIRM",
			TextStyle::Body,
			size.width / 2,
			size.height - 54,
			SDL_Color{ 235, 240, 250, 255 }
		);
		textRenderer_.drawCentered(
			renderer_,
			chinese ? "也可使用鼠标悬停并点击" : "MOUSE HOVER AND CLICK ALSO SUPPORTED",
			TextStyle::Body,
			size.width / 2,
			size.height - 22,
			SDL_Color{ 145, 180, 205, 255 }
		);

		SDL_SetRenderDrawBlendMode(
			renderer_,
			previousBlendMode
		);
	}

	// Core and strengthening panels. They share the three-card layout and the
	// selection input, but the card contents come from the roguelite catalog
	// and the resolved RogueliteStats, and only real options are drawn.
	void SdlGameRenderer::renderRogueliteOverlay(
		const GameSnapshot& snapshot) const {
		const CanvasSize size = canvasSize(renderer_);
		const bool chinese = chineseText();
		const auto cardRectangles =
			upgradeCardRects(renderer_);
		const bool corePanel =
			snapshot.panelKind == UpgradePanelKind::RogueliteCore;
		const int optionCount = std::max(
			0,
			std::min(
				snapshot.rogueliteOptionCount,
				static_cast<int>(cardRectangles.size())
			)
		);
		// The carried-over highlight may point past a short panel, so the
		// effective highlight is clamped here and used for drawing only.
		const int highlightedOption =
			optionCount > 0
				? std::clamp(
					selectedUpgradeOption_,
					0,
					optionCount - 1)
				: -1;

		SDL_BlendMode previousBlendMode =
			SDL_BLENDMODE_NONE;
		SDL_GetRenderDrawBlendMode(
			renderer_,
			&previousBlendMode
		);
		SDL_SetRenderDrawBlendMode(
			renderer_,
			SDL_BLENDMODE_BLEND
		);

		const SDL_Rect screen{
			0,
			0,
			size.width,
			size.height
		};
		SDL_SetRenderDrawColor(
			renderer_,
			4,
			5,
			14,
			220
		);
		SDL_RenderFillRect(renderer_, &screen);

		textRenderer_.drawCentered(
			renderer_,
			chinese
				? "第 " + std::to_string(snapshot.currentWave) + " 波完成"
				: "WAVE " + std::to_string(snapshot.currentWave) + " COMPLETE",
			TextStyle::Title,
			size.width / 2,
			70,
			SDL_Color{ 255, 105, 165, 255 }
		);
		textRenderer_.drawCentered(
			renderer_,
			corePanel
				? (chinese ? "选择核心" : "CHOOSE ONE CORE")
				: (chinese ? "选择强化" : "CHOOSE ONE UPGRADE"),
			TextStyle::Body,
			size.width / 2,
			116,
			SDL_Color{ 170, 225, 255, 255 }
		);

		for (int optionIndex = 0;
			optionIndex < optionCount;
			++optionIndex) {
			const RogueliteOptionSnapshot& option =
				snapshot.rogueliteOptions[optionIndex];
			const SDL_Rect card =
				cardRectangles[optionIndex];
			const bool selected =
				optionIndex == highlightedOption;

			SDL_SetRenderDrawColor(
				renderer_,
				selected ? 31 : 13,
				selected ? 45 : 23,
				selected ? 70 : 42,
				selected ? 248 : 238
			);
			SDL_RenderFillRect(renderer_, &card);
			SDL_SetRenderDrawColor(
				renderer_,
				selected ? 255 : 65,
				selected ? 85 : 170,
				selected ? 165 : 220,
				255
			);
			SDL_RenderDrawRect(renderer_, &card);
			if (selected) {
				const SDL_Rect inner{
					card.x + 3,
					card.y + 3,
					card.w - 6,
					card.h - 6
				};
				SDL_RenderDrawRect(renderer_, &inner);
			}

			std::string name;
			std::string description;
			std::string levelLine;
			std::vector<std::string> valueLines;

			if (option.kind == RogueliteOptionKind::Core) {
				const RogueliteCoreDefinition& core =
					rogueliteCoreDefinitionFor(option.core);
				name = chinese
					? core.chineseName
					: core.englishName;
				description = chinese
					? core.chineseDescription
					: core.englishDescription;
				levelLine = chinese
					? "核心机制"
					: "CORE MECHANISM";
				valueLines.push_back(
					chinese
						? "只能选择一次"
						: "CHOSEN ONLY ONCE"
				);
			} else {
				const RogueliteStrengtheningDefinition& definition =
					rogueliteStrengtheningDefinitionFor(
						option.strengthening);
				name = chinese
					? definition.chineseName
					: definition.englishName;
				description = chinese
					? definition.chineseDescription
					: definition.englishDescription;
				levelLine =
					(chinese ? "等级 " : "LEVEL ") +
					std::to_string(option.currentLevel + 1) +
					" / " +
					std::to_string(
						std::max(1, option.maximumLevel));
				valueLines = rogueliteStepLines(
					option.strengthening,
					snapshot.rogueliteStats,
					option.nextStats,
					chinese
				);
			}

			if (name.empty()) {
				continue;
			}

			const int centerX = card.x + card.w / 2;
			const SDL_Color primaryColor = selected
				? SDL_Color{ 255, 225, 240, 255 }
				: SDL_Color{ 215, 230, 245, 255 };
			constexpr int padding = 20;
			const int textWidth = std::max(1, card.w - padding * 2);
			textRenderer_.drawWrapped(
				renderer_,
				name,
				TextStyle::Body,
				SDL_Rect{ card.x + padding, card.y + 24, textWidth, 56 },
				primaryColor
			);
			textRenderer_.drawCentered(
				renderer_,
				levelLine,
				TextStyle::Body,
				centerX,
				card.y + 92,
				SDL_Color{ 110, 205, 255, 255 }
			);

			int lineY = card.y + 132;
			for (const std::string& line : valueLines) {
				textRenderer_.drawWrapped(
					renderer_,
					line,
					TextStyle::Body,
					SDL_Rect{ card.x + padding, lineY, textWidth, 34 },
					SDL_Color{ 255, 220, 125, 255 }
				);
				lineY += 38;
			}
			const int descriptionY = std::max(card.y + 182, lineY + 12);
			textRenderer_.drawWrapped(
				renderer_,
				description,
				TextStyle::Body,
				SDL_Rect{
					card.x + padding, descriptionY, textWidth,
					std::max(1, card.y + card.h - padding - descriptionY)
				},
				SDL_Color{ 190, 205, 220, 255 }
			);
		}

		// Real options only. An empty slot stays an empty slot: no card frame,
		// no hit target and no selectable text.
		if (optionCount < static_cast<int>(cardRectangles.size())) {
			const SDL_Rect empty =
				cardRectangles[
					static_cast<std::size_t>(optionCount)
				];
			textRenderer_.drawCentered(
				renderer_,
				chinese ? "无更多选项" : "NO MORE OPTIONS",
				TextStyle::Body,
				empty.x + empty.w / 2,
				empty.y + empty.h / 2,
				SDL_Color{ 110, 120, 135, 255 }
			);
		}

		textRenderer_.drawCentered(
			renderer_,
			chinese
				? "[A/D 或方向键] 选择       [Enter] 确认"
				: "[A/D OR ARROWS] SELECT       [ENTER] CONFIRM",
			TextStyle::Body,
			size.width / 2,
			size.height - 54,
			SDL_Color{ 235, 240, 250, 255 }
		);
		textRenderer_.drawCentered(
			renderer_,
			chinese
				? "也可使用鼠标悬停并点击"
				: "MOUSE HOVER AND CLICK ALSO SUPPORTED",
			TextStyle::Body,
			size.width / 2,
			size.height - 22,
			SDL_Color{ 145, 180, 205, 255 }
		);

		SDL_SetRenderDrawBlendMode(
			renderer_,
			previousBlendMode
		);
	}

	void SdlGameRenderer::renderStateOverlay(
		const GameSnapshot& snapshot) const {
		const CanvasSize size = canvasSize(renderer_);
		const int outputWidth = size.width;
		const int outputHeight = size.height;
		if (outputWidth <= 0 || outputHeight <= 0) {
			return;
		}

		const bool paused =
			snapshot.state == GameState::Paused;
		const int panelWidth =
			paused
			? std::min(720, std::max(420, outputWidth - 60))
			: std::min(600, std::max(260, outputWidth - 40));
		const int panelHeight =
			paused
			? std::min(410, std::max(340, outputHeight - 60))
			: std::min(190, std::max(150, outputHeight - 40));

		const SDL_Rect panel{
			(outputWidth - panelWidth) / 2,
			(outputHeight - panelHeight) / 2,
			panelWidth,
			panelHeight
		};

		SDL_BlendMode previousBlendMode =
			SDL_BLENDMODE_NONE;
		SDL_GetRenderDrawBlendMode(
			renderer_,
			&previousBlendMode
		);
		SDL_SetRenderDrawBlendMode(
			renderer_,
			SDL_BLENDMODE_BLEND
		);

		SDL_SetRenderDrawColor(
			renderer_,
			12,
			12,
			20,
			235
		);
		SDL_RenderFillRect(renderer_, &panel);

		SDL_SetRenderDrawColor(
			renderer_,
			255,
			70,
			100,
			255
		);
		SDL_RenderDrawRect(renderer_, &panel);

		const bool useChinese = chineseText();
		if (paused) {
			const int centerX = panel.x + panel.w / 2;
			const int leftActionX =
				centerX - panel.w * 22 / 100;
			const int rightActionX =
				centerX + panel.w * 22 / 100;

			textRenderer_.drawCentered(
				renderer_,
				useChinese ? "游戏已暂停" : "GAME PAUSED",
				TextStyle::Title,
				centerX,
				panel.y + 54,
				SDL_Color{ 255, 105, 150, 255 }
			);
			textRenderer_.drawCentered(
				renderer_,
				(useChinese ? "当前波次：" : "CURRENT WAVE: ") +
					std::to_string(snapshot.currentWave) + " / " +
					std::to_string(std::max(1, snapshot.maximumWaves)),
				TextStyle::Body,
				centerX,
				panel.y + 122,
				SDL_Color{ 150, 220, 255, 255 }
			);
			textRenderer_.drawCentered(
				renderer_,
				(useChinese ? "当前分数：" : "CURRENT SCORE: ") +
					std::to_string(snapshot.score),
				TextStyle::Body,
				centerX,
				panel.y + 164,
				SDL_Color{ 235, 235, 245, 255 }
			);
			if (pauseMenuReturnEnabled_) {
				textRenderer_.drawCentered(
					renderer_,
					useChinese ? "是否返回主菜单？" :
						"RETURN TO THE MAIN MENU?",
					TextStyle::Body,
					centerX,
					panel.y + 226,
					SDL_Color{ 245, 245, 250, 255 }
				);
				textRenderer_.drawCentered(
					renderer_,
					useChinese ? "返回后本局进度不会保存" :
						"CURRENT RUN PROGRESS WILL NOT BE SAVED",
					TextStyle::Body,
					centerX,
					panel.y + 266,
					SDL_Color{ 255, 175, 90, 255 }
				);
				textRenderer_.drawCentered(
					renderer_,
					useChinese ? "[Enter] 返回主菜单" :
						"[ENTER] MAIN MENU",
					TextStyle::Body,
					leftActionX,
					panel.y + 350,
					SDL_Color{ 255, 220, 230, 255 }
				);
			}
			textRenderer_.drawCentered(
				renderer_,
				useChinese ? "[Esc] 继续游戏" :
					"[ESC] RESUME",
				TextStyle::Body,
				pauseMenuReturnEnabled_
					? rightActionX
					: centerX,
				panel.y + 350,
				SDL_Color{ 190, 225, 255, 255 }
			);

			SDL_SetRenderDrawBlendMode(
				renderer_,
				previousBlendMode
			);
			return;
		}

		// Extended-content reinforcement losses. A completed wave or run that
		// lost reinforcements is always labelled as degraded, never as a plain
		// completion.
		const bool extendedContent =
			rogueliteContentVersionIsExtended(
				snapshot.ruleset,
				snapshot.rogueliteContentVersion);
		const ReinforcementSnapshot& reinforcements =
			snapshot.reinforcements;

		std::string title;
		std::string prompt;
		std::string detail;
		if (snapshot.state == GameState::Intermission) {
			const bool waveDegraded =
				extendedContent &&
				reinforcements.wave == snapshot.currentWave &&
				reinforcements.forfeited > 0;
			title = useChinese
				? "第 " + std::to_string(snapshot.currentWave) +
					(waveDegraded ? " 波完成（降级）" : " 波完成")
				: "WAVE " + std::to_string(snapshot.currentWave) +
					(waveDegraded ? " COMPLETE (DEGRADED)" : " COMPLETE");
			if (waveDegraded) {
				detail = useChinese
					? "本波增援损失 " +
						std::to_string(reinforcements.forfeited)
					: "REINFORCEMENTS LOST THIS WAVE: " +
						std::to_string(reinforcements.forfeited);
			}
			std::ostringstream timer;
			timer << std::fixed << std::setprecision(1)
				<< std::max(0.0f, snapshot.intermissionRemaining);
			prompt = useChinese
				? "下一波将在 " + timer.str() + " 秒后开始"
				: "NEXT WAVE IN " + timer.str() + "s";
		}
		else if (snapshot.state == GameState::Victory) {
			const bool runDegraded =
				extendedContent && (reinforcements.runDegraded || snapshot.bossEncounter.degraded);
			title = useChinese
				? (runDegraded ? "挑战完成（降级）" : "挑战完成")
				: (runDegraded ? "VICTORY (DEGRADED)" : "VICTORY");
			if (runDegraded) {
				detail = useChinese
					? "本局增援损失 " +
						std::to_string(reinforcements.runForfeited)
					: "REINFORCEMENTS LOST THIS RUN: " +
						std::to_string(reinforcements.runForfeited);
				if (snapshot.bossEncounter.degraded) detail += useChinese
					? " / Boss召唤损失 " + std::to_string(snapshot.bossEncounter.forfeited)
					: " / BOSS SUMMONS LOST: " + std::to_string(snapshot.bossEncounter.forfeited);
			}
			prompt = useChinese
				? "[R] 重新开始    [Esc] 返回主菜单"
				: "[R] RESTART    [ESC] MAIN MENU";
		}
		else if (snapshot.state == GameState::EncounterFault) {
			title = useChinese ? "Boss部署失败" : "BOSS PLACEMENT FAILED";
			detail = useChinese ? "无法找到安全位置，未判定胜利" : "NO SAFE POSITION — NOT A VICTORY";
			prompt = useChinese ? "[R] 同种子整局重开    [Esc] 返回主菜单" : "[R] SAME-SEED RESTART    [ESC] MAIN MENU";
		}
		else {
			title = useChinese ? "玩家已死亡" : "GAME OVER";
			prompt = useChinese
				? "[R] 重新开始    [Esc] 返回主菜单"
				: "[R] RESTART    [ESC] MAIN MENU";
		}

		const SDL_Color titleColor{
			255,
			110,
			130,
			255
		};
		const SDL_Color promptColor{
			240,
			240,
			250,
			255
		};

		textRenderer_.drawCentered(
			renderer_,
			title,
			TextStyle::Title,
			panel.x + panel.w / 2,
			panel.y + panel.h / 2 - 34,
			titleColor
		);
		textRenderer_.drawCentered(
			renderer_,
			prompt,
			TextStyle::Body,
			panel.x + panel.w / 2,
			panel.y + panel.h / 2 + 34,
			promptColor
		);

		if (!detail.empty()) {
			textRenderer_.drawCentered(
				renderer_,
				detail,
				TextStyle::Body,
				panel.x + panel.w / 2,
				panel.y + panel.h / 2,
				SDL_Color{ 255, 150, 70, 255 }
			);
		}

		SDL_SetRenderDrawBlendMode(
			renderer_,
			previousBlendMode
		);
	}

	void SdlGameRenderer::render(
		const GameSnapshot& snapshot,
		const std::vector<PresentationEvent>& presentationEvents,
		float frameDt) {
		if (snapshot.state == GameState::Playing &&
			(lastRenderedState_ == GameState::Gameover ||
				lastRenderedState_ == GameState::Victory || lastRenderedState_ == GameState::EncounterFault)) {
			presentationEffects_.reset();
			// A restart can reuse the same seed, map, wave and entity ids, so
			// the afterimage history is cleared explicitly here.
			lancerAfterimages_.clear();
			bossVisuals_.clear();
		}

		// Render-only Lancer dash history, observed from this snapshot.
		lancerAfterimages_.update(snapshot, frameDt);
		bossVisuals_.update(snapshot, frameDt);

		// The extended-v2 discharge links read the version gate, the pause
		// state and the obstacles from the snapshot; nothing is written back
		// and no simulation event is consumed here.
		PresentationVisualContext visualContext{};
		visualContext.extendedVisuals = usesExtendedVisuals(snapshot);
		visualContext.paused = snapshot.state == GameState::Paused;
		visualContext.obstacles = &snapshot.obstacles;
		presentationEffects_.update(
			frameDt,
			presentationEvents,
			visualContext
		);

		const auto drawRectangle =
			[this](
				const Rect& bounds,
				Uint8 red,
				Uint8 green,
				Uint8 blue) {

					const SDL_FRect rectangle{
						bounds.x,
						bounds.y,
						bounds.w,
						bounds.h
					};

					SDL_SetRenderDrawColor(
						renderer_,
						red,
						green,
						blue,
						255
					);
					SDL_RenderFillRectF(
						renderer_,
						&rectangle
					);
			};

		const auto drawTextureOrRectangle =
			[this, &drawRectangle](
				TextureId textureId,
				const Rect& bounds,
				Uint8 red,
				Uint8 green,
				Uint8 blue,
				Uint8 modulationRed,
				Uint8 modulationGreen,
				Uint8 modulationBlue) {

					SDL_Texture* texture =
						assetManager_.texture(textureId);

					if (texture != nullptr) {
						SDL_SetTextureColorMod(
							texture,
							modulationRed,
							modulationGreen,
							modulationBlue
						);
						const SDL_FRect destination{
							bounds.x,
							bounds.y,
							bounds.w,
							bounds.h
						};

						const bool rendered = SDL_RenderCopyF(
							renderer_,
							texture,
							nullptr,
							&destination
						) == 0;
						SDL_SetTextureColorMod(
							texture,
							255,
							255,
							255
						);

						if (rendered) {
							return;
						}
					}

					drawRectangle(
						bounds,
						red,
						green,
						blue
					);
			};

		const MapVisualDefinition& mapVisual =
			mapVisualFor(snapshot.mapId);

		SDL_SetRenderDrawColor(
			renderer_,
			mapVisual.backgroundFallback.red,
			mapVisual.backgroundFallback.green,
			mapVisual.backgroundFallback.blue,
			255
		);

		SDL_RenderClear(renderer_);

		if (mapVisual.backgroundTexture.has_value()) {
			SDL_Texture* backgroundTexture =
				assetManager_.texture(
					*mapVisual.backgroundTexture
				);
			if (backgroundTexture != nullptr) {
				const CanvasSize size = canvasSize(renderer_);
				const SDL_FRect destination{
					0.0f,
					0.0f,
					static_cast<float>(size.width),
					static_cast<float>(size.height)
				};
				SDL_SetTextureColorMod(
					backgroundTexture,
					180,
					180,
					180
				);
				SDL_RenderCopyF(
					renderer_,
					backgroundTexture,
					nullptr,
					&destination
				);
				SDL_SetTextureColorMod(
					backgroundTexture,
					255,
					255,
					255
				);
			}
		}

		for (const ObstacleSnapshot& obstacle :
			snapshot.obstacles) {
			drawRectangle(
				obstacle.bounds,
				12,
				14,
				24
			);

			bool rendered = false;
			if (mapVisual.obstacleTexture.has_value()) {
				SDL_Texture* obstacleTexture =
					assetManager_.texture(
						*mapVisual.obstacleTexture
					);

				if (obstacleTexture != nullptr) {
					const bool vertical =
						obstacle.bounds.h > obstacle.bounds.w;
					const SDL_FRect destination = vertical
						? SDL_FRect{
							obstacle.bounds.x +
								(obstacle.bounds.w - obstacle.bounds.h) /
								2.0f,
							obstacle.bounds.y +
								(obstacle.bounds.h - obstacle.bounds.w) /
								2.0f,
							obstacle.bounds.h,
							obstacle.bounds.w
						}
						: SDL_FRect{
							obstacle.bounds.x,
							obstacle.bounds.y,
							obstacle.bounds.w,
							obstacle.bounds.h
						};

					rendered = SDL_RenderCopyExF(
						renderer_,
						obstacleTexture,
						nullptr,
						&destination,
						vertical ? 90.0 : 0.0,
						nullptr,
						SDL_FLIP_NONE
					) == 0;
				}
			}

			if (!rendered) {
				drawRectangle(
					obstacle.bounds,
					mapVisual.obstacleFallback.red,
					mapVisual.obstacleFallback.green,
					mapVisual.obstacleFallback.blue
				);
			}

			SDL_SetRenderDrawColor(
				renderer_,
				mapVisual.obstacleFallback.red,
				mapVisual.obstacleFallback.green,
				mapVisual.obstacleFallback.blue,
				255
			);

			for (int inset = 0; inset < 3; ++inset) {
				const float insetValue =
					static_cast<float>(inset);
				const SDL_FRect outline{
					obstacle.bounds.x + insetValue,
					obstacle.bounds.y + insetValue,
					obstacle.bounds.w - insetValue * 2.0f,
					obstacle.bounds.h - insetValue * 2.0f
				};

				if (outline.w > 0.0f && outline.h > 0.0f) {
					SDL_RenderDrawRectF(
						renderer_,
						&outline
					);
				}
			}
		}

		// Extended-content melee telegraph. Only the windup phase draws
		// anything: the strike gets a short bright flash and the recovery
		// deliberately shows no warning, because the danger has passed. An
		// original-content or legacy run never leaves the pursuing phase, so
		// this block is skipped entirely and the old visuals are unchanged.
		const auto drawMeleeTelegraph =
			[](SDL_Renderer* renderer, const EnemySnapshot& enemy) {
				if (enemy.meleeAttackPhase != MeleeAttackPhase::Windup) {
					if (enemy.meleeAttackPhase != MeleeAttackPhase::Strike) {
						return;
					}
				}

				const float lockedLength = std::hypot(
					enemy.meleeLockedDirection.x,
					enemy.meleeLockedDirection.y);

				if (!std::isfinite(lockedLength) || lockedLength <= 0.0001f) {
					return; // No invented direction for a degenerate lock.
				}

				const float dirX = enemy.meleeLockedDirection.x / lockedLength;
				const float dirY = enemy.meleeLockedDirection.y / lockedLength;

				const Vec2 center{
					enemy.bounds.x + enemy.bounds.w * 0.5f,
					enemy.bounds.y + enemy.bounds.h * 0.5f};

				// The sector spans the same 120 degrees the strike accepts,
				// centered on the locked direction.
				constexpr float halfArcRadians =
					120.0f * 3.14159265358979323846f / 180.0f * 0.5f;
				constexpr int arcSegments = 14;
				constexpr float sectorRadius = 72.0f;

				const float facing = std::atan2(dirY, dirX);
				const float fill =
					enemy.meleeAttackPhase == MeleeAttackPhase::Strike
					? 1.0f
					: enemy.meleePhaseProgress;

				// The telegraph reddens as the windup completes, so the fill
				// reads as urgency rather than decoration.
				const Uint8 red = 235;
				const Uint8 green = static_cast<Uint8>(70.0f * fill);
				const Uint8 blue = static_cast<Uint8>(60.0f * fill);

				SDL_BlendMode previousBlend = SDL_BLENDMODE_NONE;
				SDL_GetRenderDrawBlendMode(renderer, &previousBlend);
				Uint8 previousRed = 0, previousGreen = 0, previousBlue = 0, previousAlpha = 0;
				SDL_GetRenderDrawColor(
					renderer, &previousRed, &previousGreen,
					&previousBlue, &previousAlpha);
				SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
				SDL_SetRenderDrawColor(renderer, red, green, blue, 70);

				// A filled wedge, drawn as a triangle fan. No texture and no
				// new asset is involved.
				for (int segment = 0; segment < arcSegments; ++segment) {
					const float firstAngle =
						facing - halfArcRadians +
						(2.0f * halfArcRadians) *
						(static_cast<float>(segment) /
							static_cast<float>(arcSegments));

					const float secondAngle =
						facing - halfArcRadians +
						(2.0f * halfArcRadians) *
						(static_cast<float>(segment + 1) /
							static_cast<float>(arcSegments));

					const std::array<SDL_Vertex, 3> vertices{{
						{ SDL_FPoint{ center.x, center.y },
						  SDL_Color{ red, green, blue, 46 }, { 0.0f, 0.0f } },
						{ SDL_FPoint{
							  center.x + std::cos(firstAngle) * sectorRadius,
							  center.y + std::sin(firstAngle) * sectorRadius },
						  SDL_Color{ red, green, blue, 70 }, { 0.0f, 0.0f } },
						{ SDL_FPoint{
							  center.x + std::cos(secondAngle) * sectorRadius,
							  center.y + std::sin(secondAngle) * sectorRadius },
						  SDL_Color{ red, green, blue, 70 }, { 0.0f, 0.0f } }
					}};
					SDL_RenderGeometry(
						renderer, nullptr, vertices.data(),
						static_cast<int>(vertices.size()), nullptr, 0);
				}

				// The outline is what makes the locked direction readable, so
				// it is stroked brighter than the fill.
				SDL_SetRenderDrawColor(renderer, 255, 90, 80, 210);
				SDL_FPoint outline[arcSegments + 2]{};
				outline[0] = SDL_FPoint{ center.x, center.y };
				for (int segment = 0; segment <= arcSegments; ++segment) {
					const float angle =
						facing - halfArcRadians +
						(2.0f * halfArcRadians) *
						(static_cast<float>(segment) /
							static_cast<float>(arcSegments));
					outline[segment + 1] = SDL_FPoint{
						center.x + std::cos(angle) * sectorRadius,
						center.y + std::sin(angle) * sectorRadius};
				}
				SDL_RenderDrawLinesF(
					renderer, outline,
					static_cast<int>(arcSegments + 2));

				if (enemy.meleeAttackPhase == MeleeAttackPhase::Strike) {
					// The swing itself is a brief bright feedback along the
					// locked direction. It is not a warning: the strike has
					// already been resolved on this frame.
					SDL_SetRenderDrawColor(renderer, 255, 220, 200, 235);
					SDL_RenderDrawLineF(
						renderer,
						center.x,
						center.y,
						center.x + dirX * (sectorRadius * 0.9f),
						center.y + dirY * (sectorRadius * 0.9f));
				}

				SDL_SetRenderDrawColor(
					renderer, previousRed, previousGreen,
					previousBlue, previousAlpha);
				SDL_SetRenderDrawBlendMode(renderer, previousBlend);
			};

		const auto drawShooterWarningRing =
			[](SDL_Renderer* renderer, const GameSnapshot& snap, const EnemySnapshot& enemy) {
				if (!enemy.alive ||
					enemy.kind != EnemyKind::Shooter ||
					!enemy.warningActive ||
					enemy.warningProgress <= 0.0f) {
					return;
				}

				if (!rogueliteContentVersionIsExtended(snap.ruleset, snap.rogueliteContentVersion)) {
					return;
				}

				const float progress = std::clamp(enemy.warningProgress, 0.0f, 1.0f);
				const Vec2 center{
					enemy.bounds.x + enemy.bounds.w * 0.5f,
					enemy.bounds.y + enemy.bounds.h * 0.5f
				};
				const float ringRadius = enemy.bounds.w * 0.5f + 6.0f;

				SDL_BlendMode previousBlend = SDL_BLENDMODE_NONE;
				SDL_GetRenderDrawBlendMode(renderer, &previousBlend);
				Uint8 previousRed = 0, previousGreen = 0, previousBlue = 0, previousAlpha = 0;
				SDL_GetRenderDrawColor(
					renderer, &previousRed, &previousGreen,
					&previousBlue, &previousAlpha);
				SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

				constexpr int totalSegments = 24;
				constexpr float twoPi = 6.28318530717958647692f;
				constexpr float startAngle = -1.57079632679489661923f;

				// Faint background circle track
				SDL_FPoint backgroundTrack[totalSegments + 1]{};
				for (int i = 0; i <= totalSegments; ++i) {
					const float angle = startAngle + twoPi * (static_cast<float>(i) / totalSegments);
					backgroundTrack[i] = SDL_FPoint{
						center.x + std::cos(angle) * ringRadius,
						center.y + std::sin(angle) * ringRadius
					};
				}
				SDL_SetRenderDrawColor(renderer, 255, 180, 50, 60);
				SDL_RenderDrawLinesF(renderer, backgroundTrack, totalSegments + 1);

				// Active progress arc whose stroke length reflects warningProgress
				const int activeSegments = std::max(1, static_cast<int>(std::ceil(totalSegments * progress)));
				constexpr int maxPoints = 26;
				SDL_FPoint arcPoints[maxPoints]{};
				const int pointCount = std::min(activeSegments + 1, maxPoints);
				for (int i = 0; i < pointCount; ++i) {
					const float frac = (static_cast<float>(i) / totalSegments);
					const float angle = startAngle + twoPi * std::min(progress, frac);
					arcPoints[i] = SDL_FPoint{
						center.x + std::cos(angle) * ringRadius,
						center.y + std::sin(angle) * ringRadius
					};
				}

				// Brightness and opacity increase as firing approaches
				const Uint8 brightness = static_cast<Uint8>(160.0f + 95.0f * progress);
				const Uint8 alpha = static_cast<Uint8>(140.0f + 115.0f * progress);
				SDL_SetRenderDrawColor(renderer, 255, brightness, 80, alpha);
				SDL_RenderDrawLinesF(renderer, arcPoints, pointCount);

				// Inner ring outline for readable stroke width
				const float innerRadius = ringRadius - 1.0f;
				SDL_FPoint innerArcPoints[maxPoints]{};
				for (int i = 0; i < pointCount; ++i) {
					const float frac = (static_cast<float>(i) / totalSegments);
					const float angle = startAngle + twoPi * std::min(progress, frac);
					innerArcPoints[i] = SDL_FPoint{
						center.x + std::cos(angle) * innerRadius,
						center.y + std::sin(angle) * innerRadius
					};
				}
				SDL_SetRenderDrawColor(renderer, 255, brightness, 120, alpha);
				SDL_RenderDrawLinesF(renderer, innerArcPoints, pointCount);

				SDL_SetRenderDrawColor(
					renderer, previousRed, previousGreen,
					previousBlue, previousAlpha);
				SDL_SetRenderDrawBlendMode(renderer, previousBlend);
			};

		// Extended-content reinforcement warnings. A marker is not an entity:
		// it is drawn beneath the enemies, has no collision and cannot be hit.
		// The fill and outline strengthen and the bar below fills over the
		// member's 1.0 s warning.
		if (rogueliteContentVersionIsExtended(
				snapshot.ruleset,
				snapshot.rogueliteContentVersion) &&
			!snapshot.reinforcements.markers.empty()) {

			SDL_BlendMode previousBlend = SDL_BLENDMODE_NONE;
			SDL_GetRenderDrawBlendMode(renderer_, &previousBlend);
			Uint8 previousRed = 0, previousGreen = 0, previousBlue = 0, previousAlpha = 0;
			SDL_GetRenderDrawColor(
				renderer_, &previousRed, &previousGreen,
				&previousBlue, &previousAlpha);
			SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);

			for (const ReinforcementMarkerSnapshot& marker :
				snapshot.reinforcements.markers) {

				const float progress =
					std::clamp(marker.progress, 0.0f, 1.0f);
				const SDL_FRect area{
					marker.bounds.x,
					marker.bounds.y,
					marker.bounds.w,
					marker.bounds.h
				};

				SDL_SetRenderDrawColor(
					renderer_, 190, 110, 255,
					static_cast<Uint8>(30.0f + 60.0f * progress));
				SDL_RenderFillRectF(renderer_, &area);

				SDL_SetRenderDrawColor(
					renderer_, 215, 150, 255,
					static_cast<Uint8>(120.0f + 135.0f * progress));
				SDL_RenderDrawRectF(renderer_, &area);
				SDL_RenderDrawLineF(
					renderer_,
					area.x, area.y,
					area.x + area.w, area.y + area.h);
				SDL_RenderDrawLineF(
					renderer_,
					area.x + area.w, area.y,
					area.x, area.y + area.h);

				const SDL_FRect track{
					area.x,
					area.y + area.h + 4.0f,
					area.w,
					4.0f
				};
				SDL_SetRenderDrawColor(renderer_, 70, 50, 90, 200);
				SDL_RenderFillRectF(renderer_, &track);

				const SDL_FRect fill{
					track.x,
					track.y,
					track.w * progress,
					track.h
				};
				SDL_SetRenderDrawColor(renderer_, 215, 150, 255, 255);
				SDL_RenderFillRectF(renderer_, &fill);
			}

			SDL_SetRenderDrawColor(
				renderer_, previousRed, previousGreen,
				previousBlue, previousAlpha);
			SDL_SetRenderDrawBlendMode(renderer_, previousBlend);
		}

		drawBossTelegraphs(renderer_, snapshot);
		for (const EnemySnapshot& enemy :
			snapshot.enemies) {

			drawMeleeTelegraph(renderer_, enemy);
			drawShooterWarningRing(renderer_, snapshot, enemy);

			// Extended-content Lancer: player-centre danger region, render-only
			// dash afterimages, the upright gold sprite fitted to its real body,
			// recovery feedback and a health bar. Only extended runs spawn
			// Lancers, so every other enemy keeps the drawing below.
			if (enemy.kind == EnemyKind::Boss && usesExtendedVisuals(snapshot)) {
				drawBossBody(renderer_, assetManager_.texture(TextureId::EnemyBoss), enemy,
					snapshot.bossEncounter, bossVisuals_);
				continue;
			}
			if (enemy.kind == EnemyKind::Lancer) {
				SDL_Texture* lancerTexture =
					assetManager_.texture(TextureId::EnemyLancer);
				drawLancerDangerRegion(renderer_, enemy);
				if (const LancerAfterimageTracker::Trail* trail =
					lancerAfterimages_.trailFor(enemy.id)) {
					drawLancerAfterimages(renderer_, lancerTexture, *trail);
				}
				drawLancerBody(
					renderer_,
					lancerTexture,
					enemy.bounds,
					VisualColor{ 255, 255, 255 },
					255);
				drawLancerRecoveryFeedback(renderer_, enemy);
				drawLancerHealthBar(renderer_, enemy);
				continue;
			}

			const bool isShooter =
				enemy.kind == EnemyKind::Shooter;

			const Uint8 shooterGreen =
				enemy.warningActive
				? static_cast<Uint8>(
					150.0f +
					105.0f * enemy.warningProgress
					)
				: 150;

			drawTextureOrRectangle(
				isShooter
				? TextureId::EnemyShooter
				: TextureId::EnemyChaser,
				enemy.bounds,
				isShooter ? 255 : 220,
				isShooter ? shooterGreen : 60,
				isShooter ? 40 : 70,
				255,
				255,
				enemy.warningActive ? 160 : 255
			);
		}

		drawTextureOrRectangle(
			TextureId::Player,
			snapshot.player.bounds,
			snapshot.player.invulnerable ? 255 : 0,
			snapshot.player.invulnerable ? 255 : 220,
			255,
			255,
			255,
			snapshot.player.invulnerable ? 150 : 255
		);

		for (const ProjectileSnapshot& projectile :
			snapshot.projectiles) {

			const bool isEnemyProjectile =
				projectile.faction ==
					ProjectileFaction::Enemy;

			if (!isEnemyProjectile && projectile.piercing &&
				std::hypot(projectile.direction.x, projectile.direction.y) > 0.0001f) {
				drawPiercingProjectile(renderer_, projectile);
				continue;
			}

			// Extended-v2 core projectiles. Only the drawing changes: the
			// projectile's bounds, velocity and damage are untouched, and
			// enemy projectiles never reach these branches.
			const ProjectileVisualStyle style =
				selectProjectileStyle(snapshot, projectile);
			if (style == ProjectileVisualStyle::FocusNeedle) {
				drawFocusNeedle(
					renderer_,
					buildFocusNeedle(
						projectileFrame(projectile),
						decorationScale(projectile.bounds)));
				continue;
			}
			if (style == ProjectileVisualStyle::ArcPlasma) {
				drawArcPlasma(
					renderer_,
					buildArcPlasma(
						projectileFrame(projectile),
						decorationScale(projectile.bounds)));
				continue;
			}

			drawTextureOrRectangle(
				isEnemyProjectile
				? TextureId::EnemyProjectile
				: TextureId::PlayerProjectile,
				projectile.bounds,
				isEnemyProjectile ? 255 : 255,
				isEnemyProjectile ? 70 : 220,
				isEnemyProjectile ? 180 : 80,
				255,
				255,
				255
			);
		}

		const Vec2 playerCenter{
			snapshot.player.bounds.x +
			snapshot.player.bounds.w / 2.0f,
			snapshot.player.bounds.y +
			snapshot.player.bounds.h / 2.0f
		};

		Vec2 aimDirection{
			snapshot.aimPosition.x -
			playerCenter.x,
			snapshot.aimPosition.y -
			playerCenter.y
		};

		const float aimLength =
			std::sqrt(
				aimDirection.x * aimDirection.x +
				aimDirection.y * aimDirection.y
			);

		const bool extendedVisuals = usesExtendedVisuals(snapshot);

		// Extended v2 replaces the pink direction line with a faint marker
		// beyond the player's body (the reticle is drawn last, on top), and
		// only during actual Playing. Legacy and Original keep the line.
		if (extendedVisuals) {
			if (shouldDrawAimingIndicators(snapshot)) {
				drawDirectionMarker(
					renderer_,
					buildDirectionMarker(
						snapshot.player.bounds,
						snapshot.aimPosition));
			}
		}
		else if (aimLength > 0.0f) {
			aimDirection.x /= aimLength;
			aimDirection.y /= aimLength;

			constexpr float lineLength = 60.0f;

			SDL_SetRenderDrawColor(
				renderer_,
				255,
				80,
				160,
				255
			);

			SDL_RenderDrawLineF(
				renderer_,
				playerCenter.x,
				playerCenter.y,
				playerCenter.x +
				aimDirection.x * lineLength,
				playerCenter.y +
				aimDirection.y * lineLength
			);
		}

		drawBossProjectiles(renderer_, snapshot, bossVisuals_);
		presentationEffects_.render(
			renderer_,
			textRenderer_
		);

		renderHud(snapshot);
		const auto& boss = snapshot.bossEncounter;
		if (boss.phase != BossEncounterPhase::Inactive && usesExtendedVisuals(snapshot)) {
			std::string bossTitle = boss.rageTriggered ? "BASTION — ENRAGED" : "BASTION";
			if (boss.phase == BossEncounterPhase::Marker) bossTitle = "BASTION — DEPLOYING";
			else if (boss.phase == BossEncounterPhase::Emerging) bossTitle = "BASTION — EMERGING";
			else if (boss.phase == BossEncounterPhase::Roar) bossTitle = "BASTION — RAGE TRANSITION";
			else if (boss.phase == BossEncounterPhase::Rally) bossTitle = "BASTION — RALLY WARNING";
			else if (boss.phase == BossEncounterPhase::Defeated) bossTitle = "BASTION DEFEATED — CLEAR MINIONS";
			textRenderer_.drawCentered(renderer_, bossTitle,
				TextStyle::Body, canvasSize(renderer_).width / 2, 66, SDL_Color{255,180,125,255});
			if (boss.maximumHealth > 0 && boss.bossId != invalidEntityId) {
				SDL_BlendMode blend; Uint8 r,g,b,a;
				SDL_GetRenderDrawBlendMode(renderer_, &blend); SDL_GetRenderDrawColor(renderer_, &r,&g,&b,&a);
				const SDL_FRect track{static_cast<float>(canvasSize(renderer_).width / 2 - 180), 85, 360, 7};
				SDL_SetRenderDrawColor(renderer_, 45,25,28,255); SDL_RenderFillRectF(renderer_, &track);
				SDL_FRect fill = track; fill.w *= std::clamp(static_cast<float>(boss.health) / boss.maximumHealth, 0.0f, 1.0f);
				SDL_SetRenderDrawColor(renderer_, 230,70,50,255); SDL_RenderFillRectF(renderer_, &fill);
				SDL_SetRenderDrawColor(renderer_,r,g,b,a); SDL_SetRenderDrawBlendMode(renderer_,blend);
			}
			if (boss.degraded) textRenderer_.drawCentered(renderer_,
				"BOSS SUMMONS LOST: " + std::to_string(boss.forfeited), TextStyle::Body,
				canvasSize(renderer_).width / 2, 104, SDL_Color{255,155,65,255});
			if (boss.pending > 0) textRenderer_.drawCentered(renderer_,
				"PENDING SUMMONS: " + std::to_string(boss.pending), TextStyle::Body,
				canvasSize(renderer_).width / 2, 121, SDL_Color{245,150,95,255});
		}

		if (snapshot.state == GameState::UpgradeSelection) {
			renderUpgradeOverlay(snapshot);
		}
		else if (snapshot.state != GameState::Playing) {
			renderStateOverlay(snapshot);
		}

		// Mouse-position reticle, on top of everything, at the logical aim
		// position the input layer already supplies. No snapping and no
		// spread or damage prediction.
		if (shouldDrawAimingIndicators(snapshot)) {
			drawReticle(
				renderer_,
				buildReticle(
					snapshot.aimPosition,
					RogueliteVisualStyle::reticleRadius));
		}

		SDL_RenderPresent(renderer_);
		lastRenderedState_ = snapshot.state;
	}

}//namespace neon::sdl
