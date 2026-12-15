#include "sdl/RogueliteVisuals.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "core/LineOfSight.h"
#include "core/Obstacle.h"
#include "core/RogueliteContentVersion.h"
#include "core/SweptAabb.h"

namespace neon::sdl {

	namespace {

		constexpr float pi = 3.14159265358979323846f;

		bool finite(float value) noexcept {
			return std::isfinite(value);
		}

		bool finite(Vec2 value) noexcept {
			return std::isfinite(value.x) && std::isfinite(value.y);
		}

		// Point at `along` units forward and `across` units to the left of
		// the frame's centre.
		Vec2 local(
			Vec2 center,
			Vec2 forward,
			float along,
			float across) noexcept {
			return Vec2{
				center.x + forward.x * along - forward.y * across,
				center.y + forward.y * along + forward.x * across
			};
		}

		// Small, well-mixed 32-bit integer hash (lowbias32).
		std::uint32_t mix(std::uint32_t value) noexcept {
			value ^= value >> 16u;
			value *= 0x7FEB352Du;
			value ^= value >> 15u;
			value *= 0x846CA68Bu;
			value ^= value >> 16u;
			return value;
		}

		// Deterministic value in [-1, 1] for decoration index `index`.
		float signedUnit(std::uint32_t seed, std::uint32_t index) noexcept {
			const std::uint32_t hashed =
				mix(seed ^ mix(index * 0x9E3779B9u + 0x7F4A7C15u));
			const double unit =
				static_cast<double>(hashed) /
				static_cast<double>(std::numeric_limits<std::uint32_t>::max());
			return static_cast<float>(unit * 2.0 - 1.0);
		}

		void fnvBytes(
			std::uint32_t& hash,
			const void* data,
			std::size_t size) noexcept {
			const unsigned char* bytes =
				static_cast<const unsigned char*>(data);
			for (std::size_t index = 0; index < size; ++index) {
				hash ^= bytes[index];
				hash *= 16777619u;
			}
		}

		template <typename Value>
		void fnvValue(std::uint32_t& hash, const Value& value) noexcept {
			fnvBytes(hash, &value, sizeof(Value));
		}

		void fnvFloat(std::uint32_t& hash, float value) noexcept {
			std::uint32_t bits = 0;
			std::memcpy(&bits, &value, sizeof(bits));
			fnvValue(hash, bits);
		}

		// True when any segment of the polyline, shifted by `offset`, touches
		// an obstacle grown by `clearance`.
		bool pathCrossesObstacle(
			const std::array<Vec2, 8>& points,
			int pointCount,
			const std::vector<ObstacleSnapshot>& obstacles,
			float clearance,
			Vec2 offset = Vec2{}) noexcept {
			for (int index = 1; index < pointCount; ++index) {
				const Vec2 from = points[static_cast<std::size_t>(index - 1)];
				const Vec2 to = points[static_cast<std::size_t>(index)];
				if (segmentTouchesObstacles(
					Vec2{ from.x + offset.x, from.y + offset.y },
					Vec2{ to.x + offset.x, to.y + offset.y },
					obstacles,
					clearance)) {
					return true;
				}
			}
			return false;
		}

		SDL_Color sdlColor(VisualColor color, std::uint8_t alpha) noexcept {
			return SDL_Color{ color.r, color.g, color.b, alpha };
		}

		std::uint8_t alphaOf(float value) noexcept {
			return static_cast<std::uint8_t>(
				std::clamp(value, 0.0f, 255.0f));
		}

		// Saves blend mode and draw colour, switches to alpha blending, and
		// restores both on scope exit.
		class RenderStateGuard {
		public:
			explicit RenderStateGuard(SDL_Renderer* renderer)
				: renderer_(renderer) {
				SDL_GetRenderDrawBlendMode(renderer_, &blend_);
				SDL_GetRenderDrawColor(
					renderer_, &red_, &green_, &blue_, &alpha_);
				SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
			}

			~RenderStateGuard() {
				SDL_SetRenderDrawColor(renderer_, red_, green_, blue_, alpha_);
				SDL_SetRenderDrawBlendMode(renderer_, blend_);
			}

			RenderStateGuard(const RenderStateGuard&) = delete;
			RenderStateGuard& operator=(const RenderStateGuard&) = delete;

		private:
			SDL_Renderer* renderer_;
			SDL_BlendMode blend_ = SDL_BLENDMODE_NONE;
			Uint8 red_ = 0;
			Uint8 green_ = 0;
			Uint8 blue_ = 0;
			Uint8 alpha_ = 0;
		};

		SDL_Vertex vertex(Vec2 point, SDL_Color color) noexcept {
			return SDL_Vertex{
				SDL_FPoint{ point.x, point.y },
				color,
				SDL_FPoint{ 0.0f, 0.0f }
			};
		}

		// Convex polygon as a triangle fan around its first point.
		template <std::size_t Count>
		bool fillConvex(
			SDL_Renderer* renderer,
			const std::array<Vec2, Count>& points,
			SDL_Color color) {
			std::array<SDL_Vertex, Count> vertices{};
			for (std::size_t index = 0; index < Count; ++index) {
				vertices[index] = vertex(points[index], color);
			}
			std::array<int, (Count - 2) * 3> indices{};
			for (std::size_t index = 0; index + 2 < Count; ++index) {
				indices[index * 3] = 0;
				indices[index * 3 + 1] = static_cast<int>(index + 1);
				indices[index * 3 + 2] = static_cast<int>(index + 2);
			}
			return SDL_RenderGeometry(
				renderer, nullptr,
				vertices.data(), static_cast<int>(vertices.size()),
				indices.data(), static_cast<int>(indices.size())) == 0;
		}

		// Ellipse oriented along `forward`, as a 16-segment fan.
		bool fillEllipse(
			SDL_Renderer* renderer,
			Vec2 center,
			Vec2 forward,
			Vec2 radii,
			SDL_Color color) {
			constexpr int segments = 16;
			std::array<SDL_Vertex, segments + 1> vertices{};
			vertices[0] = vertex(center, color);
			for (int index = 0; index < segments; ++index) {
				const float angle =
					2.0f * pi * static_cast<float>(index) /
					static_cast<float>(segments);
				vertices[static_cast<std::size_t>(index + 1)] = vertex(
					local(center, forward,
						std::cos(angle) * radii.x,
						std::sin(angle) * radii.y),
					color);
			}
			std::array<int, segments * 3> indices{};
			for (int index = 0; index < segments; ++index) {
				indices[static_cast<std::size_t>(index * 3)] = 0;
				indices[static_cast<std::size_t>(index * 3 + 1)] = index + 1;
				indices[static_cast<std::size_t>(index * 3 + 2)] =
					(index + 1) % segments + 1;
			}
			return SDL_RenderGeometry(
				renderer, nullptr,
				vertices.data(), static_cast<int>(vertices.size()),
				indices.data(), static_cast<int>(indices.size())) == 0;
		}

		void drawPolyline(
			SDL_Renderer* renderer,
			const Vec2* points,
			int count,
			Vec2 offset,
			SDL_Color color) {
			if (count < 2) {
				return;
			}
			std::array<SDL_FPoint, 8> line{};
			const int used = std::min(count, static_cast<int>(line.size()));
			for (int index = 0; index < used; ++index) {
				line[static_cast<std::size_t>(index)] = SDL_FPoint{
					points[index].x + offset.x,
					points[index].y + offset.y
				};
			}
			SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
			SDL_RenderDrawLinesF(renderer, line.data(), used);
		}

	}//namespace

	bool usesExtendedVisuals(const GameSnapshot& snapshot) noexcept {
		return rogueliteContentVersionIsExtended(
			snapshot.ruleset,
			snapshot.rogueliteContentVersion);
	}

