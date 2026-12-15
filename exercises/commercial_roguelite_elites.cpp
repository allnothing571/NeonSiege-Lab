// Extended roguelite content: the Lancer elite (first batch).
//
// Module cases check the sweep geometry, the danger region and the attack
// state machine against values worked out by hand in this file. Spawn cases
// call the public WaveManager directly. Simulation cases drive the real
// Simulation through InputCommand only: there is no test-only setter for
// positions, health or attack state. Visual cases check the texture
// registration, sprite fitting, afterimage history and render-state
// restoration with an in-memory software renderer.
//
// All tuning values are untested starting points; these cases check the
// implemented rules, not balance.

#define SDL_MAIN_HANDLED

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "core/Collision.h"
#include "core/Enemy.h"
#include "core/GameEvent.h"
#include "core/GameplayConfig.h"
#include "core/GameplayProfile.h"
#include "core/LineOfSight.h"
#include "core/MapCatalog.h"
#include "core/Obstacle.h"
#include "core/ReplayTape.h"
#include "core/RogueliteLancerAttackSystem.h"
#include "core/Simulation.h"
#include "core/SweptAabb.h"
#include "core/WaveManager.h"
#include "sdl/AssetManager.h"
#include "sdl/RogueliteVisuals.h"
#include "sdl/SdlAssetCatalog.h"
#include "roguelite_test_support.h"

namespace {

	using neon::EnemyKind;
	using neon::EntityId;
	using neon::GameEntityKind;
	using neon::GameEventType;
	using neon::GameState;
	using neon::GameplayRuleset;
	using neon::InputCommand;
	using neon::LancerAttackPhase;
	using neon::LancerTuning;
	using neon::MapId;
	using neon::Rect;
	using neon::RogueliteContentVersion;
	using neon::RogueliteCoreType;
	using neon::Vec2;

	constexpr float fixedStep = 1.0f / 60.0f;
	constexpr std::uint32_t testSeed = 20261008u;

	bool closeTo(double actual, double expected, double epsilon = 1e-3) {
		return std::fabs(actual - expected) <= epsilon;
	}

	std::string text(Vec2 value) {
		char buffer[96]{};
		std::snprintf(buffer, sizeof(buffer), "(%.4f, %.4f)", value.x, value.y);
		return buffer;
	}

	// Independent strict rectangle overlap (touching does not overlap).
	bool overlapsStrictly(const Rect& a, const Rect& b) {
		return a.x < b.x + b.w && b.x < a.x + a.w &&
			a.y < b.y + b.h && b.y < a.y + a.h;
	}

	Vec2 centerOf(const Rect& rect) {
		return Vec2{ rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f };
	}

	// Independent oracle: is p strictly inside the open danger region of the
	// segment a -> a + d * s widened by (hx, hy)? There is a t in [0, s] with
	// |p - (a + d t)| < (hx, hy) on both axes.
	bool insideDangerRegion(Vec2 p, Vec2 a, Vec2 d, double s, double hx, double hy) {
		double low = -std::numeric_limits<double>::infinity();
		double high = std::numeric_limits<double>::infinity();
		const double offset[2]{
			static_cast<double>(p.x) - a.x, static_cast<double>(p.y) - a.y };
		const double direction[2]{ d.x, d.y };
		const double half[2]{ hx, hy };
		for (int axis = 0; axis < 2; ++axis) {
			if (std::fabs(direction[axis]) < 1e-12) {
				if (!(std::fabs(offset[axis]) < half[axis])) {
					return false;
				}
				continue;
			}
			double first = (offset[axis] - half[axis]) / direction[axis];
			double second = (offset[axis] + half[axis]) / direction[axis];
			if (first > second) {
				std::swap(first, second);
			}
			low = std::max(low, first);
			high = std::min(high, second);
		}
		return low < high && high > 0.0 && low < s;
	}

	bool polygonHasVertex(const neon::DangerPolygon& polygon, Vec2 expected) {
		for (int index = 0; index < polygon.count; ++index) {
			const Vec2 vertex = polygon.vertices[static_cast<std::size_t>(index)];
			if (closeTo(vertex.x, expected.x, 1e-2) && closeTo(vertex.y, expected.y, 1e-2)) {
				return true;
			}
		}
		return false;
	}

	void checkPolygon(
		const std::string& label,
		const neon::DangerPolygon& polygon,
		const std::vector<Vec2>& expected) {
		CHECK_EQ(label + ": vertex count", static_cast<int>(expected.size()), polygon.count);
		for (const Vec2 vertex : expected) {
			if (!polygonHasVertex(polygon, vertex)) {
				neon_test::report(__FILE__, __LINE__,
					label + ": vertex present", text(vertex), "missing");
			}
		}
	}

	std::vector<neon::Obstacle> obstaclesFrom(const std::vector<Rect>& rects) {
		std::vector<neon::Obstacle> result{};
		for (const Rect& rect : rects) {
			result.emplace_back(rect);
		}
		return result;
	}

	constexpr double defaultHalf = 26.4;   // 12 (Lancer hitbox) + 14.4 (player)

	// ------------------------------------------------------------------
	// Tuning, kinds, bodies
	// ------------------------------------------------------------------

	void checkTuningAndFormulas() {
		CHECK_TRUE("approach 70 px/s", LancerTuning::approachSpeed == 70.0f);
		CHECK_TRUE("activation 220 px", LancerTuning::activationRange == 220.0f);
		CHECK_TRUE("windup 0.65 s", LancerTuning::windupSeconds == 0.65);
		CHECK_TRUE("dash 750 px/s", LancerTuning::dashSpeed == 750.0f);
		CHECK_TRUE("dash 225 px", LancerTuning::dashDistance == 225.0f);
		CHECK_TRUE("dash cap 0.30 s", LancerTuning::dashDurationCap == 0.30);
		CHECK_TRUE("recovery 1.00 s", LancerTuning::recoverySeconds == 1.00);
		CHECK_TRUE("obstructed recovery 1.60 s", LancerTuning::obstructedRecoverySeconds == 1.60);
		CHECK_TRUE("cooldown 0.80 s", LancerTuning::cooldownSeconds == 0.80);

		const neon::GameplayConfig defaults{};
		CHECK_TRUE("body 40 px at defaults", closeTo(neon::lancerBodySize(defaults), 40.0));
		neon::GameplayConfig custom{};
		custom.enemySize = 20.0f;
		CHECK_TRUE("body is 1.25 x a custom enemySize", closeTo(neon::lancerBodySize(custom), 25.0));
		CHECK_TRUE("ordinary enemy size unchanged", defaults.enemySize == 32.0f);

		CHECK_EQ("wave 6 health", 108, neon::lancerHealth(defaults, 6));
		CHECK_EQ("wave 8 health", 117, neon::lancerHealth(defaults, 8));
		CHECK_EQ("wave 10 health", 126, neon::lancerHealth(defaults, 10));
		CHECK_EQ("wave 6 dash damage", 17, neon::lancerDashDamage(defaults, 6));
		CHECK_EQ("wave 8 dash damage", 18, neon::lancerDashDamage(defaults, 8));
		CHECK_EQ("wave 10 dash damage", 19, neon::lancerDashDamage(defaults, 10));

		for (int wave = 1; wave <= 10; ++wave) {
			CHECK_EQ("Lancer waves are 6, 8 and 10",
				wave == 6 || wave == 8 || wave == 10, neon::isLancerWave(wave));
		}
	}

	void checkEnemyKindAndRuntimeHitboxes() {
		CHECK_EQ("Chaser keeps 0", 0, static_cast<int>(EnemyKind::Chaser));
		CHECK_EQ("Shooter keeps 1", 1, static_cast<int>(EnemyKind::Shooter));
		CHECK_EQ("Lancer appended as 2", 2, static_cast<int>(EnemyKind::Lancer));

		const neon::Enemy lancer{ Vec2{ 100.0f, 100.0f }, 40.0f, 70.0f, 108,
			EnemyKind::Lancer, 180.0f, 320.0f, 0.6f, 1.2f, 9u };
		const Rect bounds = lancer.bounds();
		const Rect hitbox = lancer.hitbox();
		CHECK_TRUE("40 px collision bounds", bounds.w == 40.0f && bounds.h == 40.0f);
		CHECK_TRUE("24 px hitbox (20% inset)",
			closeTo(hitbox.w, 24.0) && closeTo(hitbox.h, 24.0) &&
			closeTo(hitbox.x, 108.0) && closeTo(hitbox.y, 108.0));

		const neon::Enemy small{ Vec2{ 0.0f, 0.0f }, 25.0f, 70.0f, 10,
			EnemyKind::Lancer, 180.0f, 320.0f, 0.6f, 1.2f, 10u };
		CHECK_TRUE("hitbox follows the runtime body", closeTo(small.hitbox().w, 15.0));
	}

	// ------------------------------------------------------------------
	// Danger region
	// ------------------------------------------------------------------

	void checkDangerPolygonAxisAligned() {
		const Vec2 a{ 100.0f, 100.0f };
		checkPolygon("horizontal",
			neon::dashDangerPolygon(a, Vec2{ 1.0f, 0.0f }, 225.0, defaultHalf, defaultHalf),
			{ Vec2{ 73.6f, 73.6f }, Vec2{ 351.4f, 73.6f },
				Vec2{ 351.4f, 126.4f }, Vec2{ 73.6f, 126.4f } });
		checkPolygon("vertical",
			neon::dashDangerPolygon(a, Vec2{ 0.0f, -1.0f }, 225.0, defaultHalf, defaultHalf),
			{ Vec2{ 73.6f, -151.4f }, Vec2{ 126.4f, -151.4f },
				Vec2{ 126.4f, 126.4f }, Vec2{ 73.6f, 126.4f } });
		checkPolygon("zero length is the box",
			neon::dashDangerPolygon(a, Vec2{ 1.0f, 0.0f }, 0.0, defaultHalf, defaultHalf),
			{ Vec2{ 73.6f, 73.6f }, Vec2{ 126.4f, 73.6f },
				Vec2{ 126.4f, 126.4f }, Vec2{ 73.6f, 126.4f } });
		CHECK_EQ("invalid half-extents give no polygon", 0,
			neon::dashDangerPolygon(a, Vec2{ 1.0f, 0.0f }, 225.0, 0.0, defaultHalf).count);
	}

	void checkDangerPolygonDiagonalAnd345() {
		const Vec2 a{ 100.0f, 100.0f };
		const float r = std::sqrt(0.5f);
		const double along = 225.0 * std::sqrt(0.5);
		const float bx = static_cast<float>(100.0 + along);
		checkPolygon("45 degrees",
			neon::dashDangerPolygon(a, Vec2{ r, r }, 225.0, defaultHalf, defaultHalf),
			{ Vec2{ 73.6f, 73.6f }, Vec2{ 126.4f, 73.6f },
				Vec2{ bx + 26.4f, bx - 26.4f }, Vec2{ bx + 26.4f, bx + 26.4f },
				Vec2{ bx - 26.4f, bx + 26.4f }, Vec2{ 73.6f, 126.4f } });

		checkPolygon("3-4-5",
			neon::dashDangerPolygon(a, Vec2{ 0.6f, 0.8f }, 225.0, defaultHalf, defaultHalf),
			{ Vec2{ 73.6f, 73.6f }, Vec2{ 126.4f, 73.6f },
				Vec2{ 261.4f, 253.6f }, Vec2{ 261.4f, 306.4f },
				Vec2{ 208.6f, 306.4f }, Vec2{ 73.6f, 126.4f } });

		checkPolygon("mirrored 3-4-5",
			neon::dashDangerPolygon(a, Vec2{ -0.6f, 0.8f }, 225.0, defaultHalf, defaultHalf),
			{ Vec2{ 73.6f, 73.6f }, Vec2{ 126.4f, 73.6f },
				Vec2{ 126.4f, 126.4f }, Vec2{ -8.6f, 306.4f },
				Vec2{ -61.4f, 306.4f }, Vec2{ -61.4f, 253.6f } });

		// Lateral reach is direction dependent: 26.4 px axis-aligned and
		// 26.4 * sqrt(2) ~ 37.34 px at 45 degrees; maximum reach along the
		// 45-degree dash is 225 + 37.34 ~ 262.34 px.
		const Vec2 d{ r, r };
		const Vec2 n{ -r, r };
		const Vec2 middle{
			static_cast<float>(100.0 + along * 0.5),
			static_cast<float>(100.0 + along * 0.5) };
		const double lateral = defaultHalf * std::sqrt(2.0);
		CHECK_TRUE("45 degrees lateral reach just inside",
			insideDangerRegion(Vec2{ middle.x + n.x * static_cast<float>(lateral - 0.05),
				middle.y + n.y * static_cast<float>(lateral - 0.05) },
				a, d, 225.0, defaultHalf, defaultHalf));
		CHECK_FALSE("45 degrees lateral reach just outside",
			insideDangerRegion(Vec2{ middle.x + n.x * static_cast<float>(lateral + 0.05),
				middle.y + n.y * static_cast<float>(lateral + 0.05) },
				a, d, 225.0, defaultHalf, defaultHalf));
		const double reach = 225.0 + lateral;
		CHECK_TRUE("45 degrees forward reach just inside",
			insideDangerRegion(Vec2{ 100.0f + d.x * static_cast<float>(reach - 0.05),
				100.0f + d.y * static_cast<float>(reach - 0.05) },
				a, d, 225.0, defaultHalf, defaultHalf));
		CHECK_FALSE("45 degrees forward reach just outside",
			insideDangerRegion(Vec2{ 100.0f + d.x * static_cast<float>(reach + 0.05),
				100.0f + d.y * static_cast<float>(reach + 0.05) },
				a, d, 225.0, defaultHalf, defaultHalf));
		CHECK_TRUE("axis-aligned forward reach 251.4 inside",
			insideDangerRegion(Vec2{ 351.35f, 100.0f }, a, Vec2{ 1.0f, 0.0f }, 225.0,
				defaultHalf, defaultHalf));
		CHECK_FALSE("axis-aligned forward reach 251.4 outside",
			insideDangerRegion(Vec2{ 351.45f, 100.0f }, a, Vec2{ 1.0f, 0.0f }, 225.0,
				defaultHalf, defaultHalf));
	}

