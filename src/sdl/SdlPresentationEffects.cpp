#include "sdl/SdlPresentationEffects.h"

#include <SDL.h>

#include <algorithm>
#include <string>

#include "sdl/SdlTextRenderer.h"

namespace neon::sdl {

	void SdlPresentationEffects::reset() {
		playerFlashRemaining_ = 0.0f;
		effects_.clear();
	}

	void SdlPresentationEffects::update(
		float frameDt,
		const std::vector<PresentationEvent>& events) {
		update(frameDt, events, PresentationVisualContext{});
	}

	void SdlPresentationEffects::update(
		float frameDt,
		const std::vector<PresentationEvent>& events,
		const PresentationVisualContext& context) {

		const float dt = std::max(0.0f, frameDt);
		playerFlashRemaining_ =
			std::max(0.0f, playerFlashRemaining_ - dt);

		for (TimedEffect& effect : effects_) {
			// Extended-v2 discharge links freeze while the game is paused.
			// Every other effect keeps its original timing.
			if (effect.extendedArc && context.paused) {
				continue;
			}
			effect.remaining =
				std::max(0.0f, effect.remaining - dt);
		}

		effects_.erase(
			std::remove_if(
				effects_.begin(),
				effects_.end(),
				[](const TimedEffect& effect) {
					return effect.remaining <= 0.0f;
				}
			),
			effects_.end()
		);

		for (const PresentationEvent& event : events) {
			switch (event.type) {
			case PresentationEventType::PlayerDamaged:
				playerFlashRemaining_ =
					std::max(playerFlashRemaining_, 0.12f);
				break;

			case PresentationEventType::EnemyDamaged:
			case PresentationEventType::ProjectileHit:
				if (effects_.size() < maximumEffects) {
					effects_.push_back(
						TimedEffect{
							event.type,
							event.position,
							event.value,
							0.10f,
							0.10f
						}
					);
				}
				break;

			case PresentationEventType::EnemyDied:
				if (effects_.size() < maximumEffects) {
					effects_.push_back(
						TimedEffect{
							event.type,
							event.position,
							event.value,
							0.60f,
							0.60f
						}
					);
				}
				break;

			case PresentationEventType::ArcDischarged:
				if (context.extendedVisuals) {
					// One accepted secondary target is one event and one
					// link: from this event's position to its endPosition,
					// never a guessed or extra connection. Without a valid
					// end point nothing is drawn.
					if (!event.hasEndPosition ||
						effects_.size() >= maximumEffects) {
						break;
					}
					static const std::vector<ObstacleSnapshot> noObstacles{};
					TimedEffect effect{};
					effect.type = event.type;
					effect.position = event.position;
					effect.value = event.value;
					effect.endPosition = event.endPosition;
					effect.hasEndPosition = true;
					effect.extendedArc = true;
					effect.bolt = buildLightningBolt(
						event.position,
						event.endPosition,
						lightningSeed(event),
						context.obstacles != nullptr
							? *context.obstacles
							: noObstacles);
					if (effect.bolt.pointCount < 2) {
						break;
					}
					effect.remaining =
						RogueliteVisualStyle::lightningLifetime;
					effect.duration =
						RogueliteVisualStyle::lightningLifetime;
					effects_.push_back(effect);
					break;
				}

				// The link is visible for roughly a tenth of a second and
				// always needs both endpoints from the event itself.
				if (effects_.size() < maximumEffects) {
					TimedEffect effect{};
					effect.type = event.type;
					effect.position = event.position;
					effect.value = event.value;
					effect.remaining = 0.10f;
					effect.duration = 0.10f;
					effect.endPosition = event.endPosition;
					effect.hasEndPosition =
						event.hasEndPosition;
					effects_.push_back(effect);
				}
				break;

			case PresentationEventType::None:
			case PresentationEventType::PlayerShot:
			case PresentationEventType::EnemyShot:
			case PresentationEventType::ReloadStarted:
			case PresentationEventType::ReloadCompleted:
			case PresentationEventType::WaveStarted:
			case PresentationEventType::UpgradeSelected:
			case PresentationEventType::CoreOffered:
			case PresentationEventType::CoreSelected:
			case PresentationEventType::StrengtheningOffered:
			case PresentationEventType::StrengtheningSelected:
			case PresentationEventType::Victory:
			case PresentationEventType::GameOver:
				break;
			}
		}
	}