	ProjectileVisualStyle selectProjectileStyle(
		const GameSnapshot& snapshot,
		const ProjectileSnapshot& projectile) noexcept {

		if (projectile.faction == ProjectileFaction::Enemy) {
			return ProjectileVisualStyle::EnemyDefault;
		}

		// The existing piercing gate, kept exactly as it was in every content
		// version.
		if (projectile.piercing &&
			std::hypot(projectile.direction.x, projectile.direction.y) >
				0.0001f) {
			return ProjectileVisualStyle::Piercing;
		}

		if (!usesExtendedVisuals(snapshot) ||
			!projectileFrame(projectile).validCenter) {
			return ProjectileVisualStyle::PlayerDefault;
		}

		if (snapshot.selectedCore == RogueliteCoreType::FocusFire &&
			snapshot.rogueliteStats.focusFire.enabled) {
			return ProjectileVisualStyle::FocusNeedle;
		}

		if (snapshot.selectedCore == RogueliteCoreType::ArcLink &&
			snapshot.rogueliteStats.arcLink.enabled) {
			return ProjectileVisualStyle::ArcPlasma;
		}

		return ProjectileVisualStyle::PlayerDefault;
	}

	ProjectileFrame projectileFrame(
		const ProjectileSnapshot& projectile) noexcept {

		ProjectileFrame frame{};
		const Rect& bounds = projectile.bounds;
		frame.validCenter =
			finite(bounds.x) && finite(bounds.y) &&
			finite(bounds.w) && finite(bounds.h) &&
			bounds.w > 0.0f && bounds.h > 0.0f;
		if (frame.validCenter) {
			frame.center = Vec2{
				bounds.x + bounds.w * 0.5f,
				bounds.y + bounds.h * 0.5f
			};
		}

		const Vec2 direction = projectile.direction;
		const float length = std::hypot(direction.x, direction.y);
		frame.validDirection =
			finite(direction) && finite(length) && length > 0.0001f;
		if (frame.validDirection) {
			frame.forward = Vec2{
				direction.x / length,
				direction.y / length
			};
		}
		return frame;
	}

	float decorationScale(const Rect& bounds) noexcept {
		if (!finite(bounds.w) || !finite(bounds.h) ||
			bounds.w <= 0.0f || bounds.h <= 0.0f) {
			return 0.0f;
		}
		return std::clamp(
			std::min(bounds.w, bounds.h) /
				RogueliteVisualStyle::referenceProjectileSize,
			RogueliteVisualStyle::minimumScale,
			RogueliteVisualStyle::maximumScale);
	}

	FocusNeedleGeometry buildFocusNeedle(
		const ProjectileFrame& frame,
		float scale) noexcept {

		FocusNeedleGeometry geometry{};
		const float s = scale > 0.0f && finite(scale) ? scale : 1.0f;
		const Vec2 c = frame.center;

		if (!frame.validDirection) {
			// Visible, direction-free fallback: a small diamond.
			const float r = 2.5f * s;
			const float inner = 1.4f * s;
			geometry.fallback = true;
			geometry.head = { {
				Vec2{ c.x + r, c.y }, Vec2{ c.x, c.y + r },
				Vec2{ c.x - r, c.y }, Vec2{ c.x, c.y - r },
				Vec2{ c.x + r, c.y } } };
			geometry.core = { {
				Vec2{ c.x + inner, c.y }, Vec2{ c.x, c.y + inner },
				Vec2{ c.x - inner, c.y }, Vec2{ c.x, c.y - inner },
				Vec2{ c.x + inner, c.y } } };
			geometry.trail = { { c, c, c } };
			return geometry;
		}

		const Vec2 f = frame.forward;
		const float halfLength = RogueliteVisualStyle::focusHeadLength * 0.5f;
		const float halfWidth = RogueliteVisualStyle::focusHeadWidth * 0.5f;
		const float backHalfWidth = halfWidth * 0.5f;

		geometry.head = { {
			local(c, f, halfLength * s, 0.0f),
			local(c, f, 1.0f * s, halfWidth * s),
			local(c, f, -halfLength * s, backHalfWidth * s),
			local(c, f, -halfLength * s, -backHalfWidth * s),
			local(c, f, 1.0f * s, -halfWidth * s) } };

		geometry.core = { {
			local(c, f, (halfLength - 1.0f) * s, 0.0f),
			local(c, f, 1.0f * s, halfWidth * 0.5f * s),
			local(c, f, -(halfLength - 2.0f) * s, backHalfWidth * 0.45f * s),
			local(c, f, -(halfLength - 2.0f) * s, -backHalfWidth * 0.45f * s),
			local(c, f, 1.0f * s, -halfWidth * 0.5f * s) } };

		geometry.trail = { {
			local(c, f, -halfLength * s, backHalfWidth * s),
			local(c, f, -halfLength * s, -backHalfWidth * s),
			local(c, f,
				-(halfLength + RogueliteVisualStyle::focusTrailLength) * s,
				0.0f) } };
		return geometry;
	}

	ArcPlasmaGeometry buildArcPlasma(
		const ProjectileFrame& frame,
		float scale) noexcept {

		ArcPlasmaGeometry geometry{};
		const float s = scale > 0.0f && finite(scale) ? scale : 1.0f;
		geometry.center = frame.center;
		geometry.forward = frame.validDirection
			? frame.forward
			: Vec2{ 1.0f, 0.0f };
		geometry.bodyRadii = Vec2{
			RogueliteVisualStyle::arcBodyWidth * 0.5f * s,
			RogueliteVisualStyle::arcBodyHeight * 0.5f * s };
		geometry.haloRadii = Vec2{
			RogueliteVisualStyle::arcHaloWidth * 0.5f * s,
			RogueliteVisualStyle::arcHaloHeight * 0.5f * s };
		geometry.coreRadii = Vec2{
			RogueliteVisualStyle::arcCoreWidth * 0.5f * s,
			RogueliteVisualStyle::arcCoreHeight * 0.5f * s };

		geometry.hasTail = frame.validDirection;
		if (geometry.hasTail) {
			// A fixed angular pattern, the same for every bullet and every
			// frame, always behind the body.
			const float back = RogueliteVisualStyle::arcBodyWidth * 0.5f;
			const float step = RogueliteVisualStyle::arcTailLength / 4.0f;
			const std::array<float, 5> across{ { 0.0f, 2.0f, -2.0f, 1.5f, 0.0f } };
			for (std::size_t index = 0; index < across.size(); ++index) {
				geometry.tail[index] = local(
					geometry.center,
					geometry.forward,
					-(back + step * static_cast<float>(index)) * s,
					across[index] * s);
			}
		}
		return geometry;
	}

	std::uint32_t lightningSeed(const PresentationEvent& event) noexcept {
		std::uint32_t hash = 2166136261u;
		fnvValue(hash, event.tick);
		fnvValue(hash, static_cast<int>(event.type));
		fnvValue(hash, event.sourceId);
		fnvValue(hash, event.targetId);
		fnvValue(hash, event.value);
		fnvFloat(hash, event.position.x);
		fnvFloat(hash, event.position.y);
		fnvFloat(hash, event.endPosition.x);
		fnvFloat(hash, event.endPosition.y);
		return hash;
	}

