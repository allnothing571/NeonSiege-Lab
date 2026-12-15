// Extended-v2 combat visual refresh: FocusFire and ArcLink projectiles, the
// genuine ArcLink discharge, and the aiming indicators.
//
// Pure cases check geometry, style selection and policies against values
// worked out by hand in this file. Effect cases drive SdlPresentationEffects
// with constructed events and contexts. Pixel cases draw into an in-memory
// software renderer (no window, assets or GPU). One integration case runs two
// real Simulations in lockstep to show that feeding events to the visuals
// changes nothing in the simulation.

#define SDL_MAIN_HANDLED

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "core/GameEvent.h"
#include "core/GameSnapshot.h"
#include "core/GameplayProfile.h"
#include "core/LineOfSight.h"
#include "core/Obstacle.h"
#include "core/PresentationEvent.h"
#include "core/Simulation.h"
#include "sdl/RogueliteVisuals.h"
#include "sdl/SdlPresentationEffects.h"
#include "sdl/SdlTextRenderer.h"
#include "roguelite_test_support.h"

namespace {

	using neon::GameState;
	using neon::GameplayRuleset;
	using neon::PresentationEvent;
	using neon::PresentationEventType;
	using neon::ProjectileFaction;
	using neon::Rect;
	using neon::RogueliteContentVersion;
	using neon::RogueliteCoreType;
	using neon::Vec2;
	using neon::sdl::ProjectileVisualStyle;
	using neon::sdl::RogueliteVisualStyle;

	constexpr float tolerance = 1e-3f;

	bool closeTo(float actual, float expected, float epsilon = tolerance) {
		return std::fabs(actual - expected) <= epsilon;
	}

	bool closeTo(Vec2 actual, Vec2 expected, float epsilon = tolerance) {
		return closeTo(actual.x, expected.x, epsilon) &&
			closeTo(actual.y, expected.y, epsilon);
	}

	std::string text(Vec2 value) {
		char buffer[96]{};
		std::snprintf(buffer, sizeof(buffer), "(%.4f, %.4f)", value.x, value.y);
		return buffer;
	}

	void checkPoint(const std::string& what, Vec2 actual, Vec2 expected) {
		if (!closeTo(actual, expected)) {
			neon_test::report(__FILE__, __LINE__, what, text(expected), text(actual));
		}
	}

	neon::GameSnapshot makeSnapshot(
		GameplayRuleset ruleset,
		RogueliteContentVersion version,
		RogueliteCoreType core) {
		neon::GameSnapshot snapshot{};
		snapshot.state = GameState::Playing;
		snapshot.ruleset = ruleset;
		snapshot.rogueliteContentVersion = version;
		snapshot.selectedCore = core;
		snapshot.rogueliteStats.focusFire.enabled =
			core == RogueliteCoreType::FocusFire;
		snapshot.rogueliteStats.piercingRounds.enabled =
			core == RogueliteCoreType::PiercingRounds;
		snapshot.rogueliteStats.arcLink.enabled =
			core == RogueliteCoreType::ArcLink;
		return snapshot;
	}

	neon::GameSnapshot extendedSnapshot(RogueliteCoreType core) {
		return makeSnapshot(
			GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended,
			core);
	}

	neon::ProjectileSnapshot playerProjectile(
		Vec2 direction = Vec2{ 1.0f, 0.0f },
		Rect bounds = Rect{ 96.0f, 96.0f, 8.0f, 8.0f }) {
		neon::ProjectileSnapshot projectile{};
		projectile.bounds = bounds;
		projectile.faction = ProjectileFaction::Player;
		projectile.direction = direction;
		return projectile;
	}

	PresentationEvent arcEvent(Vec2 from, Vec2 to, std::uint64_t tick = 7u) {
		PresentationEvent event{};
		event.tick = tick;
		event.type = PresentationEventType::ArcDischarged;
		event.sourceId = 1u;
		event.targetId = 42u;
		event.value = 4;
		event.position = from;
		event.endPosition = to;
		event.hasEndPosition = true;
		return event;
	}

	// Independent segment / rectangle test (slab method, touching counts),
	// written here so the obstacle checks do not rely on the production one.
	bool segmentTouchesRect(Vec2 a, Vec2 b, const Rect& rect) {
		double low = 0.0;
		double high = 1.0;
		const double start[2]{ a.x, a.y };
		const double delta[2]{ b.x - a.x, b.y - a.y };
		const double minimum[2]{ rect.x, rect.y };
		const double maximum[2]{ rect.x + rect.w, rect.y + rect.h };
		for (int axis = 0; axis < 2; ++axis) {
			if (std::fabs(delta[axis]) < 1e-12) {
				if (start[axis] < minimum[axis] || start[axis] > maximum[axis]) {
					return false;
				}
				continue;
			}
			double first = (minimum[axis] - start[axis]) / delta[axis];
			double second = (maximum[axis] - start[axis]) / delta[axis];
			if (first > second) {
				std::swap(first, second);
			}
			low = std::max(low, first);
			high = std::min(high, second);
			if (low > high) {
				return false;
			}
		}
		return true;
	}

	bool boltTouchesRect(const neon::sdl::LightningBolt& bolt, const Rect& rect) {
		for (int index = 1; index < bolt.pointCount; ++index) {
			if (segmentTouchesRect(
				bolt.points[static_cast<std::size_t>(index - 1)],
				bolt.points[static_cast<std::size_t>(index)],
				rect)) {
				return true;
			}
		}
		return false;
	}

	// ------------------------------------------------------------------
	// Style selection and version gate
	// ------------------------------------------------------------------

	void checkVersionGateAndStyleSelection() {
		const neon::ProjectileSnapshot shot = playerProjectile();

		const neon::GameSnapshot legacy = makeSnapshot(
			GameplayRuleset::Legacy, RogueliteContentVersion::Original,
			RogueliteCoreType::FocusFire);
		const neon::GameSnapshot legacyAskingExtended = makeSnapshot(
			GameplayRuleset::Legacy, RogueliteContentVersion::Extended,
			RogueliteCoreType::ArcLink);
		const neon::GameSnapshot original = makeSnapshot(
			GameplayRuleset::Roguelite, RogueliteContentVersion::Original,
			RogueliteCoreType::FocusFire);
		const neon::GameSnapshot originalArc = makeSnapshot(
			GameplayRuleset::Roguelite, RogueliteContentVersion::Original,
			RogueliteCoreType::ArcLink);

		CHECK_FALSE("legacy is not extended", neon::sdl::usesExtendedVisuals(legacy));
		CHECK_FALSE(
			"legacy asking for extended is not extended",
			neon::sdl::usesExtendedVisuals(legacyAskingExtended));
		CHECK_FALSE("original is not extended", neon::sdl::usesExtendedVisuals(original));
		CHECK_TRUE(
			"roguelite extended is extended",
			neon::sdl::usesExtendedVisuals(extendedSnapshot(RogueliteCoreType::None)));

		const auto styleIs = [&shot](const neon::GameSnapshot& snapshot, ProjectileVisualStyle expected) {
			return neon::sdl::selectProjectileStyle(snapshot, shot) == expected;
		};

		CHECK_TRUE("legacy focus keeps the default shot",
			styleIs(legacy, ProjectileVisualStyle::PlayerDefault));
		CHECK_TRUE("legacy asking extended keeps the default shot",
			styleIs(legacyAskingExtended, ProjectileVisualStyle::PlayerDefault));
		CHECK_TRUE("original focus keeps the default shot",
			styleIs(original, ProjectileVisualStyle::PlayerDefault));
		CHECK_TRUE("original arc keeps the default shot",
			styleIs(originalArc, ProjectileVisualStyle::PlayerDefault));
		CHECK_TRUE("extended focus uses the needle",
			styleIs(extendedSnapshot(RogueliteCoreType::FocusFire),
				ProjectileVisualStyle::FocusNeedle));
		CHECK_TRUE("extended arc uses the plasma",
			styleIs(extendedSnapshot(RogueliteCoreType::ArcLink),
				ProjectileVisualStyle::ArcPlasma));
		CHECK_TRUE("extended without a core keeps the default shot",
			styleIs(extendedSnapshot(RogueliteCoreType::None),
				ProjectileVisualStyle::PlayerDefault));
		CHECK_TRUE("extended piercing core without the piercing flag keeps the default shot",
			styleIs(extendedSnapshot(RogueliteCoreType::PiercingRounds),
				ProjectileVisualStyle::PlayerDefault));

		neon::GameSnapshot disabledFocus = extendedSnapshot(RogueliteCoreType::FocusFire);
		disabledFocus.rogueliteStats.focusFire.enabled = false;
		CHECK_TRUE("a focus core whose bonus is not enabled keeps the default shot",
			styleIs(disabledFocus, ProjectileVisualStyle::PlayerDefault));
	}