	void SdlPresentationEffects::render(
		SDL_Renderer* renderer,
		const SdlTextRenderer& textRenderer) const {

		if (renderer == nullptr) {
			return;
		}

		SDL_BlendMode previousBlendMode =
			SDL_BLENDMODE_NONE;
		SDL_GetRenderDrawBlendMode(
			renderer,
			&previousBlendMode
		);
		SDL_SetRenderDrawBlendMode(
			renderer,
			SDL_BLENDMODE_BLEND
		);

		if (playerFlashRemaining_ > 0.0f) {
			const Uint8 alpha = static_cast<Uint8>(
				std::clamp(
					playerFlashRemaining_ / 0.12f * 110.0f,
					0.0f,
					110.0f
				)
			);

			int outputWidth = 0;
			int outputHeight = 0;
			if (SDL_GetRendererOutputSize(
				renderer,
				&outputWidth,
				&outputHeight) == 0) {

				const SDL_Rect screen{
					0,
					0,
					outputWidth,
					outputHeight
				};
				SDL_SetRenderDrawColor(
					renderer,
					255,
					40,
					60,
					alpha
				);
				SDL_RenderFillRect(renderer, &screen);
			}
		}

		for (const TimedEffect& effect : effects_) {
			const float progress =
				effect.duration > 0.0f
				? effect.remaining / effect.duration
				: 0.0f;

			if (effect.type == PresentationEventType::EnemyDied) {
				if (effect.value > 0 && textRenderer.ready()) {
					const SDL_Color color{
						255,
						230,
						90,
						static_cast<Uint8>(
							std::clamp(progress, 0.0f, 1.0f) * 255.0f
						)
					};
					textRenderer.drawCentered(
						renderer,
						"+" + std::to_string(effect.value),
						TextStyle::Body,
						static_cast<int>(effect.position.x),
						static_cast<int>(effect.position.y - 18.0f),
						color
					);
				}
				continue;
			}

			const float radius =
				8.0f + (1.0f - std::clamp(progress, 0.0f, 1.0f)) * 12.0f;
			const SDL_FRect ring{
				effect.position.x - radius,
				effect.position.y - radius,
				radius * 2.0f,
				radius * 2.0f
			};

			if (effect.extendedArc) {
				drawLightningBolt(
					renderer,
					effect.bolt,
					extendedArcIntensity(effect));
				continue;
			}

			if (effect.type ==
				PresentationEventType::ArcDischarged) {
				if (effect.hasEndPosition) {
					const Uint8 alpha =
						static_cast<Uint8>(
							std::clamp(
								progress,
								0.0f,
								1.0f
							) * 230.0f
						);
					SDL_SetRenderDrawColor(
						renderer,
						150,
						235,
						255,
						alpha
					);
					SDL_RenderDrawLineF(
						renderer,
						effect.position.x,
						effect.position.y,
						effect.endPosition.x,
						effect.endPosition.y
					);

					const SDL_FRect arcRing{
						effect.endPosition.x - radius,
						effect.endPosition.y - radius,
						radius * 2.0f,
						radius * 2.0f
					};
					SDL_RenderDrawRectF(renderer, &arcRing);
				}
				continue;
			}

			if (effect.type == PresentationEventType::EnemyDamaged) {
				SDL_SetRenderDrawColor(
					renderer,
					255,
					255,
					255,
					180
				);
			}
			else {
				SDL_SetRenderDrawColor(
					renderer,
					80,
					220,
					255,
					180
				);
			}

			SDL_RenderDrawRectF(renderer, &ring);
		}

		SDL_SetRenderDrawBlendMode(
			renderer,
			previousBlendMode
		);
	}

	float SdlPresentationEffects::extendedArcIntensity(
		const TimedEffect& effect) noexcept {
		if (effect.duration <= 0.0f) {
			return 0.0f;
		}
		// Fast fade: quadratic in the remaining fraction.
		const float fraction =
			std::clamp(effect.remaining / effect.duration, 0.0f, 1.0f);
		return fraction * fraction;
	}

	std::size_t SdlPresentationEffects::effectCount() const noexcept {
		return effects_.size();
	}

	std::vector<ExtendedArcLinkView>
		SdlPresentationEffects::extendedArcLinks() const {
		std::vector<ExtendedArcLinkView> links{};
		for (const TimedEffect& effect : effects_) {
			if (!effect.extendedArc) {
				continue;
			}
			ExtendedArcLinkView view{};
			view.bolt = effect.bolt;
			view.remaining = effect.remaining;
			view.duration = effect.duration;
			view.intensity = extendedArcIntensity(effect);
			links.push_back(view);
		}
		return links;
	}

}//namespace neon::sdl