	LightningBolt buildLightningBolt(
		Vec2 start,
		Vec2 end,
		std::uint32_t seed,
		const std::vector<ObstacleSnapshot>& obstacles) noexcept {

		LightningBolt bolt{};
		if (!finite(start) || !finite(end)) {
			return bolt;
		}

		// The event's own straight segment must itself be clear. If it is
		// not, the link is invalid and suppressed rather than drawn through
		// a wall.
		if (segmentTouchesObstacles(start, end, obstacles, 0.0f)) {
			return bolt;
		}

		const float dx = end.x - start.x;
		const float dy = end.y - start.y;
		const float length = std::hypot(dx, dy);

		// Glow passes and sparks are validated once, here, against the
		// actual obstacles, and stored for every later frame.
		const auto finishDecorations = [&bolt, &obstacles, seed, dx, dy, length]() {
			const std::array<Vec2, LightningBolt::glowPassCount> offsets{ {
				Vec2{ RogueliteVisualStyle::lightningGlowOffset, 0.0f },
				Vec2{ -RogueliteVisualStyle::lightningGlowOffset, 0.0f },
				Vec2{ 0.0f, RogueliteVisualStyle::lightningGlowOffset },
				Vec2{ 0.0f, -RogueliteVisualStyle::lightningGlowOffset } } };
			for (std::size_t pass = 0; pass < offsets.size(); ++pass) {
				bolt.glowOffsets[pass] = offsets[pass];
				bolt.glowVisible[pass] = !pathCrossesObstacle(
					bolt.points, bolt.pointCount, obstacles, 0.0f, offsets[pass]);
			}

			const float baseAngle = length > 0.0f ? std::atan2(dy, dx) : 0.0f;
			const Vec2 origin = bolt.points[0];
			const Vec2 tip =
				bolt.points[static_cast<std::size_t>(bolt.pointCount - 1)];
			for (std::size_t index = 0; index < 4; ++index) {
				const float quarter = pi * 0.5f * static_cast<float>(index);
				const float originAngle = baseAngle + quarter +
					0.5f * signedUnit(seed, 20u + static_cast<std::uint32_t>(index));
				const float tipAngle = baseAngle + pi + quarter +
					0.5f * signedUnit(seed, 30u + static_cast<std::uint32_t>(index));
				const float sparkLength = RogueliteVisualStyle::lightningSparkLength;

				bolt.sparkStarts[index] = origin;
				bolt.sparkEnds[index] = Vec2{
					origin.x + std::cos(originAngle) * sparkLength,
					origin.y + std::sin(originAngle) * sparkLength };
				bolt.sparkStarts[index + 4] = tip;
				bolt.sparkEnds[index + 4] = Vec2{
					tip.x + std::cos(tipAngle) * sparkLength,
					tip.y + std::sin(tipAngle) * sparkLength };
			}
			for (std::size_t index = 0; index < bolt.sparkEnds.size(); ++index) {
				bolt.sparkVisible[index] = !segmentTouchesObstacles(
					bolt.sparkStarts[index], bolt.sparkEnds[index], obstacles, 0.0f);
			}
		};

		const auto straight = [&bolt, start, end]() {
			bolt.points[0] = start;
			bolt.points[1] = end;
			bolt.pointCount = 2;
			bolt.decorated = false;
		};

		if (!finite(length) || length < 1.0f) {
			straight();
			finishDecorations();
			return bolt;
		}

		const Vec2 normal{ -dy / length, dx / length };
		const int interior = RogueliteVisualStyle::lightningInteriorPoints;
		const float maximum = std::min(
			RogueliteVisualStyle::lightningMaximumDeviation,
			length * 0.25f);

		std::array<float, 6> offsets{};
		for (std::size_t index = 0; index < offsets.size(); ++index) {
			offsets[index] = signedUnit(seed, static_cast<std::uint32_t>(index));
		}

		float deviation = maximum;
		for (int attempt = 0;
			attempt <= RogueliteVisualStyle::lightningHalvingAttempts;
			++attempt) {

			std::array<Vec2, 8> candidate{};
			candidate[0] = start;
			candidate[static_cast<std::size_t>(interior + 1)] = end;
			for (int index = 1; index <= interior; ++index) {
				const float t = static_cast<float>(index) /
					static_cast<float>(interior + 1);
				const float offset =
					offsets[static_cast<std::size_t>(index - 1)] * deviation;
				candidate[static_cast<std::size_t>(index)] = Vec2{
					start.x + dx * t + normal.x * offset,
					start.y + dy * t + normal.y * offset
				};
			}

			// The decorated core keeps a clearance from every obstacle, so it
			// never grazes a wall even where the straight link would be legal.
			if (!pathCrossesObstacle(
				candidate,
				interior + 2,
				obstacles,
				RogueliteVisualStyle::lightningClearance)) {
				bolt.points = candidate;
				bolt.pointCount = interior + 2;
				bolt.decorated = true;
				finishDecorations();
				return bolt;
			}
			deviation *= 0.5f;
		}

		// No decorated path keeps its clearance: the event's own straight
		// link, already checked clear above.
		straight();
		finishDecorations();
		return bolt;
	}

	bool segmentTouchesObstacles(
		Vec2 start,
		Vec2 end,
		const std::vector<ObstacleSnapshot>& obstacles,
		float clearance) noexcept {
		const float grow = std::max(0.0f, clearance);
		for (const ObstacleSnapshot& obstacle : obstacles) {
			const Rect grown{
				obstacle.bounds.x - grow,
				obstacle.bounds.y - grow,
				obstacle.bounds.w + grow * 2.0f,
				obstacle.bounds.h + grow * 2.0f };
			if (segmentIntersectsRect(start, end, grown)) {
				return true;
			}
		}
		return false;
	}

	ReticleGeometry buildReticle(Vec2 center, float radius) noexcept {
		ReticleGeometry geometry{};
		geometry.center = center;
		geometry.valid = finite(center) && finite(radius) && radius > 0.0f;
		if (!geometry.valid) {
			return geometry;
		}

		const float span =
			RogueliteVisualStyle::reticleArcDegrees * pi / 180.0f;
		for (int arc = 0; arc < ReticleGeometry::arcCount; ++arc) {
			const float middle = pi * 0.5f * static_cast<float>(arc);
			for (int point = 0; point < ReticleGeometry::pointsPerArc; ++point) {
				const float angle = middle - span * 0.5f +
					span * static_cast<float>(point) /
					static_cast<float>(ReticleGeometry::pointsPerArc - 1);
				geometry.arcs[static_cast<std::size_t>(arc)]
					[static_cast<std::size_t>(point)] = Vec2{
						center.x + std::cos(angle) * radius,
						center.y + std::sin(angle) * radius
					};
			}
		}
		return geometry;
	}

	float bodyExitDistance(const Rect& body, Vec2 unitDirection) noexcept {
		const float halfWidth = body.w * 0.5f;
		const float halfHeight = body.h * 0.5f;
		if (!finite(halfWidth) || !finite(halfHeight) ||
			halfWidth <= 0.0f || halfHeight <= 0.0f ||
			!finite(unitDirection)) {
			return 0.0f;
		}
		const float infinite = std::numeric_limits<float>::infinity();
		const float alongX = std::fabs(unitDirection.x) > 1e-6f
			? halfWidth / std::fabs(unitDirection.x)
			: infinite;
		const float alongY = std::fabs(unitDirection.y) > 1e-6f
			? halfHeight / std::fabs(unitDirection.y)
			: infinite;
		const float distance = std::min(alongX, alongY);
		return finite(distance) ? distance : 0.0f;
	}

	DirectionMarkerGeometry buildDirectionMarker(
		const Rect& playerBounds,
		Vec2 aimPosition) noexcept {

		DirectionMarkerGeometry geometry{};
		const Vec2 center{
			playerBounds.x + playerBounds.w * 0.5f,
			playerBounds.y + playerBounds.h * 0.5f
		};
		const Vec2 toAim{ aimPosition.x - center.x, aimPosition.y - center.y };
		const float distance = std::hypot(toAim.x, toAim.y);
		if (!finite(center) || !finite(toAim) || !finite(distance) ||
			distance <= 0.0001f) {
			return geometry;
		}

		const Vec2 unit{ toAim.x / distance, toAim.y / distance };
		const float start =
			bodyExitDistance(playerBounds, unit) +
			RogueliteVisualStyle::markerGap;
		// The marker never reaches the mouse: it stops short of the reticle.
		const float end = std::min(
			start + RogueliteVisualStyle::markerLength,
			distance - (RogueliteVisualStyle::reticleRadius + 2.0f));
		if (end - start < 2.0f) {
			return geometry;
		}

		const float half = RogueliteVisualStyle::markerBaseHalfWidth;
		geometry.points = { {
			local(center, unit, start, half),
			local(center, unit, start, -half),
			local(center, unit, end, 0.0f) } };
		geometry.startDistance = start;
		geometry.endDistance = end;
		geometry.visible = true;
		return geometry;
	}