	void checkEnemyAndPiercingProjectilesUnchanged() {
		neon::ProjectileSnapshot enemy = playerProjectile();
		enemy.faction = ProjectileFaction::Enemy;
		for (const RogueliteCoreType core : {
			RogueliteCoreType::None, RogueliteCoreType::FocusFire,
			RogueliteCoreType::PiercingRounds, RogueliteCoreType::ArcLink }) {
			CHECK_TRUE("enemy projectiles never change",
				neon::sdl::selectProjectileStyle(extendedSnapshot(core), enemy) ==
					ProjectileVisualStyle::EnemyDefault);
		}

		neon::ProjectileSnapshot piercing = playerProjectile(Vec2{ 0.6f, 0.8f });
		piercing.piercing = true;
		const std::array<neon::GameSnapshot, 3> snapshots{ {
			makeSnapshot(GameplayRuleset::Legacy, RogueliteContentVersion::Original,
				RogueliteCoreType::PiercingRounds),
			makeSnapshot(GameplayRuleset::Roguelite, RogueliteContentVersion::Original,
				RogueliteCoreType::PiercingRounds),
			extendedSnapshot(RogueliteCoreType::PiercingRounds) } };
		for (const neon::GameSnapshot& snapshot : snapshots) {
			CHECK_TRUE("piercing keeps its existing drawing in every version",
				neon::sdl::selectProjectileStyle(snapshot, piercing) ==
					ProjectileVisualStyle::Piercing);
		}

		// The existing piercing gate falls back to the default texture for a
		// zero or non-finite direction; that stays the same.
		neon::ProjectileSnapshot stationary = playerProjectile(Vec2{ 0.0f, 0.0f });
		stationary.piercing = true;
		CHECK_TRUE("stationary piercing shot keeps the default fallback",
			neon::sdl::selectProjectileStyle(
				extendedSnapshot(RogueliteCoreType::PiercingRounds), stationary) ==
				ProjectileVisualStyle::PlayerDefault);
		neon::ProjectileSnapshot broken = playerProjectile(Vec2{ NAN, 1.0f });
		broken.piercing = true;
		CHECK_TRUE("non-finite piercing direction keeps the default fallback",
			neon::sdl::selectProjectileStyle(
				extendedSnapshot(RogueliteCoreType::PiercingRounds), broken) ==
				ProjectileVisualStyle::PlayerDefault);
	}

	// ------------------------------------------------------------------
	// Projectile frames and geometry
	// ------------------------------------------------------------------

	void checkProjectileFrameAndInvalidInputs() {
		const neon::sdl::ProjectileFrame frame = neon::sdl::projectileFrame(
			playerProjectile(Vec2{ 3.0f, 4.0f }, Rect{ 10.0f, 20.0f, 8.0f, 6.0f }));
		CHECK_TRUE("centre is valid", frame.validCenter);
		checkPoint("centre from bounds", frame.center, Vec2{ 14.0f, 23.0f });
		CHECK_TRUE("direction is valid", frame.validDirection);
		checkPoint("unit direction", frame.forward, Vec2{ 0.6f, 0.8f });

		const float infinity = std::numeric_limits<float>::infinity();
		for (const Vec2 direction : {
			Vec2{ 0.0f, 0.0f }, Vec2{ NAN, 0.0f }, Vec2{ 0.0f, infinity },
			Vec2{ 1e-6f, 0.0f } }) {
			const neon::sdl::ProjectileFrame invalid =
				neon::sdl::projectileFrame(playerProjectile(direction));
			CHECK_FALSE("zero, tiny or non-finite direction is invalid",
				invalid.validDirection);
			CHECK_TRUE("the centre stays usable", invalid.validCenter);
		}

		for (const Rect bounds : {
			Rect{ NAN, 0.0f, 8.0f, 8.0f }, Rect{ 0.0f, 0.0f, 0.0f, 8.0f },
			Rect{ 0.0f, 0.0f, 8.0f, -1.0f } }) {
			const neon::sdl::ProjectileFrame invalid = neon::sdl::projectileFrame(
				playerProjectile(Vec2{ 1.0f, 0.0f }, bounds));
			CHECK_FALSE("non-finite or empty bounds are invalid", invalid.validCenter);
			CHECK_TRUE("an unusable centre keeps the default shot",
				neon::sdl::selectProjectileStyle(
					extendedSnapshot(RogueliteCoreType::FocusFire),
					playerProjectile(Vec2{ 1.0f, 0.0f }, bounds)) ==
					ProjectileVisualStyle::PlayerDefault);
		}
	}

	void checkDecorationScale() {
		CHECK_TRUE("8 px is the reference size",
			closeTo(neon::sdl::decorationScale(Rect{ 0, 0, 8, 8 }), 1.0f));
		CHECK_TRUE("16 px doubles",
			closeTo(neon::sdl::decorationScale(Rect{ 0, 0, 16, 16 }), 2.0f));
		CHECK_TRUE("the smaller side decides",
			closeTo(neon::sdl::decorationScale(Rect{ 0, 0, 16, 8 }), 1.0f));
		CHECK_TRUE("tiny bounds clamp to 0.5",
			closeTo(neon::sdl::decorationScale(Rect{ 0, 0, 2, 2 }), 0.5f));
		CHECK_TRUE("huge bounds clamp to 3",
			closeTo(neon::sdl::decorationScale(Rect{ 0, 0, 100, 100 }), 3.0f));
		CHECK_TRUE("empty bounds give 0",
			closeTo(neon::sdl::decorationScale(Rect{ 0, 0, 0, 8 }), 0.0f));
		CHECK_TRUE("non-finite bounds give 0",
			closeTo(neon::sdl::decorationScale(Rect{ 0, 0, NAN, 8 }), 0.0f));
	}

	neon::sdl::ProjectileFrame frameAt(Vec2 center, Vec2 forward, bool validDirection = true) {
		neon::sdl::ProjectileFrame frame{};
		frame.center = center;
		frame.forward = forward;
		frame.validCenter = true;
		frame.validDirection = validDirection;
		return frame;
	}

	void checkFocusNeedleGeometry() {
		// Horizontal, scale 1: head 12 px long (+6 / -6), 3 px wide, trail 14 px.
		const neon::sdl::FocusNeedleGeometry right = neon::sdl::buildFocusNeedle(
			frameAt(Vec2{ 100.0f, 50.0f }, Vec2{ 1.0f, 0.0f }), 1.0f);
		CHECK_FALSE("needle is not a fallback", right.fallback);
		checkPoint("tip", right.head[0], Vec2{ 106.0f, 50.0f });
		checkPoint("upper shoulder", right.head[1], Vec2{ 101.0f, 51.5f });
		checkPoint("upper back", right.head[2], Vec2{ 94.0f, 50.75f });
		checkPoint("lower back", right.head[3], Vec2{ 94.0f, 49.25f });
		checkPoint("lower shoulder", right.head[4], Vec2{ 101.0f, 48.5f });
		checkPoint("core tip", right.core[0], Vec2{ 105.0f, 50.0f });
		checkPoint("trail far point", right.trail[2], Vec2{ 80.0f, 50.0f });
		CHECK_TRUE("head is 12 px long",
			closeTo(right.head[0].x - right.head[2].x, 12.0f));
		CHECK_TRUE("head is 3 px wide",
			closeTo(right.head[1].y - right.head[4].y, 3.0f));
		CHECK_TRUE("trail is 14 px long",
			closeTo(right.trail[0].x - right.trail[2].x, 14.0f));

		// Vertical (down the screen): left of travel is -x.
		const neon::sdl::FocusNeedleGeometry down = neon::sdl::buildFocusNeedle(
			frameAt(Vec2{ 100.0f, 50.0f }, Vec2{ 0.0f, 1.0f }), 1.0f);
		checkPoint("vertical tip", down.head[0], Vec2{ 100.0f, 56.0f });
		checkPoint("vertical upper shoulder", down.head[1], Vec2{ 98.5f, 51.0f });
		checkPoint("vertical trail far point", down.trail[2], Vec2{ 100.0f, 30.0f });

		// Diagonal.
		const float d = std::sqrt(0.5f);
		const neon::sdl::FocusNeedleGeometry diagonal = neon::sdl::buildFocusNeedle(
			frameAt(Vec2{ 100.0f, 50.0f }, Vec2{ d, d }), 1.0f);
		checkPoint("diagonal tip", diagonal.head[0],
			Vec2{ 100.0f + 6.0f * d, 50.0f + 6.0f * d });
		checkPoint("diagonal trail far point", diagonal.trail[2],
			Vec2{ 100.0f - 20.0f * d, 50.0f - 20.0f * d });

		// Scale 2.
		const neon::sdl::FocusNeedleGeometry big = neon::sdl::buildFocusNeedle(
			frameAt(Vec2{ 100.0f, 50.0f }, Vec2{ 1.0f, 0.0f }), 2.0f);
		checkPoint("scaled tip", big.head[0], Vec2{ 112.0f, 50.0f });
		checkPoint("scaled trail", big.trail[2], Vec2{ 60.0f, 50.0f });

		// Every point finite and within the bounded decoration radius.
		for (const neon::sdl::FocusNeedleGeometry& geometry : { right, down, diagonal }) {
			for (const Vec2 point : geometry.head) {
				CHECK_TRUE("head point bounded",
					std::isfinite(point.x) && std::isfinite(point.y) &&
					std::hypot(point.x - 100.0f, point.y - 50.0f) <= 20.0f + tolerance);
			}
			for (const Vec2 point : geometry.trail) {
				CHECK_TRUE("trail point bounded",
					std::hypot(point.x - 100.0f, point.y - 50.0f) <= 20.0f + tolerance);
			}
		}

		// Invalid direction: a visible centred diamond, no trail.
		const neon::sdl::FocusNeedleGeometry fallback = neon::sdl::buildFocusNeedle(
			frameAt(Vec2{ 100.0f, 50.0f }, Vec2{ 1.0f, 0.0f }, false), 1.0f);
		CHECK_TRUE("invalid direction falls back", fallback.fallback);
		checkPoint("fallback diamond right", fallback.head[0], Vec2{ 102.5f, 50.0f });
		checkPoint("fallback diamond top", fallback.head[3], Vec2{ 100.0f, 47.5f });
		checkPoint("fallback has no trail", fallback.trail[2], Vec2{ 100.0f, 50.0f });
	}

