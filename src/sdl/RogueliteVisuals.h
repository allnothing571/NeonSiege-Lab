#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <utility>

#include "core/GameSnapshot.h"
#include "core/GameState.h"
#include "core/PresentationEvent.h"
#include "core/Types.h"

struct SDL_Renderer;
struct SDL_Texture;

namespace neon::sdl {

	// Extended-v2 combat visual refresh.
	//
	// Everything here is presentation only. Nothing reads or writes simulation
	// state, consumes events, or draws from a gameplay random engine. The
	// geometry functions are pure so they can be checked without a window; the
	// draw functions only turn that geometry into SDL2 geometry and lines.
	//
	// All sizes, colours and durations below are first-pass visual parameters,
	// not play-tested values.

	struct VisualColor {
		std::uint8_t r = 0;
		std::uint8_t g = 0;
		std::uint8_t b = 0;
	};

	struct RogueliteVisualStyle {
		// FocusFire needle (default-size starting dimensions, in pixels).
		static constexpr VisualColor focusWarmWhite{ 0xFF, 0xF4, 0xE6 };
		static constexpr VisualColor focusOrange{ 0xFF, 0xB1, 0x4A };
		static constexpr float focusHeadLength = 12.0f;
		static constexpr float focusHeadWidth = 3.0f;
		static constexpr float focusTrailLength = 14.0f;

		// ArcLink plasma.
		static constexpr VisualColor arcWhite{ 0xFF, 0xFF, 0xFF };
		static constexpr VisualColor arcViolet{ 0xB7, 0x7A, 0xFF };
		static constexpr float arcBodyWidth = 8.0f;
		static constexpr float arcBodyHeight = 6.0f;
		static constexpr float arcHaloWidth = 12.0f;
		static constexpr float arcHaloHeight = 10.0f;
		static constexpr float arcCoreWidth = 3.0f;
		static constexpr float arcCoreHeight = 2.4f;
		static constexpr float arcTailLength = 16.0f;

		// Size of the default player projectile the dimensions above are
		// authored for; decorations scale with the actual bounds.
		static constexpr float referenceProjectileSize = 8.0f;
		static constexpr float minimumScale = 0.5f;
		static constexpr float maximumScale = 3.0f;

		// Genuine ArcLink discharge.
		static constexpr float lightningLifetime = 0.14f;
		static constexpr int lightningInteriorPoints = 6;
		static constexpr float lightningMaximumDeviation = 6.0f;
		static constexpr int lightningHalvingAttempts = 5;
		static constexpr float lightningSparkLength = 4.0f;
		// A decorated core keeps at least this distance from every obstacle,
		// the width of one glow pass, so the drawn link never grazes a wall.
		static constexpr float lightningClearance = 1.0f;
		// Offset of each of the four glow passes around the core polyline.
		static constexpr float lightningGlowOffset = 1.0f;

		// Aiming indicators.
		static constexpr VisualColor reticleColor{ 0xDC, 0xEB, 0xF5 };
		static constexpr float reticleRadius = 8.0f;
		static constexpr float reticleArcDegrees = 54.0f;
		static constexpr float reticleDotHalfSize = 1.0f;
		static constexpr float markerGap = 6.0f;
		static constexpr float markerLength = 14.0f;
		static constexpr float markerBaseHalfWidth = 2.0f;
	};

	// The single gate for every new visual: roguelite ruleset on the
	// extended content version. The snapshot already normalizes Legacy to
	// Original, and the ruleset is checked as well.
	bool usesExtendedVisuals(const GameSnapshot& snapshot) noexcept;

	enum class ProjectileVisualStyle {
		EnemyDefault,
		PlayerDefault,
		Piercing,
		FocusNeedle,
		ArcPlasma
	};

	// Piercing keeps its existing look in every content version. FocusFire
	// and ArcLink only change under extended visuals, and only for player
	// projectiles. Enemy projectiles never change.
	ProjectileVisualStyle selectProjectileStyle(
		const GameSnapshot& snapshot,
		const ProjectileSnapshot& projectile) noexcept;