	bool shouldDrawAimingIndicators(const GameSnapshot& snapshot) noexcept {
		return usesExtendedVisuals(snapshot) &&
			snapshot.state == GameState::Playing;
	}

	bool shouldHideNativeCursor(const CursorPolicyInput& input) noexcept {
		return input.gameplayScreen &&
			input.extendedVisuals &&
			input.state == GameState::Playing &&
			input.windowHasMouseFocus &&
			input.pointerInsideViewport;
	}

	LogicalPoint windowPointToLogical(
		Vec2 windowPoint,
		int windowWidth,
		int windowHeight,
		int outputWidth,
		int outputHeight,
		int logicalWidth,
		int logicalHeight) noexcept {

		LogicalPoint result{};
		if (windowWidth <= 0 || windowHeight <= 0 ||
			outputWidth <= 0 || outputHeight <= 0 ||
			logicalWidth <= 0 || logicalHeight <= 0 ||
			!finite(windowPoint)) {
			return result;
		}

		const float outputX = windowPoint.x *
			static_cast<float>(outputWidth) / static_cast<float>(windowWidth);
		const float outputY = windowPoint.y *
			static_cast<float>(outputHeight) / static_cast<float>(windowHeight);
		const float scale = std::min(
			static_cast<float>(outputWidth) / static_cast<float>(logicalWidth),
			static_cast<float>(outputHeight) / static_cast<float>(logicalHeight));
		if (!(scale > 0.0f)) {
			return result;
		}

		const float viewportX =
			(static_cast<float>(outputWidth) -
				static_cast<float>(logicalWidth) * scale) * 0.5f;
		const float viewportY =
			(static_cast<float>(outputHeight) -
				static_cast<float>(logicalHeight) * scale) * 0.5f;

		result.position = Vec2{
			(outputX - viewportX) / scale,
			(outputY - viewportY) / scale
		};
		result.valid = true;
		result.inside =
			result.position.x >= 0.0f &&
			result.position.y >= 0.0f &&
			result.position.x < static_cast<float>(logicalWidth) &&
			result.position.y < static_cast<float>(logicalHeight);
		return result;
	}

	// ---- SDL drawing -------------------------------------------------

	bool drawFocusNeedle(
		SDL_Renderer* renderer,
		const FocusNeedleGeometry& geometry) {

		if (renderer == nullptr) {
			return false;
		}
		RenderStateGuard guard(renderer);
		bool rendered = true;

		if (!geometry.fallback) {
			const std::array<SDL_Vertex, 3> trail{ {
				vertex(geometry.trail[0],
					sdlColor(RogueliteVisualStyle::focusOrange, 150)),
				vertex(geometry.trail[1],
					sdlColor(RogueliteVisualStyle::focusOrange, 150)),
				vertex(geometry.trail[2],
					sdlColor(RogueliteVisualStyle::focusOrange, 0)) } };
			rendered = SDL_RenderGeometry(
				renderer, nullptr, trail.data(),
				static_cast<int>(trail.size()), nullptr, 0) == 0 && rendered;
		}

		rendered = fillConvex(renderer, geometry.head,
			sdlColor(RogueliteVisualStyle::focusOrange, 235)) && rendered;
		rendered = fillConvex(renderer, geometry.core,
			sdlColor(RogueliteVisualStyle::focusWarmWhite, 255)) && rendered;

		if (!rendered) {
			// Renderers without geometry support still show the shot.
			const Vec2 back = geometry.fallback
				? geometry.head[2]
				: geometry.trail[2];
			const Vec2 front = geometry.head[0];
			SDL_SetRenderDrawColor(renderer,
				RogueliteVisualStyle::focusOrange.r,
				RogueliteVisualStyle::focusOrange.g,
				RogueliteVisualStyle::focusOrange.b, 230);
			SDL_RenderDrawLineF(renderer, back.x, back.y, front.x, front.y);
		}
		return rendered;
	}

	bool drawArcPlasma(
		SDL_Renderer* renderer,
		const ArcPlasmaGeometry& geometry) {

		if (renderer == nullptr) {
			return false;
		}
		RenderStateGuard guard(renderer);

		if (geometry.hasTail) {
			drawPolyline(renderer, geometry.tail.data(),
				static_cast<int>(geometry.tail.size()), Vec2{},
				sdlColor(RogueliteVisualStyle::arcViolet, 200));
			drawPolyline(renderer, geometry.tail.data(), 3, Vec2{},
				SDL_Color{ 225, 200, 255, 220 });
		}

		bool rendered = true;
		rendered = fillEllipse(renderer, geometry.center, geometry.forward,
			geometry.haloRadii,
			sdlColor(RogueliteVisualStyle::arcViolet, 70)) && rendered;
		rendered = fillEllipse(renderer, geometry.center, geometry.forward,
			geometry.bodyRadii,
			sdlColor(RogueliteVisualStyle::arcViolet, 210)) && rendered;
		rendered = fillEllipse(renderer, geometry.center, geometry.forward,
			geometry.coreRadii,
			sdlColor(RogueliteVisualStyle::arcWhite, 255)) && rendered;

		if (!rendered) {
			const SDL_FRect body{
				geometry.center.x - geometry.bodyRadii.x,
				geometry.center.y - geometry.bodyRadii.y,
				geometry.bodyRadii.x * 2.0f,
				geometry.bodyRadii.y * 2.0f };
			SDL_SetRenderDrawColor(renderer,
				RogueliteVisualStyle::arcViolet.r,
				RogueliteVisualStyle::arcViolet.g,
				RogueliteVisualStyle::arcViolet.b, 230);
			SDL_RenderFillRectF(renderer, &body);
		}
		return rendered;
	}

	bool drawLightningBolt(
		SDL_Renderer* renderer,
		const LightningBolt& bolt,
		float intensity) {

		if (renderer == nullptr || bolt.pointCount < 2) {
			return false;
		}
		const float strength = std::clamp(intensity, 0.0f, 1.0f);
		if (strength <= 0.0f) {
			return true;
		}
		RenderStateGuard guard(renderer);

		const Vec2* points = bolt.points.data();
		const int count = bolt.pointCount;

		// Layered glow: only the offset passes validated at creation, then
		// the white core.
		const SDL_Color glow =
			sdlColor(RogueliteVisualStyle::arcViolet, alphaOf(90.0f * strength));
		for (std::size_t pass = 0; pass < bolt.glowOffsets.size(); ++pass) {
			if (bolt.glowVisible[pass]) {
				drawPolyline(renderer, points, count, bolt.glowOffsets[pass], glow);
			}
		}
		drawPolyline(renderer, points, count, Vec2{},
			sdlColor(RogueliteVisualStyle::arcWhite, alphaOf(245.0f * strength)));

		// Modest sparks at both ends, only those validated at creation.
		SDL_SetRenderDrawColor(renderer,
			RogueliteVisualStyle::arcViolet.r,
			RogueliteVisualStyle::arcViolet.g,
			RogueliteVisualStyle::arcViolet.b,
			alphaOf(200.0f * strength));
		for (std::size_t index = 0; index < bolt.sparkEnds.size(); ++index) {
			if (!bolt.sparkVisible[index]) {
				continue;
			}
			SDL_RenderDrawLineF(renderer,
				bolt.sparkStarts[index].x, bolt.sparkStarts[index].y,
				bolt.sparkEnds[index].x, bolt.sparkEnds[index].y);
		}
		return true;
	}