	void checkArcPlasmaGeometryStableTail() {
		const neon::sdl::ArcPlasmaGeometry plasma = neon::sdl::buildArcPlasma(
			frameAt(Vec2{ 100.0f, 50.0f }, Vec2{ 1.0f, 0.0f }), 1.0f);
		checkPoint("body radii 8 x 6", plasma.bodyRadii, Vec2{ 4.0f, 3.0f });
		checkPoint("halo radii 12 x 10", plasma.haloRadii, Vec2{ 6.0f, 5.0f });
		checkPoint("core radii", plasma.coreRadii, Vec2{ 1.5f, 1.2f });
		CHECK_TRUE("tail present", plasma.hasTail);
		checkPoint("tail 0", plasma.tail[0], Vec2{ 96.0f, 50.0f });
		checkPoint("tail 1", plasma.tail[1], Vec2{ 92.0f, 52.0f });
		checkPoint("tail 2", plasma.tail[2], Vec2{ 88.0f, 48.0f });
		checkPoint("tail 3", plasma.tail[3], Vec2{ 84.0f, 51.5f });
		checkPoint("tail 4", plasma.tail[4], Vec2{ 80.0f, 50.0f });
		CHECK_TRUE("tail is 16 px long",
			closeTo(plasma.tail[0].x - plasma.tail[4].x, 16.0f));

		// Upwards: left of travel is +x. The tail stays behind the bullet.
		const neon::sdl::ArcPlasmaGeometry up = neon::sdl::buildArcPlasma(
			frameAt(Vec2{ 100.0f, 50.0f }, Vec2{ 0.0f, -1.0f }), 1.0f);
		checkPoint("upwards tail 1", up.tail[1], Vec2{ 102.0f, 58.0f });
		for (const Vec2 point : up.tail) {
			CHECK_TRUE("tail behind the bullet", point.y >= 54.0f - tolerance);
		}

		// Same input, same tail: nothing is regenerated per frame.
		const neon::sdl::ArcPlasmaGeometry again = neon::sdl::buildArcPlasma(
			frameAt(Vec2{ 100.0f, 50.0f }, Vec2{ 1.0f, 0.0f }), 1.0f);
		for (std::size_t index = 0; index < plasma.tail.size(); ++index) {
			CHECK_TRUE("tail is stable",
				plasma.tail[index].x == again.tail[index].x &&
				plasma.tail[index].y == again.tail[index].y);
		}

		const neon::sdl::ArcPlasmaGeometry still = neon::sdl::buildArcPlasma(
			frameAt(Vec2{ 100.0f, 50.0f }, Vec2{ 1.0f, 0.0f }, false), 1.0f);
		CHECK_FALSE("no tail without a direction", still.hasTail);
		checkPoint("body still drawn at the centre", still.center, Vec2{ 100.0f, 50.0f });
	}

	// ------------------------------------------------------------------
	// Lightning
	// ------------------------------------------------------------------

	void checkLightningEndpointsBoundsAndStability() {
		const std::vector<neon::ObstacleSnapshot> none{};
		const Vec2 start{ 100.0f, 100.0f };
		const Vec2 end{ 240.0f, 100.0f };
		const neon::sdl::LightningBolt bolt =
			neon::sdl::buildLightningBolt(start, end, 12345u, none);

		CHECK_EQ("eight points: both ends and six interior", 8, bolt.pointCount);
		CHECK_TRUE("decorated", bolt.decorated);
		CHECK_TRUE("start kept exactly",
			bolt.points[0].x == start.x && bolt.points[0].y == start.y);
		CHECK_TRUE("end kept exactly",
			bolt.points[7].x == end.x && bolt.points[7].y == end.y);

		bool anyDeviation = false;
		for (int index = 1; index <= 6; ++index) {
			const Vec2 point = bolt.points[static_cast<std::size_t>(index)];
			CHECK_TRUE("interior point evenly spaced along the link",
				closeTo(point.x, 100.0f + 140.0f * static_cast<float>(index) / 7.0f));
			CHECK_TRUE("lateral deviation at most 6 px",
				std::fabs(point.y - 100.0f) <= 6.0f + 1e-4f);
			anyDeviation = anyDeviation || std::fabs(point.y - 100.0f) > 0.01f;
		}
		CHECK_TRUE("the link is actually jagged", anyDeviation);

		const neon::sdl::LightningBolt again =
			neon::sdl::buildLightningBolt(start, end, 12345u, none);
		bool identical = again.pointCount == bolt.pointCount;
		for (int index = 0; identical && index < bolt.pointCount; ++index) {
			identical =
				again.points[static_cast<std::size_t>(index)].x ==
					bolt.points[static_cast<std::size_t>(index)].x &&
				again.points[static_cast<std::size_t>(index)].y ==
					bolt.points[static_cast<std::size_t>(index)].y;
		}
		CHECK_TRUE("same seed gives the same geometry", identical);

		// Selected seeds: at least two of them differ (no claim about all pairs).
		std::vector<float> firstOffsets{};
		for (const std::uint32_t seed : { 1u, 2u, 3u, 4u }) {
			firstOffsets.push_back(
				neon::sdl::buildLightningBolt(start, end, seed, none).points[1].y);
		}
		bool seedsDiffer = false;
		for (std::size_t index = 1; index < firstOffsets.size(); ++index) {
			seedsDiffer = seedsDiffer || firstOffsets[index] != firstOffsets[0];
		}
		CHECK_TRUE("selected seeds decorate differently", seedsDiffer);

		// Diagonal: perpendicular distance and position along the link.
		const Vec2 a{ 10.0f, 10.0f };
		const Vec2 b{ 110.0f, 110.0f };
		const neon::sdl::LightningBolt diagonal =
			neon::sdl::buildLightningBolt(a, b, 99u, none);
		const float length = std::hypot(100.0f, 100.0f);
		for (int index = 1; index <= 6; ++index) {
			const Vec2 p = diagonal.points[static_cast<std::size_t>(index)];
			const float along = ((p.x - a.x) * 100.0f + (p.y - a.y) * 100.0f) / length;
			const float across =
				std::fabs((p.x - a.x) * 100.0f - (p.y - a.y) * 100.0f) / length;
			CHECK_TRUE("diagonal deviation at most 6 px", across <= 6.0f + 1e-3f);
			CHECK_TRUE("diagonal point position along the link",
				closeTo(along, length * static_cast<float>(index) / 7.0f, 1e-2f));
		}

		// Short link: deviation limited to a quarter of its length.
		const neon::sdl::LightningBolt shortLink = neon::sdl::buildLightningBolt(
			Vec2{ 0.0f, 0.0f }, Vec2{ 8.0f, 0.0f }, 5u, none);
		for (int index = 1; index + 1 < shortLink.pointCount; ++index) {
			CHECK_TRUE("short link deviation at most 2 px",
				std::fabs(shortLink.points[static_cast<std::size_t>(index)].y) <= 2.0f + 1e-4f);
		}

		const neon::sdl::LightningBolt zero = neon::sdl::buildLightningBolt(
			Vec2{ 5.0f, 5.0f }, Vec2{ 5.0f, 5.0f }, 1u, none);
		CHECK_EQ("zero-length link keeps two points", 2, zero.pointCount);
		CHECK_FALSE("zero-length link is not decorated", zero.decorated);

		const neon::sdl::LightningBolt invalid = neon::sdl::buildLightningBolt(
			Vec2{ NAN, 5.0f }, Vec2{ 5.0f, 5.0f }, 1u, none);
		CHECK_EQ("non-finite endpoint gives no link", 0, invalid.pointCount);

		// Seeds come from the event's own fields only.
		const PresentationEvent event = arcEvent(start, end);
		CHECK_EQ("same event, same seed",
			neon::sdl::lightningSeed(event), neon::sdl::lightningSeed(arcEvent(start, end)));
		CHECK_NE("a different tick changes the seed",
			neon::sdl::lightningSeed(event),
			neon::sdl::lightningSeed(arcEvent(start, end, 8u)));
	}

	Rect grownBy(const Rect& rect, float amount) {
		return Rect{
			rect.x - amount, rect.y - amount,
			rect.w + amount * 2.0f, rect.h + amount * 2.0f };
	}

	bool shiftedBoltTouchesRect(
		const neon::sdl::LightningBolt& bolt,
		Vec2 offset,
		const Rect& rect) {
		for (int index = 1; index < bolt.pointCount; ++index) {
			const Vec2 a = bolt.points[static_cast<std::size_t>(index - 1)];
			const Vec2 b = bolt.points[static_cast<std::size_t>(index)];
			if (segmentTouchesRect(
				Vec2{ a.x + offset.x, a.y + offset.y },
				Vec2{ b.x + offset.x, b.y + offset.y },
				rect)) {
				return true;
			}
		}
		return false;
	}

	// Every glow pass and spark is visible exactly when it stays clear of
	// every obstacle, checked independently of the production test.
	void checkDecorationVisibility(
		const std::string& label,
		const neon::sdl::LightningBolt& bolt,
		const std::vector<neon::ObstacleSnapshot>& obstacles) {

		for (std::size_t pass = 0; pass < bolt.glowOffsets.size(); ++pass) {
			bool touches = false;
			for (const neon::ObstacleSnapshot& obstacle : obstacles) {
				touches = touches ||
					shiftedBoltTouchesRect(bolt, bolt.glowOffsets[pass], obstacle.bounds);
			}
			CHECK_EQ(label + ": glow pass " + std::to_string(pass) +
				" shown exactly when clear", !touches, bolt.glowVisible[pass]);
		}
		for (std::size_t spark = 0; spark < bolt.sparkEnds.size(); ++spark) {
			bool touches = false;
			for (const neon::ObstacleSnapshot& obstacle : obstacles) {
				touches = touches || segmentTouchesRect(
					bolt.sparkStarts[spark], bolt.sparkEnds[spark], obstacle.bounds);
			}
			CHECK_EQ(label + ": spark " + std::to_string(spark) +
				" shown exactly when clear", !touches, bolt.sparkVisible[spark]);
			CHECK_TRUE(label + ": spark length is 4 px", closeTo(
				std::hypot(bolt.sparkEnds[spark].x - bolt.sparkStarts[spark].x,
					bolt.sparkEnds[spark].y - bolt.sparkStarts[spark].y), 4.0f));
		}
	}