	// Centre and unit direction of a projectile. `validCenter` is false for
	// non-finite or empty bounds; `validDirection` is false for a zero or
	// non-finite direction.
	struct ProjectileFrame {
		Vec2 center{};
		Vec2 forward{ 1.0f, 0.0f };
		bool validCenter = false;
		bool validDirection = false;
	};

	ProjectileFrame projectileFrame(
		const ProjectileSnapshot& projectile) noexcept;

	// Scale of the decorations from the projectile's own bounds, clamped.
	// Returns 0 when the bounds are not usable.
	float decorationScale(const Rect& bounds) noexcept;

	struct FocusNeedleGeometry {
		// Outer head: tip, upper shoulder, upper back, lower back, lower
		// shoulder. The core is the same shape, shrunk.
		std::array<Vec2, 5> head{};
		std::array<Vec2, 5> core{};
		// Trail: upper base, lower base, far point.
		std::array<Vec2, 3> trail{};
		// True when the direction was unusable: only a small centred marker
		// (`head` holds a diamond around the centre) is drawn, with no trail.
		bool fallback = false;
	};

	FocusNeedleGeometry buildFocusNeedle(
		const ProjectileFrame& frame,
		float scale) noexcept;

	struct ArcPlasmaGeometry {
		Vec2 center{};
		Vec2 forward{ 1.0f, 0.0f };
		Vec2 bodyRadii{};
		Vec2 haloRadii{};
		Vec2 coreRadii{};
		// Fixed angular tail behind the bullet, starting at the back of the
		// body. Empty when the direction is unusable.
		std::array<Vec2, 5> tail{};
		bool hasTail = false;
	};

	ArcPlasmaGeometry buildArcPlasma(
		const ProjectileFrame& frame,
		float scale) noexcept;

	// One genuine discharge link, from the event's position to its
	// endPosition. The endpoints are kept exactly. Everything that is drawn
	// (core polyline, each glow pass, each spark) is validated against the
	// obstacles once, at creation, and stored; drawing never regenerates or
	// re-checks it.
	struct LightningBolt {
		std::array<Vec2, 8> points{};
		int pointCount = 0;
		bool decorated = false;

		// Glow passes are the core polyline shifted by these offsets: +x, -x,
		// +y, -y. A pass that would touch an obstacle is omitted.
		static constexpr int glowPassCount = 4;
		std::array<Vec2, glowPassCount> glowOffsets{};
		std::array<bool, glowPassCount> glowVisible{};

		// Spark segments: four from the origin, then four from the end. A
		// spark that would touch an obstacle is omitted.
		static constexpr int sparkCount = 8;
		std::array<Vec2, sparkCount> sparkStarts{};
		std::array<Vec2, sparkCount> sparkEnds{};
		std::array<bool, sparkCount> sparkVisible{};
	};

	// Deterministic decoration seed from the event's own fields only.
	std::uint32_t lightningSeed(const PresentationEvent& event) noexcept;

	// Builds the bolt. Returns pointCount == 0 (no link at all) when either
	// endpoint is not finite, or when the event's own straight segment
	// touches an obstacle: an invalid link is suppressed, never drawn through
	// a wall. A decorated core keeps `lightningClearance` from every obstacle;
	// otherwise the clear straight segment is used. A zero-length link keeps
	// its two identical endpoints.
	LightningBolt buildLightningBolt(
		Vec2 start,
		Vec2 end,
		std::uint32_t seed,
		const std::vector<ObstacleSnapshot>& obstacles) noexcept;

	struct ReticleGeometry {
		static constexpr int arcCount = 4;
		static constexpr int pointsPerArc = 7;
		std::array<std::array<Vec2, pointsPerArc>, arcCount> arcs{};
		Vec2 center{};
		bool valid = false;
	};

	ReticleGeometry buildReticle(Vec2 center, float radius) noexcept;

	// Faint tapered marker on the actual aiming ray, starting a fixed gap
	// beyond the player's body. `visible` is false for a zero or non-finite
	// aim, or when the mouse is too close for the marker to fit before it.
	struct DirectionMarkerGeometry {
		// Base left, base right, tip.
		std::array<Vec2, 3> points{};
		float startDistance = 0.0f;
		float endDistance = 0.0f;
		bool visible = false;
	};