	bool drawReticle(
		SDL_Renderer* renderer,
		const ReticleGeometry& geometry) {

		if (renderer == nullptr || !geometry.valid) {
			return false;
		}
		RenderStateGuard guard(renderer);

		const SDL_Color edge{ 10, 14, 22, 150 };
		const SDL_Color light =
			sdlColor(RogueliteVisualStyle::reticleColor, 235);
		const Vec2 c = geometry.center;

		for (const auto& arc : geometry.arcs) {
			// Dark edging just inside and outside the light arc.
			for (const float factor : { 0.85f, 1.15f }) {
				std::array<Vec2, ReticleGeometry::pointsPerArc> edged{};
				for (std::size_t index = 0; index < arc.size(); ++index) {
					edged[index] = Vec2{
						c.x + (arc[index].x - c.x) * factor,
						c.y + (arc[index].y - c.y) * factor };
				}
				drawPolyline(renderer, edged.data(),
					static_cast<int>(edged.size()), Vec2{}, edge);
			}
			drawPolyline(renderer, arc.data(),
				static_cast<int>(arc.size()), Vec2{}, light);
		}

		const float half = RogueliteVisualStyle::reticleDotHalfSize;
		const SDL_FRect backing{ c.x - half - 1.0f, c.y - half - 1.0f,
			(half + 1.0f) * 2.0f, (half + 1.0f) * 2.0f };
		const SDL_FRect dot{ c.x - half, c.y - half, half * 2.0f, half * 2.0f };
		SDL_SetRenderDrawColor(renderer, edge.r, edge.g, edge.b, edge.a);
		SDL_RenderFillRectF(renderer, &backing);
		SDL_SetRenderDrawColor(renderer, light.r, light.g, light.b, light.a);
		SDL_RenderFillRectF(renderer, &dot);
		return true;
	}

	bool drawDirectionMarker(
		SDL_Renderer* renderer,
		const DirectionMarkerGeometry& geometry) {

		if (renderer == nullptr || !geometry.visible) {
			return false;
		}
		RenderStateGuard guard(renderer);

		const std::array<SDL_Vertex, 3> marker{ {
			vertex(geometry.points[0],
				sdlColor(RogueliteVisualStyle::reticleColor, 110)),
			vertex(geometry.points[1],
				sdlColor(RogueliteVisualStyle::reticleColor, 110)),
			vertex(geometry.points[2],
				sdlColor(RogueliteVisualStyle::reticleColor, 35)) } };
		const bool rendered = SDL_RenderGeometry(
			renderer, nullptr, marker.data(),
			static_cast<int>(marker.size()), nullptr, 0) == 0;
		if (!rendered) {
			const Vec2 base{
				(geometry.points[0].x + geometry.points[1].x) * 0.5f,
				(geometry.points[0].y + geometry.points[1].y) * 0.5f };
			SDL_SetRenderDrawColor(renderer,
				RogueliteVisualStyle::reticleColor.r,
				RogueliteVisualStyle::reticleColor.g,
				RogueliteVisualStyle::reticleColor.b, 110);
			SDL_RenderDrawLineF(renderer, base.x, base.y,
				geometry.points[2].x, geometry.points[2].y);
		}
		return rendered;
	}

	// ---- Extended-content Lancer elite ---------------------------------

	Rect lancerSpriteDestination(
		const Rect& body,
		int textureWidth,
		int textureHeight) noexcept {

		if (!finite(body.x) || !finite(body.y) ||
			!finite(body.w) || !finite(body.h) ||
			body.w <= 0.0f || body.h <= 0.0f) {
			return body;
		}
		const float width = static_cast<float>(
			textureWidth > 0 ? textureWidth : LancerVisualStyle::contentWidth);
		const float height = static_cast<float>(
			textureHeight > 0 ? textureHeight : LancerVisualStyle::contentHeight);

		// The visible content's height matches the body; aspect preserved.
		const float scale = body.h / height;
		const float destinationWidth = width * scale;
		return Rect{
			body.x + (body.w - destinationWidth) * 0.5f,
			body.y,
			destinationWidth,
			body.h
		};
	}

	void LancerAfterimageTracker::clear() {
		trails_.clear();
		hasIdentity_ = false;
	}

	void LancerAfterimageTracker::update(
		const GameSnapshot& snapshot,
		float frameDt) {

		// Additional protection only: an explicit clear() is still required
		// for resets that reuse the same seed, map, wave and entity ids.
		if (!hasIdentity_ ||
			snapshot.runSeed != runSeed_ ||
			snapshot.mapId != mapId_ ||
			snapshot.currentWave != wave_) {
			trails_.clear();
			hasIdentity_ = true;
			runSeed_ = snapshot.runSeed;
			mapId_ = snapshot.mapId;
			wave_ = snapshot.currentWave;
		}

		// A Lancer that is gone takes its trail with it.
		trails_.erase(
			std::remove_if(
				trails_.begin(),
				trails_.end(),
				[&snapshot](const Trail& trail) {
					return std::none_of(
						snapshot.enemies.begin(),
						snapshot.enemies.end(),
						[&trail](const EnemySnapshot& enemy) {
							return enemy.id == trail.id &&
								enemy.kind == EnemyKind::Lancer &&
								enemy.alive;
						});
				}),
			trails_.end());

		// Fading only advances during actual play; a pause freezes it.
		if (snapshot.state == GameState::Playing &&
			frameDt > 0.0f && finite(frameDt)) {
			for (Trail& trail : trails_) {
				int kept = 0;
				for (int index = 0; index < trail.count; ++index) {
					LancerAfterimage image =
						trail.images[static_cast<std::size_t>(index)];
					image.age += frameDt;
					if (image.age < fadeSeconds) {
						trail.images[static_cast<std::size_t>(kept++)] = image;
					}
				}
				trail.count = kept;
			}
		}

		for (const EnemySnapshot& enemy : snapshot.enemies) {
			if (enemy.kind != EnemyKind::Lancer || !enemy.alive) {
				continue;
			}

			auto found = std::find_if(
				trails_.begin(),
				trails_.end(),
				[&enemy](const Trail& trail) { return trail.id == enemy.id; });
			if (found == trails_.end()) {
				Trail trail{};
				trail.id = enemy.id;
				trail.lastPhase = enemy.lancerPhase;
				trail.lastBounds = enemy.bounds;
				trails_.push_back(trail);
				continue;
			}

			Trail& trail = *found;
			// A new attack never inherits the previous dash's images.
			if (enemy.lancerPhase == LancerAttackPhase::Windup &&
				trail.lastPhase != LancerAttackPhase::Windup) {
				trail.count = 0;
			}

			const bool moved =
				enemy.bounds.x != trail.lastBounds.x ||
				enemy.bounds.y != trail.lastBounds.y;
			// Dash movement, including the final step that already reports
			// Recover. Chasing in Approach or Cooldown is never recorded.
			const bool dashMovement =
				enemy.lancerPhase == LancerAttackPhase::Dash ||
				(enemy.lancerPhase == LancerAttackPhase::Recover &&
					(trail.lastPhase == LancerAttackPhase::Dash ||
						trail.lastPhase == LancerAttackPhase::Windup));
			if (moved && dashMovement) {
				for (int index = maximumImages - 1; index > 0; --index) {
					trail.images[static_cast<std::size_t>(index)] =
						trail.images[static_cast<std::size_t>(index - 1)];
				}
				trail.images[0] = LancerAfterimage{ trail.lastBounds, 0.0f };
				trail.count = std::min(trail.count + 1, maximumImages);
			}

			trail.lastPhase = enemy.lancerPhase;
			trail.lastBounds = enemy.bounds;
		}
	}

	const LancerAfterimageTracker::Trail* LancerAfterimageTracker::trailFor(
		EntityId id) const {
		for (const Trail& trail : trails_) {
			if (trail.id == id) {
				return &trail;
			}
		}
		return nullptr;
	}

	std::size_t LancerAfterimageTracker::trailCount() const noexcept {
		return trails_.size();
	}