	// Production contact for a straight segment agrees with the oracle at
	// probes 0.01 px inside and outside every edge, and every point just
	// outside the region is safe.
	void checkDangerRegionProbesAndOutsideSafety() {
		const Vec2 a{ 200.0f, 200.0f };
		const std::array<Vec2, 5> directions{ {
			Vec2{ 1.0f, 0.0f }, Vec2{ 0.0f, 1.0f },
			Vec2{ std::sqrt(0.5f), std::sqrt(0.5f) }, Vec2{ 0.6f, 0.8f },
			Vec2{ -0.6f, -0.8f } } };

		for (const Vec2 d : directions) {
			const neon::DangerPolygon polygon =
				neon::dashDangerPolygon(a, d, 225.0, defaultHalf, defaultHalf);
			const Vec2 b{ a.x + d.x * 225.0f, a.y + d.y * 225.0f };
			const std::string label = "direction " + text(d);
			CHECK_TRUE(label + ": polygon built", polygon.count >= 4);

			// Polygon centroid, to orient each edge's outward normal.
			Vec2 centroid{};
			for (int index = 0; index < polygon.count; ++index) {
				centroid.x += polygon.vertices[static_cast<std::size_t>(index)].x;
				centroid.y += polygon.vertices[static_cast<std::size_t>(index)].y;
			}
			centroid.x /= static_cast<float>(polygon.count);
			centroid.y /= static_cast<float>(polygon.count);

			for (int index = 0; index < polygon.count; ++index) {
				const Vec2 p0 = polygon.vertices[static_cast<std::size_t>(index)];
				const Vec2 p1 = polygon.vertices[
					static_cast<std::size_t>((index + 1) % polygon.count)];
				const float ex = p1.x - p0.x;
				const float ey = p1.y - p0.y;
				const float length = std::hypot(ex, ey);
				Vec2 normal{ ey / length, -ex / length };
				const Vec2 mid{ (p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f };
				if ((mid.x - centroid.x) * normal.x + (mid.y - centroid.y) * normal.y < 0.0f) {
					normal = Vec2{ -normal.x, -normal.y };
				}
				for (int sample = 1; sample <= 7; ++sample) {
					const float t = static_cast<float>(sample) / 8.0f;
					const Vec2 onEdge{ p0.x + ex * t, p0.y + ey * t };
					const Vec2 outside{ onEdge.x + normal.x * 0.01f, onEdge.y + normal.y * 0.01f };
					const Vec2 inside{ onEdge.x - normal.x * 0.01f, onEdge.y - normal.y * 0.01f };
					CHECK_FALSE(label + ": just outside is outside (oracle)",
						insideDangerRegion(outside, a, d, 225.0, defaultHalf, defaultHalf));
					CHECK_TRUE(label + ": just outside is never hit",
						neon::segmentOpenBoxContact(a, b, outside, defaultHalf, defaultHalf) < 0.0);
					CHECK_TRUE(label + ": just inside is inside (oracle)",
						insideDangerRegion(inside, a, d, 225.0, defaultHalf, defaultHalf));
					CHECK_TRUE(label + ": just inside is hit by the full segment",
						neon::segmentOpenBoxContact(a, b, inside, defaultHalf, defaultHalf) >= 0.0);
				}
			}
		}

		// A start overlap counts even without movement.
		CHECK_TRUE("zero-length segment with overlap is contact",
			neon::segmentOpenBoxContact(a, a, Vec2{ 210.0f, 200.0f }, defaultHalf, defaultHalf) == 0.0);
		CHECK_TRUE("zero-length segment without overlap is no contact",
			neon::segmentOpenBoxContact(a, a, Vec2{ 230.0f, 200.0f }, defaultHalf, defaultHalf) < 0.0);
	}

	// ------------------------------------------------------------------
	// Continuous sweep
	// ------------------------------------------------------------------

	void checkSweepWallsWorldEdgesAndEquality() {
		const Rect world{ 0.0f, 0.0f, 1280.0f, 720.0f };
		const Rect body{ 100.0f, 100.0f, 40.0f, 40.0f };   // centre (120, 120)

		// A 1 px wall: entry = 300 - 20 - 120 = 160; commit 159.99.
		const std::vector<neon::Obstacle> thinWall = obstaclesFrom({ Rect{ 300.0f, 0.0f, 1.0f, 720.0f } });
		neon::SweepPlan plan = neon::planSweep(body, Vec2{ 1.0f, 0.0f }, 225.0f, world, thinWall);
		CHECK_TRUE("thin wall: obstructed", plan.valid && plan.obstructed);
		CHECK_TRUE("thin wall: obstacle", plan.obstruction == neon::SweepObstruction::Obstacle);
		CHECK_TRUE("thin wall: entry 160", closeTo(plan.entry, 160.0, 1e-6));
		CHECK_TRUE("thin wall: commit entry - 0.01", closeTo(plan.committed, 159.99, 1e-6));

		// One large step never tunnels.
		plan = neon::planSweep(body, Vec2{ 1.0f, 0.0f }, 5000.0f, world, thinWall);
		CHECK_TRUE("large step stops at the thin wall", closeTo(plan.committed, 159.99, 1e-6));

		// Diagonal onto an obstacle corner: the Minkowski box starts at 229
		// on both axes, entered at (229 - 120) / sqrt(0.5).
		const float r = std::sqrt(0.5f);
		const std::vector<neon::Obstacle> corner = obstaclesFrom({ Rect{ 249.0f, 249.0f, 2.0f, 2.0f } });
		plan = neon::planSweep(body, Vec2{ r, r }, 225.0f, world, corner);
		const double cornerEntry = (229.0 - 120.0) / static_cast<double>(r);
		CHECK_TRUE("diagonal corner obstructed", plan.obstructed);
		CHECK_TRUE("diagonal corner entry", closeTo(plan.entry, cornerEntry, 1e-3));

		// World edges on all four sides.
		const std::vector<neon::Obstacle> none{};
		plan = neon::planSweep(Rect{ 1200.0f, 100.0f, 40.0f, 40.0f }, Vec2{ 1.0f, 0.0f }, 225.0f, world, none);
		CHECK_TRUE("right edge", plan.obstruction == neon::SweepObstruction::World && closeTo(plan.committed, 39.99, 1e-6));
		plan = neon::planSweep(Rect{ 10.0f, 100.0f, 40.0f, 40.0f }, Vec2{ -1.0f, 0.0f }, 225.0f, world, none);
		CHECK_TRUE("left edge", plan.obstruction == neon::SweepObstruction::World && closeTo(plan.committed, 9.99, 1e-6));
		plan = neon::planSweep(Rect{ 100.0f, 670.0f, 40.0f, 40.0f }, Vec2{ 0.0f, 1.0f }, 225.0f, world, none);
		CHECK_TRUE("bottom edge", plan.obstruction == neon::SweepObstruction::World && closeTo(plan.committed, 9.99, 1e-6));
		plan = neon::planSweep(Rect{ 100.0f, 5.0f, 40.0f, 40.0f }, Vec2{ 0.0f, -1.0f }, 225.0f, world, none);
		CHECK_TRUE("top edge", plan.obstruction == neon::SweepObstruction::World && closeTo(plan.committed, 4.99, 1e-6));

		// Entry equal to the requested distance is obstructed.
		const std::vector<neon::Obstacle> equalWall = obstaclesFrom({ Rect{ 152.5f, 0.0f, 10.0f, 720.0f } });
		plan = neon::planSweep(body, Vec2{ 1.0f, 0.0f }, 12.5f, world, equalWall);
		CHECK_TRUE("equality obstructs", plan.obstructed && closeTo(plan.entry, 12.5, 1e-6));
		CHECK_TRUE("equality commits 12.49", closeTo(plan.committed, 12.49, 1e-6));

		// Just beyond the step: clear now, blocked at zero on the next step.
		const std::vector<neon::Obstacle> beyondWall = obstaclesFrom({ Rect{ 152.50005f, 0.0f, 10.0f, 720.0f } });
		plan = neon::planSweep(body, Vec2{ 1.0f, 0.0f }, 12.5f, world, beyondWall);
		CHECK_FALSE("just beyond: not obstructed this step", plan.obstructed);
		CHECK_TRUE("just beyond: full step", closeTo(plan.committed, 12.5, 1e-9));
		plan = neon::planSweep(Rect{ 112.5f, 100.0f, 40.0f, 40.0f }, Vec2{ 1.0f, 0.0f }, 12.5f, world, beyondWall);
		CHECK_TRUE("just beyond: next step obstructed", plan.obstructed);
		CHECK_TRUE("just beyond: next step commits nothing", closeTo(plan.committed, 0.0, 1e-9));

		// Touching and moving away, or grazing, never blocks.
		const std::vector<neon::Obstacle> touching = obstaclesFrom({ Rect{ 140.0f, 0.0f, 10.0f, 720.0f } });
		plan = neon::planSweep(body, Vec2{ -1.0f, 0.0f }, 12.5f, world, touching);
		CHECK_FALSE("moving away from a touching face", plan.obstructed);
		plan = neon::planSweep(body, Vec2{ 1.0f, 0.0f }, 12.5f, world, touching);
		CHECK_TRUE("moving into a touching face", plan.obstructed && closeTo(plan.committed, 0.0, 1e-9));
		const std::vector<neon::Obstacle> floor = obstaclesFrom({ Rect{ 0.0f, 140.0f, 1280.0f, 10.0f } });
		plan = neon::planSweep(body, Vec2{ 1.0f, 0.0f }, 12.5f, world, floor);
		CHECK_FALSE("grazing along a face", plan.obstructed);
	}

	void checkSweepValidationAndInvalidInputs() {
		const Rect world{ 0.0f, 0.0f, 1280.0f, 720.0f };
		const std::vector<neon::Obstacle> none{};
		neon::SweepPlan plan = neon::planSweep(
			Rect{ 100.0f, 100.0f, 40.0f, 40.0f }, Vec2{ 1.0f, 0.0f }, 12.5f, world, none);
		plan = neon::commitSweep(plan, [](double) { return false; });
		CHECK_TRUE("validation rejection commits nothing", closeTo(plan.committed, 0.0, 1e-12));
		CHECK_TRUE("validation rejection is an obstruction",
			plan.obstructed && plan.obstruction == neon::SweepObstruction::Validation);

		CHECK_FALSE("NaN direction is rejected",
			neon::planSweep(Rect{ 0, 0, 40, 40 }, Vec2{ NAN, 0.0f }, 1.0f, world, none).valid);
		CHECK_FALSE("non-unit direction is rejected",
			neon::planSweep(Rect{ 0, 0, 40, 40 }, Vec2{ 2.0f, 0.0f }, 1.0f, world, none).valid);
		CHECK_FALSE("negative distance is rejected",
			neon::planSweep(Rect{ 0, 0, 40, 40 }, Vec2{ 1.0f, 0.0f }, -1.0f, world, none).valid);

		neon::Enemy enemy{ Vec2{ 100.0f, 100.0f }, 40.0f, 70.0f, 10,
			EnemyKind::Lancer, 180.0f, 320.0f, 0.6f, 1.2f, 3u };
		const neon::SweepMoveResult rejected =
			enemy.sweepMove(Vec2{ 2.0f, 0.0f }, 10.0f, world, none);
		CHECK_TRUE("sweepMove rejects a non-unit direction", rejected.rejected);
		CHECK_TRUE("rejected move leaves the body in place",
			enemy.bounds().x == 100.0f && enemy.bounds().y == 100.0f);

		const std::vector<neon::Obstacle> wall = obstaclesFrom({ Rect{ 300.0f, 0.0f, 1.0f, 720.0f } });
		const neon::SweepMoveResult moved = enemy.sweepMove(Vec2{ 1.0f, 0.0f }, 225.0f, world, wall);
		CHECK_TRUE("real move stops before the wall", moved.obstructed && closeTo(moved.committedDistance, 159.99, 1e-3));
		CHECK_FALSE("real move never overlaps the wall",
			overlapsStrictly(enemy.bounds(), wall.front().bounds()));
		CHECK_TRUE("start and end centres reported",
			closeTo(moved.startCenter.x, 120.0) && closeTo(moved.endCenter.x, 279.99, 1e-3));
	}

	// Exact boundaries of the damage contact: the closed committed segment
	// against the OPEN box. Every coordinate here is exactly representable,
	// so no case depends on rounding. The box is centred at (20, 0) with
	// half-extents 2: interior (18, 22) x (-2, 2).
	void checkSegmentContactExactBoundaries() {
		const Vec2 box{ 20.0f, 0.0f };
		const auto contact = [&box](Vec2 start, Vec2 end) {
			return neon::segmentOpenBoxContact(start, end, box, 2.0, 2.0);
		};
		// Oracle agreement for axis-aligned and zero-length segments.
		const auto oracle = [&box](Vec2 start, Vec2 end) {
			const double length = std::hypot(
				static_cast<double>(end.x) - start.x, static_cast<double>(end.y) - start.y);
			const Vec2 d = length > 0.0
				? Vec2{ static_cast<float>((end.x - start.x) / length),
					static_cast<float>((end.y - start.y) / length) }
				: Vec2{ 1.0f, 0.0f };
			return insideDangerRegion(box, start, d, length, 2.0, 2.0);
		};

		// Codex counterexample: the end only reaches the front face.
		CHECK_TRUE("endpoint on the front cap is not contact (counterexample)",
			neon::segmentOpenBoxContact(Vec2{ 0, 0 }, Vec2{ 10, 0 }, Vec2{ 12, 0 }, 2.0, 2.0) < 0.0);
		CHECK_TRUE("endpoint on the front cap is not contact", contact(Vec2{ 0, 0 }, Vec2{ 18, 0 }) < 0.0);
		CHECK_FALSE("oracle agrees at the front cap", oracle(Vec2{ 0, 0 }, Vec2{ 18, 0 }));
		CHECK_TRUE("one pixel past the cap is contact at the face",
			contact(Vec2{ 0, 0 }, Vec2{ 19, 0 }) == 18.0);
		CHECK_TRUE("oracle agrees past the cap", oracle(Vec2{ 0, 0 }, Vec2{ 19, 0 }));
		CHECK_TRUE("through the box", contact(Vec2{ 0, 0 }, Vec2{ 40, 0 }) == 18.0);
		CHECK_TRUE("endpoint on the far face from inside counts from the start",
			contact(Vec2{ 20, 0 }, Vec2{ 22, 0 }) == 0.0);

		// Side edges: running exactly along a face is harmless; just inside is not.
		CHECK_TRUE("grazing the top face", contact(Vec2{ 0, -2 }, Vec2{ 40, -2 }) < 0.0);
		CHECK_TRUE("grazing the bottom face", contact(Vec2{ 0, 2 }, Vec2{ 40, 2 }) < 0.0);
		CHECK_FALSE("oracle agrees on a grazing face", oracle(Vec2{ 0, 2 }, Vec2{ 40, 2 }));
		CHECK_TRUE("half a pixel inside the side is contact",
			contact(Vec2{ 0, 1.5f }, Vec2{ 40, 1.5f }) == 18.0);
		CHECK_TRUE("vertical graze of the left face", contact(Vec2{ 18, -10 }, Vec2{ 18, 10 }) < 0.0);
		CHECK_TRUE("vertical pass through the interior", contact(Vec2{ 19, -10 }, Vec2{ 19, 10 }) == 8.0);

		// Corners.
		CHECK_TRUE("diagonal ending exactly on a corner", contact(Vec2{ 10, -10 }, Vec2{ 18, -2 }) < 0.0);
		CHECK_TRUE("diagonal continuing past the corner into the interior",
			closeTo(contact(Vec2{ 10, -10 }, Vec2{ 19, -1 }), std::hypot(8.0, 8.0), 1e-9));
		CHECK_TRUE("diagonal touching only the corner (22, -2)",
			contact(Vec2{ 18, -6 }, Vec2{ 26, 2 }) < 0.0);
		CHECK_TRUE("axis segment ending on a corner", contact(Vec2{ 0, -2 }, Vec2{ 18, -2 }) < 0.0);

		// Zero movement: strict start overlap only.
		CHECK_TRUE("zero movement strictly inside", contact(Vec2{ 20, 0 }, Vec2{ 20, 0 }) == 0.0);
		CHECK_TRUE("oracle agrees for zero movement inside", oracle(Vec2{ 20, 0 }, Vec2{ 20, 0 }));
		CHECK_TRUE("zero movement on a face", contact(Vec2{ 18, 0 }, Vec2{ 18, 0 }) < 0.0);
		CHECK_FALSE("oracle agrees for zero movement on a face", oracle(Vec2{ 18, 0 }, Vec2{ 18, 0 }));
		CHECK_TRUE("zero movement on a corner", contact(Vec2{ 22, 2 }, Vec2{ 22, 2 }) < 0.0);

		// From the boundary: inwards is contact, outwards is not.
		CHECK_TRUE("boundary start moving inwards", contact(Vec2{ 18, 0 }, Vec2{ 25, 0 }) == 0.0);
		CHECK_TRUE("boundary start moving outwards", contact(Vec2{ 18, 0 }, Vec2{ 10, 0 }) < 0.0);
		CHECK_TRUE("strict start overlap moving out", contact(Vec2{ 20, 0 }, Vec2{ 40, 0 }) == 0.0);

		// The obstacle rule stays different: an entry equal to the request
		// obstructs (entry 12.5 == 12.5, see the sweep case above).
		const std::vector<neon::Obstacle> equalWall = obstaclesFrom({ Rect{ 152.5f, 0.0f, 10.0f, 720.0f } });
		const neon::SweepPlan plan = neon::planSweep(Rect{ 100.0f, 100.0f, 40.0f, 40.0f },
			Vec2{ 1.0f, 0.0f }, 12.5f, Rect{ 0.0f, 0.0f, 1280.0f, 720.0f }, equalWall);
		CHECK_TRUE("obstacle equality still obstructs", plan.obstructed && plan.entry == 12.5);
	}

	void checkInvalidGeometryInputs() {
		const float nan = std::numeric_limits<float>::quiet_NaN();
		const float inf = std::numeric_limits<float>::infinity();
		const Vec2 a{ 100.0f, 100.0f };

		// Danger polygon: nothing invalid reaches the hull.
		const auto none = [&a](Vec2 d, double length, double hx, double hy) {
			return neon::dashDangerPolygon(a, d, length, hx, hy).count == 0;
		};
		CHECK_TRUE("NaN direction x", none(Vec2{ nan, 0.0f }, 225.0, 26.4, 26.4));
		CHECK_TRUE("NaN direction y", none(Vec2{ 1.0f, nan }, 225.0, 26.4, 26.4));
		CHECK_TRUE("infinite direction", none(Vec2{ inf, 0.0f }, 225.0, 26.4, 26.4));
		CHECK_TRUE("zero direction", none(Vec2{ 0.0f, 0.0f }, 225.0, 26.4, 26.4));
		CHECK_TRUE("non-unit direction", none(Vec2{ 2.0f, 0.0f }, 225.0, 26.4, 26.4));
		CHECK_TRUE("NaN direction with zero length", none(Vec2{ nan, 0.0f }, 0.0, 26.4, 26.4));
		CHECK_TRUE("negative length", none(Vec2{ 1.0f, 0.0f }, -1.0, 26.4, 26.4));
		CHECK_TRUE("NaN length", none(Vec2{ 1.0f, 0.0f }, std::nan(""), 26.4, 26.4));
		CHECK_TRUE("infinite length", none(Vec2{ 1.0f, 0.0f }, static_cast<double>(inf), 26.4, 26.4));
		CHECK_TRUE("NaN half-extent", none(Vec2{ 1.0f, 0.0f }, 225.0, std::nan(""), 26.4));
		CHECK_TRUE("infinite half-extent", none(Vec2{ 1.0f, 0.0f }, 225.0, 26.4, static_cast<double>(inf)));
		CHECK_TRUE("negative half-extent", none(Vec2{ 1.0f, 0.0f }, 225.0, -1.0, 26.4));
		CHECK_EQ("NaN start", 0, neon::dashDangerPolygon(Vec2{ nan, 0.0f }, Vec2{ 1.0f, 0.0f }, 225.0, 26.4, 26.4).count);
		CHECK_EQ("valid zero length keeps the box", 4,
			neon::dashDangerPolygon(a, Vec2{ 1.0f, 0.0f }, 0.0, 26.4, 26.4).count);
		const neon::DangerPolygon diagonal =
			neon::dashDangerPolygon(a, Vec2{ 0.6f, 0.8f }, 225.0, 26.4, 26.4);
		bool finite = diagonal.count == 6;
		for (int index = 0; index < diagonal.count; ++index) {
			finite = finite && std::isfinite(diagonal.vertices[static_cast<std::size_t>(index)].x) &&
				std::isfinite(diagonal.vertices[static_cast<std::size_t>(index)].y);
		}
		CHECK_TRUE("valid diagonal polygon is finite", finite);

		// Contact: invalid input is never contact.
		const Vec2 c{ 20.0f, 0.0f };
		CHECK_TRUE("NaN start", neon::segmentOpenBoxContact(Vec2{ nan, 0 }, Vec2{ 30, 0 }, c, 2.0, 2.0) < 0.0);
		CHECK_TRUE("infinite end", neon::segmentOpenBoxContact(Vec2{ 0, 0 }, Vec2{ inf, 0 }, c, 2.0, 2.0) < 0.0);
		CHECK_TRUE("NaN box centre", neon::segmentOpenBoxContact(Vec2{ 0, 0 }, Vec2{ 30, 0 }, Vec2{ nan, 0 }, 2.0, 2.0) < 0.0);
		CHECK_TRUE("zero half-extent", neon::segmentOpenBoxContact(Vec2{ 0, 0 }, Vec2{ 30, 0 }, c, 0.0, 2.0) < 0.0);
		CHECK_TRUE("negative half-extent", neon::segmentOpenBoxContact(Vec2{ 0, 0 }, Vec2{ 30, 0 }, c, 2.0, -2.0) < 0.0);
		CHECK_TRUE("NaN half-extent", neon::segmentOpenBoxContact(Vec2{ 0, 0 }, Vec2{ 30, 0 }, c, std::nan(""), 2.0) < 0.0);
		CHECK_TRUE("infinite half-extent", neon::segmentOpenBoxContact(Vec2{ 0, 0 }, Vec2{ 30, 0 }, c, 2.0, static_cast<double>(inf)) < 0.0);

		// Sweep: every invalid input is Rejected and commits nothing.
		const Rect world{ 0.0f, 0.0f, 1280.0f, 720.0f };
		const Rect body{ 100.0f, 100.0f, 40.0f, 40.0f };
		const std::vector<neon::Obstacle> clear{};
		const auto rejected = [](const neon::SweepPlan& plan) {
			return !plan.valid && plan.obstruction == neon::SweepObstruction::Rejected &&
				plan.committed == 0.0;
		};
		CHECK_TRUE("NaN request", rejected(neon::planSweep(body, Vec2{ 1, 0 }, nan, world, clear)));
		CHECK_TRUE("infinite request", rejected(neon::planSweep(body, Vec2{ 1, 0 }, inf, world, clear)));
		CHECK_TRUE("infinite body", rejected(neon::planSweep(Rect{ inf, 100, 40, 40 }, Vec2{ 1, 0 }, 10.0f, world, clear)));
		CHECK_TRUE("zero-size body", rejected(neon::planSweep(Rect{ 100, 100, 0, 40 }, Vec2{ 1, 0 }, 10.0f, world, clear)));
		CHECK_TRUE("NaN world", rejected(neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, Rect{ nan, 0, 1280, 720 }, clear)));
		CHECK_TRUE("infinite world", rejected(neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, Rect{ 0, 0, inf, 720 }, clear)));
		CHECK_TRUE("zero-width world", rejected(neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, Rect{ 0, 0, 0, 720 }, clear)));
		CHECK_TRUE("negative-height world", rejected(neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, Rect{ 0, 0, 1280, -5 }, clear)));
		CHECK_TRUE("world smaller than the body", rejected(neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, Rect{ 100, 100, 30, 720 }, clear)));
		CHECK_TRUE("NaN obstacle",
			rejected(neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, world, obstaclesFrom({ Rect{ nan, 0, 10, 10 } }))));
		CHECK_TRUE("zero-width obstacle",
			rejected(neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, world, obstaclesFrom({ Rect{ 300, 0, 0, 720 } }))));
		CHECK_TRUE("negative-height obstacle",
			rejected(neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, world, obstaclesFrom({ Rect{ 300, 0, 10, -1 } }))));
		CHECK_TRUE("infinite obstacle",
			rejected(neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, world, obstaclesFrom({ Rect{ 300, 0, inf, 10 } }))));
		CHECK_TRUE("a valid sweep is still valid", neon::planSweep(body, Vec2{ 1, 0 }, 10.0f, world, clear).valid);

		// The real body never moves on invalid input.
		neon::Enemy enemy{ Vec2{ 100.0f, 100.0f }, 40.0f, 70.0f, 10,
			EnemyKind::Lancer, 180.0f, 320.0f, 0.6f, 1.2f, 4u };
		const auto unmoved = [&enemy](const neon::SweepMoveResult& result) {
			return result.rejected && result.committedDistance == 0.0f &&
				enemy.bounds().x == 100.0f && enemy.bounds().y == 100.0f;
		};
		CHECK_TRUE("sweepMove: NaN request", unmoved(enemy.sweepMove(Vec2{ 1, 0 }, nan, world, clear)));
		CHECK_TRUE("sweepMove: NaN direction", unmoved(enemy.sweepMove(Vec2{ nan, 0 }, 10.0f, world, clear)));
		CHECK_TRUE("sweepMove: NaN world", unmoved(enemy.sweepMove(Vec2{ 1, 0 }, 10.0f, Rect{ nan, 0, 1280, 720 }, clear)));
		CHECK_TRUE("sweepMove: invalid obstacle",
			unmoved(enemy.sweepMove(Vec2{ 1, 0 }, 10.0f, world, obstaclesFrom({ Rect{ 300, 0, 0, 720 } }))));
	}

	// ------------------------------------------------------------------
	// Attack state machine
	// ------------------------------------------------------------------

	struct MachineRun {
		neon::RogueliteLancerAttackSystem system{};
		EntityId id = 77u;
		int step = 0;
		std::vector<float> requests{};
	};

	// One step: advance, then activation (with a fixed geometry) or a dash
	// commit of the full request, optionally obstructed at a given step.
	LancerAttackPhase stepMachine(MachineRun& run, float dt, int obstructAtStep = -1) {
		++run.step;
		const neon::LancerStepPlan plan = run.system.advance(run.id, dt);
		if (plan.mayActivate) {
			run.system.tryBeginWindup(run.id, Vec2{ 0.0f, 0.0f }, Vec2{ 100.0f, 0.0f }, true,
				[](Vec2) { return 225.0f; });
		}
		if (plan.dashMove) {
			run.requests.push_back(plan.dashRequest);
			run.system.recordDashStep(run.id, plan.dashRequest, run.step == obstructAtStep);
		}
		return run.system.phaseOf(run.id);
	}

	int stepsUntil(MachineRun& run, LancerAttackPhase phase, float dt, int limit, int obstructAtStep = -1) {
		for (int index = 0; index < limit; ++index) {
			if (stepMachine(run, dt, obstructAtStep) == phase) {
				return run.step;
			}
		}
		return -1;
	}

	void checkPhaseTiming60Hz() {
		MachineRun run{};
		CHECK_TRUE("activation on step 1",
			stepMachine(run, fixedStep) == LancerAttackPhase::Windup);
		const int k = 1;
		CHECK_EQ("Dash begins at k+39", k + 39, stepsUntil(run, LancerAttackPhase::Dash, fixedStep, 100));
		CHECK_TRUE("no movement on the Windup-to-Dash step", run.requests.empty());
		CHECK_EQ("dash ends at k+57", k + 57, stepsUntil(run, LancerAttackPhase::Recover, fixedStep, 100));
		CHECK_EQ("18 movement steps", 18, static_cast<int>(run.requests.size()));
		double total = 0.0;
		for (const float request : run.requests) {
			total += request;
		}
		CHECK_TRUE("first request 12.5 px", !run.requests.empty() && closeTo(run.requests.front(), 12.5, 1e-3));
		CHECK_TRUE("total exactly 225 px", closeTo(total, 225.0, 1e-3));
		CHECK_EQ("Cooldown at j+60", k + 57 + 60, stepsUntil(run, LancerAttackPhase::Cooldown, fixedStep, 200));
		CHECK_EQ("Approach at j+108", k + 57 + 108, stepsUntil(run, LancerAttackPhase::Approach, fixedStep, 200));

		// Obstructed on the fifth movement step (k+44).
		MachineRun blocked{};
		stepMachine(blocked, fixedStep);
		const int j = k + 44;
		CHECK_EQ("obstructed dash ends at its step", j,
			stepsUntil(blocked, LancerAttackPhase::Recover, fixedStep, 100, j));
		CHECK_TRUE("obstruction recorded", blocked.system.obstructedOf(blocked.id));
		CHECK_EQ("obstructed Cooldown at j+96", j + 96,
			stepsUntil(blocked, LancerAttackPhase::Cooldown, fixedStep, 200));
		CHECK_EQ("obstructed Approach at j+144", j + 144,
			stepsUntil(blocked, LancerAttackPhase::Approach, fixedStep, 200));
	}

	void checkPhaseTimingLargerSteps() {
		MachineRun tenth{};
		stepMachine(tenth, 0.1f);
		CHECK_EQ("0.1 s: Dash after 7 windup steps", 8, stepsUntil(tenth, LancerAttackPhase::Dash, 0.1f, 50));
		CHECK_EQ("0.1 s: dash ends after 3 steps", 11, stepsUntil(tenth, LancerAttackPhase::Recover, 0.1f, 50));
		CHECK_EQ("0.1 s: three 75 px steps", 3, static_cast<int>(tenth.requests.size()));
		for (const float request : tenth.requests) {
			CHECK_TRUE("0.1 s: 75 px", closeTo(request, 75.0, 1e-3));
		}
		CHECK_EQ("0.1 s: Cooldown after 10 steps", 21, stepsUntil(tenth, LancerAttackPhase::Cooldown, 0.1f, 50));
		CHECK_EQ("0.1 s: Approach after 8 steps", 29, stepsUntil(tenth, LancerAttackPhase::Approach, 0.1f, 50));

		MachineRun quarter{};
		stepMachine(quarter, 0.25f);
		CHECK_EQ("0.25 s: Dash after 3 windup steps", 4, stepsUntil(quarter, LancerAttackPhase::Dash, 0.25f, 50));
		CHECK_EQ("0.25 s: dash ends after 2 steps", 6, stepsUntil(quarter, LancerAttackPhase::Recover, 0.25f, 50));
		CHECK_EQ("0.25 s: two requests", 2, static_cast<int>(quarter.requests.size()));
		if (quarter.requests.size() == 2u) {
			CHECK_TRUE("0.25 s: 187.5 px", closeTo(quarter.requests[0], 187.5, 1e-3));
			CHECK_TRUE("0.25 s: then 37.5 px (time-limited)", closeTo(quarter.requests[1], 37.5, 1e-3));
		}
		CHECK_EQ("0.25 s: Cooldown after 4 steps", 10, stepsUntil(quarter, LancerAttackPhase::Cooldown, 0.25f, 50));
		CHECK_EQ("0.25 s: Approach after 4 steps", 14, stepsUntil(quarter, LancerAttackPhase::Approach, 0.25f, 50));
	}

	void checkLockCoincidentAndOneAttempt() {
		neon::RogueliteLancerAttackSystem system{};
		const auto predict = [](Vec2) { return 225.0f; };

		system.advance(1u, fixedStep);
		CHECK_FALSE("no windup beyond 220 px",
			system.tryBeginWindup(1u, Vec2{ 0, 0 }, Vec2{ 0, 300 }, true, predict));
		CHECK_FALSE("no windup without line of sight",
			system.tryBeginWindup(1u, Vec2{ 0, 0 }, Vec2{ 0, 100 }, false, predict));
		CHECK_TRUE("coincident centres use the last valid direction",
			system.tryBeginWindup(1u, Vec2{ 5, 5 }, Vec2{ 5, 5 }, true, predict));
		const Vec2 locked = system.lockedDirectionOf(1u);
		CHECK_TRUE("locked (0, 1)", closeTo(locked.x, 0.0) && closeTo(locked.y, 1.0));
		CHECK_TRUE("predicted distance stored", closeTo(system.predictedDistanceOf(1u), 225.0));
		CHECK_TRUE("dash origin stored", closeTo(system.dashOriginOf(1u).x, 5.0));

		system.advance(2u, fixedStep);
		CHECK_TRUE("coincident with no history locks (1, 0)",
			system.tryBeginWindup(2u, Vec2{ 7, 7 }, Vec2{ 7, 7 }, true, predict));
		CHECK_TRUE("(1, 0) fallback",
			closeTo(system.lockedDirectionOf(2u).x, 1.0) && closeTo(system.lockedDirectionOf(2u).y, 0.0));
		CHECK_TRUE("locked direction finite",
			std::isfinite(system.lockedDirectionOf(2u).x) && std::isfinite(system.lockedDirectionOf(2u).y));

		// The direction never changes during windup and dash.
		MachineRun run{};
		stepMachine(run, fixedStep);
		const Vec2 first = run.system.lockedDirectionOf(run.id);
		CHECK_FALSE("no damage attempt before the dash", run.system.spendDamageAttempt(run.id));
		stepsUntil(run, LancerAttackPhase::Dash, fixedStep, 100);
		CHECK_TRUE("lock unchanged at dash start",
			run.system.lockedDirectionOf(run.id).x == first.x &&
			run.system.lockedDirectionOf(run.id).y == first.y);
		CHECK_TRUE("first contact spends the attempt", run.system.spendDamageAttempt(run.id));
		CHECK_FALSE("no second attempt in the same dash", run.system.spendDamageAttempt(run.id));
		stepsUntil(run, LancerAttackPhase::Recover, fixedStep, 100);
		CHECK_FALSE("no attempt during recovery", run.system.spendDamageAttempt(run.id));
		stepsUntil(run, LancerAttackPhase::Dash, fixedStep, 400);
		CHECK_TRUE("a new dash has a new attempt", run.system.spendDamageAttempt(run.id));
	}

	void checkForgetAndReset() {
		neon::RogueliteLancerAttackSystem system{};
		system.advance(5u, fixedStep);
		system.tryBeginWindup(5u, Vec2{ 0, 0 }, Vec2{ 50, 0 }, true, [](Vec2) { return 225.0f; });
		CHECK_TRUE("windup tracked", system.phaseOf(5u) == LancerAttackPhase::Windup);
		system.forget(5u);
		CHECK_FALSE("forget drops the state", system.tracks(5u));
		CHECK_TRUE("forgotten id reads Approach", system.phaseOf(5u) == LancerAttackPhase::Approach);
		system.advance(6u, fixedStep);
		system.tryBeginWindup(6u, Vec2{ 0, 0 }, Vec2{ 50, 0 }, true, [](Vec2) { return 225.0f; });
		system.reset();
		CHECK_FALSE("reset drops every state", system.tracks(6u));
	}

	// ------------------------------------------------------------------
	// Spawning (public WaveManager)
	// ------------------------------------------------------------------

	neon::GameplayConfig spawnConfig(GameplayRuleset ruleset, RogueliteContentVersion version) {
		neon::GameplayConfig config = neon::makeProductionGameplayConfig(ruleset, version);
		config.maximumEnemiesPerWave = 16;
		return config;
	}

	std::vector<neon::Obstacle> crossfireObstacles() {
		std::vector<neon::Obstacle> result{};
		const neon::MapDefinition* map = neon::findPresetMap(MapId::Crossfire);
		if (map != nullptr) {
			for (const Rect& bounds : map->obstacleBounds) {
				result.emplace_back(bounds);
			}
		}
		return result;
	}

	const Rect crossfirePlayer{ 616.0f, 336.0f, 48.0f, 48.0f };

	void checkSpawnIsolationWavesOneToFive() {
		const std::vector<neon::Obstacle> obstacles = crossfireObstacles();
		neon::WaveManager extended{};
		neon::WaveManager original{};
		neon::WaveManager legacy{};
		std::mt19937 extendedEngine{ testSeed };
		std::mt19937 originalEngine{ testSeed };
		std::mt19937 legacyEngine{ testSeed };
		EntityId extendedId = 2u;
		EntityId originalId = 2u;
		EntityId legacyId = 2u;
		const neon::GameplayConfig extendedConfig =
			spawnConfig(GameplayRuleset::Roguelite, RogueliteContentVersion::Extended);
		const neon::GameplayConfig originalConfig =
			spawnConfig(GameplayRuleset::Roguelite, RogueliteContentVersion::Original);
		const neon::GameplayConfig legacyConfig =
			spawnConfig(GameplayRuleset::Legacy, RogueliteContentVersion::Extended);

		for (int wave = 1; wave <= 10; ++wave) {
			std::vector<neon::Enemy> a{};
			std::vector<neon::Enemy> b{};
			std::vector<neon::Enemy> c{};
			extended.spawnNextWave(a, extendedEngine, extendedConfig, crossfirePlayer, obstacles, extendedId);
			original.spawnNextWave(b, originalEngine, originalConfig, crossfirePlayer, obstacles, originalId);
			legacy.spawnNextWave(c, legacyEngine, legacyConfig, crossfirePlayer, obstacles, legacyId);
			const std::string label = "wave " + std::to_string(wave);

			const auto lancers = [](const std::vector<neon::Enemy>& enemies) {
				return static_cast<int>(std::count_if(enemies.begin(), enemies.end(),
					[](const neon::Enemy& enemy) { return enemy.kind() == EnemyKind::Lancer; }));
			};
			CHECK_EQ(label + ": Original never spawns a Lancer", 0, lancers(b));
			CHECK_EQ(label + ": Legacy never spawns a Lancer", 0, lancers(c));

			if (wave <= 5) {
				bool same = a.size() == b.size();
				for (std::size_t index = 0; same && index < a.size(); ++index) {
					same = a[index].bounds().x == b[index].bounds().x &&
						a[index].bounds().y == b[index].bounds().y &&
						a[index].id() == b[index].id() &&
						a[index].kind() == b[index].kind();
				}
				CHECK_TRUE(label + ": Extended and Original placements identical", same);
				CHECK_TRUE(label + ": random-engine states identical", extendedEngine == originalEngine);
				CHECK_TRUE(label + ": entity ids identical", extendedId == originalId);
			}
		}
	}

	void checkSpawnLancerLegality() {
		const std::vector<neon::Obstacle> obstacles = crossfireObstacles();
		const neon::GameplayConfig config =
			spawnConfig(GameplayRuleset::Roguelite, RogueliteContentVersion::Extended);
		const Rect world = config.worldBounds;
		const float margin = config.playerSpawnSafeMargin;
		const Rect protectedPlayer{
			crossfirePlayer.x - margin, crossfirePlayer.y - margin,
			crossfirePlayer.w + margin * 2.0f, crossfirePlayer.h + margin * 2.0f };

		for (const std::uint32_t seed : { testSeed, 7u, 1337u }) {
			neon::WaveManager manager{};
			std::mt19937 engine{ seed };
			EntityId nextId = 2u;
			for (int wave = 1; wave <= 10; ++wave) {
				std::vector<neon::Enemy> enemies{};
				const EntityId firstId = nextId;
				const int spawned = manager.spawnNextWave(
					enemies, engine, config, crossfirePlayer, obstacles, nextId);
				const std::string label =
					"seed " + std::to_string(seed) + " wave " + std::to_string(wave);

				CHECK_EQ(label + ": ids only for actual spawns",
					static_cast<int>(firstId) + spawned, static_cast<int>(nextId));
				CHECK_TRUE(label + ": never more than planned",
					spawned <= neon::WaveManager::plannedInitialEnemyCount(wave, config));

				int lancerIndex = -1;
				int lancerCount = 0;
				for (std::size_t index = 0; index < enemies.size(); ++index) {
					const neon::Enemy& enemy = enemies[index];
					const Rect bounds = enemy.bounds();
					CHECK_TRUE(label + ": inside the world",
						bounds.x >= world.x && bounds.y >= world.y &&
						bounds.x + bounds.w <= world.x + world.w &&
						bounds.y + bounds.h <= world.y + world.h);
					for (const neon::Obstacle& obstacle : obstacles) {
						CHECK_FALSE(label + ": clear of obstacles",
							overlapsStrictly(bounds, obstacle.bounds()));
					}
					CHECK_FALSE(label + ": outside the player margin",
						overlapsStrictly(bounds, protectedPlayer));
					for (std::size_t other = 0; other < index; ++other) {
						CHECK_FALSE(label + ": no enemy overlap",
							overlapsStrictly(bounds, enemies[other].bounds()));
					}
					if (enemy.kind() == EnemyKind::Lancer) {
						++lancerCount;
						lancerIndex = static_cast<int>(index);
						CHECK_TRUE(label + ": Lancer body is 40 px", bounds.w == 40.0f && bounds.h == 40.0f);
						CHECK_EQ(label + ": Lancer health", neon::lancerHealth(config, wave), enemy.health());
					}
					else {
						CHECK_TRUE(label + ": ordinary body is enemySize", bounds.w == config.enemySize);
					}
				}

				CHECK_TRUE(label + ": at most one Lancer", lancerCount <= 1);
				if (!neon::isLancerWave(wave)) {
					CHECK_EQ(label + ": no Lancer outside waves 6/8/10", 0, lancerCount);
				}
				else {
					CHECK_EQ(label + ": the open Crossfire map places its Lancer", 1, lancerCount);
				}
				if (lancerIndex >= 0) {
					for (int index = lancerIndex + 1; index < static_cast<int>(enemies.size()); ++index) {
						CHECK_TRUE(label + ": no Shooter after the Lancer",
							enemies[static_cast<std::size_t>(index)].kind() != EnemyKind::Shooter);
					}
				}
			}
		}
	}

	void checkSpawnWithoutLegalLancerPlacement() {
		// A 200 x 200 world cut by 4 px bars every 40 px: free cells are
		// 36 x 36, so an ordinary 32 px enemy fits but a 40 px Lancer never does.
		neon::GameplayConfig config =
			spawnConfig(GameplayRuleset::Roguelite, RogueliteContentVersion::Extended);
		config.worldBounds = Rect{ 0.0f, 0.0f, 200.0f, 200.0f };
		std::vector<Rect> bars{};
		for (int index = 1; index < 5; ++index) {
			const float at = 40.0f * static_cast<float>(index) - 4.0f;
			bars.push_back(Rect{ at, 0.0f, 4.0f, 200.0f });
			bars.push_back(Rect{ 0.0f, at, 200.0f, 4.0f });
		}
		const std::vector<neon::Obstacle> obstacles = obstaclesFrom(bars);
		const Rect farPlayer{ 2000.0f, 2000.0f, 48.0f, 48.0f };

		neon::WaveManager manager{};
		std::mt19937 engine{ testSeed };
		EntityId nextId = 2u;
		for (int wave = 1; wave <= 6; ++wave) {
			std::vector<neon::Enemy> enemies{};
			const int spawned = manager.spawnNextWave(
				enemies, engine, config, farPlayer, obstacles, nextId);
			if (wave < 6) {
				continue;
			}
			CHECK_TRUE("constrained wave 6 spawned something", spawned > 0);
			CHECK_TRUE("never more than planned", spawned <= 8);
			for (const neon::Enemy& enemy : enemies) {
				CHECK_TRUE("no Lancer when 40 px never fits", enemy.kind() != EnemyKind::Lancer);
				CHECK_TRUE("fallback chasers use enemySize", enemy.bounds().w == config.enemySize);
				for (const neon::Obstacle& obstacle : obstacles) {
					CHECK_FALSE("fallback stays legal", overlapsStrictly(enemy.bounds(), obstacle.bounds()));
				}
			}
		}
	}

	// ------------------------------------------------------------------
	// Assets and visuals
	// ------------------------------------------------------------------

	void checkTextureRegistrationAndFiltering() {
		using neon::sdl::AssetManager;
		using neon::sdl::TextureId;
		CHECK_EQ("EnemyProjectile keeps 10", 10, static_cast<int>(TextureId::EnemyProjectile));
		CHECK_EQ("EnemyLancer appended as 11", 11, static_cast<int>(TextureId::EnemyLancer));

		const auto& definitions = neon::sdl::textureAssetDefinitions();
		CHECK_EQ("catalog has 13 entries", 13, static_cast<int>(definitions.size()));
		int lancerEntries = 0;
		for (const auto& definition : definitions) {
			if (definition.id == TextureId::EnemyLancer) {
				++lancerEntries;
				CHECK_TRUE("Lancer path",
					definition.relativePath == "textures/entities/enemy_lancer.png");
			}
			if (definition.id == TextureId::EnemyChaser) {
				CHECK_TRUE("Chaser path unchanged",
					definition.relativePath == "textures/entities/enemy_chaser.png");
			}
		}
		CHECK_EQ("Lancer registered once", 1, lancerEntries);

		for (std::size_t index = 0; index < static_cast<std::size_t>(TextureId::Count); ++index) {
			const TextureId id = static_cast<TextureId>(index);
			const bool lancer = id == TextureId::EnemyLancer;
			const bool boss = id == TextureId::EnemyBoss;
			CHECK_EQ("linear filtering for Lancer and Boss; earlier textures unchanged", lancer || boss,
				AssetManager::usesLinearFiltering(id));
			const bool obstacle = id == TextureId::ObstacleCrossfire ||
				id == TextureId::ObstacleSplitCorridors ||
				id == TextureId::ObstacleBrokenDistrict;
			CHECK_EQ("crop thresholds unchanged except Lancer and Boss",
				(lancer || boss) ? 17 : (obstacle ? 24 : 1),
				static_cast<int>(AssetManager::visibleAlphaThreshold(id)));
		}
	}

	void checkSpriteContentFit() {
		const Rect body{ 100.0f, 100.0f, 40.0f, 40.0f };
		const Rect fitted = neon::sdl::lancerSpriteDestination(body, 898, 984);
		const double width = 898.0 * 40.0 / 984.0;
		CHECK_TRUE("content height equals the body", closeTo(fitted.h, 40.0) && closeTo(fitted.y, 100.0));
		CHECK_TRUE("aspect preserved", closeTo(fitted.w, width, 1e-3));
		CHECK_TRUE("centred on the body", closeTo(fitted.x, 100.0 + (40.0 - width) / 2.0, 1e-3));

		const Rect fallback = neon::sdl::lancerSpriteDestination(body, 0, 0);
		CHECK_TRUE("unknown texture size uses the reviewed content box",
			closeTo(fallback.w, width, 1e-3) && closeTo(fallback.h, 40.0));

		const Rect small = neon::sdl::lancerSpriteDestination(Rect{ 0.0f, 0.0f, 25.0f, 25.0f }, 898, 984);
		CHECK_TRUE("scales with the runtime body", closeTo(small.h, 25.0) &&
			closeTo(small.w, 898.0 * 25.0 / 984.0, 1e-3));
	}

	neon::GameSnapshot lancerSnapshot(
		EntityId id,
		Rect bounds,
		LancerAttackPhase phase,
		GameState state = GameState::Playing,
		std::uint32_t seed = 5u,
		int wave = 6) {
		neon::GameSnapshot snapshot{};
		snapshot.state = state;
		snapshot.runSeed = seed;
		snapshot.mapId = MapId::Crossfire;
		snapshot.currentWave = wave;
		neon::EnemySnapshot enemy{};
		enemy.id = id;
		enemy.kind = EnemyKind::Lancer;
		enemy.alive = true;
		enemy.bounds = bounds;
		enemy.lancerPhase = phase;
		snapshot.enemies.push_back(enemy);
		return snapshot;
	}

	Rect at(float x) {
		return Rect{ x, 100.0f, 40.0f, 40.0f };
	}

	void checkAfterimageTracker() {
		using Tracker = neon::sdl::LancerAfterimageTracker;
		Tracker tracker{};
		tracker.update(lancerSnapshot(9u, at(100.0f), LancerAttackPhase::Approach), fixedStep);
		tracker.update(lancerSnapshot(9u, at(110.0f), LancerAttackPhase::Approach), fixedStep);
		const Tracker::Trail* trail = tracker.trailFor(9u);
		CHECK_TRUE("trail exists", trail != nullptr);
		CHECK_EQ("chasing is never recorded", 0, trail != nullptr ? trail->count : -1);

		tracker.update(lancerSnapshot(9u, at(110.0f), LancerAttackPhase::Windup), fixedStep);
		tracker.update(lancerSnapshot(9u, at(110.0f), LancerAttackPhase::Dash), fixedStep);
		CHECK_EQ("the non-moving dash start records nothing", 0, tracker.trailFor(9u)->count);
		tracker.update(lancerSnapshot(9u, at(122.5f), LancerAttackPhase::Dash), fixedStep);
		tracker.update(lancerSnapshot(9u, at(135.0f), LancerAttackPhase::Dash), fixedStep);
		CHECK_EQ("two dash movements", 2, tracker.trailFor(9u)->count);
		CHECK_TRUE("newest image is the previous committed position",
			tracker.trailFor(9u)->images[0].bounds.x == 122.5f);
		// Final moving step already reports Recover.
		tracker.update(lancerSnapshot(9u, at(147.5f), LancerAttackPhase::Recover), fixedStep);
		CHECK_EQ("the final Dash-to-Recover movement is recorded", 3, tracker.trailFor(9u)->count);
		CHECK_TRUE("at most three, newest first", tracker.trailFor(9u)->images[0].bounds.x == 135.0f &&
			tracker.trailFor(9u)->images[2].bounds.x == 110.0f);
		tracker.update(lancerSnapshot(9u, at(147.5f), LancerAttackPhase::Recover), 0.0f);
		CHECK_EQ("never more than three", 3, tracker.trailFor(9u)->count);

		// Paused: frozen.
		for (int index = 0; index < 60; ++index) {
			tracker.update(lancerSnapshot(9u, at(147.5f), LancerAttackPhase::Recover, GameState::Paused), fixedStep);
		}
		CHECK_EQ("pause freezes fading", 3, tracker.trailFor(9u)->count);
		CHECK_TRUE("ages unchanged while paused", tracker.trailFor(9u)->images[0].age == 0.0f);

		// Playing: fades out.
		for (int index = 0; index < 12; ++index) {
			tracker.update(lancerSnapshot(9u, at(147.5f), LancerAttackPhase::Recover), fixedStep);
		}
		CHECK_EQ("images fade out", 0, tracker.trailFor(9u)->count);

		// A new windup clears old images immediately.
		tracker.update(lancerSnapshot(9u, at(147.5f), LancerAttackPhase::Cooldown), fixedStep);
		tracker.update(lancerSnapshot(9u, at(147.5f), LancerAttackPhase::Dash), fixedStep);
		tracker.update(lancerSnapshot(9u, at(160.0f), LancerAttackPhase::Dash), fixedStep);
		CHECK_EQ("image before the new windup", 1, tracker.trailFor(9u)->count);
		tracker.update(lancerSnapshot(9u, at(160.0f), LancerAttackPhase::Windup), fixedStep);
		CHECK_EQ("a new windup starts clean", 0, tracker.trailFor(9u)->count);

		// Removal.
		neon::GameSnapshot empty = lancerSnapshot(9u, at(160.0f), LancerAttackPhase::Approach);
		empty.enemies.clear();
		tracker.update(empty, fixedStep);
		CHECK_TRUE("removed Lancer loses its trail", tracker.trailFor(9u) == nullptr);

		// Wave change.
		tracker.update(lancerSnapshot(9u, at(100.0f), LancerAttackPhase::Dash), fixedStep);
		tracker.update(lancerSnapshot(9u, at(112.5f), LancerAttackPhase::Dash), fixedStep);
		CHECK_EQ("history before the wave change", 1, tracker.trailFor(9u)->count);
		tracker.update(lancerSnapshot(9u, at(112.5f), LancerAttackPhase::Dash, GameState::Playing, 5u, 8), fixedStep);
		CHECK_EQ("a wave change clears history", 0, tracker.trailFor(9u)->count);

		// Explicit reset with identical seed, map, wave and a reused id.
		tracker.update(lancerSnapshot(9u, at(125.0f), LancerAttackPhase::Dash, GameState::Playing, 5u, 8), fixedStep);
		CHECK_EQ("history before the reset", 1, tracker.trailFor(9u)->count);
		tracker.clear();
		CHECK_EQ("clear removes every trail", 0, static_cast<int>(tracker.trailCount()));
		tracker.update(lancerSnapshot(9u, at(137.5f), LancerAttackPhase::Dash, GameState::Playing, 5u, 8), fixedStep);
		CHECK_EQ("a reused id after reset starts with no history", 0, tracker.trailFor(9u)->count);
	}

	struct Canvas {
		SDL_Surface* surface = nullptr;
		SDL_Renderer* renderer = nullptr;
		Canvas() {
			surface = SDL_CreateRGBSurfaceWithFormat(0, 200, 200, 32, SDL_PIXELFORMAT_ARGB8888);
			renderer = surface != nullptr ? SDL_CreateSoftwareRenderer(surface) : nullptr;
		}
		~Canvas() {
			if (renderer != nullptr) {
				SDL_DestroyRenderer(renderer);
			}
			if (surface != nullptr) {
				SDL_FreeSurface(surface);
			}
		}
		Canvas(const Canvas&) = delete;
		Canvas& operator=(const Canvas&) = delete;
	};

	void checkLancerDrawingRestoresRenderState() {
		Canvas canvas{};
		if (canvas.renderer == nullptr) {
			neon_test::report(__FILE__, __LINE__, "software renderer available", "a renderer", SDL_GetError());
			return;
		}
		SDL_Renderer* renderer = canvas.renderer;

		neon::EnemySnapshot enemy{};
		enemy.id = 4u;
		enemy.kind = EnemyKind::Lancer;
		enemy.alive = true;
		enemy.bounds = Rect{ 80.0f, 80.0f, 40.0f, 40.0f };
		enemy.health = 50;
		enemy.lancerMaximumHealth = 108;
		enemy.lancerPhase = LancerAttackPhase::Windup;
		enemy.lancerPhaseProgress = 0.5f;
		enemy.lancerDashOrigin = Vec2{ 100.0f, 100.0f };
		enemy.lancerLockedDirection = Vec2{ 1.0f, 0.0f };
		enemy.lancerPredictedDistance = 60.0f;
		enemy.lancerDangerHalfExtents = Vec2{ 26.4f, 26.4f };

		SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
		SDL_SetRenderDrawColor(renderer, 1, 2, 3, 4);
		neon::sdl::drawLancerDangerRegion(renderer, enemy);
		neon::sdl::drawLancerHealthBar(renderer, enemy);
		enemy.lancerPhase = LancerAttackPhase::Recover;
		enemy.lancerObstructed = true;
		neon::sdl::drawLancerRecoveryFeedback(renderer, enemy);
		Uint8 r = 0, g = 0, b = 0, a = 0;
		SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
		SDL_BlendMode blend = SDL_BLENDMODE_BLEND;
		SDL_GetRenderDrawBlendMode(renderer, &blend);
		CHECK_TRUE("draw colour restored", r == 1 && g == 2 && b == 3 && a == 4);
		CHECK_TRUE("blend mode restored", blend == SDL_BLENDMODE_NONE);

		SDL_Texture* texture = SDL_CreateTexture(
			renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 8, 8);
		if (texture == nullptr) {
			neon_test::report(__FILE__, __LINE__, "texture created", "a texture", SDL_GetError());
			return;
		}
		SDL_SetTextureColorMod(texture, 10, 20, 30);
		SDL_SetTextureAlphaMod(texture, 40);
		neon::sdl::drawLancerBody(renderer, texture, enemy.bounds,
			neon::sdl::VisualColor{ 200, 150, 60 }, 90);
		Uint8 tr = 0, tg = 0, tb = 0, ta = 0;
		SDL_GetTextureColorMod(texture, &tr, &tg, &tb);
		SDL_GetTextureAlphaMod(texture, &ta);
		CHECK_TRUE("texture colour modulation restored", tr == 10 && tg == 20 && tb == 30);
		CHECK_TRUE("texture alpha modulation restored", ta == 40);
		SDL_DestroyTexture(texture);

		// Without a texture: a gold body in the actual bounds.
		SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
		SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
		SDL_RenderClear(renderer);
		const bool textured = neon::sdl::drawLancerBody(renderer, nullptr, enemy.bounds,
			neon::sdl::LancerVisualStyle::gold, 255);
		SDL_RenderFlush(renderer);
		CHECK_FALSE("no texture reports the fallback", textured);
		Uint32 pixel = 0;
		const Uint8* row = static_cast<const Uint8*>(canvas.surface->pixels) + 100 * canvas.surface->pitch;
		std::memcpy(&pixel, row + 100 * 4, sizeof(pixel));
		Uint8 pr = 0, pg = 0, pb = 0, pa = 0;
		SDL_GetRGBA(pixel, canvas.surface->format, &pr, &pg, &pb, &pa);
		CHECK_TRUE("fallback is gold", pr > 200 && pg > 150 && pb < 120);
	}

	// ------------------------------------------------------------------
	// Simulation (InputCommand only)
	// ------------------------------------------------------------------

	enum class Policy {
		// Stand still and never fire.
		Hold,
		// Fire at the nearest visible enemy, the Lancer included. While the
		// wave is down to its last two enemies it fires single shots only, so
		// no stray bullet is still in flight when the next wave spawns.
		AdvanceKill,
		// Never target the Lancer and never fire along a ray that could reach
		// it; hold fire while the Lancer winds up or dashes.
		PreserveElite,
		// Canonical production replay: keep distance, sidestep bullets and
		// dash lanes, and fire at the nearest visible enemy.
		Kite
	};

	bool isTerminal(GameState state) {
		return state == GameState::Gameover || state == GameState::Victory;
	}

	std::vector<neon::Obstacle> obstaclesOf(const neon::GameSnapshot& snapshot) {
		std::vector<neon::Obstacle> result{};
		result.reserve(snapshot.obstacles.size());
		for (const neon::ObstacleSnapshot& obstacle : snapshot.obstacles) {
			result.emplace_back(obstacle.bounds);
		}
		return result;
	}

	Vec2 normalized(Vec2 value) {
		const float length = std::sqrt(value.x * value.x + value.y * value.y);
		if (length <= 0.0f) {
			return Vec2{};
		}
		return Vec2{ value.x / length, value.y / length };
	}

	int outstandingOf(const neon::ReinforcementSnapshot& snapshot) {
		return snapshot.queued + snapshot.placing + snapshot.warning;
	}

	const neon::EnemySnapshot* findEnemy(const neon::GameSnapshot& snapshot, EntityId id) {
		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			if (enemy.id == id) {
				return &enemy;
			}
		}
		return nullptr;
	}

	const neon::EnemySnapshot* findLancer(const neon::GameSnapshot& snapshot) {
		for (const neon::EnemySnapshot& enemy : snapshot.enemies) {
			if (enemy.alive && enemy.kind == EnemyKind::Lancer) {
				return &enemy;
			}
		}
		return nullptr;
	}

	int livingEnemies(const neon::GameSnapshot& snapshot) {
		return static_cast<int>(std::count_if(snapshot.enemies.begin(), snapshot.enemies.end(),
			[](const neon::EnemySnapshot& enemy) { return enemy.alive; }));
	}

	int lancersIn(const neon::GameSnapshot& snapshot) {
		return static_cast<int>(std::count_if(snapshot.enemies.begin(), snapshot.enemies.end(),
			[](const neon::EnemySnapshot& enemy) { return enemy.kind == EnemyKind::Lancer; }));
	}

	bool playerProjectileInFlight(const neon::GameSnapshot& snapshot) {
		return std::any_of(snapshot.projectiles.begin(), snapshot.projectiles.end(),
			[](const neon::ProjectileSnapshot& projectile) {
				return projectile.faction == neon::ProjectileFaction::Player;
			});
	}

	bool hasWaveStarted(const std::vector<neon::GameEvent>& events, int wave) {
		return std::any_of(events.begin(), events.end(), [wave](const neon::GameEvent& event) {
			return event.type == GameEventType::WaveStarted && event.value == wave;
		});
	}

	bool sameEvent(const neon::GameEvent& first, const neon::GameEvent& second) {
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

	InputCommand makeSelectCommand(int selection) {
		InputCommand command{};
		command.upgradeSelection = selection;
		return command;
	}

	InputCommand makePauseCommand() {
		InputCommand command{};
		command.pausePressed = true;
		return command;
	}

	std::string describe(const neon::GameSnapshot& snapshot) {
		std::ostringstream out;
		out << "state=" << static_cast<int>(snapshot.state)
			<< " wave=" << snapshot.currentWave
			<< " enemies=" << snapshot.enemies.size()
			<< " lancers=" << lancersIn(snapshot)
			<< " player=(" << snapshot.player.bounds.x << "," << snapshot.player.bounds.y << ")"
			<< " hp=" << snapshot.player.health
			<< " score=" << snapshot.score
			<< " outstanding=" << outstandingOf(snapshot.reinforcements);
		return out.str();
	}

	// Is the player's hitbox centre inside the open danger region the
	// snapshot shows for this Lancer? Uses the independent oracle.
	bool playerInsideDanger(const neon::GameSnapshot& snapshot, const neon::EnemySnapshot& lancer) {
		return insideDangerRegion(centerOf(snapshot.player.bounds),
			lancer.lancerDashOrigin, lancer.lancerLockedDirection,
			lancer.lancerPredictedDistance,
			lancer.lancerDangerHalfExtents.x, lancer.lancerDangerHalfExtents.y);
	}

	bool playerCellIsFree(const Rect& rect, const Rect& world, const std::vector<neon::Obstacle>& obstacles) {
		if (rect.x < world.x || rect.y < world.y ||
			rect.x + rect.w > world.x + world.w || rect.y + rect.h > world.y + world.h) {
			return false;
		}
		const Rect padded = neon::inflateRect(rect, 3.0f);
		for (const neon::Obstacle& obstacle : obstacles) {
			if (neon::intersects(padded, obstacle.bounds())) {
				return false;
			}
		}
		return true;
	}

	// One movement direction along a breadth-first path over a 16 px grid
	// from the player towards a target point. Test-side navigation only.
	Vec2 pathDirection(const neon::GameSnapshot& snapshot, Vec2 target) {
		const Rect world = neon::GameplayConfig{}.worldBounds;
		const std::vector<neon::Obstacle> obstacles = obstaclesOf(snapshot);
		const Rect player = snapshot.player.bounds;
		const Vec2 playerCenter = centerOf(player);
		const float cell = 16.0f;
		const int columns = static_cast<int>((world.w - player.w) / cell) + 1;
		const int rows = static_cast<int>((world.h - player.h) / cell) + 1;
		const Vec2 straight = normalized(Vec2{ target.x - playerCenter.x, target.y - playerCenter.y });
		if (columns <= 0 || rows <= 0) {
			return straight;
		}
		const auto clampIndex = [](long value, int count) {
			return static_cast<int>(std::max(0L, std::min(static_cast<long>(count - 1), value)));
		};
		const int start = clampIndex(std::lround((player.y - world.y) / cell), rows) * columns +
			clampIndex(std::lround((player.x - world.x) / cell), columns);
		const int goalColumn = clampIndex(std::lround((target.x - player.w * 0.5f - world.x) / cell), columns);
		const int goalRow = clampIndex(std::lround((target.y - player.h * 0.5f - world.y) / cell), rows);
		const int goal = goalRow * columns + goalColumn;

		std::vector<int> parent(static_cast<std::size_t>(columns * rows), -2);
		std::vector<int> queue{};
		parent[static_cast<std::size_t>(start)] = -1;
		queue.push_back(start);
		int closest = start;
		long closestDistance = -1;
		const int offsets[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		for (std::size_t head = 0; head < queue.size(); ++head) {
			const int current = queue[head];
			const int column = current % columns;
			const int row = current / columns;
			const long distance = static_cast<long>(column - goalColumn) * (column - goalColumn) +
				static_cast<long>(row - goalRow) * (row - goalRow);
			if (closestDistance < 0 || distance < closestDistance) {
				closestDistance = distance;
				closest = current;
			}
			if (current == goal) {
				break;
			}
			for (const auto& offset : offsets) {
				const int nextColumn = column + offset[0];
				const int nextRow = row + offset[1];
				if (nextColumn < 0 || nextColumn >= columns || nextRow < 0 || nextRow >= rows) {
					continue;
				}
				const int next = nextRow * columns + nextColumn;
				if (parent[static_cast<std::size_t>(next)] != -2) {
					continue;
				}
				const Rect nextRect{ world.x + static_cast<float>(nextColumn) * cell,
					world.y + static_cast<float>(nextRow) * cell, player.w, player.h };
				if (!playerCellIsFree(nextRect, world, obstacles)) {
					continue;
				}
				parent[static_cast<std::size_t>(next)] = current;
				queue.push_back(next);
			}
		}
		if (closest == start) {
			return straight;
		}
		int stepCell = closest;
		while (parent[static_cast<std::size_t>(stepCell)] != start &&
			parent[static_cast<std::size_t>(stepCell)] >= 0) {
			stepCell = parent[static_cast<std::size_t>(stepCell)];
		}
		const Vec2 waypoint{ world.x + static_cast<float>(stepCell % columns) * cell,
			world.y + static_cast<float>(stepCell / columns) * cell };
		return normalized(Vec2{ waypoint.x - player.x, waypoint.y - player.y });
	}

	// PreserveElite fire safety. Every point of the shot ray, until it leaves
	// the world or meets an obstacle, stays outside the Lancer's bounds
	// inflated by the projectile half size, a 6 px margin and the distance the
	// Lancer could chase while the shot travels that far.
	bool shotAvoidsLancer(
		Vec2 origin,
		Vec2 direction,
		const neon::EnemySnapshot& lancer,
		float projectileSpeed,
		const std::vector<neon::Obstacle>& obstacles) {
		const Rect world = neon::GameplayConfig{}.worldBounds;
		const float speed = std::max(projectileSpeed, 1.0f);
		const float projectileHalf = 8.0f;
		for (float s = 0.0f; s <= 1600.0f; s += 4.0f) {
			const Vec2 p{ origin.x + direction.x * s, origin.y + direction.y * s };
			if (p.x < world.x || p.y < world.y || p.x > world.x + world.w || p.y > world.y + world.h) {
				return true;
			}
			for (const neon::Obstacle& obstacle : obstacles) {
				const Rect bounds = obstacle.bounds();
				if (p.x > bounds.x && p.x < bounds.x + bounds.w &&
					p.y > bounds.y && p.y < bounds.y + bounds.h) {
					return true;
				}
			}
			const Rect zone = neon::inflateRect(lancer.bounds,
				projectileHalf + 6.0f + LancerTuning::approachSpeed * s / speed);
			if (p.x > zone.x && p.x < zone.x + zone.w && p.y > zone.y && p.y < zone.y + zone.h) {
				return false;
			}
		}
		return true;
	}

	class Driver {
	public:
		explicit Driver(neon::Simulation& simulation)
			: simulation_(simulation), last_(simulation.snapshot()), previous_(last_) {
		}

		// Re-reads the simulation after a reset done outside the driver.
		void resync() {
			simulation_.consumeEvents();
			simulation_.consumePresentationEvents();
			last_ = simulation_.snapshot();
			previous_ = last_;
			events_.clear();
			presentations_.clear();
		}

		void step(const InputCommand& command) {
			previous_ = last_;
			playingStep_ = previous_.state == GameState::Playing && !command.pausePressed;
			simulation_.step(command, fixedStep);
			events_ = simulation_.consumeEvents();
			presentations_ = simulation_.consumePresentationEvents();
			last_ = simulation_.snapshot();
			allEvents_.insert(allEvents_.end(), events_.begin(), events_.end());
			allPresentations_.insert(allPresentations_.end(), presentations_.begin(), presentations_.end());
			audit();
		}

		InputCommand command(Policy policy) const {
			if (last_.state == GameState::UpgradeSelection) {
				return makeSelectCommand(preferredOption(policy));
			}
			const Vec2 origin = centerOf(last_.player.bounds);
			InputCommand result{};
			result.aimPosition = Vec2{ origin.x + 1.0f, origin.y };
			if (last_.state != GameState::Playing || policy == Policy::Hold) {
				return result;
			}
			if (policy == Policy::Kite) {
				return kiteCommand();
			}

			const bool preserve = policy == Policy::PreserveElite;
			const neon::EnemySnapshot* lancer = findLancer(last_);
			const std::vector<neon::Obstacle> obstacles = obstaclesOf(last_);
			const bool lancerCommitted = preserve && lancer != nullptr &&
				(lancer->lancerPhase == LancerAttackPhase::Windup ||
					lancer->lancerPhase == LancerAttackPhase::Dash);
			const bool singleShot = !preserve && livingEnemies(last_) <= 2 &&
				outstandingOf(last_.reinforcements) == 0;
			const bool mayFire = !lancerCommitted && !(singleShot && playerProjectileInFlight(last_));

			const neon::EnemySnapshot* best = nullptr;
			Vec2 bestAim{};
			float bestDistance = 0.0f;
			const neon::EnemySnapshot* nearest = nullptr;
			float nearestDistance = 0.0f;
			bool blockedByLancer = false;
			for (const neon::EnemySnapshot& enemy : last_.enemies) {
				if (!enemy.alive || (preserve && enemy.kind == EnemyKind::Lancer)) {
					continue;
				}
				const Vec2 center = centerOf(enemy.bounds);
				const float distance = std::hypot(center.x - origin.x, center.y - origin.y);
				if (nearest == nullptr || distance < nearestDistance) {
					nearest = &enemy;
					nearestDistance = distance;
				}
				if (!neon::hasLineOfSight(origin, center, obstacles)) {
					continue;
				}
				const Vec2 aim = leadPoint(enemy, origin);
				const Vec2 direction = normalized(Vec2{ aim.x - origin.x, aim.y - origin.y });
				if (preserve && lancer != nullptr &&
					!shotAvoidsLancer(origin, direction, *lancer, projectileSpeed(), obstacles)) {
					blockedByLancer = true;
					continue;
				}
				if (best == nullptr || distance < bestDistance) {
					best = &enemy;
					bestAim = aim;
					bestDistance = distance;
				}
			}

			if (best != nullptr) {
				result.aimPosition = bestAim;
				result.fireHeld = mayFire;
				return result;
			}
			if (nearest != nullptr) {
				const Vec2 center = centerOf(nearest->bounds);
				result.aimPosition = center;
				if (blockedByLancer && lancer != nullptr) {
					// Step sideways off the line through the Lancer.
					const Vec2 toTarget = normalized(Vec2{ center.x - origin.x, center.y - origin.y });
					Vec2 side{ -toTarget.y, toTarget.x };
					const Vec2 lancerCenter = centerOf(lancer->bounds);
					if ((lancerCenter.x - origin.x) * side.x + (lancerCenter.y - origin.y) * side.y > 0.0f) {
						side = Vec2{ -side.x, -side.y };
					}
					result.movement = side;
				}
				else {
					result.movement = pathDirection(last_, center);
				}
			}
			return result;
		}

		const neon::GameSnapshot& last() const noexcept { return last_; }
		const neon::GameSnapshot& previous() const noexcept { return previous_; }
		const std::vector<neon::GameEvent>& events() const noexcept { return events_; }
		const std::vector<neon::PresentationEvent>& presentations() const noexcept { return presentations_; }
		const std::vector<neon::GameEvent>& allEvents() const noexcept { return allEvents_; }
		const std::vector<neon::PresentationEvent>& allPresentations() const noexcept { return allPresentations_; }
		bool playingStep() const noexcept { return playingStep_; }
		std::uint64_t tick() const { return simulation_.tick(); }

		// Invariants collected on every step.
		int lancerDamageOutsideDash = 0;
		int windupStarts = 0;
		int windupViolations = 0;
		// Independent per-step Lancer position audit: finite bounds, inside
		// the configured world, no strict overlap with any obstacle.
		int lancerPositionChecks = 0;
		int lancerPositionViolations = 0;
		// Phases in which a Lancer position was audited (bit per phase).
		unsigned auditedPhases = 0u;
		std::string violation{};
		// Set when a required core was not offered. The option index then
		// falls back to 0 only to keep the run defined; every scenario
		// asserts that this stays empty and stops when it does not.
		mutable std::string selectionFailure{};

	private:
		float projectileSpeed() const {
			return last_.ruleset == GameplayRuleset::Roguelite
				? last_.rogueliteStats.projectileSpeed
				: last_.upgradeStats.projectileSpeed;
		}

		int preferredOption(Policy policy) const {
			if (last_.panelKind == neon::UpgradePanelKind::RogueliteCore) {
				const RogueliteCoreType wanted = policy == Policy::Kite
					? RogueliteCoreType::ArcLink
					: RogueliteCoreType::FocusFire;
				for (int index = 0; index < last_.rogueliteOptionCount; ++index) {
					if (last_.rogueliteOptions[static_cast<std::size_t>(index)].kind ==
							neon::RogueliteOptionKind::Core &&
						last_.rogueliteOptions[static_cast<std::size_t>(index)].core == wanted) {
						return index;
					}
				}
				selectionFailure += " [required core " + std::to_string(static_cast<int>(wanted)) +
					" not offered at wave " + std::to_string(last_.currentWave) + "]";
			}
			if (policy == Policy::Kite &&
				last_.panelKind == neon::UpgradePanelKind::RogueliteStrengthening) {
				for (const neon::RogueliteStrengtheningType wanted : {
					neon::RogueliteStrengtheningType::ArmorCore,
					neon::RogueliteStrengtheningType::FireRate,
					neon::RogueliteStrengtheningType::DamageBoost }) {
					for (int index = 0; index < last_.rogueliteOptionCount; ++index) {
						if (last_.rogueliteOptions[static_cast<std::size_t>(index)].strengthening == wanted) {
							return index;
						}
					}
				}
			}
			return 0;
		}

		// A Lancer may only hurt the player on a step that began in Dash, and
		// every windup must start in range with a clear centre line of sight.
		void audit() {
			for (const neon::GameEvent& event : events_) {
				if (event.type != GameEventType::DamageApplied ||
					event.targetKind != GameEntityKind::Player) {
					continue;
				}
				const neon::EnemySnapshot* before = findEnemy(previous_, event.sourceId);
				if (before != nullptr && before->kind == EnemyKind::Lancer &&
					before->lancerPhase != LancerAttackPhase::Dash) {
					++lancerDamageOutsideDash;
					violation += " [damage at tick " + std::to_string(event.tick) + " outside Dash]";
				}
			}
			const std::vector<neon::Obstacle> obstacles = obstaclesOf(last_);
			const Rect world = neon::GameplayConfig{}.worldBounds;
			for (const neon::EnemySnapshot& enemy : last_.enemies) {
				if (enemy.kind != EnemyKind::Lancer || !enemy.alive) {
					continue;
				}
				++lancerPositionChecks;
				auditedPhases |= 1u << static_cast<unsigned>(enemy.lancerPhase);
				const Rect bounds = enemy.bounds;
				bool legal = std::isfinite(bounds.x) && std::isfinite(bounds.y) &&
					std::isfinite(bounds.w) && std::isfinite(bounds.h) &&
					bounds.x >= world.x && bounds.y >= world.y &&
					bounds.x + bounds.w <= world.x + world.w &&
					bounds.y + bounds.h <= world.y + world.h;
				for (const neon::Obstacle& obstacle : obstacles) {
					legal = legal && !overlapsStrictly(bounds, obstacle.bounds());
				}
				if (!legal) {
					++lancerPositionViolations;
					violation += " [Lancer " + std::to_string(enemy.id) + " illegal at tick " +
						std::to_string(simulation_.tick()) + " " + text(Vec2{ bounds.x, bounds.y }) + "]";
				}
			}
			if (last_.state != GameState::Playing) {
				return;
			}
			const Vec2 playerCenter = centerOf(last_.player.bounds);
			for (const neon::EnemySnapshot& enemy : last_.enemies) {
				if (enemy.kind != EnemyKind::Lancer || enemy.lancerPhase != LancerAttackPhase::Windup) {
					continue;
				}
				const neon::EnemySnapshot* before = findEnemy(previous_, enemy.id);
				if (before == nullptr || before->lancerPhase != LancerAttackPhase::Approach) {
					continue;
				}
				++windupStarts;
				const Vec2 center = centerOf(enemy.bounds);
				const float distance = std::hypot(playerCenter.x - center.x, playerCenter.y - center.y);
				const bool visible = neon::hasLineOfSight(center, playerCenter, obstacles);
				const bool originMatches = closeTo(enemy.lancerDashOrigin.x, center.x, 1e-3) &&
					closeTo(enemy.lancerDashOrigin.y, center.y, 1e-3);
				if (distance > LancerTuning::activationRange + 1e-3f || !visible || !originMatches) {
					++windupViolations;
					violation += " [windup at tick " + std::to_string(simulation_.tick()) +
						" distance " + std::to_string(distance) +
						" visible " + std::to_string(visible) + "]";
				}
			}
		}

		Vec2 leadPoint(const neon::EnemySnapshot& enemy, Vec2 origin) const {
			const Vec2 center = centerOf(enemy.bounds);
			Vec2 velocity{};
			if (const neon::EnemySnapshot* before = findEnemy(previous_, enemy.id)) {
				const Vec2 previousCenter = centerOf(before->bounds);
				velocity = Vec2{ (center.x - previousCenter.x) / fixedStep,
					(center.y - previousCenter.y) / fixedStep };
			}
			const float speed = projectileSpeed();
			if (speed <= 1.0f) {
				return center;
			}
			const float flightTime = std::hypot(center.x - origin.x, center.y - origin.y) / speed;
			return Vec2{ center.x + velocity.x * flightTime, center.y + velocity.y * flightTime };
		}

		InputCommand kiteCommand() const {
			const Vec2 origin = centerOf(last_.player.bounds);
			const std::vector<neon::Obstacle> obstacles = obstaclesOf(last_);
			InputCommand result{};
			result.aimPosition = Vec2{ origin.x + 1.0f, origin.y };
			const neon::EnemySnapshot* visible = nullptr;
			const neon::EnemySnapshot* nearest = nullptr;
			float visibleDistance = 0.0f;
			float nearestDistance = 0.0f;
			for (const neon::EnemySnapshot& enemy : last_.enemies) {
				if (!enemy.alive) {
					continue;
				}
				const Vec2 center = centerOf(enemy.bounds);
				const float distance = std::hypot(center.x - origin.x, center.y - origin.y);
				if (nearest == nullptr || distance < nearestDistance) {
					nearest = &enemy;
					nearestDistance = distance;
				}
				if ((visible == nullptr || distance < visibleDistance) &&
					neon::hasLineOfSight(origin, center, obstacles)) {
					visible = &enemy;
					visibleDistance = distance;
				}
			}
			const Vec2 evade = kiteMovement(obstacles);
			if (visible != nullptr) {
				result.aimPosition = leadPoint(*visible, origin);
				result.fireHeld = true;
				result.movement = evade;
				return result;
			}
			if (evade.x != 0.0f || evade.y != 0.0f) {
				result.movement = evade;
				return result;
			}
			if (nearest != nullptr && nearestDistance > 260.0f) {
				const Vec2 center = centerOf(nearest->bounds);
				result.movement = pathDirection(last_, center);
				result.aimPosition = center;
			}
			return result;
		}

		// Move away from nearby enemies, out of any Lancer dash lane, off
		// enemy bullet lines, and clear of walls and obstacles.
		Vec2 kiteMovement(const std::vector<neon::Obstacle>& obstacles) const {
			const Rect world = neon::GameplayConfig{}.worldBounds;
			const Vec2 origin = centerOf(last_.player.bounds);
			Vec2 push{};
			for (const neon::EnemySnapshot& enemy : last_.enemies) {
				if (!enemy.alive) {
					continue;
				}
				const Vec2 center = centerOf(enemy.bounds);
				Vec2 away{ origin.x - center.x, origin.y - center.y };
				float distance = std::hypot(away.x, away.y);
				if (distance < 0.001f) {
					away = Vec2{ 1.0f, 0.0f };
					distance = 1.0f;
				}
				if (enemy.kind == EnemyKind::Lancer &&
					(enemy.lancerPhase == LancerAttackPhase::Windup ||
						enemy.lancerPhase == LancerAttackPhase::Dash)) {
					// Leave the dash lane sideways.
					const Vec2 a = enemy.lancerDashOrigin;
					const Vec2 d = enemy.lancerLockedDirection;
					const float along = std::clamp(
						(origin.x - a.x) * d.x + (origin.y - a.y) * d.y,
						0.0f, enemy.lancerPredictedDistance);
					const Vec2 offset{ origin.x - (a.x + d.x * along), origin.y - (a.y + d.y * along) };
					const float lateral = std::hypot(offset.x, offset.y);
					if (lateral < 90.0f) {
						const Vec2 side = lateral > 0.5f
							? Vec2{ offset.x / lateral, offset.y / lateral }
							: Vec2{ -d.y, d.x };
						push.x += side.x * 4.0f;
						push.y += side.y * 4.0f;
					}
					continue;
				}
				const float danger = enemy.kind == EnemyKind::Lancer ? 260.0f
					: (enemy.kind == EnemyKind::Chaser ? 170.0f : 140.0f);
				if (distance < danger) {
					const float weight = 2.0f * (danger - distance) / danger;
					push.x += away.x / distance * weight;
					push.y += away.y / distance * weight;
				}
			}
			for (const neon::ProjectileSnapshot& projectile : last_.projectiles) {
				if (projectile.faction != neon::ProjectileFaction::Enemy) {
					continue;
				}
				const Vec2 center = centerOf(projectile.bounds);
				const Vec2 relative{ origin.x - center.x, origin.y - center.y };
				const float distance = std::hypot(relative.x, relative.y);
				const Vec2 direction = normalized(projectile.direction);
				const float along = relative.x * direction.x + relative.y * direction.y;
				if (distance > 220.0f || along <= 0.0f) {
					continue;
				}
				const Vec2 lateral{ relative.x - direction.x * along, relative.y - direction.y * along };
				const float lateralLength = std::hypot(lateral.x, lateral.y);
				if (lateralLength >= 40.0f) {
					continue;
				}
				const Vec2 sidestep = lateralLength > 0.5f
					? Vec2{ lateral.x / lateralLength, lateral.y / lateralLength }
					: Vec2{ -direction.y, direction.x };
				push.x += sidestep.x * 1.5f;
				push.y += sidestep.y * 1.5f;
			}
			const float wallMargin = 100.0f;
			if (origin.x - world.x < wallMargin) {
				push.x += (wallMargin - (origin.x - world.x)) / wallMargin;
			}
			if (world.x + world.w - origin.x < wallMargin) {
				push.x -= (wallMargin - (world.x + world.w - origin.x)) / wallMargin;
			}
			if (origin.y - world.y < wallMargin) {
				push.y += (wallMargin - (origin.y - world.y)) / wallMargin;
			}
			if (world.y + world.h - origin.y < wallMargin) {
				push.y -= (wallMargin - (world.y + world.h - origin.y)) / wallMargin;
			}
			const float obstacleMargin = 60.0f;
			for (const neon::Obstacle& obstacle : obstacles) {
				const Rect bounds = obstacle.bounds();
				const Vec2 closest{ std::clamp(origin.x, bounds.x, bounds.x + bounds.w),
					std::clamp(origin.y, bounds.y, bounds.y + bounds.h) };
				const Vec2 away{ origin.x - closest.x, origin.y - closest.y };
				const float distance = std::hypot(away.x, away.y);
				if (distance > 0.001f && distance < obstacleMargin) {
					const float weight = (obstacleMargin - distance) / obstacleMargin;
					push.x += away.x / distance * weight;
					push.y += away.y / distance * weight;
				}
			}
			if (std::hypot(push.x, push.y) < 0.05f) {
				return Vec2{};
			}
			return normalized(push);
		}

		neon::Simulation& simulation_;
		neon::GameSnapshot last_;
		neon::GameSnapshot previous_;
		std::vector<neon::GameEvent> events_{};
		std::vector<neon::PresentationEvent> presentations_{};
		std::vector<neon::GameEvent> allEvents_{};
		std::vector<neon::PresentationEvent> allPresentations_{};
		bool playingStep_ = false;
	};

	// The extended production profile plus test-only combat values so a
	// scripted player clears waves quickly and survives long waits. With
	// enemyHealth 1 the Lancer has scaledEnemyHealth(3, wave) = 4 health in
	// waves 6, 8 and 10; its dash damage keeps the default contact damage,
	// 15 + tier = 17 in wave 6.
	neon::GameplayConfig trialConfig(
		GameplayRuleset ruleset = GameplayRuleset::Roguelite,
		RogueliteContentVersion version = RogueliteContentVersion::Extended) {
		neon::GameplayConfig config = neon::makeProductionGameplayConfig(ruleset, version);
		config.maximumWaves = 10;
		config.randomSeed = testSeed;
		config.waveIntermissionDuration = 0.0f;
		config.playerInitialHealth = 1000000;
		config.enemyHealth = 1;
		config.shooterHealth = 1;
		config.shooterRetreatDistance = 0.0f;
		config.shooterApproachDistance = 0.0f;
		config.fireInterval = 0.05f;
		config.magazineCapacity = 200;
		config.playerProjectileSpeed = 1500.0f;
		config.playerProjectileSpreadDegrees = 0.0f;
		return config;
	}

	constexpr int trialLancerHealth = 4;
	constexpr int waveSixDashDamage = 17;

	// Independent arithmetic for the Lancer's health: 3 x base health plus
	// 10 % per difficulty tier ((wave - 1) / 2), rounded half up.
	int expectedLancerHealth(int enemyHealth, int wave) {
		const int base = 3 * enemyHealth;
		const int tier = (wave - 1) / 2;
		return base + (base * tier + 5) / 10;
	}

	// The FocusFire core must actually be selected and enabled. A missing
	// core is a preparation failure, never a silent fallback.
	bool focusFireBuildActive(const Driver& driver, const std::string& label) {
		const neon::GameSnapshot& snapshot = driver.last();
		CHECK_TRUE(label + ": required core offered" + driver.selectionFailure,
			driver.selectionFailure.empty());
		CHECK_TRUE(label + ": FocusFire selected", snapshot.selectedCore == RogueliteCoreType::FocusFire);
		CHECK_TRUE(label + ": FocusFire bonus enabled", snapshot.rogueliteStats.focusFire.enabled);
		return driver.selectionFailure.empty() &&
			snapshot.selectedCore == RogueliteCoreType::FocusFire &&
			snapshot.rogueliteStats.focusFire.enabled;
	}

	// Advances to the start of `wave` with AdvanceKill and checks the new
	// Lancer in the very snapshot of its WaveStarted step, before it has
	// taken any attack step: Approach, zero progress, zero predicted
	// distance, no obstruction, the neutral (1, 0) direction and origin.
	EntityId reachLancerWave(Driver& driver, int wave, const std::string& label, int expectedHealth) {
		bool started = false;
		for (int index = 0; index < 60 * 60 * 20 && !started; ++index) {
			if (isTerminal(driver.last().state)) {
				break;
			}
			driver.step(driver.command(Policy::AdvanceKill));
			started = hasWaveStarted(driver.events(), wave);
		}
		CHECK_TRUE(label + ": reached wave " + std::to_string(wave) +
			" (" + describe(driver.last()) + ")", started);
		if (!started) {
			return neon::invalidEntityId;
		}

		const neon::EnemySnapshot* spawned = findLancer(driver.last());
		CHECK_TRUE(label + ": the wave has a Lancer (" + describe(driver.last()) + ")", spawned != nullptr);
		if (spawned == nullptr) {
			return neon::invalidEntityId;
		}
		const EntityId id = spawned->id;
		CHECK_EQ(label + ": one Lancer", 1, lancersIn(driver.last()));
		CHECK_EQ(label + ": spawn health", expectedHealth, spawned->health);
		CHECK_EQ(label + ": maximum health readout", expectedHealth, spawned->lancerMaximumHealth);
		CHECK_TRUE(label + ": 40 px body", spawned->bounds.w == 40.0f && spawned->bounds.h == 40.0f);
		CHECK_TRUE(label + ": fresh Lancer phase Approach", spawned->lancerPhase == LancerAttackPhase::Approach);
		CHECK_TRUE(label + ": fresh Lancer progress 0", spawned->lancerPhaseProgress == 0.0f);
		CHECK_TRUE(label + ": fresh Lancer predicted distance 0", spawned->lancerPredictedDistance == 0.0f);
		CHECK_FALSE(label + ": fresh Lancer not obstructed", spawned->lancerObstructed);
		CHECK_TRUE(label + ": fresh Lancer neutral direction",
			spawned->lancerLockedDirection.x == 1.0f && spawned->lancerLockedDirection.y == 0.0f);
		CHECK_TRUE(label + ": fresh Lancer neutral origin",
			spawned->lancerDashOrigin.x == 0.0f && spawned->lancerDashOrigin.y == 0.0f);
		if (!focusFireBuildActive(driver, label)) {
			return neon::invalidEntityId;
		}
		return id;
	}

	// Clears every other enemy and every reinforcement with PreserveElite.
	// Audits that no hit, damage or arc ever targeted the Lancer and that
	// its health stayed at the spawn value.
	bool clearAroundLancer(Driver& driver, EntityId id, int expectedHealth, const std::string& label) {
		const std::size_t auditFrom = driver.allEvents().size();
		bool isolated = false;
		bool healthKept = true;
		for (int index = 0; index < 60 * 60 * 20; ++index) {
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			if (lancer == nullptr || !lancer->alive || isTerminal(driver.last().state)) {
				break;
			}
			healthKept = healthKept && lancer->health == expectedHealth;
			if (livingEnemies(driver.last()) == 1 && outstandingOf(driver.last().reinforcements) == 0 &&
				driver.last().state == GameState::Playing) {
				isolated = true;
				break;
			}
			driver.step(driver.command(Policy::PreserveElite));
		}

		int collateral = 0;
		for (std::size_t index = auditFrom; index < driver.allEvents().size(); ++index) {
			const neon::GameEvent& event = driver.allEvents()[index];
			if (event.targetId == id &&
				(event.type == GameEventType::ProjectileHit ||
					event.type == GameEventType::DamageApplied ||
					event.type == GameEventType::ArcDamaged)) {
				++collateral;
			}
		}
		CHECK_EQ(label + ": PreserveElite never hit the Lancer", 0, collateral);
		CHECK_TRUE(label + ": Lancer health stayed at its spawn value", healthKept);
		CHECK_TRUE(label + ": the Lancer was isolated (" + describe(driver.last()) + ")", isolated);
		return isolated && collateral == 0 && healthKept;
	}

	// Reach `wave`, verify the fresh Lancer, then isolate it. Returns its id,
	// or invalidEntityId after reporting why.
	EntityId isolateLancer(Driver& driver, int wave, const std::string& label,
		int expectedHealth = trialLancerHealth) {
		const EntityId id = reachLancerWave(driver, wave, label, expectedHealth);
		if (id == neon::invalidEntityId) {
			return id;
		}
		return clearAroundLancer(driver, id, expectedHealth, label) ? id : neon::invalidEntityId;
	}

	// Brings the player into range and holds still; never fires.
	InputCommand approachCommand(const neon::GameSnapshot& snapshot, EntityId id) {
		const Vec2 origin = centerOf(snapshot.player.bounds);
		InputCommand command{};
		command.aimPosition = Vec2{ origin.x + 1.0f, origin.y };
		const neon::EnemySnapshot* lancer = findEnemy(snapshot, id);
		if (snapshot.state != GameState::Playing || lancer == nullptr) {
			return command;
		}
		if (lancer->lancerPhase == LancerAttackPhase::Approach ||
			lancer->lancerPhase == LancerAttackPhase::Cooldown) {
			const Vec2 center = centerOf(lancer->bounds);
			const float distance = std::hypot(center.x - origin.x, center.y - origin.y);
			if (distance > 180.0f || !neon::hasLineOfSight(origin, center, obstaclesOf(snapshot))) {
				command.movement = pathDirection(snapshot, center);
			}
		}
		return command;
	}

	bool isWindupStart(const Driver& driver, EntityId id) {
		const neon::EnemySnapshot* now = findEnemy(driver.last(), id);
		const neon::EnemySnapshot* before = findEnemy(driver.previous(), id);
		return now != nullptr && before != nullptr &&
			now->lancerPhase == LancerAttackPhase::Windup &&
			before->lancerPhase == LancerAttackPhase::Approach;
	}

	struct CycleResult {
		bool completed = false;
		int windupSteps = 0;
		bool lockConstant = true;
		bool invulnerableAtDash = false;
		bool insideAtDashStart = false;
		int damageEvents = 0;
		int damageValue = 0;
		int damagedPresentations = 0;
		int healthBefore = 0;
		int healthAfter = 0;
	};

	// One full Lancer cycle from a windup start to the end of the dash.
	// `waitVulnerable` first waits for Approach with the player vulnerable;
	// `dodge` moves sideways off the locked lane from the windup start.
	CycleResult runCycle(Driver& driver, EntityId id, bool waitVulnerable, bool dodge) {
		CycleResult result{};
		const int limit = 60 * 30;
		int index = 0;
		if (waitVulnerable) {
			for (; index < limit; ++index) {
				const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
				if (lancer == nullptr) {
					return result;
				}
				if (lancer->lancerPhase == LancerAttackPhase::Approach && !driver.last().player.invulnerable) {
					break;
				}
				driver.step(approachCommand(driver.last(), id));
			}
		}
		for (; index < limit && !isWindupStart(driver, id); ++index) {
			if (findEnemy(driver.last(), id) == nullptr) {
				return result;
			}
			driver.step(approachCommand(driver.last(), id));
		}
		if (!isWindupStart(driver, id)) {
			return result;
		}

		const neon::EnemySnapshot* start = findEnemy(driver.last(), id);
		const Vec2 lock = start->lancerLockedDirection;
		result.healthBefore = driver.last().player.health;

		// The dodge side with more room inside the world.
		const Rect world = neon::GameplayConfig{}.worldBounds;
		const Vec2 origin = centerOf(driver.last().player.bounds);
		Vec2 side{ -lock.y, lock.x };
		const auto room = [&](Vec2 direction) {
			float free = 0.0f;
			const std::vector<neon::Obstacle> obstacles = obstaclesOf(driver.last());
			for (float s = 8.0f; s <= 200.0f; s += 8.0f) {
				const Rect probe{ origin.x + direction.x * s - 24.0f, origin.y + direction.y * s - 24.0f, 48.0f, 48.0f };
				if (!playerCellIsFree(probe, world, obstacles)) {
					break;
				}
				free = s;
			}
			return free;
		};
		if (room(Vec2{ -side.x, -side.y }) > room(side)) {
			side = Vec2{ -side.x, -side.y };
		}
		InputCommand move{};
		move.aimPosition = Vec2{ origin.x + 1.0f, origin.y };
		if (dodge) {
			move.movement = side;
		}

		// Windup.
		for (; index < limit; ++index) {
			driver.step(move);
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			if (lancer == nullptr) {
				return result;
			}
			if (driver.playingStep()) {
				++result.windupSteps;
			}
			result.lockConstant = result.lockConstant &&
				lancer->lancerLockedDirection.x == lock.x && lancer->lancerLockedDirection.y == lock.y;
			if (lancer->lancerPhase == LancerAttackPhase::Dash) {
				result.invulnerableAtDash = driver.last().player.invulnerable;
				result.insideAtDashStart = playerInsideDanger(driver.last(), *lancer);
				break;
			}
		}

		// Dash.
		for (; index < limit; ++index) {
			driver.step(move);
			for (const neon::GameEvent& event : driver.events()) {
				if (event.type == GameEventType::DamageApplied && event.sourceId == id) {
					++result.damageEvents;
					result.damageValue = event.value;
				}
			}
			for (const neon::PresentationEvent& event : driver.presentations()) {
				if (event.type == neon::PresentationEventType::PlayerDamaged && event.sourceId == id) {
					++result.damagedPresentations;
				}
			}
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			if (lancer == nullptr) {
				return result;
			}
			result.lockConstant = result.lockConstant &&
				lancer->lancerLockedDirection.x == lock.x && lancer->lancerLockedDirection.y == lock.y;
			if (lancer->lancerPhase != LancerAttackPhase::Dash) {
				result.completed = lancer->lancerPhase == LancerAttackPhase::Recover;
				break;
			}
		}
		result.healthAfter = driver.last().player.health;
		return result;
	}

	void checkSimulationVersionIsolation() {
		struct VersionCase {
			const char* label;
			GameplayRuleset ruleset;
			RogueliteContentVersion version;
			int lancersInWaveSix;
		};
		const std::array<VersionCase, 3> cases{ {
			{ "Legacy", GameplayRuleset::Legacy, RogueliteContentVersion::Extended, 0 },
			{ "Original", GameplayRuleset::Roguelite, RogueliteContentVersion::Original, 0 },
			{ "Extended", GameplayRuleset::Roguelite, RogueliteContentVersion::Extended, 1 } } };

		for (const VersionCase& versionCase : cases) {
			const std::string label = versionCase.label;
			neon::Simulation simulation{ trialConfig(versionCase.ruleset, versionCase.version) };
			CHECK_TRUE(label + ": run starts", simulation.reset(MapId::Crossfire, testSeed));
			Driver driver{ simulation };
			bool reachedSix = false;
			for (int index = 0; index < 60 * 60 * 20 && !reachedSix; ++index) {
				if (isTerminal(driver.last().state)) {
					break;
				}
				driver.step(driver.command(Policy::AdvanceKill));
				for (int wave = 1; wave <= 6; ++wave) {
					if (!hasWaveStarted(driver.events(), wave)) {
						continue;
					}
					const int expected = wave == 6 ? versionCase.lancersInWaveSix : 0;
					CHECK_EQ(label + ": Lancers at the start of wave " + std::to_string(wave),
						expected, lancersIn(driver.last()));
					for (const neon::EnemySnapshot& enemy : driver.last().enemies) {
						if (enemy.kind != EnemyKind::Lancer) {
							CHECK_TRUE(label + ": neutral Lancer readout on ordinary enemies",
								enemy.lancerPhase == LancerAttackPhase::Approach &&
								enemy.lancerMaximumHealth == 0 &&
								enemy.lancerDangerHalfExtents.x == 0.0f &&
								enemy.lancerPredictedDistance == 0.0f);
						}
						else {
							CHECK_EQ(label + ": wave 6 Lancer health", trialLancerHealth, enemy.health);
							CHECK_TRUE(label + ": wave 6 Lancer size",
								enemy.bounds.w == 40.0f && enemy.bounds.h == 40.0f);
							CHECK_TRUE(label + ": danger half-extents from the actual hitboxes (26.4)",
								closeTo(enemy.lancerDangerHalfExtents.x, defaultHalf, 1e-3) &&
								closeTo(enemy.lancerDangerHalfExtents.y, defaultHalf, 1e-3));
						}
					}
					reachedSix = reachedSix || wave == 6;
				}
			}
			CHECK_TRUE(label + ": reached wave 6 (" + describe(driver.last()) + ")", reachedSix);
			CHECK_TRUE(label + ": required core offered" + driver.selectionFailure, driver.selectionFailure.empty());
			if (versionCase.ruleset == GameplayRuleset::Roguelite) {
				CHECK_TRUE(label + ": FocusFire selected and enabled",
					driver.last().selectedCore == RogueliteCoreType::FocusFire &&
					driver.last().rogueliteStats.focusFire.enabled);
			}
			CHECK_EQ(label + ": position audit (" + driver.violation + ")", 0, driver.lancerPositionViolations);
		}
	}

	void checkSimulationDashDamageInvulnerabilityAndDodge() {
		neon::GameplayConfig config = trialConfig();
		config.playerInvulnerabilityDuration = 4.0f;
		neon::Simulation simulation{ config };
		CHECK_TRUE("dash case: run starts", simulation.reset(MapId::Crossfire, testSeed));
		Driver driver{ simulation };
		const EntityId id = isolateLancer(driver, 6, "dash case");
		if (id == neon::invalidEntityId) {
			return;
		}

		// 1. A real dash against a vulnerable, stationary player.
		const CycleResult hit = runCycle(driver, id, true, false);
		CHECK_TRUE("hit cycle completed (" + describe(driver.last()) + ")", hit.completed);
		CHECK_EQ("Windup lasts 39 Playing steps", 39, hit.windupSteps);
		CHECK_TRUE("locked direction constant through windup and dash", hit.lockConstant);
		CHECK_TRUE("the player stood in the danger region at the dash start", hit.insideAtDashStart);
		CHECK_EQ("one DamageApplied from the dash", 1, hit.damageEvents);
		CHECK_EQ("dash damage 17 in wave 6", waveSixDashDamage, hit.damageValue);
		CHECK_EQ("one PlayerDamaged presentation", 1, hit.damagedPresentations);
		CHECK_EQ("health fell by 17", hit.healthBefore - waveSixDashDamage, hit.healthAfter);

		// 2. The next dash while the 4 s invulnerability still runs: the
		//    contact spends the attempt and is rejected.
		const CycleResult rejected = runCycle(driver, id, false, false);
		CHECK_TRUE("rejected cycle completed", rejected.completed);
		CHECK_TRUE("still invulnerable at the second dash", rejected.invulnerableAtDash);
		CHECK_TRUE("the player stood in the second danger region", rejected.insideAtDashStart);
		CHECK_EQ("invulnerability rejects the dash", 0, rejected.damageEvents);
		CHECK_EQ("no presentation for a rejected dash", 0, rejected.damagedPresentations);
		CHECK_EQ("health unchanged by the rejected dash", rejected.healthBefore, rejected.healthAfter);

		// 3. Moving sideways during the windup leaves the region.
		const CycleResult dodged = runCycle(driver, id, true, true);
		CHECK_TRUE("dodge cycle completed", dodged.completed);
		CHECK_EQ("dodge windup also 39 steps", 39, dodged.windupSteps);
		CHECK_FALSE("the player left the danger region before the dash", dodged.insideAtDashStart);
		CHECK_FALSE("the dodging player was vulnerable", dodged.invulnerableAtDash);
		CHECK_EQ("a dodged dash deals no damage", 0, dodged.damageEvents);
		CHECK_EQ("health unchanged by the dodged dash", dodged.healthBefore, dodged.healthAfter);

		CHECK_EQ("Lancer damage only on dash steps (" + driver.violation + ")", 0, driver.lancerDamageOutsideDash);
		CHECK_TRUE("at least three windups observed", driver.windupStarts >= 3);
		CHECK_EQ("every windup started in range with line of sight (" + driver.violation + ")",
			0, driver.windupViolations);
		CHECK_EQ("Lancer position legal on every observed step (" + driver.violation + ")",
			0, driver.lancerPositionViolations);
		CHECK_EQ("position audit covered all five phases", 0x1Fu, driver.auditedPhases);
	}

	void checkSimulationPauseFreezesLancer() {
		neon::Simulation simulation{ trialConfig() };
		CHECK_TRUE("pause case: run starts", simulation.reset(MapId::Crossfire, testSeed));
		Driver driver{ simulation };
		const EntityId id = isolateLancer(driver, 6, "pause case");
		if (id == neon::invalidEntityId) {
			return;
		}
		for (int index = 0; index < 60 * 30 && !isWindupStart(driver, id); ++index) {
			driver.step(approachCommand(driver.last(), id));
		}
		CHECK_TRUE("pause case: windup observed", isWindupStart(driver, id));
		if (!isWindupStart(driver, id)) {
			return;
		}

		int playingSteps = 0;
		InputCommand hold{};
		for (int index = 0; index < 10; ++index) {
			driver.step(hold);
			playingSteps += driver.playingStep() ? 1 : 0;
		}
		driver.step(makePauseCommand());
		CHECK_TRUE("paused", driver.last().state == GameState::Paused);
		const neon::EnemySnapshot frozen = *findEnemy(driver.last(), id);
		CHECK_TRUE("still in windup when paused", frozen.lancerPhase == LancerAttackPhase::Windup);
		bool unchanged = true;
		for (int index = 0; index < 90; ++index) {
			driver.step(hold);
			const neon::EnemySnapshot* now = findEnemy(driver.last(), id);
			unchanged = unchanged && now != nullptr &&
				driver.last().state == GameState::Paused &&
				now->lancerPhase == frozen.lancerPhase &&
				now->lancerPhaseProgress == frozen.lancerPhaseProgress &&
				now->bounds.x == frozen.bounds.x && now->bounds.y == frozen.bounds.y;
		}
		CHECK_TRUE("pause freezes phase, progress and position", unchanged);
		driver.step(makePauseCommand());
		CHECK_TRUE("resumed", driver.last().state == GameState::Playing);
		CHECK_TRUE("the resume step does not advance the windup",
			findEnemy(driver.last(), id)->lancerPhaseProgress == frozen.lancerPhaseProgress);

		for (int index = 0; index < 120; ++index) {
			driver.step(hold);
			playingSteps += driver.playingStep() ? 1 : 0;
			if (findEnemy(driver.last(), id)->lancerPhase == LancerAttackPhase::Dash) {
				break;
			}
		}
		CHECK_TRUE("Dash reached after the pause",
			findEnemy(driver.last(), id)->lancerPhase == LancerAttackPhase::Dash);
		CHECK_EQ("Dash after 39 Playing windup steps in total", 39, playingSteps);
		CHECK_EQ("pause case: position audit (" + driver.violation + ")", 0, driver.lancerPositionViolations);
	}

	const char* entityKindName(GameEntityKind kind) {
		switch (kind) {
		case GameEntityKind::None: return "None";
		case GameEntityKind::Player: return "Player";
		case GameEntityKind::Enemy: return "Enemy";
		case GameEntityKind::Projectile: return "Projectile";
		case GameEntityKind::Obstacle: return "Obstacle";
		}
		return "?";
	}

	std::string describeEvent(const neon::GameEvent& event) {
		return "[type " + std::to_string(static_cast<int>(event.type)) +
			" tick " + std::to_string(event.tick) +
			" source " + entityKindName(event.sourceKind) + ":" + std::to_string(event.sourceId) +
			" target " + entityKindName(event.targetKind) + ":" + std::to_string(event.targetId) +
			" value " + std::to_string(event.value) + "]";
	}

	// The lethal hit of one Lancer death, as identified in the event stream.
	struct DeathRecord {
		EntityId id = neon::invalidEntityId;
		// Index of the EntityDied event in Driver::allEvents, -1 if none.
		int deathIndex = -1;
		std::uint64_t tick = 0;
		// The lethal DamageApplied recorded just before EntityDied, same tick.
		bool lethalDamageFound = false;
		int lethalValue = 0;
	};

	// Kills the isolated Lancer while it is observed in `phase` at the start
	// of the killing step, and checks the death step itself: intended
	// pre-lethal phase, exact score settlement, one death presentation and
	// the lethal DamageApplied that precedes EntityDied in the same tick.
	DeathRecord killLancerInPhase(Driver& driver, EntityId id, LancerAttackPhase phase, const std::string& label) {
		DeathRecord record{};
		record.id = id;
		for (int cycle = 0; cycle < 6; ++cycle) {
			// Wait for the phase.
			bool reached = false;
			for (int index = 0; index < 60 * 30; ++index) {
				const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
				if (lancer == nullptr) {
					return record;
				}
				if (lancer->lancerPhase == phase) {
					reached = true;
					break;
				}
				driver.step(approachCommand(driver.last(), id));
			}
			if (!reached) {
				break;
			}
			// Fire while the phase lasts (only the first three dash steps, so
			// no shot is still in flight when the dash ends).
			for (int shot = 0; shot < 120; ++shot) {
				const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
				if (lancer == nullptr || lancer->lancerPhase != phase) {
					break;
				}
				const Vec2 origin = centerOf(driver.last().player.bounds);
				const Vec2 center = centerOf(lancer->bounds);
				InputCommand command{};
				command.aimPosition = center;
				command.fireHeld = neon::hasLineOfSight(origin, center, obstaclesOf(driver.last())) &&
					(phase != LancerAttackPhase::Dash || shot < 3);
				const std::size_t before = driver.allEvents().size();
				driver.step(command);
				for (std::size_t index = before; index < driver.allEvents().size(); ++index) {
					const neon::GameEvent& event = driver.allEvents()[index];
					if (event.type != GameEventType::EntityDied || event.sourceId != id) {
						continue;
					}
					record.deathIndex = static_cast<int>(index);
					record.tick = event.tick;
					// The lethal damage is the last DamageApplied on this
					// Lancer before EntityDied in the same tick.
					for (std::size_t back = index; back > before; --back) {
						const neon::GameEvent& candidate = driver.allEvents()[back - 1];
						if (candidate.type == GameEventType::DamageApplied &&
							candidate.targetKind == GameEntityKind::Enemy &&
							candidate.targetId == id && candidate.tick == event.tick) {
							record.lethalDamageFound = true;
							record.lethalValue = candidate.value;
							break;
						}
					}
					const neon::EnemySnapshot* previous = findEnemy(driver.previous(), id);
					CHECK_TRUE(label + ": killed in the intended phase",
						previous != nullptr && previous->lancerPhase == phase);
					CHECK_TRUE(label + ": lethal DamageApplied precedes EntityDied in the same tick",
						record.lethalDamageFound && record.lethalValue > 0);
					CHECK_EQ(label + ": score for the kill",
						driver.previous().score + neon::GameplayConfig{}.scorePerEnemy,
						driver.last().score);
					int deathPresentations = 0;
					for (const neon::PresentationEvent& presentation : driver.presentations()) {
						deathPresentations += presentation.type == neon::PresentationEventType::EnemyDied &&
							presentation.sourceId == id ? 1 : 0;
					}
					CHECK_EQ(label + ": one death presentation in the death step", 1, deathPresentations);
					return record;
				}
			}
			// Let any missed shot leave before the next cycle.
			for (int index = 0; index < 120 && playerProjectileInFlight(driver.last()); ++index) {
				driver.step(approachCommand(driver.last(), id));
			}
		}
		CHECK_TRUE(label + ": the Lancer was killed in its phase (" + describe(driver.last()) + ")", false);
		return record;
	}

	void checkSimulationDeathInEveryPhase() {
		neon::Simulation simulation{ trialConfig() };
		CHECK_TRUE("death case: run starts", simulation.reset(MapId::Crossfire, testSeed));
		Driver driver{ simulation };

		struct DeathCase {
			int wave;
			LancerAttackPhase phase;
			const char* label;
		};
		const std::array<DeathCase, 3> cases{ {
			{ 6, LancerAttackPhase::Windup, "wave 6 death in Windup" },
			{ 8, LancerAttackPhase::Recover, "wave 8 death in Recover" },
			{ 10, LancerAttackPhase::Dash, "wave 10 death in Dash" } } };

		std::vector<DeathRecord> deaths{};
		EntityId previousId = neon::invalidEntityId;
		for (const DeathCase& deathCase : cases) {
			const std::string label = deathCase.label;
			const EntityId id = isolateLancer(driver, deathCase.wave, label);
			if (id == neon::invalidEntityId) {
				return;
			}
			CHECK_NE(label + ": a new Lancer entity", previousId, id);
			previousId = id;
			const DeathRecord record = killLancerInPhase(driver, id, deathCase.phase, label);
			if (record.deathIndex < 0) {
				return;
			}
			deaths.push_back(record);
			CHECK_TRUE(label + ": removed from the snapshot or dead",
				findEnemy(driver.last(), id) == nullptr || !findEnemy(driver.last(), id)->alive);
		}

		// Let the run settle, then audit the whole event stream.
		for (int index = 0; index < 60 * 10 && !isTerminal(driver.last().state); ++index) {
			driver.step(driver.command(Policy::AdvanceKill));
		}
		const std::vector<neon::GameEvent>& events = driver.allEvents();
		for (const DeathRecord& record : deaths) {
			const std::string label = "Lancer " + std::to_string(record.id);
			int deathsOfId = 0;
			for (const neon::GameEvent& event : events) {
				deathsOfId += event.type == GameEventType::EntityDied && event.sourceId == record.id ? 1 : 0;
			}
			CHECK_EQ(label + ": EntityDied exactly once", 1, deathsOfId);

			int deathPresentations = 0;
			for (const neon::PresentationEvent& presentation : driver.allPresentations()) {
				deathPresentations += presentation.type == neon::PresentationEventType::EnemyDied &&
					presentation.sourceId == record.id ? 1 : 0;
			}
			CHECK_EQ(label + ": exactly one death presentation", 1, deathPresentations);

			// The production resolver settles a lethal projectile in this
			// order within one tick: DamageApplied, EntityDied (inside
			// applyEnemyDamage), then the ProjectileHit of that SAME
			// projectile on the now-dead enemy. Exactly that one event is the
			// legitimate same-tick settlement; it is identified by its tick,
			// projectile source and enemy target, and carries the lethal
			// damage value. Every other later event that names this Lancer is
			// unexpected.
			int settlementIndex = -1;
			int settlementMatches = 0;
			for (std::size_t index = static_cast<std::size_t>(record.deathIndex) + 1; index < events.size(); ++index) {
				const neon::GameEvent& event = events[index];
				if (event.tick == record.tick &&
					event.type == GameEventType::ProjectileHit &&
					event.sourceKind == GameEntityKind::Projectile &&
					event.sourceId != neon::invalidEntityId && event.sourceId != record.id &&
					event.targetKind == GameEntityKind::Enemy &&
					event.targetId == record.id &&
					record.lethalDamageFound && event.value == record.lethalValue) {
					++settlementMatches;
					if (settlementIndex < 0) {
						settlementIndex = static_cast<int>(index);
					}
				}
			}
			CHECK_EQ(label + ": exactly one lethal ProjectileHit settles the death in its tick",
				1, settlementMatches);

			// The lethal projectile hit nothing else afterwards (it was consumed).
			if (settlementIndex >= 0) {
				const EntityId projectileId = events[static_cast<std::size_t>(settlementIndex)].sourceId;
				int laterProjectileEvents = 0;
				for (std::size_t index = static_cast<std::size_t>(settlementIndex) + 1; index < events.size(); ++index) {
					laterProjectileEvents += events[index].sourceId == projectileId ? 1 : 0;
				}
				CHECK_EQ(label + ": the lethal projectile is spent", 0, laterProjectileEvents);
			}

			std::string unexpected;
			int unexpectedCount = 0;
			for (std::size_t index = static_cast<std::size_t>(record.deathIndex) + 1; index < events.size(); ++index) {
				const neon::GameEvent& event = events[index];
				if (static_cast<int>(index) == settlementIndex) {
					continue;
				}
				if (event.sourceId == record.id || event.targetId == record.id) {
					++unexpectedCount;
					unexpected += " " + describeEvent(event);
				}
			}
			CHECK_EQ(label + ": no activity from or against it after its death" + unexpected, 0, unexpectedCount);
			CHECK_TRUE(label + ": removed from the snapshot", findEnemy(driver.last(), record.id) == nullptr);
		}
		CHECK_EQ("Lancer damage only on dash steps (" + driver.violation + ")", 0, driver.lancerDamageOutsideDash);
		CHECK_EQ("windup invariant (" + driver.violation + ")", 0, driver.windupViolations);
		CHECK_EQ("death case: position audit (" + driver.violation + ")", 0, driver.lancerPositionViolations);
	}

	void checkSimulationResetClearsLancerState() {
		neon::Simulation simulation{ trialConfig() };
		CHECK_TRUE("reset case: run starts", simulation.reset(MapId::Crossfire, testSeed));
		Driver driver{ simulation };
		const EntityId id = isolateLancer(driver, 6, "reset case");
		if (id == neon::invalidEntityId) {
			return;
		}
		for (int index = 0; index < 60 * 30 && !isWindupStart(driver, id); ++index) {
			driver.step(approachCommand(driver.last(), id));
		}
		const neon::EnemySnapshot* before = findEnemy(driver.last(), id);
		CHECK_TRUE("reset case: Lancer mid-attack before the reset",
			before != nullptr && before->lancerPhase == LancerAttackPhase::Windup &&
			before->lancerPredictedDistance > 0.0f);
		if (before == nullptr || before->lancerPhase != LancerAttackPhase::Windup) {
			return;
		}

		simulation.resetWithSeed(testSeed);
		driver.resync();
		CHECK_EQ("reset returns to wave 1", 1, driver.last().currentWave);
		CHECK_EQ("no Lancer after the reset", 0, lancersIn(driver.last()));

		// Initialization evidence is taken in the WaveStarted snapshot of the
		// new wave 6, before the new Lancer has had any attack step
		// (reachLancerWave checks Approach, zero progress, zero predicted
		// distance, no obstruction, neutral direction and origin).
		const EntityId fresh = reachLancerWave(driver, 6, "after reset", trialLancerHealth);
		if (fresh == neon::invalidEntityId) {
			return;
		}
		const neon::EnemySnapshot* spawned = findEnemy(driver.last(), fresh);
		CHECK_TRUE("after reset: the spawn snapshot is the WaveStarted step",
			hasWaveStarted(driver.events(), 6) && spawned != nullptr &&
			spawned->lancerPhase == LancerAttackPhase::Approach &&
			spawned->lancerPhaseProgress == 0.0f && spawned->lancerPredictedDistance == 0.0f &&
			!spawned->lancerObstructed);

		// Separately: the new Lancer attacks normally.
		if (!clearAroundLancer(driver, fresh, trialLancerHealth, "after reset")) {
			return;
		}
		const CycleResult attack = runCycle(driver, fresh, true, false);
		CHECK_TRUE("after reset: a full attack cycle", attack.completed);
		CHECK_EQ("after reset: windup 39 steps", 39, attack.windupSteps);
		CHECK_EQ("after reset: the dash hits once", 1, attack.damageEvents);
		CHECK_EQ("after reset: dash damage 17", waveSixDashDamage, attack.damageValue);
		CHECK_EQ("after reset: windup invariant (" + driver.violation + ")", 0, driver.windupViolations);
		CHECK_EQ("after reset: position audit (" + driver.violation + ")", 0, driver.lancerPositionViolations);
	}

	// Independent hitbox: the 20 % inset both bodies use.
	Rect insetHitbox(const Rect& bounds) {
		return Rect{ bounds.x + bounds.w * 0.2f, bounds.y + bounds.h * 0.2f,
			bounds.w * 0.6f, bounds.h * 0.6f };
	}

	InputCommand fireAt(const neon::GameSnapshot& snapshot, const neon::EnemySnapshot& target) {
		const Vec2 origin = centerOf(snapshot.player.bounds);
		const Vec2 center = centerOf(target.bounds);
		InputCommand command{};
		command.aimPosition = center;
		command.fireHeld = neon::hasLineOfSight(origin, center, obstaclesOf(snapshot));
		return command;
	}

	bool waitForWindupStart(Driver& driver, EntityId id, int limit) {
		for (int index = 0; index < limit && !isWindupStart(driver, id); ++index) {
			if (findEnemy(driver.last(), id) == nullptr || isTerminal(driver.last().state)) {
				return false;
			}
			driver.step(approachCommand(driver.last(), id));
		}
		return isWindupStart(driver, id);
	}

	// Independent: does the closed segment a -> b cross the open interior of
	// an obstacle? Equivalent to the obstacle's centre lying strictly inside
	// the segment's Minkowski region with the obstacle's half-extents.
	bool segmentBlocked(Vec2 a, Vec2 b, const std::vector<neon::Obstacle>& obstacles) {
		const double length = std::hypot(static_cast<double>(b.x) - a.x, static_cast<double>(b.y) - a.y);
		const Vec2 d = length > 0.0 ? normalized(Vec2{ b.x - a.x, b.y - a.y }) : Vec2{ 1.0f, 0.0f };
		for (const neon::Obstacle& obstacle : obstacles) {
			const Rect r = obstacle.bounds();
			if (insideDangerRegion(centerOf(r), a, d, length, r.w * 0.5, r.h * 0.5)) {
				return true;
			}
		}
		return false;
	}

	// Independent danger half-extents from the actual bodies: each hitbox is
	// 60 % of its body, so each half-extent is 30 % of the body size.
	Vec2 combinedHalfExtents(const Rect& lancer, const Rect& player) {
		return Vec2{ lancer.w * 0.3f + player.w * 0.3f, lancer.h * 0.3f + player.h * 0.3f };
	}

	// One locked attack lane: the full 225 px dash from `origin` along
	// `direction`, and the obstruction-clipped distance it can actually reach.
	struct AttackLane {
		Vec2 origin{};
		Vec2 direction{ 1.0f, 0.0f };
		double clipped = 0.0;
		Vec2 half{};
	};

	// The game's own rule for a legal player position: the full body stays
	// inside the world and the movement hitbox (12.5 % inset per side) does
	// not strictly overlap any obstacle. Test-side planning only.
	bool playerPositionLegal(
		Vec2 center,
		float size,
		const Rect& world,
		const std::vector<neon::Obstacle>& obstacles) {
		const Rect bounds{ center.x - size * 0.5f, center.y - size * 0.5f, size, size };
		if (bounds.x < world.x || bounds.y < world.y ||
			bounds.x + bounds.w > world.x + world.w || bounds.y + bounds.h > world.y + world.h) {
			return false;
		}
		const float inset = size * 0.125f;
		const Rect movement{ bounds.x + inset, bounds.y + inset, size - inset * 2.0f, size - inset * 2.0f };
		for (const neon::Obstacle& obstacle : obstacles) {
			if (overlapsStrictly(movement, obstacle.bounds())) {
				return false;
			}
		}
		return true;
	}

	// How far the cover search got for one actual windup: how many candidate
	// points passed each successive geometric stage.
	struct CoverSearchStages {
		bool usableLane = false;
		int candidates = 0;
		int insideFullRegion = 0;
		int outsideClippedRegion = 0;
		int segmentBlocked = 0;
		int legalBody = 0;
		int reachable = 0;

		// The first stage that eliminated every candidate.
		std::string limitingStage() const {
			if (!usableLane) {
				return "clipped-lane-is-full-225";
			}
			if (insideFullRegion == 0) {
				return "not-inside-full-region";
			}
			if (outsideClippedRegion == 0) {
				return "not-outside-clipped-region";
			}
			if (segmentBlocked == 0) {
				return "segment-not-blocked";
			}
			if (legalBody == 0) {
				return "player-body-illegal";
			}
			if (reachable == 0) {
				return "not-reachable-in-budget";
			}
			return "found";
		}

		std::string text() const {
			return "lane=" + std::to_string(usableLane) + " n=" + std::to_string(candidates) +
				" full=" + std::to_string(insideFullRegion) + " outClip=" + std::to_string(outsideClippedRegion) +
				" blocked=" + std::to_string(segmentBlocked) + " legal=" + std::to_string(legalBody) +
				" reach=" + std::to_string(reachable);
		}
	};

	// Planning margins. They only make the PLANNED point robust to the
	// player's 4 px movement quantisation; the final evidence (CoverEvidence)
	// is exact and is never relaxed by them.
	constexpr double coverRegionMargin = 4.0;
	constexpr float coverBlockedProbe = 3.0f;
	constexpr float coverGridSpacing = 2.0f;

	// Searches a cover point for one ACTUAL locked attack, reachable from
	// `from` by a straight legal move of at most `reach` px, and records how
	// far the candidates got. A lane whose clipped distance is the full
	// 225 px cannot have a point inside the full region but outside the
	// (identical) clipped one, so it is reported as unusable and not searched.
	bool findCoverStaged(
		const neon::GameSnapshot& snapshot,
		Vec2 from,
		const AttackLane& lane,
		float reach,
		Vec2& cover,
		CoverSearchStages& stages) {
		stages = CoverSearchStages{};
		stages.usableLane = lane.clipped < LancerTuning::dashDistance - 1.0;
		if (!stages.usableLane) {
			return false;
		}
		const Rect world = neon::GameplayConfig{}.worldBounds;
		const std::vector<neon::Obstacle> obstacles = obstaclesOf(snapshot);
		const float size = snapshot.player.bounds.w;
		float best = std::numeric_limits<float>::infinity();
		for (float ox = -reach; ox <= reach; ox += coverGridSpacing) {
			for (float oy = -reach; oy <= reach; oy += coverGridSpacing) {
				const float distance = std::hypot(ox, oy);
				if (distance > reach) {
					continue;
				}
				++stages.candidates;
				const Vec2 candidate{ from.x + ox, from.y + oy };
				if (!insideDangerRegion(candidate, lane.origin, lane.direction, LancerTuning::dashDistance,
					lane.half.x - coverRegionMargin, lane.half.y - coverRegionMargin)) {
					continue;
				}
				++stages.insideFullRegion;
				if (insideDangerRegion(candidate, lane.origin, lane.direction, lane.clipped,
					lane.half.x + coverRegionMargin, lane.half.y + coverRegionMargin)) {
					continue;
				}
				++stages.outsideClippedRegion;
				bool blocked = segmentBlocked(lane.origin, candidate, obstacles);
				for (const Vec2 probe : { Vec2{ coverBlockedProbe, 0.0f }, Vec2{ -coverBlockedProbe, 0.0f },
					Vec2{ 0.0f, coverBlockedProbe }, Vec2{ 0.0f, -coverBlockedProbe } }) {
					blocked = blocked && segmentBlocked(lane.origin,
						Vec2{ candidate.x + probe.x, candidate.y + probe.y }, obstacles);
				}
				if (!blocked) {
					continue;
				}
				++stages.segmentBlocked;
				if (!playerPositionLegal(candidate, size, world, obstacles)) {
					continue;
				}
				++stages.legalBody;
				bool straight = true;
				for (float s = 2.0f; s < distance && straight; s += 2.0f) {
					straight = playerPositionLegal(
						Vec2{ from.x + ox * s / distance, from.y + oy * s / distance }, size, world, obstacles);
				}
				if (!straight) {
					continue;
				}
				++stages.reachable;
				if (distance < best) {
					best = distance;
					cover = candidate;
				}
			}
		}
		return best < std::numeric_limits<float>::infinity();
	}

	bool windupStarted(const neon::GameSnapshot& previous, const neon::GameSnapshot& last, EntityId id) {
		const neon::EnemySnapshot* now = findEnemy(last, id);
		const neon::EnemySnapshot* before = findEnemy(previous, id);
		return now != nullptr && before != nullptr &&
			now->lancerPhase == LancerAttackPhase::Windup &&
			before->lancerPhase == LancerAttackPhase::Approach;
	}

	// An ordinary copy of the asserted run, stepped through InputCommand only,
	// for deterministic input search. Nothing is written into it directly.
	struct TrialRun {
		neon::Simulation simulation;
		neon::GameSnapshot last;
		neon::GameSnapshot previous;
		std::vector<neon::GameEvent> events{};
		std::vector<neon::PresentationEvent> presentations{};

		explicit TrialRun(const neon::Simulation& base)
			: simulation(base), last(simulation.snapshot()), previous(last) {
		}

		void step(const InputCommand& command) {
			previous = last;
			simulation.step(command, fixedStep);
			events = simulation.consumeEvents();
			presentations = simulation.consumePresentationEvents();
			last = simulation.snapshot();
		}
	};

	// Evidence for ONE locked attack of ONE Lancer, from its windup start to
	// the end of its dash, with independent geometry:
	// - at the dash start the player's centre is strictly inside the
	//   hypothetical full 225 px danger region computed WITHOUT clipping;
	// - the segment from the dash origin to the player crosses a real
	//   obstacle's open interior;
	// - the dash ends in Recover, obstructed, short of 224 px, and its
	//   committed path never contains the player on any dash step;
	// - origin and direction stay locked; Lancer positions stay legal;
	// - damage, PlayerDamaged and health loss are counted for the verdict.
	struct CoverEvidence {
		EntityId id = neon::invalidEntityId;
		AttackLane lane{};
		int healthBefore = 0;
		bool lockKept = true;
		bool dashStarted = false;
		bool coveredAtDash = false;
		bool reached = false;
		bool obstructed = false;
		bool ended = false;
		bool lost = false;
		bool positionsLegal = true;
		int damage = 0;
		int presentations = 0;
		int healthLoss = 0;

		void begin(EntityId lancerId, const neon::GameSnapshot& snapshot) {
			id = lancerId;
			const neon::EnemySnapshot* windup = findEnemy(snapshot, id);
			if (windup == nullptr) {
				lost = true;
				return;
			}
			lane.origin = windup->lancerDashOrigin;
			lane.direction = windup->lancerLockedDirection;
			lane.clipped = windup->lancerPredictedDistance;
			lane.half = combinedHalfExtents(windup->bounds, snapshot.player.bounds);
			healthBefore = snapshot.player.health;
		}

		// Observes one step. Returns false once the attack is over.
		bool observe(
			const neon::GameSnapshot& last,
			const std::vector<neon::GameEvent>& events,
			const std::vector<neon::PresentationEvent>& presentationEvents) {
			for (const neon::GameEvent& event : events) {
				damage += event.type == GameEventType::DamageApplied && event.sourceId == id ? 1 : 0;
			}
			for (const neon::PresentationEvent& event : presentationEvents) {
				presentations += event.type == neon::PresentationEventType::PlayerDamaged &&
					event.sourceId == id ? 1 : 0;
			}
			const neon::EnemySnapshot* now = findEnemy(last, id);
			if (lost || now == nullptr || !now->alive) {
				lost = true;
				ended = true;
				return false;
			}
			lockKept = lockKept &&
				now->lancerLockedDirection.x == lane.direction.x &&
				now->lancerLockedDirection.y == lane.direction.y &&
				now->lancerDashOrigin.x == lane.origin.x && now->lancerDashOrigin.y == lane.origin.y;

			const Rect world = neon::GameplayConfig{}.worldBounds;
			const Rect body = now->bounds;
			bool legal = std::isfinite(body.x) && std::isfinite(body.y) &&
				body.x >= world.x && body.y >= world.y &&
				body.x + body.w <= world.x + world.w && body.y + body.h <= world.y + world.h;
			for (const neon::ObstacleSnapshot& obstacle : last.obstacles) {
				legal = legal && !overlapsStrictly(body, obstacle.bounds);
			}
			positionsLegal = positionsLegal && legal;

			const Vec2 player = centerOf(last.player.bounds);
			if (!dashStarted && now->lancerPhase == LancerAttackPhase::Dash) {
				dashStarted = true;
				coveredAtDash =
					insideDangerRegion(player, lane.origin, lane.direction, LancerTuning::dashDistance,
						lane.half.x, lane.half.y) &&
					segmentBlocked(lane.origin, player, obstaclesOf(last));
			}
			if (dashStarted) {
				const Vec2 at = centerOf(now->bounds);
				const double travelled = std::hypot(
					static_cast<double>(at.x) - lane.origin.x, static_cast<double>(at.y) - lane.origin.y);
				reached = reached ||
					insideDangerRegion(player, lane.origin, lane.direction, travelled, lane.half.x, lane.half.y);
				if (now->lancerPhase != LancerAttackPhase::Dash) {
					obstructed = now->lancerPhase == LancerAttackPhase::Recover && now->lancerObstructed &&
						travelled < LancerTuning::dashDistance - 1.0;
					ended = true;
					healthLoss = healthBefore - last.player.health;
					return false;
				}
			}
			return true;
		}

		bool genuine() const {
			return ended && !lost && dashStarted && coveredAtDash && obstructed && !reached &&
				lockKept && positionsLegal;
		}

		std::string summary() const {
			return "dash=" + std::to_string(dashStarted) + " covered=" + std::to_string(coveredAtDash) +
				" obstructed=" + std::to_string(obstructed) + " reached=" + std::to_string(reached) +
				" lock=" + std::to_string(lockKept) + " legal=" + std::to_string(positionsLegal) +
				" damage=" + std::to_string(damage);
		}
	};

	// Deterministic, bounded list of hiding stations for the current Lancer
	// position: legal player positions 20 px off an obstacle face (2 px
	// clear of the movement hitbox), at five fractions along each face, whose
	// segment from the Lancer crosses THAT obstacle and which are at least
	// 160 px from the Lancer. The Lancer must then come around an end of the
	// obstacle and first gains line of sight with a lane that grazes its
	// corner, which is exactly the geometry where the body sweep is clipped
	// while the centre line is clear. Nearest to the player first.
	std::vector<Vec2> hideStations(const neon::GameSnapshot& snapshot, Vec2 lancer, std::size_t limit) {
		const Rect world = neon::GameplayConfig{}.worldBounds;
		const std::vector<neon::Obstacle> obstacles = obstaclesOf(snapshot);
		const Vec2 player = centerOf(snapshot.player.bounds);
		const float size = snapshot.player.bounds.w;
		const float offset = size * 0.375f + 2.0f;
		std::vector<Vec2> stations{};
		for (const neon::Obstacle& obstacle : obstacles) {
			const Rect r = obstacle.bounds();
			const std::vector<neon::Obstacle> only{ obstacle };
			for (const float fraction : { 0.15f, 0.3f, 0.5f, 0.7f, 0.85f }) {
				const float x = r.x + r.w * fraction;
				const float y = r.y + r.h * fraction;
				for (const Vec2 point : { Vec2{ x, r.y - offset }, Vec2{ x, r.y + r.h + offset },
					Vec2{ r.x - offset, y }, Vec2{ r.x + r.w + offset, y } }) {
					if (!playerPositionLegal(point, size, world, obstacles) ||
						!segmentBlocked(lancer, point, only) ||
						std::hypot(point.x - lancer.x, point.y - lancer.y) < 160.0f) {
						continue;
					}
					bool duplicate = false;
					for (const Vec2 existing : stations) {
						duplicate = duplicate || std::hypot(existing.x - point.x, existing.y - point.y) < 8.0f;
					}
					if (!duplicate) {
						stations.push_back(point);
					}
				}
			}
		}
		std::sort(stations.begin(), stations.end(), [&player](Vec2 first, Vec2 second) {
			return std::hypot(first.x - player.x, first.y - player.y) <
				std::hypot(second.x - player.x, second.y - player.y);
		});
		if (stations.size() > limit) {
			stations.resize(limit);
		}
		return stations;
	}

	struct CoverRoute {
		bool found = false;
		std::vector<InputCommand> commands{};
		// Index into `commands` of the step whose snapshot shows the windup
		// start of the covered attack.
		std::size_t windupStep = 0;
		Vec2 station{};
		Vec2 cover{};
	};

	// Tries each hiding route on a fresh copy of `base` (InputCommand only):
	// the player leaves the recovering Lancer and walks to the station, and
	// keeps moving there through any attack it is not using, so the setup
	// never collapses into close-contact cycles. At every ACTUAL windup start
	// (up to four per route) the real origin, direction, player distance and
	// clipped distance are recorded and the lane is qualified; for a usable
	// lane a cover point is searched from the real geometry. When one is
	// found the player moves straight to it and the attack is judged with
	// CoverEvidence. The first genuine route is returned with its commands.
	CoverRoute searchCoverRoute(const neon::Simulation& base, EntityId id, std::string& diagnostics) {
		const neon::GameSnapshot start = base.snapshot();
		const neon::EnemySnapshot* startLancer = findEnemy(start, id);
		if (startLancer == nullptr) {
			diagnostics = " Lancer missing at the search base";
			return CoverRoute{};
		}
		const std::vector<Vec2> stations = hideStations(start, centerOf(startLancer->bounds), 40);
		int reachedStations = 0;
		int windupsSeen = 0;
		int coverAttempts = 0;
		std::array<int, 7> limiting{};   // indexed like limitingStage
		const std::array<const char*, 7> limitingNames{ { "clipped-lane-is-full-225", "not-inside-full-region",
			"not-outside-clipped-region", "segment-not-blocked", "player-body-illegal",
			"not-reachable-in-budget", "found" } };
		std::string routes;
		for (std::size_t routeIndex = 0; routeIndex < stations.size(); ++routeIndex) {
			const Vec2 station = stations[routeIndex];
			TrialRun run{ base };
			CoverRoute route{};
			route.station = station;
			bool reachedStation = false;
			bool covering = false;
			int windups = 0;
			Vec2 heading{};
			CoverEvidence evidence{};
			std::string outcome = "no-windup";
			std::string windupNotes;
			for (int index = 0; index < 60 * 14; ++index) {
				const neon::EnemySnapshot* lancer = findEnemy(run.last, id);
				if (lancer == nullptr || isTerminal(run.last.state)) {
					outcome = "lost";
					break;
				}
				InputCommand command{};
				const Vec2 player = centerOf(run.last.player.bounds);
				if (covering) {
					if (!evidence.dashStarted &&
						std::hypot(route.cover.x - player.x, route.cover.y - player.y) > 2.0f) {
						command.movement = normalized(Vec2{ route.cover.x - player.x, route.cover.y - player.y });
					}
				}
				else {
					const float distance = std::hypot(station.x - player.x, station.y - player.y);
					if (distance > 24.0f) {
						if (index % 3 == 0) {
							heading = pathDirection(run.last, station);
						}
						command.movement = heading;
					}
					else if (distance > 2.0f) {
						command.movement = normalized(Vec2{ station.x - player.x, station.y - player.y });
					}
				}
				run.step(command);
				route.commands.push_back(command);
				const Vec2 after = centerOf(run.last.player.bounds);
				reachedStation = reachedStation || std::hypot(station.x - after.x, station.y - after.y) <= 6.0f;

				if (covering) {
					if (!evidence.observe(run.last, run.events, run.presentations)) {
						outcome = evidence.genuine() ? "genuine" : "attempt(" + evidence.summary() + ")";
						break;
					}
					continue;
				}
				if (!windupStarted(run.previous, run.last, id)) {
					continue;
				}
				++windups;
				++windupsSeen;
				const neon::EnemySnapshot* windup = findEnemy(run.last, id);
				AttackLane lane{};
				lane.origin = windup->lancerDashOrigin;
				lane.direction = windup->lancerLockedDirection;
				lane.clipped = windup->lancerPredictedDistance;
				lane.half = combinedHalfExtents(windup->bounds, run.last.player.bounds);
				const float playerDistance = std::hypot(after.x - lane.origin.x, after.y - lane.origin.y);
				const float speed = std::max(run.last.rogueliteStats.moveSpeed, 1.0f);
				const float reach = std::min(140.0f, speed * 36.0f / 60.0f - 4.0f);
				CoverSearchStages stages{};
				const bool found = findCoverStaged(run.last, after, lane, reach, route.cover, stages);
				const std::string stage = stages.limitingStage();
				for (std::size_t name = 0; name < limitingNames.size(); ++name) {
					limiting[name] += stage == limitingNames[name] ? 1 : 0;
				}
				if (windupNotes.size() < 400) {
					windupNotes += " {o" + text(lane.origin) + " d" + text(lane.direction) +
						" dist=" + std::to_string(static_cast<int>(playerDistance)) +
						" clip=" + std::to_string(static_cast<int>(lane.clipped)) + " " + stages.text() + "}";
				}
				if (found) {
					covering = true;
					++coverAttempts;
					route.windupStep = route.commands.size() - 1;
					evidence.begin(id, run.last);
				}
				else if (windups >= 4) {
					outcome = "no-cover";
					break;
				}
			}
			reachedStations += reachedStation ? 1 : 0;
			if (routes.size() < 2400) {
				routes += " [" + std::to_string(routeIndex) + " station" + text(station) +
					" reached=" + std::to_string(reachedStation) + " windups=" + std::to_string(windups) +
					" " + outcome + windupNotes + "]";
			}
			if (covering && evidence.genuine()) {
				route.found = true;
				diagnostics = " route " + std::to_string(routeIndex) + " of " + std::to_string(stations.size());
				return route;
			}
		}
		std::string constraints;
		for (std::size_t name = 0; name < limitingNames.size(); ++name) {
			constraints += " " + std::string(limitingNames[name]) + "=" + std::to_string(limiting[name]);
		}
		diagnostics = " stations=" + std::to_string(stations.size()) +
			" reached=" + std::to_string(reachedStations) +
			" windups=" + std::to_string(windupsSeen) +
			" coverAttempts=" + std::to_string(coverAttempts) +
			" limiting:" + constraints + routes;
		return CoverRoute{};
	}

	void checkSimulationCoverDuringWindup() {
		// Preparation is an input search on ordinary copies of this run,
		// judged on ACTUAL windup geometry. The chosen commands are then
		// replayed on the asserted run, where the genuine-cover evidence is
		// required again for the same Lancer and the same locked attack.
		neon::Simulation simulation{ trialConfig() };
		CHECK_TRUE("cover case: run starts", simulation.reset(MapId::Crossfire, testSeed));
		Driver driver{ simulation };
		const EntityId id = isolateLancer(driver, 6, "cover case");
		if (id == neon::invalidEntityId) {
			return;
		}

		// A well-defined start for every route: the Lancer has just finished
		// a dash and stands still in Recover.
		bool recovering = false;
		for (int index = 0; index < 60 * 30 && !recovering; ++index) {
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			if (lancer == nullptr) {
				break;
			}
			recovering = lancer->lancerPhase == LancerAttackPhase::Recover;
			if (!recovering) {
				driver.step(approachCommand(driver.last(), id));
			}
		}
		CHECK_TRUE("cover case: search base in Recover (" + describe(driver.last()) + ")", recovering);
		if (!recovering) {
			return;
		}

		std::string diagnostics;
		const CoverRoute route = searchCoverRoute(simulation, id, diagnostics);
		CHECK_TRUE("cover case: input search found a genuine covered attack:" + diagnostics, route.found);
		if (!route.found) {
			return;
		}

		// Replay on the asserted run.
		for (std::size_t index = 0; index <= route.windupStep && index < route.commands.size(); ++index) {
			driver.step(route.commands[index]);
		}
		CHECK_TRUE("cover case: the replay reaches the same windup start" + diagnostics, isWindupStart(driver, id));
		if (!isWindupStart(driver, id)) {
			return;
		}
		CoverEvidence evidence{};
		evidence.begin(id, driver.last());
		bool open = true;
		for (std::size_t index = route.windupStep + 1; index < route.commands.size() && open; ++index) {
			driver.step(route.commands[index]);
			open = evidence.observe(driver.last(), driver.events(), driver.presentations());
		}
		const std::string detail = " (" + evidence.summary() + " station " + text(route.station) +
			" cover " + text(route.cover) + ")";
		CHECK_TRUE("cover case: the covered attack ended within the replay" + detail, evidence.ended && !evidence.lost);
		CHECK_TRUE("cover case: same Lancer, same locked origin and direction" + detail, evidence.lockKept);
		CHECK_TRUE("cover case: player inside the unobstructed 225 px region with line of sight blocked by an obstacle" +
			detail, evidence.coveredAtDash);
		CHECK_TRUE("cover case: the dash was obstructed short of its full distance" + detail, evidence.obstructed);
		CHECK_FALSE("cover case: the committed dash never reached the player" + detail, evidence.reached);
		CHECK_TRUE("cover case: legal Lancer positions throughout the attack" + detail, evidence.positionsLegal);
		CHECK_EQ("cover case: no DamageApplied from the covered attack", 0, evidence.damage);
		CHECK_EQ("cover case: no PlayerDamaged from the covered attack", 0, evidence.presentations);
		CHECK_EQ("cover case: no health loss from the covered attack", 0, evidence.healthLoss);
		CHECK_EQ("cover case: Lancer damage only on dash steps (" + driver.violation + ")",
			0, driver.lancerDamageOutsideDash);
		CHECK_EQ("cover case: windup invariant (" + driver.violation + ")", 0, driver.windupViolations);
		CHECK_EQ("cover case: position audit (" + driver.violation + ")", 0, driver.lancerPositionViolations);
	}

	void checkSimulationObstructedDashRecovery() {
		neon::Simulation simulation{ trialConfig() };
		CHECK_TRUE("obstructed case: run starts", simulation.reset(MapId::Crossfire, testSeed));
		Driver driver{ simulation };
		const EntityId id = isolateLancer(driver, 6, "obstructed case");
		if (id == neon::invalidEntityId) {
			return;
		}

		// The player presses against the top face of Crossfire's lower-left
		// bar, under the Lancer, so a downward dash runs into the bar.
		const Rect bar{ 220.0f, 568.0f, 180.0f, 32.0f };
		bool barPresent = false;
		for (const neon::ObstacleSnapshot& obstacle : driver.last().obstacles) {
			barPresent = barPresent || (obstacle.bounds.x == bar.x && obstacle.bounds.y == bar.y &&
				obstacle.bounds.w == bar.w && obstacle.bounds.h == bar.h);
		}
		CHECK_TRUE("obstructed case: Crossfire bar present", barPresent);
		if (!barPresent) {
			return;
		}
		const float half = driver.last().player.bounds.w * 0.5f;

		bool observed = false;
		std::string notes;
		for (int cycle = 0; cycle < 8 && !observed; ++cycle) {
			for (int index = 0; index < 60 * 30 && !isWindupStart(driver, id); ++index) {
				const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
				if (lancer == nullptr) {
					CHECK_TRUE("obstructed case: Lancer survives", false);
					return;
				}
				InputCommand command{};
				if (lancer->lancerPhase == LancerAttackPhase::Approach ||
					lancer->lancerPhase == LancerAttackPhase::Cooldown ||
					lancer->lancerPhase == LancerAttackPhase::Recover) {
					const Vec2 player = centerOf(driver.last().player.bounds);
					const float targetX = std::clamp(centerOf(lancer->bounds).x,
						bar.x + half, bar.x + bar.w - half);
					const bool aboveBar = player.x > bar.x && player.x < bar.x + bar.w &&
						player.y >= bar.y - half - 40.0f && player.y < bar.y;
					if (aboveBar) {
						// Slide along the face while pressing down onto it.
						const float dx = targetX - player.x;
						command.movement = Vec2{ std::fabs(dx) > 2.0f ? (dx > 0.0f ? 1.0f : -1.0f) : 0.0f, 1.0f };
					}
					else {
						command.movement = pathDirection(driver.last(), Vec2{ targetX, bar.y - half - 16.0f });
					}
				}
				driver.step(command);
			}
			if (!isWindupStart(driver, id)) {
				CHECK_TRUE("obstructed case: a windup started (" + describe(driver.last()) + ")", false);
				return;
			}

			// Hold still through the windup and the dash.
			const InputCommand hold{};
			for (int index = 0; index < 120; ++index) {
				driver.step(hold);
				const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
				if (lancer == nullptr) {
					return;
				}
				if (lancer->lancerPhase == LancerAttackPhase::Recover) {
					break;
				}
			}
			const neon::EnemySnapshot* stopped = findEnemy(driver.last(), id);
			if (stopped == nullptr || stopped->lancerPhase != LancerAttackPhase::Recover) {
				continue;
			}
			const Rect body = stopped->bounds;
			const bool againstBar = body.y + body.h <= bar.y && body.y + body.h >= bar.y - 0.05f &&
				body.x < bar.x + bar.w && bar.x < body.x + body.w;
			notes += " [cycle " + std::to_string(cycle) + " obstructed=" +
				std::to_string(stopped->lancerObstructed) + " againstBar=" + std::to_string(againstBar) +
				" at " + text(Vec2{ body.x, body.y }) + "]";
			if (!stopped->lancerObstructed || !againstBar) {
				continue;
			}
			observed = true;

			// Recovery is timed from this stopping step j: Cooldown at j+96,
			// Approach at j+144 (1.60 s and then 0.80 s of Playing time).
			int steps = 0;
			for (int index = 0; index < 200; ++index) {
				driver.step(hold);
				steps += driver.playingStep() ? 1 : 0;
				const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
				if (lancer == nullptr || lancer->lancerPhase != LancerAttackPhase::Recover) {
					break;
				}
				CHECK_TRUE("obstructed case: obstruction stays reported through recovery", lancer->lancerObstructed);
				CHECK_TRUE("obstructed case: the body stays put while recovering",
					lancer->bounds.x == body.x && lancer->bounds.y == body.y);
			}
			CHECK_EQ("obstructed case: Cooldown at j+96", 96, steps);
			for (int index = 0; index < 200; ++index) {
				const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
				if (lancer == nullptr || lancer->lancerPhase != LancerAttackPhase::Cooldown) {
					break;
				}
				driver.step(hold);
				steps += driver.playingStep() ? 1 : 0;
			}
			const neon::EnemySnapshot* after = findEnemy(driver.last(), id);
			CHECK_TRUE("obstructed case: back to Approach",
				after != nullptr && (after->lancerPhase == LancerAttackPhase::Approach ||
					after->lancerPhase == LancerAttackPhase::Windup));
			CHECK_EQ("obstructed case: Approach at j+144", 144, steps);
		}

		CHECK_TRUE("obstructed case: a dash genuinely stopped at the bar" + notes, observed);
		CHECK_EQ("obstructed case: Lancer damage only on dash steps (" + driver.violation + ")",
			0, driver.lancerDamageOutsideDash);
		CHECK_EQ("obstructed case: position audit (" + driver.violation + ")", 0, driver.lancerPositionViolations);
	}

	void checkSimulationBuildStateBreakAndRejection() {
		// Real build state: FocusFire stacks built by real shots on the
		// Lancer. Lancer health is raised through enemyHealth so it survives
		// the shots: 3 x 30 = 90, +18 at tier 2 = 108 in wave 6.
		neon::GameplayConfig config = trialConfig();
		config.enemyHealth = 30;
		config.playerInvulnerabilityDuration = 3.3f;
		const int health = expectedLancerHealth(30, 6);
		CHECK_EQ("build case: independent Lancer health", 108, health);
		neon::Simulation simulation{ config };
		CHECK_TRUE("build case: run starts", simulation.reset(MapId::Crossfire, testSeed));
		Driver driver{ simulation };
		const EntityId id = isolateLancer(driver, 6, "build case", health);
		if (id == neon::invalidEntityId) {
			return;
		}

		// Fires two shots in the first six windup steps (all land long before
		// the dash), then holds still until the dash starts.
		const auto windupWithShots = [&driver, id]() {
			for (int index = 0; index < 60; ++index) {
				const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
				if (lancer == nullptr || lancer->lancerPhase == LancerAttackPhase::Dash) {
					break;
				}
				driver.step(index < 6 ? fireAt(driver.last(), *lancer) : InputCommand{});
			}
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			return lancer != nullptr && lancer->lancerPhase == LancerAttackPhase::Dash;
		};

		// Cycle A: vulnerable player, the dash hits and the break clears the build.
		for (int index = 0; index < 60 * 30; ++index) {
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			if (lancer == nullptr || (lancer->lancerPhase == LancerAttackPhase::Approach &&
				!driver.last().player.invulnerable)) {
				break;
			}
			driver.step(approachCommand(driver.last(), id));
		}
		if (!waitForWindupStart(driver, id, 60 * 30) || !windupWithShots()) {
			CHECK_TRUE("build case: first windup and dash (" + describe(driver.last()) + ")", false);
			return;
		}
		CHECK_TRUE("build case: real shots built FocusFire stacks on the Lancer",
			driver.last().focusStacks > 0 && driver.last().focusTarget == id);
		CHECK_TRUE("build case: the Lancer survived the shots", findEnemy(driver.last(), id)->health < health);
		int hits = 0;
		bool cleared = false;
		for (int index = 0; index < 40; ++index) {
			driver.step(InputCommand{});
			for (const neon::GameEvent& event : driver.events()) {
				if (event.type == GameEventType::DamageApplied && event.sourceId == id) {
					++hits;
					cleared = driver.previous().focusStacks > 0 && driver.last().focusStacks == 0 &&
						driver.last().focusTarget == neon::invalidEntityId;
				}
			}
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			if (lancer == nullptr || lancer->lancerPhase != LancerAttackPhase::Dash) {
				break;
			}
		}
		CHECK_EQ("build case: the first dash hits once", 1, hits);
		CHECK_TRUE("build case: successful dash damage clears the build", cleared);

		// Step away during recovery so the next windup starts at range and
		// the shots do not start inside the Lancer.
		for (int index = 0; index < 200; ++index) {
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			if (lancer == nullptr || lancer->lancerPhase != LancerAttackPhase::Recover) {
				break;
			}
			InputCommand command{};
			if (index < 36) {
				const Vec2 player = centerOf(driver.last().player.bounds);
				const Vec2 center = centerOf(lancer->bounds);
				const Rect world = neon::GameplayConfig{}.worldBounds;
				const Vec2 away = normalized(Vec2{ player.x - center.x, player.y - center.y });
				const Vec2 target{
					std::clamp(player.x + away.x * 150.0f, world.x + 60.0f, world.x + world.w - 60.0f),
					std::clamp(player.y + away.y * 150.0f, world.y + 60.0f, world.y + world.h - 60.0f) };
				command.movement = pathDirection(driver.last(), target);
			}
			driver.step(command);
		}

		// Cycle B: the player is still invulnerable; the contact is rejected,
		// spends the attempt and keeps the build; invulnerability then runs
		// out within the same dash or recovery and nothing retries.
		if (!waitForWindupStart(driver, id, 60 * 10) || !windupWithShots()) {
			CHECK_TRUE("build case: second windup and dash (" + describe(driver.last()) + ")", false);
			return;
		}
		CHECK_TRUE("build case: invulnerable at the second dash", driver.last().player.invulnerable);
		CHECK_TRUE("build case: stacks rebuilt by real shots",
			driver.last().focusStacks > 0 && driver.last().focusTarget == id);
		// Contact is found with the independent oracle on the committed step
		// segment and independent half-extents. After it, the player walks
		// onto the Lancer so that, once invulnerability has run out and while
		// the SAME attack is still in Dash or Recover, the hitboxes overlap
		// with the player vulnerable. Nothing may hurt the player then: the
		// attack's single attempt is already spent. FocusFire stacks may run
		// out naturally (1.5 s timer) after the contact; only the contact step
		// itself is checked for a damage-triggered break.
		bool contact = false;
		bool contactWhileInvulnerable = false;
		bool preserved = false;
		bool expiredAfterContact = false;
		int vulnerableOverlap = 0;
		int lateDamage = 0;
		int latePresentations = 0;
		int healthAtContact = 0;
		bool sameAttackEnded = false;
		for (int index = 0; index < 200; ++index) {
			InputCommand command{};
			if (contact) {
				if (const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id)) {
					const Vec2 player = centerOf(driver.last().player.bounds);
					const Vec2 center = centerOf(lancer->bounds);
					if (std::hypot(center.x - player.x, center.y - player.y) > 3.0f) {
						command.movement = normalized(Vec2{ center.x - player.x, center.y - player.y });
					}
				}
			}
			driver.step(command);
			const neon::EnemySnapshot* before = findEnemy(driver.previous(), id);
			const neon::EnemySnapshot* now = findEnemy(driver.last(), id);
			if (before == nullptr || now == nullptr || !now->alive) {
				break;
			}
			if (now->lancerPhase != LancerAttackPhase::Dash && now->lancerPhase != LancerAttackPhase::Recover) {
				sameAttackEnded = true;
				break;
			}
			if (contact) {
				for (const neon::GameEvent& event : driver.events()) {
					lateDamage += event.type == GameEventType::DamageApplied && event.sourceId == id ? 1 : 0;
				}
				for (const neon::PresentationEvent& event : driver.presentations()) {
					latePresentations += event.type == neon::PresentationEventType::PlayerDamaged &&
						event.sourceId == id ? 1 : 0;
				}
			}
			const Vec2 half = combinedHalfExtents(now->bounds, driver.last().player.bounds);
			if (!contact && before->lancerPhase == LancerAttackPhase::Dash) {
				const Vec2 a = centerOf(before->bounds);
				const Vec2 b = centerOf(now->bounds);
				const double length = std::hypot(static_cast<double>(b.x) - a.x, static_cast<double>(b.y) - a.y);
				if (insideDangerRegion(centerOf(driver.last().player.bounds), a, now->lancerLockedDirection,
					length, half.x, half.y)) {
					contact = true;
					healthAtContact = driver.last().player.health;
					contactWhileInvulnerable = driver.previous().player.invulnerable;
					preserved = driver.previous().focusStacks > 0 &&
						driver.last().focusStacks == driver.previous().focusStacks &&
						driver.last().focusTarget == id;
					for (const neon::GameEvent& event : driver.events()) {
						lateDamage += event.type == GameEventType::DamageApplied && event.sourceId == id ? 1 : 0;
					}
				}
			}
			if (contact && !driver.last().player.invulnerable) {
				expiredAfterContact = true;
			}
			// Effective contact geometry with a vulnerable player: the
			// player's centre strictly inside the Lancer's combined box (the
			// zero-length danger region), in the same attack.
			if (expiredAfterContact && !driver.previous().player.invulnerable &&
				insideDangerRegion(centerOf(driver.last().player.bounds), centerOf(now->bounds),
					now->lancerLockedDirection, 0.0, half.x, half.y) &&
				overlapsStrictly(insetHitbox(now->bounds), insetHitbox(driver.last().player.bounds))) {
				++vulnerableOverlap;
			}
		}
		const neon::EnemySnapshot* survivor = findEnemy(driver.last(), id);
		CHECK_TRUE("build case: the second dash reached valid contact geometry", contact);
		CHECK_TRUE("build case: contact while invulnerable", contactWhileInvulnerable);
		CHECK_TRUE("build case: invulnerability rejection preserves the build", preserved);
		CHECK_TRUE("build case: invulnerability expired within the same dash or recovery", expiredAfterContact);
		CHECK_TRUE("build case: vulnerable contact geometry in the same attack after expiry (" +
			std::to_string(vulnerableOverlap) + " steps)", vulnerableOverlap >= 1);
		CHECK_TRUE("build case: the same attack was followed to its end", sameAttackEnded);
		CHECK_EQ("build case: no delayed DamageApplied", 0, lateDamage);
		CHECK_EQ("build case: no delayed PlayerDamaged", 0, latePresentations);
		CHECK_EQ("build case: no additional health loss", healthAtContact, driver.last().player.health);
		CHECK_TRUE("build case: the Lancer remains alive", survivor != nullptr && survivor->alive);
		CHECK_EQ("build case: Lancer damage only on dash steps (" + driver.violation + ")",
			0, driver.lancerDamageOutsideDash);
		CHECK_EQ("build case: position audit (" + driver.violation + ")", 0, driver.lancerPositionViolations);
	}

	void checkSimulationBodyOverlapOutsideDash() {
		neon::Simulation simulation{ trialConfig() };
		CHECK_TRUE("overlap case: run starts", simulation.reset(MapId::Crossfire, testSeed));
		Driver driver{ simulation };
		const EntityId id = isolateLancer(driver, 6, "overlap case");
		if (id == neon::invalidEntityId) {
			return;
		}
		// Let one dash finish (hold through windup and dash).
		bool recovering = false;
		for (int index = 0; index < 60 * 30 && !recovering; ++index) {
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			if (lancer == nullptr) {
				break;
			}
			recovering = lancer->lancerPhase == LancerAttackPhase::Recover;
			if (!recovering) {
				driver.step(approachCommand(driver.last(), id));
			}
		}
		if (!recovering) {
			CHECK_TRUE("overlap case: a dash finished (" + describe(driver.last()) + ")", false);
			return;
		}

		// Walk into the Lancer and stay on it through Recover, Cooldown and
		// Approach; stop at the next windup start. Only observations with the
		// player vulnerable on both sides of the step count as evidence.
		const int healthAtStart = driver.last().player.health;
		int vulnerableOverlap = 0;
		int damage = 0;
		int presentations = 0;
		int healthLossDuringOverlap = 0;
		bool died = false;
		bool healthKept = true;
		for (int index = 0; index < 60 * 6; ++index) {
			const neon::EnemySnapshot* lancer = findEnemy(driver.last(), id);
			if (lancer == nullptr || isWindupStart(driver, id)) {
				break;
			}
			const Vec2 player = centerOf(driver.last().player.bounds);
			const Vec2 center = centerOf(lancer->bounds);
			InputCommand command{};
			if (std::hypot(center.x - player.x, center.y - player.y) > 3.0f) {
				command.movement = normalized(Vec2{ center.x - player.x, center.y - player.y });
			}
			driver.step(command);
			const neon::EnemySnapshot* before = findEnemy(driver.previous(), id);
			const neon::EnemySnapshot* now = findEnemy(driver.last(), id);
			for (const neon::GameEvent& event : driver.events()) {
				damage += event.type == GameEventType::DamageApplied && event.sourceId == id ? 1 : 0;
				died = died || (event.type == GameEventType::EntityDied && event.sourceId == id);
			}
			for (const neon::PresentationEvent& event : driver.presentations()) {
				presentations += event.type == neon::PresentationEventType::PlayerDamaged &&
					event.sourceId == id ? 1 : 0;
			}
			if (now == nullptr || !now->alive) {
				died = true;
				break;
			}
			healthKept = healthKept && now->health == trialLancerHealth;
			if (before != nullptr && before->lancerPhase != LancerAttackPhase::Dash &&
				now->lancerPhase != LancerAttackPhase::Dash &&
				!driver.previous().player.invulnerable && !driver.last().player.invulnerable &&
				overlapsStrictly(insetHitbox(now->bounds), insetHitbox(driver.last().player.bounds))) {
				++vulnerableOverlap;
				healthLossDuringOverlap += driver.previous().player.health - driver.last().player.health;
			}
		}
		CHECK_TRUE("overlap case: hitboxes overlapped outside Dash with the player vulnerable (" +
			std::to_string(vulnerableOverlap) + " steps)", vulnerableOverlap >= 10);
		CHECK_EQ("overlap case: no passive DamageApplied", 0, damage);
		CHECK_EQ("overlap case: no PlayerDamaged", 0, presentations);
		CHECK_EQ("overlap case: no health loss during the overlap observations", 0, healthLossDuringOverlap);
		CHECK_EQ("overlap case: no health loss over the whole walk", healthAtStart, driver.last().player.health);
		CHECK_FALSE("overlap case: no contact self-destruction", died);
		CHECK_TRUE("overlap case: Lancer health unchanged", healthKept);
		CHECK_EQ("overlap case: position audit (" + driver.violation + ")", 0, driver.lancerPositionViolations);
	}

	void checkProductionReplayRecordsLancerDash() {
		// Canonical production-profile replay. Combat values are the
		// unchanged production profile; the recording must reach wave 6 or
		// later and contain a real, moving Lancer dash. A fixed ordered list
		// of (map, seed) candidates is tried with the evasive test player;
		// there is no exemption when none succeeds.
		struct Candidate {
			MapId map;
			std::uint32_t seed;
		};
		const std::array<Candidate, 8> candidates{ {
			{ MapId::Crossfire, testSeed },
			{ MapId::Crossfire, 7u },
			{ MapId::Crossfire, 1337u },
			{ MapId::BrokenDistrict, testSeed },
			{ MapId::SplitCorridors, testSeed },
			{ MapId::Crossfire, 424242u },
			{ MapId::BrokenDistrict, 7u },
			{ MapId::SplitCorridors, 1337u } } };

		const auto dashMovedBetween = [](const neon::GameSnapshot& before, const neon::GameSnapshot& after) {
			for (const neon::EnemySnapshot& enemy : after.enemies) {
				if (enemy.kind != EnemyKind::Lancer || enemy.lancerPhase != LancerAttackPhase::Dash) {
					continue;
				}
				const neon::EnemySnapshot* earlier = findEnemy(before, enemy.id);
				if (earlier != nullptr && earlier->lancerPhase == LancerAttackPhase::Dash &&
					(earlier->bounds.x != enemy.bounds.x || earlier->bounds.y != enemy.bounds.y)) {
					return true;
				}
			}
			return false;
		};

		bool recordedDash = false;
		Candidate chosen{ MapId::Crossfire, testSeed };
		std::vector<neon::ReplayFrame> frames{};
		std::vector<neon::GameEvent> original{};
		std::uint64_t firstDashTick = 0;
		std::uint64_t recordedTick = 0;
		int highestWave = 0;
		std::string diagnostics;

		for (const Candidate& candidate : candidates) {
			neon::Simulation recorded{ neon::makeProductionGameplayConfig(
				GameplayRuleset::Roguelite, RogueliteContentVersion::Extended) };
			if (!recorded.reset(candidate.map, candidate.seed)) {
				diagnostics += " [map rejected]";
				continue;
			}
			Driver driver{ recorded };
			int stepsAfterDash = -1;
			std::uint64_t dashTick = 0;
			for (int index = 0; index < 60 * 60 * 12 && !isTerminal(driver.last().state) &&
				stepsAfterDash < 60; ++index) {
				driver.step(driver.command(Policy::Kite));
				if (stepsAfterDash >= 0) {
					++stepsAfterDash;
				}
				else if (driver.last().currentWave >= 6 && dashMovedBetween(driver.previous(), driver.last())) {
					stepsAfterDash = 0;
					dashTick = driver.tick();
				}
			}
			diagnostics += " [map " + std::to_string(static_cast<int>(candidate.map)) +
				" seed " + std::to_string(candidate.seed) + ": " + describe(driver.last()) +
				" lancerWindups=" + std::to_string(driver.windupStarts) + "]";
			CHECK_EQ("production run: Lancer damage only on dash steps (" + driver.violation + ")",
				0, driver.lancerDamageOutsideDash);
			CHECK_EQ("production run: windup invariant (" + driver.violation + ")", 0, driver.windupViolations);
			CHECK_EQ("production run: position audit (" + driver.violation + ")",
				0, driver.lancerPositionViolations);
			if (!driver.selectionFailure.empty()) {
				// The ArcLink core is required; never a silent fallback.
				diagnostics += " [core unavailable:" + driver.selectionFailure + "]";
				continue;
			}
			if (stepsAfterDash >= 0) {
				CHECK_TRUE("production run: ArcLink selected and enabled",
					driver.last().selectedCore == RogueliteCoreType::ArcLink &&
					driver.last().rogueliteStats.arcLink.enabled);
				recordedDash = true;
				chosen = candidate;
				frames = recorded.consumeRecordedInputs();
				original = driver.allEvents();
				firstDashTick = dashTick;
				recordedTick = recorded.tick();
				highestWave = driver.last().currentWave;
				break;
			}
		}

		CHECK_TRUE("a production-profile recording reached wave 6+ and a real Lancer dash:" + diagnostics,
			recordedDash);
		if (!recordedDash) {
			return;
		}
		CHECK_TRUE("the recording reached wave 6 or later", highestWave >= 6);

		neon::ReplayTape tape{};
		tape.randomSeed = chosen.seed;
		tape.mapId = chosen.map;
		tape.ruleset = GameplayRuleset::Roguelite;
		tape.contentVersion = RogueliteContentVersion::Extended;
		tape.fixedDt = fixedStep;
		tape.frames = frames;
		std::ostringstream output;
		std::string error;
		CHECK_TRUE("tape written: " + error, neon::writeReplay(output, tape, error));
		std::istringstream input(output.str());
		neon::ReplayTape restored{};
		CHECK_TRUE("tape read: " + error, neon::readReplay(input, restored, error));
		CHECK_EQ("format 5", 5u, restored.version);
		CHECK_TRUE("restored content version", restored.contentVersion == RogueliteContentVersion::Extended);

		neon::Simulation replayed{ neon::makeProductionGameplayConfig(restored.ruleset, restored.contentVersion) };
		CHECK_TRUE("replayed run starts", replayed.reset(restored.mapId, restored.randomSeed));
		std::vector<neon::GameEvent> replayedEvents = replayed.consumeEvents();
		neon::GameSnapshot before = replayed.snapshot();
		std::uint64_t replayedDashTick = 0;
		for (const neon::ReplayFrame& frame : restored.frames) {
			replayed.step(frame.command, restored.fixedDt);
			const std::vector<neon::GameEvent> stepEvents = replayed.consumeEvents();
			replayedEvents.insert(replayedEvents.end(), stepEvents.begin(), stepEvents.end());
			const neon::GameSnapshot after = replayed.snapshot();
			if (replayedDashTick == 0 && after.currentWave >= 6 && dashMovedBetween(before, after)) {
				replayedDashTick = replayed.tick();
			}
			before = after;
		}

		CHECK_EQ("replayed event count", static_cast<int>(original.size()), static_cast<int>(replayedEvents.size()));
		bool sameStream = original.size() == replayedEvents.size();
		for (std::size_t index = 0; sameStream && index < original.size(); ++index) {
			sameStream = sameEvent(original[index], replayedEvents[index]);
		}
		CHECK_TRUE("the replayed event stream is identical", sameStream);
		CHECK_EQ("same final tick", recordedTick, replayed.tick());
		CHECK_TRUE("the replay contains the Lancer dash", replayedDashTick != 0);
		CHECK_EQ("same first Lancer dash tick", firstDashTick, replayedDashTick);
	}

	void runAll() {
		SDL_SetMainReady();

		NEON_TEST_CASE(checkTuningAndFormulas);
		NEON_TEST_CASE(checkEnemyKindAndRuntimeHitboxes);
		NEON_TEST_CASE(checkDangerPolygonAxisAligned);
		NEON_TEST_CASE(checkDangerPolygonDiagonalAnd345);
		NEON_TEST_CASE(checkDangerRegionProbesAndOutsideSafety);
		NEON_TEST_CASE(checkSweepWallsWorldEdgesAndEquality);
		NEON_TEST_CASE(checkSweepValidationAndInvalidInputs);
		NEON_TEST_CASE(checkSegmentContactExactBoundaries);
		NEON_TEST_CASE(checkInvalidGeometryInputs);
		NEON_TEST_CASE(checkPhaseTiming60Hz);
		NEON_TEST_CASE(checkPhaseTimingLargerSteps);
		NEON_TEST_CASE(checkLockCoincidentAndOneAttempt);
		NEON_TEST_CASE(checkForgetAndReset);
		NEON_TEST_CASE(checkSpawnIsolationWavesOneToFive);
		NEON_TEST_CASE(checkSpawnLancerLegality);
		NEON_TEST_CASE(checkSpawnWithoutLegalLancerPlacement);
		NEON_TEST_CASE(checkTextureRegistrationAndFiltering);
		NEON_TEST_CASE(checkSpriteContentFit);
		NEON_TEST_CASE(checkAfterimageTracker);
		NEON_TEST_CASE(checkLancerDrawingRestoresRenderState);
		NEON_TEST_CASE(checkSimulationVersionIsolation);
		NEON_TEST_CASE(checkSimulationDashDamageInvulnerabilityAndDodge);
		NEON_TEST_CASE(checkSimulationPauseFreezesLancer);
		NEON_TEST_CASE(checkSimulationDeathInEveryPhase);
		NEON_TEST_CASE(checkSimulationResetClearsLancerState);
		NEON_TEST_CASE(checkSimulationCoverDuringWindup);
		NEON_TEST_CASE(checkSimulationObstructedDashRecovery);
		NEON_TEST_CASE(checkSimulationBuildStateBreakAndRejection);
		NEON_TEST_CASE(checkSimulationBodyOverlapOutsideDash);
		NEON_TEST_CASE(checkProductionReplayRecordsLancerDash);
	}

}//namespace

NEON_TEST_MAIN()