	// Distance from the centre of an axis-aligned body to its edge along a
	// unit direction. Returns 0 for an empty body.
	float bodyExitDistance(const Rect& body, Vec2 unitDirection) noexcept;

	DirectionMarkerGeometry buildDirectionMarker(
		const Rect& playerBounds,
		Vec2 aimPosition) noexcept;

	// Only actual extended-v2 Playing draws the reticle and the marker.
	bool shouldDrawAimingIndicators(const GameSnapshot& snapshot) noexcept;

	// Native cursor policy. The arrow is hidden only during actual
	// extended-v2 Playing, while the window has mouse focus and the pointer
	// is inside the game viewport. Every other case shows it.
	struct CursorPolicyInput {
		bool gameplayScreen = false;
		bool extendedVisuals = false;
		GameState state = GameState::Playing;
		bool windowHasMouseFocus = false;
		bool pointerInsideViewport = false;
	};

	bool shouldHideNativeCursor(const CursorPolicyInput& input) noexcept;

	// Letterboxed window point to logical point, matching SDL's logical-size
	// scaling (uniform scale, centred viewport).
	struct LogicalPoint {
		Vec2 position{};
		bool inside = false;
		bool valid = false;
	};

	LogicalPoint windowPointToLogical(
		Vec2 windowPoint,
		int windowWidth,
		int windowHeight,
		int outputWidth,
		int outputHeight,
		int logicalWidth,
		int logicalHeight) noexcept;

	// ---- SDL drawing -------------------------------------------------
	// Each function saves and restores the renderer's blend mode and draw
	// colour. They return false when geometry rendering failed and a line
	// fallback was used instead.

	bool drawFocusNeedle(
		SDL_Renderer* renderer,
		const FocusNeedleGeometry& geometry);

	bool drawArcPlasma(
		SDL_Renderer* renderer,
		const ArcPlasmaGeometry& geometry);

	// intensity is 0..1 (already faded by the caller).
	bool drawLightningBolt(
		SDL_Renderer* renderer,
		const LightningBolt& bolt,
		float intensity);

	// ---- Extended-content Lancer elite ---------------------------------

	struct LancerVisualStyle {
		static constexpr VisualColor gold{ 0xFF, 0xC8, 0x3C };
		static constexpr VisualColor danger{ 0xFF, 0x6A, 0x3A };
		static constexpr VisualColor obstructed{ 0xFF, 0x3C, 0x5A };
		// Reviewed opaque content box of enemy_lancer.png at alpha > 16
		// (the loader crops to it); used when the texture size is unknown.
		static constexpr int contentWidth = 898;
		static constexpr int contentHeight = 984;
		static constexpr float healthBarHeight = 3.0f;
		static constexpr float healthBarGap = 5.0f;
	};

	// Destination of the Lancer sprite: the texture's visible content fitted
	// to the body's height, aspect preserved, centred on the body. The
	// loader has already cropped the texture to that content, so its size
	// is the content size; unusable sizes fall back to the reviewed box.
	Rect lancerSpriteDestination(
		const Rect& body,
		int textureWidth,
		int textureHeight) noexcept;

	// Render-only afterimages of Lancer dashes. Each trail keeps at most
	// three actually observed committed dash positions, newest first. Nothing
	// here touches the simulation.
	struct LancerAfterimage {
		Rect bounds{};
		float age = 0.0f;
	};

	class LancerAfterimageTracker {
	public:
		static constexpr int maximumImages = 3;
		static constexpr float fadeSeconds = 0.18f;

		struct Trail {
			EntityId id = invalidEntityId;
			LancerAttackPhase lastPhase = LancerAttackPhase::Approach;
			Rect lastBounds{};
			std::array<LancerAfterimage, maximumImages> images{};
			int count = 0;
		};

		// Explicit clearing: reset, restart, map change, menu. Identity
		// checks in update() are only additional protection.
		void clear();