	void checkLightningObstacleSafetyAndStraightFallback() {
		const Vec2 start{ 100.0f, 100.5f };
		const Vec2 end{ 240.0f, 100.5f };

		// 1. A legal narrow corridor: the straight link is 0.5 px clear of
		//    both walls, so it is valid, but no decorated path can keep the
		//    1 px clearance. The straight fallback is required, and the glow
		//    passes that would touch the walls are omitted.
		const std::vector<neon::ObstacleSnapshot> corridor{
			neon::ObstacleSnapshot{ Rect{ 120.0f, 96.5f, 100.0f, 3.5f } },
			neon::ObstacleSnapshot{ Rect{ 120.0f, 101.0f, 100.0f, 3.5f } } };
		for (const neon::ObstacleSnapshot& wall : corridor) {
			CHECK_FALSE("corridor fixture: the straight link is legal",
				segmentTouchesRect(start, end, wall.bounds));
		}
		for (const std::uint32_t seed : { 1u, 2u, 3u, 4u, 5u }) {
			const neon::sdl::LightningBolt bolt =
				neon::sdl::buildLightningBolt(start, end, seed, corridor);
			CHECK_EQ("corridor: straight fallback required", 2, bolt.pointCount);
			CHECK_FALSE("corridor: not decorated", bolt.decorated);
			CHECK_TRUE("corridor: exact endpoints",
				bolt.points[0].x == start.x && bolt.points[0].y == start.y &&
				bolt.points[1].x == end.x && bolt.points[1].y == end.y);
			// +x and -x passes stay on y = 100.5 (clear); +y and -y would
			// touch the walls.
			CHECK_TRUE("corridor: horizontal glow passes kept",
				bolt.glowVisible[0] && bolt.glowVisible[1]);
			CHECK_TRUE("corridor: vertical glow passes omitted",
				!bolt.glowVisible[2] && !bolt.glowVisible[3]);
			checkDecorationVisibility("corridor", bolt, corridor);
		}

		// 2. A thin obstacle just below the link: a decorated core keeps a
		//    1 px clearance; otherwise the clear straight link is used.
		const std::vector<neon::ObstacleSnapshot> beside{
			neon::ObstacleSnapshot{ Rect{ 120.0f, 102.0f, 100.0f, 2.0f } } };
		for (const std::uint32_t seed : { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u }) {
			const neon::sdl::LightningBolt bolt =
				neon::sdl::buildLightningBolt(start, end, seed, beside);
			CHECK_TRUE("beside: a valid link exists", bolt.pointCount >= 2);
			if (bolt.pointCount < 2) {
				continue;
			}
			CHECK_TRUE("beside: endpoints kept",
				bolt.points[0].x == start.x && bolt.points[0].y == start.y &&
				bolt.points[static_cast<std::size_t>(bolt.pointCount - 1)].x == end.x &&
				bolt.points[static_cast<std::size_t>(bolt.pointCount - 1)].y == end.y);
			CHECK_FALSE("beside: the core never touches the obstacle",
				boltTouchesRect(bolt, beside.front().bounds));
			if (bolt.decorated) {
				CHECK_FALSE("beside: a decorated core keeps 1 px clearance",
					boltTouchesRect(bolt, grownBy(beside.front().bounds, 1.0f)));
				for (int index = 1; index + 1 < bolt.pointCount; ++index) {
					CHECK_TRUE("beside: deviation still bounded",
						std::fabs(bolt.points[static_cast<std::size_t>(index)].y - 100.5f) <=
							6.0f + 1e-4f);
				}
			}
			else {
				CHECK_EQ("beside: fallback is the straight link", 2, bolt.pointCount);
			}
			checkDecorationVisibility("beside", bolt, beside);
		}

		// 3. An obstructed baseline is invalid: no link at all, not a
		//    straight line through the wall.
		const std::vector<neon::ObstacleSnapshot> wall{
			neon::ObstacleSnapshot{ Rect{ 170.0f, 80.0f, 2.0f, 40.0f } } };
		CHECK_TRUE("wall fixture: the straight link is blocked",
			segmentTouchesRect(start, end, wall.front().bounds));
		const neon::sdl::LightningBolt blocked =
			neon::sdl::buildLightningBolt(start, end, 3u, wall);
		CHECK_EQ("blocked baseline suppresses the link", 0, blocked.pointCount);

		neon::sdl::SdlPresentationEffects effects{};
		neon::sdl::PresentationVisualContext context{};
		context.extendedVisuals = true;
		context.obstacles = &wall;
		effects.update(0.0f, { arcEvent(start, end) }, context);
		CHECK_EQ("no effect for a blocked link", 0, static_cast<int>(effects.effectCount()));

		// 4. Near-wall sparks: the link ends 2.5 px before a wall, so the
		//    end spark pointing at the wall is omitted, the others kept.
		const Vec2 sparkStart{ 100.5f, 60.5f };
		const Vec2 sparkEnd{ 200.5f, 60.5f };
		const std::vector<neon::ObstacleSnapshot> endWall{
			neon::ObstacleSnapshot{ Rect{ 203.0f, 50.0f, 10.0f, 20.0f } } };
		for (const std::uint32_t seed : { 11u, 12u, 13u }) {
			const neon::sdl::LightningBolt bolt =
				neon::sdl::buildLightningBolt(sparkStart, sparkEnd, seed, endWall);
			CHECK_TRUE("end wall: a valid link exists", bolt.pointCount >= 2);
			if (bolt.pointCount < 2) {
				continue;
			}
			// End spark 2 points at the base angle 0 (towards the wall),
			// within +-0.5 rad, so it reaches at least 3.5 px towards it.
			CHECK_FALSE("end wall: the spark towards the wall is omitted",
				bolt.sparkVisible[6]);
			CHECK_TRUE("end wall: the spark away from the wall is kept",
				bolt.sparkVisible[4]);
			checkDecorationVisibility("end wall", bolt, endWall);
		}
	}

	struct SoftwareCanvas {
		SDL_Surface* surface = nullptr;
		SDL_Renderer* renderer = nullptr;

		SoftwareCanvas(int width, int height) {
			surface = SDL_CreateRGBSurfaceWithFormat(
				0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
			renderer = surface != nullptr
				? SDL_CreateSoftwareRenderer(surface)
				: nullptr;
		}

		~SoftwareCanvas() {
			if (renderer != nullptr) {
				SDL_DestroyRenderer(renderer);
			}
			if (surface != nullptr) {
				SDL_FreeSurface(surface);
			}
		}

		SoftwareCanvas(const SoftwareCanvas&) = delete;
		SoftwareCanvas& operator=(const SoftwareCanvas&) = delete;

		bool ready() const {
			return renderer != nullptr;
		}
	};


	// ------------------------------------------------------------------
	// Presentation effects
	// ------------------------------------------------------------------

	neon::sdl::PresentationVisualContext extendedContext(
		const std::vector<neon::ObstacleSnapshot>& obstacles,
		bool paused = false) {
		neon::sdl::PresentationVisualContext context{};
		context.extendedVisuals = true;
		context.paused = paused;
		context.obstacles = &obstacles;
		return context;
	}