	bool drawLancerDangerRegion(
		SDL_Renderer* renderer,
		const EnemySnapshot& enemy) {

		if (renderer == nullptr ||
			enemy.kind != EnemyKind::Lancer ||
			(enemy.lancerPhase != LancerAttackPhase::Windup &&
				enemy.lancerPhase != LancerAttackPhase::Dash)) {
			return false;
		}

		const DangerPolygon polygon = dashDangerPolygon(
			enemy.lancerDashOrigin,
			enemy.lancerLockedDirection,
			static_cast<double>(enemy.lancerPredictedDistance),
			static_cast<double>(enemy.lancerDangerHalfExtents.x),
			static_cast<double>(enemy.lancerDangerHalfExtents.y));
		if (polygon.count < 3) {
			return false;
		}

		RenderStateGuard guard(renderer);
		const bool dashing = enemy.lancerPhase == LancerAttackPhase::Dash;
		const float progress = std::clamp(enemy.lancerPhaseProgress, 0.0f, 1.0f);
		const SDL_Color fill = sdlColor(LancerVisualStyle::danger,
			dashing ? std::uint8_t{ 95 } : alphaOf(25.0f + 70.0f * progress));
		const SDL_Color edge = sdlColor(LancerVisualStyle::danger,
			dashing ? std::uint8_t{ 255 } : alphaOf(110.0f + 145.0f * progress));

		std::array<SDL_Vertex, 8> vertices{};
		std::array<int, 18> indices{};
		int indexCount = 0;
		for (int index = 0; index < polygon.count; ++index) {
			vertices[static_cast<std::size_t>(index)] =
				vertex(polygon.vertices[static_cast<std::size_t>(index)], fill);
		}
		for (int index = 1; index + 1 < polygon.count; ++index) {
			indices[static_cast<std::size_t>(indexCount++)] = 0;
			indices[static_cast<std::size_t>(indexCount++)] = index;
			indices[static_cast<std::size_t>(indexCount++)] = index + 1;
		}
		const bool rendered = SDL_RenderGeometry(
			renderer, nullptr,
			vertices.data(), polygon.count,
			indices.data(), indexCount) == 0;

		std::array<SDL_FPoint, 9> outline{};
		for (int index = 0; index <= polygon.count; ++index) {
			const Vec2 point =
				polygon.vertices[static_cast<std::size_t>(index % polygon.count)];
			outline[static_cast<std::size_t>(index)] = SDL_FPoint{ point.x, point.y };
		}
		SDL_SetRenderDrawColor(renderer, edge.r, edge.g, edge.b, edge.a);
		SDL_RenderDrawLinesF(renderer, outline.data(), polygon.count + 1);
		return rendered;
	}

	bool drawLancerBody(
		SDL_Renderer* renderer,
		SDL_Texture* texture,
		const Rect& body,
		VisualColor tint,
		std::uint8_t alpha) {

		if (renderer == nullptr) {
			return false;
		}

		if (texture != nullptr) {
			int width = 0;
			int height = 0;
			if (SDL_QueryTexture(texture, nullptr, nullptr, &width, &height) == 0) {
				const Rect destination =
					lancerSpriteDestination(body, width, height);
				Uint8 red = 255;
				Uint8 green = 255;
				Uint8 blue = 255;
				Uint8 previousAlpha = 255;
				SDL_GetTextureColorMod(texture, &red, &green, &blue);
				SDL_GetTextureAlphaMod(texture, &previousAlpha);
				SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
				SDL_SetTextureAlphaMod(texture, alpha);
				const SDL_FRect target{
					destination.x, destination.y, destination.w, destination.h };
				const bool copied =
					SDL_RenderCopyF(renderer, texture, nullptr, &target) == 0;
				SDL_SetTextureColorMod(texture, red, green, blue);
				SDL_SetTextureAlphaMod(texture, previousAlpha);
				if (copied) {
					return true;
				}
			}
		}

		// No texture (or it could not be drawn): a gold body in the actual
		// collision bounds.
		RenderStateGuard guard(renderer);
		const SDL_FRect area{ body.x, body.y, body.w, body.h };
		SDL_SetRenderDrawColor(renderer, tint.r, tint.g, tint.b, alpha);
		SDL_RenderFillRectF(renderer, &area);
		return false;
	}

	void drawLancerAfterimages(
		SDL_Renderer* renderer,
		SDL_Texture* texture,
		const LancerAfterimageTracker::Trail& trail) {

		constexpr std::array<float, LancerAfterimageTracker::maximumImages>
			baseAlpha{ { 110.0f, 75.0f, 45.0f } };
		constexpr VisualColor dimGold{ 0xC8, 0x96, 0x3C };
		// Oldest first, so the newest copy sits on top.
		for (int index = trail.count - 1; index >= 0; --index) {
			const LancerAfterimage& image =
				trail.images[static_cast<std::size_t>(index)];
			const float fade = std::clamp(
				1.0f - image.age / LancerAfterimageTracker::fadeSeconds,
				0.0f, 1.0f);
			drawLancerBody(renderer, texture, image.bounds, dimGold,
				alphaOf(baseAlpha[static_cast<std::size_t>(index)] * fade));
		}
	}

	void drawLancerHealthBar(
		SDL_Renderer* renderer,
		const EnemySnapshot& enemy) {

		if (renderer == nullptr ||
			enemy.kind != EnemyKind::Lancer ||
			enemy.lancerMaximumHealth <= 0) {
			return;
		}
		RenderStateGuard guard(renderer);
		const float fraction = std::clamp(
			static_cast<float>(enemy.health) /
				static_cast<float>(enemy.lancerMaximumHealth),
			0.0f, 1.0f);
		const float y = enemy.bounds.y - LancerVisualStyle::healthBarGap -
			LancerVisualStyle::healthBarHeight;
		const SDL_FRect track{
			enemy.bounds.x, y, enemy.bounds.w, LancerVisualStyle::healthBarHeight };
		const SDL_FRect fill{
			enemy.bounds.x, y, enemy.bounds.w * fraction,
			LancerVisualStyle::healthBarHeight };
		SDL_SetRenderDrawColor(renderer, 20, 16, 10, 200);
		SDL_RenderFillRectF(renderer, &track);
		SDL_SetRenderDrawColor(renderer,
			LancerVisualStyle::gold.r, LancerVisualStyle::gold.g,
			LancerVisualStyle::gold.b, 235);
		SDL_RenderFillRectF(renderer, &fill);
	}