		// Observes one rendered snapshot. A position is recorded only when it
		// changed by a dash movement (Dash, or the final Dash-to-Recover
		// step); nothing is predicted or interpolated. Ageing advances only
		// while Playing. A new windup clears that Lancer's old images, and a
		// Lancer that is no longer present loses its trail.
		void update(const GameSnapshot& snapshot, float frameDt);

		const Trail* trailFor(EntityId id) const;
		std::size_t trailCount() const noexcept;

	private:
		bool hasIdentity_ = false;
		std::uint32_t runSeed_ = 0u;
		MapId mapId_ = MapId::Legacy;
		int wave_ = 0;
		std::vector<Trail> trails_{};
	};

	// Draw helpers. Each restores the renderer's draw colour and blend mode,
	// and any texture colour/alpha modulation it changes.
	bool drawLancerDangerRegion(
		SDL_Renderer* renderer,
		const EnemySnapshot& enemy);

	// Draws the texture at the content-fit destination, or a gold
	// rectangle in the body bounds when there is no texture.
	bool drawLancerBody(
		SDL_Renderer* renderer,
		SDL_Texture* texture,
		const Rect& body,
		VisualColor tint,
		std::uint8_t alpha);

	void drawLancerAfterimages(
		SDL_Renderer* renderer,
		SDL_Texture* texture,
		const LancerAfterimageTracker::Trail& trail);

	void drawLancerHealthBar(
		SDL_Renderer* renderer,
		const EnemySnapshot& enemy);

	// Distinct outline while recovering; brighter and doubled after an
	// obstructed dash.
	void drawLancerRecoveryFeedback(
		SDL_Renderer* renderer,
		const EnemySnapshot& enemy);

	// True when a straight segment touches an obstacle (touching counts),
	// optionally with every obstacle grown by `clearance` on each side.
	bool segmentTouchesObstacles(
		Vec2 start,
		Vec2 end,
		const std::vector<ObstacleSnapshot>& obstacles,
		float clearance) noexcept;

	bool drawReticle(
		SDL_Renderer* renderer,
		const ReticleGeometry& geometry);

	bool drawDirectionMarker(
		SDL_Renderer* renderer,
		const DirectionMarkerGeometry& geometry);

	Rect bossSpriteDestination(Rect body, int textureWidth, int textureHeight) noexcept;
	class BossVisualTracker {
	public:
		void clear();
		void update(const GameSnapshot& snapshot, float dt);
		struct Spark { Vec2 position{}; float age = 0; };
		std::vector<LancerAfterimage> images{};
		std::vector<Spark> sparks{};
		float pulseTime = 0;
		// One-time rage flash: three cycles of 0.2 s red + 0.2 s normal (1.2 s of
		// Playing time), started only when this tracker saw the same Boss before
		// rage and then sees rageTriggered become true. Presentation only.
		static constexpr float flashHalfCycle = 0.2f;
		static constexpr int flashCycles = 3;
		bool flashActive() const noexcept { return flashActive_; }
		bool flashRed() const noexcept;
		float flashElapsed() const noexcept { return flashElapsed_; }
		int flashTriggers() const noexcept { return flashTriggers_; }
	private:
		bool flashActive_ = false;
		float flashElapsed_ = 0;
		int flashTriggers_ = 0;
		bool sawCalm_ = false, sawRage_ = false;
		EntityId id_ = invalidEntityId;
		std::uint32_t seed_ = 0;
		MapId map_ = MapId::Legacy;
		Rect previous_{};
		BossAttackPhase previousPhase_ = BossAttackPhase::Stalk;
		int lastImpactSerial_ = 0;
	};
	void drawBossTelegraphs(SDL_Renderer* renderer, const GameSnapshot& snapshot);
	void drawBossBody(SDL_Renderer* renderer, SDL_Texture* texture, const EnemySnapshot& enemy,
	                  const BossEncounterSnapshot& boss, const BossVisualTracker& tracker);
	void drawBossProjectiles(SDL_Renderer* renderer, const GameSnapshot& snapshot, const BossVisualTracker& tracker);

}//namespace neon::sdl