	void checkExtendedArcEffectLifecyclePauseReset() {
		const std::vector<neon::ObstacleSnapshot> none{};
		neon::sdl::SdlPresentationEffects effects{};
		const Vec2 from{ 100.0f, 100.0f };
		const Vec2 to{ 200.0f, 130.0f };

		effects.update(0.0f, { arcEvent(from, to) }, extendedContext(none));
		std::vector<neon::sdl::ExtendedArcLinkView> links = effects.extendedArcLinks();
		CHECK_EQ("one event, one link", 1, static_cast<int>(links.size()));
		CHECK_EQ("one timed effect for the whole link", 1, static_cast<int>(effects.effectCount()));
		if (links.empty()) {
			return;
		}
		const neon::sdl::LightningBolt created = links.front().bolt;
		CHECK_TRUE("lifetime is 0.14 s", closeTo(links.front().duration, 0.14f));
		CHECK_TRUE("starts at full intensity", closeTo(links.front().intensity, 1.0f));
		CHECK_TRUE("link starts at the event position",
			created.points[0].x == from.x && created.points[0].y == from.y);
		CHECK_TRUE("link ends at the event end position",
			created.points[static_cast<std::size_t>(created.pointCount - 1)].x == to.x &&
			created.points[static_cast<std::size_t>(created.pointCount - 1)].y == to.y);

		effects.update(0.10f, {}, extendedContext(none));
		links = effects.extendedArcLinks();
		CHECK_EQ("still alive at 0.10 s", 1, static_cast<int>(links.size()));
		if (!links.empty()) {
			const float fraction = 0.04f / 0.14f;
			CHECK_TRUE("fast quadratic fade", closeTo(links.front().intensity, fraction * fraction));
			bool same = links.front().bolt.pointCount == created.pointCount;
			for (int index = 0; same && index < created.pointCount; ++index) {
				same = links.front().bolt.points[static_cast<std::size_t>(index)].x ==
					created.points[static_cast<std::size_t>(index)].x &&
					links.front().bolt.points[static_cast<std::size_t>(index)].y ==
					created.points[static_cast<std::size_t>(index)].y;
			}
			CHECK_TRUE("geometry captured once, no jitter", same);
		}

		// Paused: frozen, however long the frame.
		effects.update(5.0f, {}, extendedContext(none, true));
		links = effects.extendedArcLinks();
		CHECK_EQ("frozen while paused", 1, static_cast<int>(links.size()));
		if (!links.empty()) {
			CHECK_TRUE("remaining time unchanged while paused",
				closeTo(links.front().remaining, 0.04f));
		}

		effects.update(0.05f, {}, extendedContext(none));
		CHECK_EQ("gone after 0.14 s of unpaused time", 0,
			static_cast<int>(effects.extendedArcLinks().size()));

		// Reset clears.
		effects.update(0.0f, { arcEvent(from, to) }, extendedContext(none));
		effects.reset();
		CHECK_EQ("reset clears every link", 0, static_cast<int>(effects.effectCount()));

		// No fake links: no end position, or a non-finite one, draws nothing.
		PresentationEvent noEnd = arcEvent(from, to);
		noEnd.hasEndPosition = false;
		effects.update(0.0f, { noEnd, arcEvent(from, Vec2{ NAN, 1.0f }) },
			extendedContext(none));
		CHECK_EQ("no link without a valid end point", 0,
			static_cast<int>(effects.effectCount()));

		// Two accepted targets: two independent links from the same primary.
		effects.update(0.0f, {
			arcEvent(from, Vec2{ 160.0f, 60.0f }),
			arcEvent(from, Vec2{ 150.0f, 160.0f }) }, extendedContext(none));
		links = effects.extendedArcLinks();
		CHECK_EQ("two events, two links", 2, static_cast<int>(links.size()));
		for (const neon::sdl::ExtendedArcLinkView& link : links) {
			CHECK_TRUE("every link starts at the primary",
				link.bolt.points[0].x == from.x && link.bolt.points[0].y == from.y);
		}

		// Bounded storage.
		effects.reset();
		std::vector<PresentationEvent> burst{};
		for (int index = 0; index < 40; ++index) {
			burst.push_back(arcEvent(
				from,
				Vec2{ 200.0f, 100.0f + static_cast<float>(index) },
				static_cast<std::uint64_t>(100 + index)));
		}
		effects.update(0.0f, burst, extendedContext(none));
		CHECK_TRUE("effects stay bounded", effects.effectCount() <= 32u);
	}

	void checkLegacyArcEffectAndOtherEffectsUnchanged() {
		const std::vector<neon::ObstacleSnapshot> none{};
		neon::sdl::SdlPresentationEffects effects{};
		const PresentationEvent event = arcEvent(Vec2{ 0, 0 }, Vec2{ 50, 0 });

		// Original two-argument update: the old 0.10 s straight link.
		effects.update(0.0f, { event });
		CHECK_EQ("v1 keeps one old-style effect", 1, static_cast<int>(effects.effectCount()));
		CHECK_EQ("v1 makes no extended link", 0,
			static_cast<int>(effects.extendedArcLinks().size()));
		effects.update(0.09f, {});
		CHECK_EQ("v1 link alive at 0.09 s", 1, static_cast<int>(effects.effectCount()));
		effects.update(0.02f, {});
		CHECK_EQ("v1 link gone after 0.10 s", 0, static_cast<int>(effects.effectCount()));

		// A non-extended context keeps the old timing even when paused.
		effects.update(0.0f, { event }, neon::sdl::PresentationVisualContext{});
		neon::sdl::PresentationVisualContext pausedOriginal{};
		pausedOriginal.paused = true;
		effects.update(0.11f, {}, pausedOriginal);
		CHECK_EQ("v1 timing is unchanged while paused", 0,
			static_cast<int>(effects.effectCount()));

		// Unrelated effects keep their timing under extended visuals.
		PresentationEvent died{};
		died.type = PresentationEventType::EnemyDied;
		died.value = 100;
		effects.update(0.0f, { died }, extendedContext(none));
		effects.update(0.59f, {}, extendedContext(none));
		CHECK_EQ("death effect alive at 0.59 s", 1, static_cast<int>(effects.effectCount()));
		effects.update(0.02f, {}, extendedContext(none, true));
		CHECK_EQ("death effect keeps its original timing", 0,
			static_cast<int>(effects.effectCount()));

		PresentationEvent hit{};
		hit.type = PresentationEventType::ProjectileHit;
		effects.update(0.0f, { hit }, extendedContext(none));
		CHECK_EQ("hit effect still created", 1, static_cast<int>(effects.effectCount()));
		CHECK_EQ("hit effect is not an arc link", 0,
			static_cast<int>(effects.extendedArcLinks().size()));
	}

	// ------------------------------------------------------------------
	// Aiming indicators, cursor policy, coordinate mapping
	// ------------------------------------------------------------------

	void checkReticleGeometry() {
		const neon::sdl::ReticleGeometry reticle =
			neon::sdl::buildReticle(Vec2{ 300.0f, 200.0f }, 8.0f);
		CHECK_TRUE("reticle valid", reticle.valid);
		for (const auto& arc : reticle.arcs) {
			for (const Vec2 point : arc) {
				CHECK_TRUE("every arc point on the 8 px ring",
					closeTo(std::hypot(point.x - 300.0f, point.y - 200.0f), 8.0f));
			}
		}
		checkPoint("right arc middle", reticle.arcs[0][3], Vec2{ 308.0f, 200.0f });
		checkPoint("lower arc middle", reticle.arcs[1][3], Vec2{ 300.0f, 208.0f });
		checkPoint("left arc middle", reticle.arcs[2][3], Vec2{ 292.0f, 200.0f });
		checkPoint("upper arc middle", reticle.arcs[3][3], Vec2{ 300.0f, 192.0f });

		// Separated arcs: each spans 54 degrees, leaving 36-degree gaps.
		const float rad = 3.14159265f / 180.0f;
		checkPoint("right arc end at +27 degrees", reticle.arcs[0][6],
			Vec2{ 300.0f + 8.0f * std::cos(27.0f * rad), 200.0f + 8.0f * std::sin(27.0f * rad) });
		checkPoint("lower arc start at +63 degrees", reticle.arcs[1][0],
			Vec2{ 300.0f + 8.0f * std::cos(63.0f * rad), 200.0f + 8.0f * std::sin(63.0f * rad) });

		CHECK_FALSE("non-finite centre is invalid",
			neon::sdl::buildReticle(Vec2{ NAN, 0.0f }, 8.0f).valid);
		CHECK_FALSE("zero radius is invalid",
			neon::sdl::buildReticle(Vec2{ 0.0f, 0.0f }, 0.0f).valid);
	}

	void checkDirectionMarkerGeometry() {
		const Rect body{ 100.0f, 100.0f, 48.0f, 48.0f };

		const neon::sdl::DirectionMarkerGeometry right =
			neon::sdl::buildDirectionMarker(body, Vec2{ 300.0f, 124.0f });
		CHECK_TRUE("marker visible", right.visible);
		CHECK_TRUE("starts 6 px beyond the body edge", closeTo(right.startDistance, 30.0f));
		CHECK_TRUE("14 px long", closeTo(right.endDistance - right.startDistance, 14.0f));
		checkPoint("base left", right.points[0], Vec2{ 154.0f, 126.0f });
		checkPoint("base right", right.points[1], Vec2{ 154.0f, 122.0f });
		checkPoint("tip", right.points[2], Vec2{ 168.0f, 124.0f });

		const neon::sdl::DirectionMarkerGeometry down =
			neon::sdl::buildDirectionMarker(body, Vec2{ 124.0f, 400.0f });
		checkPoint("vertical tip", down.points[2], Vec2{ 124.0f, 168.0f });

		const neon::sdl::DirectionMarkerGeometry diagonal =
			neon::sdl::buildDirectionMarker(body, Vec2{ 324.0f, 324.0f });
		const float exit = 24.0f / std::sqrt(0.5f);
		CHECK_TRUE("diagonal body exit from the corner",
			closeTo(diagonal.startDistance, exit + 6.0f));
		const float tip = (exit + 20.0f) * std::sqrt(0.5f);
		checkPoint("diagonal tip", diagonal.points[2], Vec2{ 124.0f + tip, 124.0f + tip });

		// A wide, short body: the exit depends on the direction.
		const Rect wide{ 100.0f, 100.0f, 60.0f, 20.0f };
		CHECK_TRUE("wide body, horizontal exit",
			closeTo(neon::sdl::buildDirectionMarker(wide, Vec2{ 400.0f, 110.0f }).startDistance, 36.0f));
		CHECK_TRUE("wide body, vertical exit",
			closeTo(neon::sdl::buildDirectionMarker(wide, Vec2{ 130.0f, 400.0f }).startDistance, 16.0f));
		CHECK_TRUE("bodyExitDistance of an empty body is 0",
			closeTo(neon::sdl::bodyExitDistance(Rect{ 0, 0, 0, 0 }, Vec2{ 1, 0 }), 0.0f));

		CHECK_FALSE("zero aim omits the marker",
			neon::sdl::buildDirectionMarker(body, Vec2{ 124.0f, 124.0f }).visible);
		CHECK_FALSE("non-finite aim omits the marker",
			neon::sdl::buildDirectionMarker(body, Vec2{ NAN, 124.0f }).visible);
		CHECK_FALSE("a mouse too close omits the marker",
			neon::sdl::buildDirectionMarker(body, Vec2{ 164.0f, 124.0f }).visible);

		// Never connects to the mouse: it stops short of the reticle.
		const neon::sdl::DirectionMarkerGeometry shortAim =
			neon::sdl::buildDirectionMarker(body, Vec2{ 174.0f, 124.0f });
		CHECK_TRUE("short aim still visible", shortAim.visible);
		CHECK_TRUE("stops 10 px before the mouse", closeTo(shortAim.endDistance, 40.0f));
	}