	void drawLancerRecoveryFeedback(
		SDL_Renderer* renderer,
		const EnemySnapshot& enemy) {

		if (renderer == nullptr ||
			enemy.kind != EnemyKind::Lancer ||
			enemy.lancerPhase != LancerAttackPhase::Recover) {
			return;
		}
		RenderStateGuard guard(renderer);
		const float progress = std::clamp(enemy.lancerPhaseProgress, 0.0f, 1.0f);
		const auto outline = [renderer, &enemy](float inset) {
			const SDL_FRect area{
				enemy.bounds.x - inset, enemy.bounds.y - inset,
				enemy.bounds.w + inset * 2.0f, enemy.bounds.h + inset * 2.0f };
			SDL_RenderDrawRectF(renderer, &area);
		};

		if (enemy.lancerObstructed) {
			SDL_SetRenderDrawColor(renderer,
				LancerVisualStyle::obstructed.r, LancerVisualStyle::obstructed.g,
				LancerVisualStyle::obstructed.b, alphaOf(230.0f - 90.0f * progress));
			outline(3.0f);
			outline(5.0f);
		}
		else {
			SDL_SetRenderDrawColor(renderer,
				LancerVisualStyle::gold.r, LancerVisualStyle::gold.g,
				LancerVisualStyle::gold.b, alphaOf(150.0f - 80.0f * progress));
			outline(3.0f);
		}
	}

Rect bossSpriteDestination(Rect body, int width, int height) noexcept {
    if (width <= 0 || height <= 0) { width = 1154; height = 1009; }
    const float scale = std::min(body.w / width, body.h / height);
    return {body.x + (body.w - width * scale) / 2, body.y + (body.h - height * scale) / 2,
            width * scale, height * scale};
}
void BossVisualTracker::clear() { *this = BossVisualTracker{}; }
void BossVisualTracker::update(const GameSnapshot& snapshot, float dt) {
    const auto& boss = snapshot.bossEncounter;
    const EnemySnapshot* enemy = nullptr;
    for (const auto& e : snapshot.enemies) if (e.id == boss.bossId && e.alive) enemy = &e;
    if (!usesExtendedVisuals(snapshot) || !enemy) { clear(); return; }
    if (id_ != enemy->id || seed_ != snapshot.runSeed || map_ != snapshot.mapId) {
        clear(); id_ = enemy->id; seed_ = snapshot.runSeed; map_ = snapshot.mapId; previous_ = enemy->bounds;
    }
    if (snapshot.state == GameState::Playing && std::isfinite(dt) && dt > 0) {
        if (flashActive_) {
            flashElapsed_ += dt;
            if (flashElapsed_ >= flashHalfCycle * 2 * flashCycles) { flashActive_ = false; flashElapsed_ = 0; }
        }
        pulseTime += dt;
        for (auto& image : images) image.age += dt;
        for (auto& spark : sparks) spark.age += dt;
        images.erase(std::remove_if(images.begin(), images.end(), [](const auto& i){return i.age >= 0.18f;}), images.end());
        sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [](const auto& s){return s.age >= 0.12f;}), sparks.end());
    }
    if (boss.attack == BossAttackPhase::RamWindup && previousPhase_ != boss.attack) images.clear();
    if ((previousPhase_ == BossAttackPhase::Ram || boss.attack == BossAttackPhase::Ram) &&
        (previous_.x != enemy->bounds.x || previous_.y != enemy->bounds.y)) {
        images.insert(images.begin(), {previous_, 0}); if (images.size() > 3) images.resize(3);
    }
    if (previousPhase_ == BossAttackPhase::Ram && boss.obstructed && boss.attack == BossAttackPhase::Recover)
        sparks.push_back({{enemy->bounds.x + enemy->bounds.w/2, enemy->bounds.y + enemy->bounds.h/2},0});
    if (boss.impactSerial != lastImpactSerial_) {
        for (Vec2 p : boss.impacts) sparks.push_back({p,0});
        lastImpactSerial_ = boss.impactSerial;
    }
    if (sparks.size() > 32) sparks.erase(sparks.begin(), sparks.end() - 32);
    // Rage flash: once per observed Boss identity, only on an observed
    // false -> true transition (never for a Boss first seen already enraged).
    if (!boss.rageTriggered) sawCalm_ = true;
    else if (!sawRage_) {
        sawRage_ = true;
        if (sawCalm_) { flashActive_ = true; flashElapsed_ = 0; ++flashTriggers_; }
    }
    previous_ = enemy->bounds; previousPhase_ = boss.attack;
}
bool BossVisualTracker::flashRed() const noexcept {
    if (!flashActive_) return false;
    return std::fmod(flashElapsed_, flashHalfCycle * 2) < flashHalfCycle;
}
namespace {
void bossRingDraw(SDL_Renderer* renderer, Vec2 center, float inner, float outer,
                  SDL_Color color, const std::vector<ObstacleSnapshot>& obstacles, bool clipped) {
    if (outer <= 0 || inner >= outer) return;
    std::vector<double> angles;
    constexpr double turn = 6.283185307179586;
    for (int i = 0; i <= 192; ++i) angles.push_back(turn * i / 192);
    if (clipped) for (const auto& o : obstacles) {
        const Rect r = o.bounds;
        for (Vec2 p : {Vec2{r.x,r.y},Vec2{r.x+r.w,r.y},Vec2{r.x,r.y+r.h},Vec2{r.x+r.w,r.y+r.h}}) {
            double a = std::atan2(p.y-center.y,p.x-center.x); if (a < 0) a += turn;
            angles.push_back(a); angles.push_back(std::max(0.0,a-1e-5)); angles.push_back(std::min(turn,a+1e-5));
        }
    }
    std::sort(angles.begin(),angles.end());
    angles.erase(std::unique(angles.begin(),angles.end()),angles.end());
    const auto radius = [&](double a) {
        double result = outer;
        if (clipped) for (const auto& o : obstacles) {
            const auto r = o.bounds;
            const double entry = openBoxEntry(center.x,center.y,std::cos(a),std::sin(a),r.x,r.y,r.x+r.w,r.y+r.h);
            result = std::min(result,std::max(0.0,entry-0.01));
        }
        return static_cast<float>(result);
    };
    const auto point = [&](double a,float r){return SDL_FPoint{center.x+r*static_cast<float>(std::cos(a)),center.y+r*static_cast<float>(std::sin(a))};};
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    vertices.reserve(angles.size()*4); indices.reserve(angles.size()*6);
    for (std::size_t i = 1; i < angles.size(); ++i) {
        const double nudge=std::min(1e-8,(angles[i]-angles[i-1])*0.25);
        const float r0=radius(angles[i-1]+nudge),r1=radius(angles[i]-nudge);
        if (r0 <= inner && r1 <= inner) continue;
        const int base=static_cast<int>(vertices.size());
        vertices.push_back({point(angles[i-1],std::min(inner,r0)),color,{}});
        vertices.push_back({point(angles[i-1],r0),color,{}});
        vertices.push_back({point(angles[i],r1),color,{}});
        vertices.push_back({point(angles[i],std::min(inner,r1)),color,{}});
        for(int offset:{0,1,2,0,2,3})indices.push_back(base+offset);
    }
    if(!vertices.empty())SDL_RenderGeometry(renderer,nullptr,vertices.data(),static_cast<int>(vertices.size()),
        indices.data(),static_cast<int>(indices.size()));
}
enum class BossTint { Normal, Afterimage, RageFlash };
void bossTexture(SDL_Renderer* renderer, SDL_Texture* texture, Rect body, Uint8 alpha, BossTint tint) {
    if (!texture) {
        // Missing texture: the body rectangle carries the same feedback.
        if (tint == BossTint::RageFlash) SDL_SetRenderDrawColor(renderer,255,30,30,alpha);
        else SDL_SetRenderDrawColor(renderer,150,45,40,alpha);
        const SDL_FRect r{body.x,body.y,body.w,body.h};
        SDL_RenderFillRectF(renderer,&r); return;
    }
    Uint8 r,g,b,a; SDL_GetTextureColorMod(texture,&r,&g,&b); SDL_GetTextureAlphaMod(texture,&a);
    int w=0,h=0; SDL_QueryTexture(texture,nullptr,nullptr,&w,&h);
    const Rect dest=bossSpriteDestination(body,w,h); const SDL_FRect target{dest.x,dest.y,dest.w,dest.h};
    if (tint == BossTint::RageFlash) SDL_SetTextureColorMod(texture,255,45,45);
    else if (tint == BossTint::Afterimage) SDL_SetTextureColorMod(texture,255,95,80);
    else SDL_SetTextureColorMod(texture,255,255,255);
    SDL_SetTextureAlphaMod(texture,alpha);
    SDL_RenderCopyF(renderer,texture,nullptr,&target);
    SDL_SetTextureColorMod(texture,r,g,b); SDL_SetTextureAlphaMod(texture,a);
}
// Ram danger half-extents from the actual runtime bodies: each hitbox is 60 %
// of its body (20 % inset per side), so each half-extent is 30 % of the body.
Vec2 bossRamHalfExtents(const GameSnapshot& snapshot) {
    float bossW = BossTuning::body, bossH = BossTuning::body;
    for (const auto& e : snapshot.enemies)
        if (e.id == snapshot.bossEncounter.bossId && e.kind == EnemyKind::Boss) { bossW = e.bounds.w; bossH = e.bounds.h; }
    return {bossW * 0.3f + snapshot.player.bounds.w * 0.3f, bossH * 0.3f + snapshot.player.bounds.h * 0.3f};
}
// Volley lane preview length: unchanged projectile behaviour, independent of
// the Nova ring radius.
constexpr float bossVolleyLaneLength = 240.0f;
}
void drawBossTelegraphs(SDL_Renderer* renderer, const GameSnapshot& snapshot) {
    if (!renderer || !usesExtendedVisuals(snapshot)) return;
    const auto& b=snapshot.bossEncounter;
    if (b.phase==BossEncounterPhase::Inactive) return;
    RenderStateGuard guard(renderer); SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    const auto marker=[&](Rect r,float progress,SDL_Color color){
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        const SDL_FRect box{r.x,r.y,r.w,r.h}; SDL_RenderDrawRectF(renderer,&box);
        const SDL_FRect fill{r.x,r.y+r.h*(1-progress),r.w,r.h*progress}; SDL_RenderFillRectF(renderer,&fill);
    };
    if (b.phase==BossEncounterPhase::Marker) marker(b.marker,b.progress,{255,110,65,80});
    for (const auto& m:b.markers) marker(m.bounds,static_cast<float>(std::min(1.0,m.elapsed/(m.rage?1.2:1.0))),{255,100,55,65});
    if (b.phase==BossEncounterPhase::Roar) {
        Vec2 position=b.origin;
        for(const auto& e:snapshot.enemies)if(e.id==b.bossId)position={e.bounds.x+e.bounds.w/2,e.bounds.y+e.bounds.h/2};
        const float radius=36+8*b.progress;
        bossRingDraw(renderer,position,radius-2,radius,{255,100,65,145},snapshot.obstacles,false);
    }
    if (b.phase!=BossEncounterPhase::Active) return;
    if (b.attack==BossAttackPhase::CallWindup) {
        const float radius=34+8*b.progress;
        bossRingDraw(renderer,b.origin,radius-2,radius,{255,155,90,140},snapshot.obstacles,false);
        SDL_SetRenderDrawColor(renderer,255,135,90,110);
        SDL_RenderDrawLineF(renderer,b.origin.x,b.origin.y-48,b.origin.x,b.origin.y-32);
    }
    if (b.attack==BossAttackPhase::RamWindup || b.attack==BossAttackPhase::Ram) {
        const Vec2 half=bossRamHalfExtents(snapshot);
        const auto polygon=dashDangerPolygon(b.origin,b.direction,b.predictedDistance,half.x,half.y);
        if (polygon.count>=3) {
            SDL_Vertex vertices[8]{}; int indices[18]{};
            for(int i=0;i<polygon.count;++i) vertices[i]={{polygon.vertices[i].x,polygon.vertices[i].y},{255,70,55,55},{}};
            for(int i=0;i<polygon.count-2;++i){indices[i*3]=0;indices[i*3+1]=i+1;indices[i*3+2]=i+2;}
            SDL_RenderGeometry(renderer,nullptr,vertices,polygon.count,indices,(polygon.count-2)*3);
        }
    }
    if (b.attack==BossAttackPhase::NovaWindup) {
        // Windup preview at the release origin (the Boss stands still until
        // release): a faint full-reach warning with obstacle shadows (cover
        // agrees with the damage rule), the 1200 px boundary, the 28 px start
        // band and the unchanged volley lanes. Segment count does not depend
        // on the radius; SDL clips what lies off screen.
        const float end=BossTuning::ringEnd, width=BossTuning::ringWidth;
        bossRingDraw(renderer,b.origin,0,end,{255,135,60,14},snapshot.obstacles,true);
        bossRingDraw(renderer,b.origin,end-2,end,{255,180,90,125},snapshot.obstacles,true);
        bossRingDraw(renderer,b.origin,BossTuning::ringStart-width,BossTuning::ringStart,{255,120,55,60},snapshot.obstacles,true);
        SDL_SetRenderDrawColor(renderer,255,75,65,80);
        for(int i=0;i<12;++i){const float a=(b.novaIndex%2?pi/12:0)+i*pi/6;
            SDL_RenderDrawLineF(renderer,b.origin.x,b.origin.y,
                b.origin.x+bossVolleyLaneLength*std::cos(a),b.origin.y+bossVolleyLaneLength*std::sin(a));}
    }
    if (b.attack==BossAttackPhase::Nova && b.ringRadius>0) {
        // The actual 28 px damage band around the immutable release origin.
        bossRingDraw(renderer,b.ringOrigin,std::max(0.0f,b.ringRadius-BossTuning::ringWidth),b.ringRadius,
            {255,90,35,100},snapshot.obstacles,true);
        bossRingDraw(renderer,b.ringOrigin,std::max(0.0f,b.ringRadius-1.5f),b.ringRadius,{255,240,215,200},snapshot.obstacles,true);
    }
}
void drawBossBody(SDL_Renderer* renderer, SDL_Texture* texture, const EnemySnapshot& enemy,
                  const BossEncounterSnapshot& boss, const BossVisualTracker& tracker) {
    if (!renderer) return;
    RenderStateGuard guard(renderer); SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    for(const auto& image:tracker.images) bossTexture(renderer,texture,image.bounds,
        static_cast<Uint8>(85*std::max(0.0f,1-image.age/0.18f)),BossTint::Afterimage);
    bossTexture(renderer,texture,enemy.bounds,255,tracker.flashRed()?BossTint::RageFlash:BossTint::Normal);
    // The enraged reactor pulse resumes after the one-time flash.
    if(boss.rageTriggered && !tracker.flashActive()){
        int w=1154,h=1009; if(texture)SDL_QueryTexture(texture,nullptr,nullptr,&w,&h);
        const Rect dest=bossSpriteDestination(enemy.bounds,w,h);
        const Vec2 core{dest.x+dest.w*0.5f,dest.y+dest.h*0.365f};
        const Uint8 alpha=static_cast<Uint8>(45+35*(1+std::sin(tracker.pulseTime*12)));
        bossRingDraw(renderer,core,0,5,{255,180,80,alpha},{},false);
    }
    if(boss.attack==BossAttackPhase::Recover){
        SDL_SetRenderDrawColor(renderer,160,80,60,boss.obstructed?180:100);
        const SDL_FRect box{enemy.bounds.x-2,enemy.bounds.y-2,enemy.bounds.w+4,enemy.bounds.h+4}; SDL_RenderDrawRectF(renderer,&box);
    }
}
void drawBossProjectiles(SDL_Renderer* renderer,const GameSnapshot& snapshot,const BossVisualTracker& tracker){
    if(!renderer || !usesExtendedVisuals(snapshot))return;
    RenderStateGuard guard(renderer); SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    for(const auto& p:snapshot.bossEncounter.projectiles){
        SDL_SetRenderDrawColor(renderer,220,45,55,130);
        SDL_RenderDrawLineF(renderer,p.center.x,p.center.y,p.center.x-p.direction.x*14,p.center.y-p.direction.y*14);
        const Rect b=p.bounds();const SDL_FRect outer{b.x,b.y,b.w,b.h},inner{b.x+1,b.y+1,b.w-2,b.h-2},core{b.x+4,b.y+4,4,4};
        SDL_SetRenderDrawColor(renderer,25,10,15,255);SDL_RenderFillRectF(renderer,&outer);
        SDL_SetRenderDrawColor(renderer,240,65,70,255);SDL_RenderFillRectF(renderer,&inner);
        SDL_SetRenderDrawColor(renderer,255,240,225,255);SDL_RenderFillRectF(renderer,&core);
    }
    for(const auto& spark:tracker.sparks){
        SDL_SetRenderDrawColor(renderer,255,175,80,static_cast<Uint8>(220*std::max(0.0f,1-spark.age/0.12f)));
        for(int i=0;i<4;++i){const float a=i*pi/2;
            SDL_RenderDrawLineF(renderer,spark.position.x,spark.position.y,spark.position.x+5*std::cos(a),spark.position.y+5*std::sin(a));}
    }
}
}//namespace neon::sdl