	void checkAimingIndicatorGate() {
		for (const GameState state : {
			GameState::Playing, GameState::Paused, GameState::Intermission,
			GameState::UpgradeSelection, GameState::Gameover, GameState::Victory }) {
			neon::GameSnapshot extended = extendedSnapshot(RogueliteCoreType::None);
			extended.state = state;
			CHECK_EQ("extended indicators only while Playing",
				state == GameState::Playing,
				neon::sdl::shouldDrawAimingIndicators(extended));

			neon::GameSnapshot original = makeSnapshot(
				GameplayRuleset::Roguelite, RogueliteContentVersion::Original,
				RogueliteCoreType::None);
			original.state = state;
			CHECK_FALSE("original never draws them",
				neon::sdl::shouldDrawAimingIndicators(original));

			neon::GameSnapshot legacy = makeSnapshot(
				GameplayRuleset::Legacy, RogueliteContentVersion::Original,
				RogueliteCoreType::None);
			legacy.state = state;
			CHECK_FALSE("legacy never draws them",
				neon::sdl::shouldDrawAimingIndicators(legacy));
		}
	}

	void checkCursorPolicy() {
		int combinations = 0;
		for (const GameState state : {
			GameState::Playing, GameState::Paused, GameState::Intermission,
			GameState::UpgradeSelection, GameState::Gameover, GameState::Victory }) {
			for (const bool gameplay : { false, true }) {
				for (const bool extended : { false, true }) {
					for (const bool focus : { false, true }) {
						for (const bool inside : { false, true }) {
							neon::sdl::CursorPolicyInput input{};
							input.gameplayScreen = gameplay;
							input.extendedVisuals = extended;
							input.state = state;
							input.windowHasMouseFocus = focus;
							input.pointerInsideViewport = inside;
							const bool expected =
								gameplay && extended && focus && inside &&
								state == GameState::Playing;
							CHECK_EQ("cursor hidden only in extended Playing with focus inside",
								expected, neon::sdl::shouldHideNativeCursor(input));
							++combinations;
						}
					}
				}
			}
		}
		CHECK_EQ("every combination checked", 96, combinations);
	}

	void checkWindowPointToLogical() {
		const neon::sdl::LogicalPoint same = neon::sdl::windowPointToLogical(
			Vec2{ 640.0f, 360.0f }, 1280, 720, 1280, 720, 1280, 720);
		CHECK_TRUE("same size maps 1:1", same.valid && same.inside);
		checkPoint("same size point", same.position, Vec2{ 640.0f, 360.0f });

		const neon::sdl::LogicalPoint scaled = neon::sdl::windowPointToLogical(
			Vec2{ 800.0f, 450.0f }, 1600, 900, 1600, 900, 1280, 720);
		checkPoint("1.25 scale", scaled.position, Vec2{ 640.0f, 360.0f });
		CHECK_TRUE("scaled point inside", scaled.inside);

		// Horizontal letterbox: 80 px bars at 1440 x 720.
		CHECK_FALSE("left bar is outside", neon::sdl::windowPointToLogical(
			Vec2{ 40.0f, 360.0f }, 1440, 720, 1440, 720, 1280, 720).inside);
		CHECK_TRUE("viewport left edge is inside", neon::sdl::windowPointToLogical(
			Vec2{ 80.0f, 360.0f }, 1440, 720, 1440, 720, 1280, 720).inside);
		CHECK_FALSE("right bar is outside", neon::sdl::windowPointToLogical(
			Vec2{ 1360.0f, 360.0f }, 1440, 720, 1440, 720, 1280, 720).inside);

		// High-DPI: window points are scaled to output pixels first.
		const neon::sdl::LogicalPoint dpi = neon::sdl::windowPointToLogical(
			Vec2{ 400.0f, 225.0f }, 800, 450, 1600, 900, 1280, 720);
		checkPoint("high-DPI point", dpi.position, Vec2{ 640.0f, 360.0f });

		CHECK_FALSE("invalid sizes are not valid", neon::sdl::windowPointToLogical(
			Vec2{ 1.0f, 1.0f }, 0, 720, 1280, 720, 1280, 720).valid);
		CHECK_FALSE("non-finite point is not valid", neon::sdl::windowPointToLogical(
			Vec2{ NAN, 1.0f }, 1280, 720, 1280, 720, 1280, 720).valid);
	}

	// ------------------------------------------------------------------
	// Software-renderer pixels (no window, assets or GPU)
	// ------------------------------------------------------------------

	struct Pixel {
		Uint8 r = 0;
		Uint8 g = 0;
		Uint8 b = 0;
	};

	Pixel pixelAt(SDL_Surface* surface, int x, int y) {
		Pixel pixel{};
		if (surface == nullptr || x < 0 || y < 0 || x >= surface->w || y >= surface->h) {
			return pixel;
		}
		const Uint8* row = static_cast<const Uint8*>(surface->pixels) +
			static_cast<std::ptrdiff_t>(y) * surface->pitch;
		Uint32 value = 0;
		std::memcpy(&value, row + static_cast<std::ptrdiff_t>(x) * 4, sizeof(value));
		Uint8 alpha = 0;
		SDL_GetRGBA(value, surface->format, &pixel.r, &pixel.g, &pixel.b, &alpha);
		return pixel;
	}

	void clear(SDL_Renderer* renderer) {
		SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
		SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
		SDL_RenderClear(renderer);
	}

	bool isBlack(const Pixel& pixel) {
		return pixel.r == 0 && pixel.g == 0 && pixel.b == 0;
	}

	// Brightest pixel in the 3 x 3 block around (x, y), so a check does not
	// depend on how a half-pixel coordinate is rounded by the rasterizer.
	Pixel brightestNear(SDL_Surface* surface, int x, int y) {
		Pixel brightest{};
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				const Pixel sample = pixelAt(surface, x + dx, y + dy);
				if (sample.r + sample.g + sample.b >
					brightest.r + brightest.g + brightest.b) {
					brightest = sample;
				}
			}
		}
		return brightest;
	}

	// Every pixel whose centre lies inside the rectangle, one pixel in from
	// each edge (to stay clear of edge rasterization), is still black.
	bool rectInteriorIsBlack(SDL_Surface* surface, const Rect& rect) {
		const int left = static_cast<int>(std::ceil(rect.x)) + 1;
		const int top = static_cast<int>(std::ceil(rect.y)) + 1;
		const int right = static_cast<int>(std::floor(rect.x + rect.w)) - 1;
		const int bottom = static_cast<int>(std::floor(rect.y + rect.h)) - 1;
		for (int y = top; y < bottom; ++y) {
			for (int x = left; x < right; ++x) {
				if (!isBlack(pixelAt(surface, x, y))) {
					return false;
				}
			}
		}
		return true;
	}

	// Drawn decorations never land inside an obstacle: the corridor walls
	// (vertical glow passes omitted) and the wall next to the link's end
	// (the spark towards it omitted) stay black, while the link itself is
	// drawn.
	void checkLightningDecorationsStayOutOfObstaclesInPixels() {
		SoftwareCanvas canvas{ 260, 140 };
		if (!canvas.ready()) {
			neon_test::report(__FILE__, __LINE__,
				"software renderer available", "a renderer", SDL_GetError());
			return;
		}

		const std::vector<neon::ObstacleSnapshot> corridor{
			neon::ObstacleSnapshot{ Rect{ 120.0f, 96.5f, 100.0f, 3.5f } },
			neon::ObstacleSnapshot{ Rect{ 120.0f, 101.0f, 100.0f, 3.5f } } };
		const neon::sdl::LightningBolt corridorBolt = neon::sdl::buildLightningBolt(
			Vec2{ 100.0f, 100.5f }, Vec2{ 240.0f, 100.5f }, 1u, corridor);
		clear(canvas.renderer);
		neon::sdl::drawLightningBolt(canvas.renderer, corridorBolt, 1.0f);
		SDL_RenderFlush(canvas.renderer);
		CHECK_FALSE("corridor link is drawn",
			isBlack(brightestNear(canvas.surface, 170, 100)));
		for (const neon::ObstacleSnapshot& wall : corridor) {
			CHECK_TRUE("nothing drawn inside a corridor wall",
				rectInteriorIsBlack(canvas.surface, wall.bounds));
		}

		const Rect endWall{ 203.0f, 50.0f, 10.0f, 20.0f };
		const std::vector<neon::ObstacleSnapshot> endWalls{
			neon::ObstacleSnapshot{ endWall } };
		for (const std::uint32_t seed : { 11u, 12u, 13u }) {
			const neon::sdl::LightningBolt bolt = neon::sdl::buildLightningBolt(
				Vec2{ 100.5f, 60.5f }, Vec2{ 200.5f, 60.5f }, seed, endWalls);
			clear(canvas.renderer);
			neon::sdl::drawLightningBolt(canvas.renderer, bolt, 1.0f);
			SDL_RenderFlush(canvas.renderer);
			CHECK_FALSE("link end is drawn",
				isBlack(brightestNear(canvas.surface, 200, 60)));
			CHECK_TRUE("nothing drawn inside the wall next to the link's end",
				rectInteriorIsBlack(canvas.surface, endWall));
		}
	}

	void checkSoftwareRendererPixels() {
		SDL_Surface* surface =
			SDL_CreateRGBSurfaceWithFormat(0, 160, 120, 32, SDL_PIXELFORMAT_ARGB8888);
		SDL_Renderer* renderer =
			surface != nullptr ? SDL_CreateSoftwareRenderer(surface) : nullptr;
		if (renderer == nullptr) {
			neon_test::report(__FILE__, __LINE__,
				"software renderer available", "a renderer", SDL_GetError());
			if (surface != nullptr) {
				SDL_FreeSurface(surface);
			}
			return;
		}

		const Vec2 center{ 80.5f, 60.5f };

		// Needle: warm core/orange on the axis, nothing far away. The draw
		// call restores the caller's colour and blend mode.
		clear(renderer);
		SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
		SDL_SetRenderDrawColor(renderer, 1, 2, 3, 4);
		neon::sdl::drawFocusNeedle(renderer, neon::sdl::buildFocusNeedle(
			frameAt(center, Vec2{ 1.0f, 0.0f }), 1.0f));
		SDL_RenderFlush(renderer);
		Uint8 r = 0, g = 0, b = 0, a = 0;
		SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
		SDL_BlendMode blend = SDL_BLENDMODE_BLEND;
		SDL_GetRenderDrawBlendMode(renderer, &blend);
		CHECK_TRUE("draw colour restored", r == 1 && g == 2 && b == 3 && a == 4);
		CHECK_TRUE("blend mode restored", blend == SDL_BLENDMODE_NONE);
		const Pixel needle = pixelAt(surface, 82, 60);
		CHECK_TRUE("needle head is warm and bright",
			needle.r > 200 && needle.g > 150 && needle.r >= needle.b);
		const Pixel distant = pixelAt(surface, 80, 20);
		CHECK_TRUE("nothing drawn far from the needle",
			distant.r == 0 && distant.g == 0 && distant.b == 0);

		// Plasma: white core, violet halo.
		clear(renderer);
		neon::sdl::drawArcPlasma(renderer, neon::sdl::buildArcPlasma(
			frameAt(center, Vec2{ 1.0f, 0.0f }), 1.0f));
		SDL_RenderFlush(renderer);
		const Pixel core = pixelAt(surface, 80, 60);
		CHECK_TRUE("plasma core is white", core.r > 200 && core.g > 200 && core.b > 200);
		const Pixel halo = pixelAt(surface, 85, 60);
		CHECK_TRUE("plasma halo is violet", halo.b > halo.g && halo.b > 30);

		// Lightning core along a straight link.
		clear(renderer);
		neon::sdl::LightningBolt bolt{};
		bolt.points[0] = Vec2{ 20.5f, 30.5f };
		bolt.points[1] = Vec2{ 140.5f, 30.5f };
		bolt.pointCount = 2;
		neon::sdl::drawLightningBolt(renderer, bolt, 1.0f);
		SDL_RenderFlush(renderer);
		const Pixel link = brightestNear(surface, 80, 30);
		CHECK_TRUE("lightning core is bright", link.r > 180 && link.g > 180 && link.b > 180);

		// Reticle: lit on the ring at 0 degrees, dark in the 45-degree gap.
		clear(renderer);
		neon::sdl::drawReticle(renderer, neon::sdl::buildReticle(center, 8.0f));
		SDL_RenderFlush(renderer);
		Pixel brightest{};
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				const Pixel sample = pixelAt(surface, 88 + dx, 60 + dy);
				if (sample.r + sample.g + sample.b > brightest.r + brightest.g + brightest.b) {
					brightest = sample;
				}
			}
		}
		CHECK_TRUE("reticle arc drawn at 0 degrees",
			brightest.r > 150 && brightest.g > 150 && brightest.b > 150);
		const Pixel gap = pixelAt(surface, 86, 66);
		CHECK_TRUE("reticle gap at 45 degrees stays dark",
			gap.r < 60 && gap.g < 60 && gap.b < 60);
		const Pixel dot = pixelAt(surface, 80, 60);
		CHECK_TRUE("reticle centre dot drawn", dot.r > 150 && dot.g > 150 && dot.b > 150);

		// Direction marker beyond a 48 px body.
		clear(renderer);
		neon::sdl::drawDirectionMarker(renderer, neon::sdl::buildDirectionMarker(
			Rect{ 40.0f, 40.5f, 48.0f, 48.0f }, Vec2{ 158.0f, 64.5f }));
		SDL_RenderFlush(renderer);
		const Pixel marker = pixelAt(surface, 97, 64);
		CHECK_TRUE("faint marker drawn beyond the body", marker.r > 30 && marker.b > 30);
		const Pixel inside = pixelAt(surface, 80, 64);
		CHECK_TRUE("nothing drawn inside the body",
			inside.r == 0 && inside.g == 0 && inside.b == 0);

		SDL_DestroyRenderer(renderer);
		SDL_FreeSurface(surface);
	}

	// ------------------------------------------------------------------
	// Integration: visuals never touch the simulation
	// ------------------------------------------------------------------

	bool sameEvent(const PresentationEvent& first, const PresentationEvent& second) {
		return first.tick == second.tick &&
			first.type == second.type &&
			first.sourceId == second.sourceId &&
			first.targetId == second.targetId &&
			first.value == second.value &&
			first.position.x == second.position.x &&
			first.position.y == second.position.y &&
			first.hasEndPosition == second.hasEndPosition &&
			first.endPosition.x == second.endPosition.x &&
			first.endPosition.y == second.endPosition.y;
	}

	bool sameGameEvent(const neon::GameEvent& first, const neon::GameEvent& second) {
		return first.tick == second.tick &&
			first.type == second.type &&
			first.sourceKind == second.sourceKind &&
			first.sourceId == second.sourceId &&
			first.targetKind == second.targetKind &&
			first.targetId == second.targetId &&
			first.value == second.value &&
			first.position.x == second.position.x &&
			first.position.y == second.position.y;
	}

	bool sameRect(const Rect& first, const Rect& second) {
		return first.x == second.x && first.y == second.y &&
			first.w == second.w && first.h == second.h;
	}

	// The gameplay-relevant snapshot fields compared between the two runs.
	bool sameSnapshotState(
		const neon::GameSnapshot& first,
		const neon::GameSnapshot& second) {
		if (first.state != second.state ||
			first.score != second.score ||
			first.currentWave != second.currentWave ||
			first.selectedCore != second.selectedCore ||
			first.arcCharge != second.arcCharge ||
			first.player.health != second.player.health ||
			!sameRect(first.player.bounds, second.player.bounds) ||
			first.enemies.size() != second.enemies.size() ||
			first.projectiles.size() != second.projectiles.size()) {
			return false;
		}
		for (std::size_t index = 0; index < first.enemies.size(); ++index) {
			if (first.enemies[index].id != second.enemies[index].id ||
				first.enemies[index].health != second.enemies[index].health ||
				!sameRect(first.enemies[index].bounds, second.enemies[index].bounds)) {
				return false;
			}
		}
		for (std::size_t index = 0; index < first.projectiles.size(); ++index) {
			if (first.projectiles[index].faction != second.projectiles[index].faction ||
				!sameRect(first.projectiles[index].bounds, second.projectiles[index].bounds)) {
				return false;
			}
		}
		return true;
	}

	std::string describeRun(const neon::GameSnapshot& snapshot) {
		char buffer[192]{};
		std::snprintf(buffer, sizeof(buffer),
			"state=%d wave=%d enemies=%d core=%d arcEnabled=%d arcCharge=%d hp=%d",
			static_cast<int>(snapshot.state), snapshot.currentWave,
			static_cast<int>(snapshot.enemies.size()),
			static_cast<int>(snapshot.selectedCore),
			snapshot.rogueliteStats.arcLink.enabled ? 1 : 0,
			snapshot.arcCharge, snapshot.player.health);
		return buffer;
	}

	// Nearest living enemy with a clear line of sight from the player's centre.
	bool nearestVisibleEnemy(const neon::GameSnapshot& snapshot, Vec2& target) {
		std::vector<neon::Obstacle> obstacles{};
		for (const neon::ObstacleSnapshot& obstacle : snapshot.obstacles) {
			obstacles.emplace_back(obstacle.bounds);
		}
		const Vec2 origin{
			snapshot.player.bounds.x + snapshot.player.bounds.w * 0.5f,
			snapshot.player.bounds.y + snapshot.player.bounds.h * 0.5f };
		bool found = false;
		float best = 0.0f;
		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			if (!enemy.alive) {
				continue;
			}
			const Vec2 center{
				enemy.bounds.x + enemy.bounds.w * 0.5f,
				enemy.bounds.y + enemy.bounds.h * 0.5f };
			const float distance = std::hypot(center.x - origin.x, center.y - origin.y);
			if ((!found || distance < best) &&
				neon::hasLineOfSight(origin, center, obstacles)) {
				found = true;
				best = distance;
				target = center;
			}
		}
		return found;
	}

	// Genuine ArcLink evidence, through the public interface only.
	//
	// Two identical Simulations run in lockstep on the same commands. Wave 1
	// is cleared, the offered ArcLink core is selected by identity and
	// verified, and wave 2 produces real direct hits and real secondary
	// discharges. Every genuine ArcDischarged event of the first run is fed
	// to SdlPresentationEffects and must create exactly one extended link with
	// the event's own endpoints; the links are then drawn through the real
	// effects render path into an in-memory software renderer. Gameplay
	// events, presentation events and snapshot state of both runs must stay
	// identical throughout.
	//
	// Test-only combat values: enemy contact and projectile damage are 0, so
	// the player is never hurt and the arc charge is never broken; enemies
	// have 60 health so they survive several hits; the shot is fast and
	// accurate. Nothing here changes production code.
	void checkGenuineArcLinkDischargeIntegration() {
		neon::GameplayConfig config = neon::makeProductionGameplayConfig(
			GameplayRuleset::Roguelite,
			RogueliteContentVersion::Extended);
		config.randomSeed = 20261007u;
		config.maximumWaves = 2;
		config.waveIntermissionDuration = 0.0f;
		config.enemyContactDamage = 0;
		config.enemyProjectileDamage = 0;
		config.enemyHealth = 60;
		config.shooterHealth = 60;
		config.shooterRetreatDistance = 0.0f;
		config.shooterApproachDistance = 0.0f;
		config.fireInterval = 0.05f;
		config.magazineCapacity = 200;
		config.playerProjectileSpeed = 1500.0f;
		config.playerProjectileSpreadDegrees = 0.0f;

		SoftwareCanvas canvas{ 1280, 720 };
		if (!canvas.ready()) {
			neon_test::report(__FILE__, __LINE__,
				"genuine arc setup: software renderer available", "a renderer", SDL_GetError());
			return;
		}
		const neon::sdl::SdlTextRenderer textRenderer{};

		neon::Simulation rendered{ config };
		neon::Simulation plain{ config };
		neon::sdl::SdlPresentationEffects effects{};
		constexpr float stepSeconds = 1.0f / 60.0f;

		bool identical = true;
		bool arcSelected = false;
		bool selectionVerified = false;
		int directHitsAfterSelection = 0;
		int genuineArcEvents = 0;
		int linksCreated = 0;
		int linksMatched = 0;
		int renderedLinkFrames = 0;
		int litLinkOrigins = 0;
		std::string setupFailure;

		for (int step = 0; step < 60 * 60 * 4 && identical; ++step) {
			const neon::GameSnapshot before = rendered.snapshot();
			if (before.state == GameState::Gameover ||
				before.state == GameState::Victory ||
				genuineArcEvents >= 3) {
				break;
			}

			neon::InputCommand command{};
			if (before.state == GameState::UpgradeSelection) {
				int arcIndex = -1;
				for (int index = 0; index < before.rogueliteOptionCount; ++index) {
					const neon::RogueliteOptionSnapshot& option =
						before.rogueliteOptions[static_cast<std::size_t>(index)];
					if (option.kind == neon::RogueliteOptionKind::Core &&
						option.core == RogueliteCoreType::ArcLink) {
						arcIndex = index;
					}
				}
				if (before.panelKind != neon::UpgradePanelKind::RogueliteCore ||
					arcIndex < 0) {
					setupFailure = "the core panel did not offer ArcLink";
					break;
				}
				command.upgradeSelection = arcIndex;
			}
			else if (before.state == GameState::Playing) {
				Vec2 target{};
				if (nearestVisibleEnemy(before, target)) {
					command.aimPosition = target;
					command.fireHeld = true;
				}
			}

			rendered.step(command, stepSeconds);
			plain.step(command, stepSeconds);

			const std::vector<neon::GameEvent> renderedGameEvents = rendered.consumeEvents();
			const std::vector<neon::GameEvent> plainGameEvents = plain.consumeEvents();
			const std::vector<PresentationEvent> renderedEvents =
				rendered.consumePresentationEvents();
			const std::vector<PresentationEvent> plainEvents =
				plain.consumePresentationEvents();
			const neon::GameSnapshot after = rendered.snapshot();
			const neon::GameSnapshot plainAfter = plain.snapshot();

			identical = renderedGameEvents.size() == plainGameEvents.size() &&
				renderedEvents.size() == plainEvents.size() &&
				sameSnapshotState(after, plainAfter);
			for (std::size_t index = 0; identical && index < renderedGameEvents.size(); ++index) {
				identical = sameGameEvent(renderedGameEvents[index], plainGameEvents[index]);
			}
			for (std::size_t index = 0; identical && index < renderedEvents.size(); ++index) {
				identical = sameEvent(renderedEvents[index], plainEvents[index]);
			}

			bool selectedThisStep = false;
			for (const neon::GameEvent& event : renderedGameEvents) {
				if (event.type == neon::GameEventType::CoreSelected &&
					event.value == static_cast<int>(RogueliteCoreType::ArcLink)) {
					arcSelected = true;
					selectedThisStep = true;
				}
				if (arcSelected && !selectedThisStep &&
					event.type == neon::GameEventType::ProjectileHit &&
					event.targetKind == neon::GameEntityKind::Enemy) {
					++directHitsAfterSelection;
				}
			}
			if (command.upgradeSelection >= 0) {
				selectionVerified = selectedThisStep &&
					after.selectedCore == RogueliteCoreType::ArcLink &&
					after.rogueliteStats.arcLink.enabled;
				if (!selectionVerified) {
					setupFailure = "ArcLink selection was not confirmed: " + describeRun(after);
					break;
				}
			}

			// Feed the genuine presentation events to the visuals.
			neon::sdl::PresentationVisualContext context{};
			context.extendedVisuals = neon::sdl::usesExtendedVisuals(after);
			context.paused = after.state == GameState::Paused;
			context.obstacles = &after.obstacles;
			effects.update(stepSeconds, renderedEvents, context);

			// Links created by this update still have their full lifetime;
			// older ones have already been decremented.
			const std::vector<neon::sdl::ExtendedArcLinkView> links =
				effects.extendedArcLinks();
			std::vector<bool> used(links.size(), false);
			int newLinks = 0;
			for (const neon::sdl::ExtendedArcLinkView& link : links) {
				if (link.remaining == link.duration) {
					++newLinks;
				}
			}
			linksCreated += newLinks;

			std::vector<Vec2> origins{};
			for (const PresentationEvent& event : renderedEvents) {
				if (event.type != PresentationEventType::ArcDischarged ||
					!event.hasEndPosition) {
					continue;
				}
				++genuineArcEvents;
				for (std::size_t index = 0; index < links.size(); ++index) {
					const neon::sdl::LightningBolt& bolt = links[index].bolt;
					if (used[index] ||
						links[index].remaining != links[index].duration ||
						bolt.pointCount < 2) {
						continue;
					}
					const Vec2 first = bolt.points[0];
					const Vec2 last = bolt.points[static_cast<std::size_t>(bolt.pointCount - 1)];
					if (first.x == event.position.x && first.y == event.position.y &&
						last.x == event.endPosition.x && last.y == event.endPosition.y) {
						used[index] = true;
						++linksMatched;
						origins.push_back(event.position);
						break;
					}
				}
			}

			// Draw through the real effects render path.
			if (newLinks > 0) {
				clear(canvas.renderer);
				effects.render(canvas.renderer, textRenderer);
				SDL_RenderFlush(canvas.renderer);
				++renderedLinkFrames;
				for (const Vec2 origin : origins) {
					if (!isBlack(brightestNear(canvas.surface,
						static_cast<int>(std::floor(origin.x)),
						static_cast<int>(std::floor(origin.y))))) {
						++litLinkOrigins;
					}
				}
			}
		}

		const neon::GameSnapshot finalState = rendered.snapshot();
		if (!setupFailure.empty()) {
			neon_test::report(__FILE__, __LINE__,
				"genuine arc setup", "ArcLink selected and verified", setupFailure);
			return;
		}

		CHECK_TRUE("both runs stay identical: gameplay events, presentation events and state",
			identical);
		CHECK_TRUE("ArcLink was selected by identity and its bonus verified (" +
			describeRun(finalState) + ")", selectionVerified);
		CHECK_TRUE("real direct hits after the selection (" +
			std::to_string(directHitsAfterSelection) + ")", directHitsAfterSelection >= 3);
		CHECK_TRUE("at least one genuine secondary discharge (" + describeRun(finalState) + ")",
			genuineArcEvents >= 1);
		CHECK_EQ("every genuine discharge created exactly one link",
			genuineArcEvents, linksCreated);
		CHECK_EQ("every genuine discharge has a link with its own endpoints",
			genuineArcEvents, linksMatched);
		CHECK_TRUE("the effects render path drew the new links", renderedLinkFrames >= 1);
		CHECK_EQ("every drawn link is visible at its origin", linksMatched, litLinkOrigins);
	}

	void runAll() {
		SDL_SetMainReady();

		NEON_TEST_CASE(checkVersionGateAndStyleSelection);
		NEON_TEST_CASE(checkEnemyAndPiercingProjectilesUnchanged);
		NEON_TEST_CASE(checkProjectileFrameAndInvalidInputs);
		NEON_TEST_CASE(checkDecorationScale);
		NEON_TEST_CASE(checkFocusNeedleGeometry);
		NEON_TEST_CASE(checkArcPlasmaGeometryStableTail);
		NEON_TEST_CASE(checkLightningEndpointsBoundsAndStability);
		NEON_TEST_CASE(checkLightningObstacleSafetyAndStraightFallback);
		NEON_TEST_CASE(checkExtendedArcEffectLifecyclePauseReset);
		NEON_TEST_CASE(checkLegacyArcEffectAndOtherEffectsUnchanged);
		NEON_TEST_CASE(checkReticleGeometry);
		NEON_TEST_CASE(checkDirectionMarkerGeometry);
		NEON_TEST_CASE(checkAimingIndicatorGate);
		NEON_TEST_CASE(checkCursorPolicy);
		NEON_TEST_CASE(checkWindowPointToLogical);
		NEON_TEST_CASE(checkSoftwareRendererPixels);
		NEON_TEST_CASE(checkLightningDecorationsStayOutOfObstaclesInPixels);
		NEON_TEST_CASE(checkGenuineArcLinkDischargeIntegration);
	}

}//namespace

NEON_TEST_MAIN()
