#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

#include "core/Obstacle.h"
#include "core/Types.h"

namespace neon {

	// Pure continuous-sweep geometry for the extended-content Lancer dash.
	//
	// Semantics shared by every helper here:
	// - Obstacles and the forbidden area outside the world are OPEN regions.
	//   Touching a face, moving away from a touching face, or travelling
	//   exactly along a face is not an entry.
	// - A forward entry at distance s_entry is an obstruction whenever
	//   s_entry <= requested distance, equality included. There is no
	//   positive end tolerance: nothing here can authorize penetration.
	// - An obstructed sweep commits max(0, s_entry - backOff).
	// All arithmetic is done in double precision.
	struct SweptAabbTuning {
		// Distance kept from the face that stopped a sweep, in pixels.
		static constexpr double backOff = 0.01;
		// A direction is accepted only when its length is within this of 1.
		static constexpr double directionTolerance = 1e-4;
		// A direction component this small is treated as parallel.
		static constexpr double parallelEpsilon = 1e-12;
	};

	enum class SweepObstruction {
		None,
		Obstacle,
		World,
		// The final occupancy check rejected the planned end position.
		Validation,
		// Non-finite input, a non-unit direction or a negative distance.
		Rejected
	};

	struct SweepPlan {
		bool valid = false;
		double requested = 0.0;
		double entry = std::numeric_limits<double>::infinity();
		bool obstructed = false;
		SweepObstruction obstruction = SweepObstruction::None;
		double committed = 0.0;
	};

	struct SweepMoveResult {
		bool rejected = false;
		bool obstructed = false;
		SweepObstruction obstruction = SweepObstruction::None;
		float committedDistance = 0.0f;
		Vec2 startCenter{};
		Vec2 endCenter{};
	};

	inline bool sweepDirectionIsValid(Vec2 direction) noexcept {
		if (!std::isfinite(direction.x) || !std::isfinite(direction.y)) {
			return false;
		}
		const double length = std::hypot(
			static_cast<double>(direction.x),
			static_cast<double>(direction.y));
		return std::fabs(length - 1.0) <= SweptAabbTuning::directionTolerance;
	}

	// A rectangle usable as geometry: finite position and finite, strictly
	// positive size.
	inline bool sweepRectIsValid(const Rect& rect) noexcept {
		return std::isfinite(rect.x) && std::isfinite(rect.y) &&
			std::isfinite(rect.w) && std::isfinite(rect.h) &&
			rect.w > 0.0f && rect.h > 0.0f;
	}

	// Distance along the unit direction (dx, dy) at which the point (cx, cy)
	// enters the open box (minX, maxX) x (minY, maxY) with an overlap of
	// positive length. 0 when the point is already inside or enters at once;
	// +infinity when it never enters at or beyond distance 0.
	inline double openBoxEntry(
		double cx,
		double cy,
		double dx,
		double dy,
		double minX,
		double minY,
		double maxX,
		double maxY) noexcept {

		const double infinity = std::numeric_limits<double>::infinity();
		double enter = -infinity;
		double exit = infinity;

		const double start[2]{ cx, cy };
		const double delta[2]{ dx, dy };
		const double minimum[2]{ minX, minY };
		const double maximum[2]{ maxX, maxY };

		for (int axis = 0; axis < 2; ++axis) {
			if (std::fabs(delta[axis]) <= SweptAabbTuning::parallelEpsilon) {
				if (!(start[axis] > minimum[axis] && start[axis] < maximum[axis])) {
					return infinity;
				}
				continue;
			}
			double first = (minimum[axis] - start[axis]) / delta[axis];
			double second = (maximum[axis] - start[axis]) / delta[axis];
			if (first > second) {
				std::swap(first, second);
			}
			enter = std::max(enter, first);
			exit = std::min(exit, second);
		}

		if (!(enter < exit) || !(exit > 0.0)) {
			return infinity;
		}
		return std::max(0.0, enter);
	}

	// Plans one straight sweep of an axis-aligned body along a unit
	// direction against the world bounds and the obstacles. Any invalid
	// input (non-unit or non-finite direction, non-finite or negative
	// distance, a body, world or obstacle rectangle that is non-finite or has
	// a non-positive size, or a world smaller than the body) is Rejected: the
	// plan is not valid and commits nothing.
	inline SweepPlan planSweep(
		const Rect& body,
		Vec2 unitDirection,
		float requestedDistance,
		const Rect& worldBounds,
		const std::vector<Obstacle>& obstacles) noexcept {

		SweepPlan plan{};
		bool acceptable = sweepDirectionIsValid(unitDirection) &&
			std::isfinite(requestedDistance) &&
			requestedDistance >= 0.0f &&
			sweepRectIsValid(body) &&
			sweepRectIsValid(worldBounds) &&
			body.w <= worldBounds.w && body.h <= worldBounds.h;
		for (const Obstacle& obstacle : obstacles) {
			acceptable = acceptable && sweepRectIsValid(obstacle.bounds());
		}
		if (!acceptable) {
			plan.obstruction = SweepObstruction::Rejected;
			plan.obstructed = true;
			return plan;
		}

		plan.valid = true;
		plan.requested = static_cast<double>(requestedDistance);

		const double halfWidth = static_cast<double>(body.w) * 0.5;
		const double halfHeight = static_cast<double>(body.h) * 0.5;
		const double cx = static_cast<double>(body.x) + halfWidth;
		const double cy = static_cast<double>(body.y) + halfHeight;
		const double dx = static_cast<double>(unitDirection.x);
		const double dy = static_cast<double>(unitDirection.y);
		const double infinity = std::numeric_limits<double>::infinity();

		// The world: the centre must stay within [min, max] on each axis; the
		// open area beyond is forbidden. Only forward motion can enter it.
		const double worldMinX = static_cast<double>(worldBounds.x) + halfWidth;
		const double worldMaxX =
			static_cast<double>(worldBounds.x) +
			static_cast<double>(worldBounds.w) - halfWidth;
		const double worldMinY = static_cast<double>(worldBounds.y) + halfHeight;
		const double worldMaxY =
			static_cast<double>(worldBounds.y) +
			static_cast<double>(worldBounds.h) - halfHeight;

		double worldEntry = infinity;
		if (dx > SweptAabbTuning::parallelEpsilon) {
			worldEntry = std::min(worldEntry, std::max(0.0, (worldMaxX - cx) / dx));
		}
		else if (dx < -SweptAabbTuning::parallelEpsilon) {
			worldEntry = std::min(worldEntry, std::max(0.0, (worldMinX - cx) / dx));
		}
		if (dy > SweptAabbTuning::parallelEpsilon) {
			worldEntry = std::min(worldEntry, std::max(0.0, (worldMaxY - cy) / dy));
		}
		else if (dy < -SweptAabbTuning::parallelEpsilon) {
			worldEntry = std::min(worldEntry, std::max(0.0, (worldMinY - cy) / dy));
		}

		double obstacleEntry = infinity;
		for (const Obstacle& obstacle : obstacles) {
			const Rect bounds = obstacle.bounds();
			obstacleEntry = std::min(obstacleEntry, openBoxEntry(
				cx, cy, dx, dy,
				static_cast<double>(bounds.x) - halfWidth,
				static_cast<double>(bounds.y) - halfHeight,
				static_cast<double>(bounds.x) + static_cast<double>(bounds.w) + halfWidth,
				static_cast<double>(bounds.y) + static_cast<double>(bounds.h) + halfHeight));
		}

		plan.entry = std::min(worldEntry, obstacleEntry);
		plan.obstructed = plan.entry <= plan.requested;
		if (plan.obstructed) {
			plan.obstruction = obstacleEntry <= worldEntry
				? SweepObstruction::Obstacle
				: SweepObstruction::World;
			plan.committed = std::max(0.0, plan.entry - SweptAabbTuning::backOff);
		}
		else {
			plan.committed = plan.requested;
		}
		return plan;
	}

	// Applies the final occupancy check. `fits(distance)` must return
	// whether the body at that committed distance is legal. A rejected end
	// position commits nothing and is reported as a Validation obstruction.
	template <typename Fits>
	SweepPlan commitSweep(SweepPlan plan, Fits fits) {
		if (!plan.valid) {
			return plan;
		}
		if (!fits(plan.committed)) {
			plan.committed = 0.0;
			plan.obstructed = true;
			plan.obstruction = SweepObstruction::Validation;
		}
		return plan;
	}

	// Genuine intersection of the CLOSED segment start -> end with the OPEN
	// box centred on boxCenter with half-extents (halfX, halfY). Returns the
	// distance along the segment of the boundary crossing that begins a
	// positive length of interior overlap (0 when the start is strictly
	// inside), or -1 for no contact.
	// - Reaching the boundary only at the segment end is not contact.
	// - Running exactly along a face, or touching only a corner, is not
	//   contact.
	// - A zero-length segment is contact only when its point is strictly
	//   inside.
	// - Non-finite input or a non-positive half-extent is never contact.
	// This is exactly "boxCenter lies strictly inside the danger region of
	// the segment" (dashDangerPolygon). It deliberately differs from the
	// obstacle rule of planSweep, where an entry equal to the requested
	// distance already obstructs.
	inline double segmentOpenBoxContact(
		Vec2 start,
		Vec2 end,
		Vec2 boxCenter,
		double halfX,
		double halfY) noexcept {

		if (!std::isfinite(start.x) || !std::isfinite(start.y) ||
			!std::isfinite(end.x) || !std::isfinite(end.y) ||
			!std::isfinite(boxCenter.x) || !std::isfinite(boxCenter.y) ||
			!std::isfinite(halfX) || !std::isfinite(halfY) ||
			!(halfX > 0.0) || !(halfY > 0.0)) {
			return -1.0;
		}

		const double sx = static_cast<double>(start.x);
		const double sy = static_cast<double>(start.y);
		const double dx = static_cast<double>(end.x) - sx;
		const double dy = static_cast<double>(end.y) - sy;
		const double length = std::hypot(dx, dy);
		const double minX = static_cast<double>(boxCenter.x) - halfX;
		const double maxX = static_cast<double>(boxCenter.x) + halfX;
		const double minY = static_cast<double>(boxCenter.y) - halfY;
		const double maxY = static_cast<double>(boxCenter.y) + halfY;

		if (!(length > SweptAabbTuning::parallelEpsilon)) {
			const bool inside =
				sx > minX && sx < maxX &&
				sy > minY && sy < maxY;
			return inside ? 0.0 : -1.0;
		}

		// The line is strictly inside the box for distances in the open
		// interval (enter, exit); the segment covers the closed [0, length].
		const double infinity = std::numeric_limits<double>::infinity();
		double enter = -infinity;
		double exit = infinity;
		const double origin[2]{ sx, sy };
		const double direction[2]{ dx / length, dy / length };
		const double minimum[2]{ minX, minY };
		const double maximum[2]{ maxX, maxY };
		for (int axis = 0; axis < 2; ++axis) {
			if (std::fabs(direction[axis]) <= SweptAabbTuning::parallelEpsilon) {
				if (!(origin[axis] > minimum[axis] && origin[axis] < maximum[axis])) {
					return -1.0;
				}
				continue;
			}
			double first = (minimum[axis] - origin[axis]) / direction[axis];
			double second = (maximum[axis] - origin[axis]) / direction[axis];
			if (first > second) {
				std::swap(first, second);
			}
			enter = std::max(enter, first);
			exit = std::min(exit, second);
		}

		// Contact needs a positive-length overlap of (enter, exit) with
		// [0, length]: enter == length is a boundary-only end touch.
		if (!(enter < exit) || !(exit > 0.0) || !(enter < length)) {
			return -1.0;
		}
		return std::max(0.0, enter);
	}

	// The danger region of a dash for the PLAYER CENTRE: the Minkowski sum of
	// the segment A -> A + direction * length with the open box of half-extents
	// (halfX, halfY), as its exact convex polygon (a rectangle for an
	// axis-aligned dash, a hexagon for a diagonal one, the box itself for a
	// zero-length dash). Vertices are listed counter-clockwise in the usual
	// x-right, y-up sense (clockwise on a y-down screen). The region is open:
	// a point exactly on an edge is outside it. A non-finite start, a
	// non-finite or negative length, a non-unit or non-finite direction, or a
	// non-positive or non-finite half-extent yields no polygon (count 0), so
	// nothing invalid reaches the hull or the renderer. A valid direction
	// with length 0 gives the box itself.
	struct DangerPolygon {
		std::array<Vec2, 8> vertices{};
		int count = 0;
	};

	inline DangerPolygon dashDangerPolygon(
		Vec2 start,
		Vec2 unitDirection,
		double length,
		double halfX,
		double halfY) noexcept {

		DangerPolygon polygon{};
		if (!std::isfinite(start.x) || !std::isfinite(start.y) ||
			!std::isfinite(length) || length < 0.0 ||
			!sweepDirectionIsValid(unitDirection) ||
			!std::isfinite(halfX) || !std::isfinite(halfY) ||
			!(halfX > 0.0) || !(halfY > 0.0)) {
			return polygon;
		}

		const double reach = length;
		const double ax = static_cast<double>(start.x);
		const double ay = static_cast<double>(start.y);
		const double bx = ax + static_cast<double>(unitDirection.x) * reach;
		const double by = ay + static_cast<double>(unitDirection.y) * reach;

		struct Point {
			double x;
			double y;
		};
		std::array<Point, 8> points{ {
			{ ax - halfX, ay - halfY }, { ax + halfX, ay - halfY },
			{ ax + halfX, ay + halfY }, { ax - halfX, ay + halfY },
			{ bx - halfX, by - halfY }, { bx + halfX, by - halfY },
			{ bx + halfX, by + halfY }, { bx - halfX, by + halfY } } };

		std::sort(points.begin(), points.end(),
			[](const Point& first, const Point& second) {
				return first.x < second.x ||
					(first.x == second.x && first.y < second.y);
			});

		// Andrew's monotone chain; collinear points are dropped so only real
		// corners remain.
		const auto cross = [](const Point& o, const Point& a, const Point& b) {
			return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
		};
		std::array<Point, 16> hull{};
		int size = 0;
		for (const Point& point : points) {
			while (size >= 2 &&
				cross(hull[static_cast<std::size_t>(size - 2)],
					hull[static_cast<std::size_t>(size - 1)], point) <= 0.0) {
				--size;
			}
			hull[static_cast<std::size_t>(size++)] = point;
		}
		const int lower = size + 1;
		for (int index = static_cast<int>(points.size()) - 2; index >= 0; --index) {
			const Point& point = points[static_cast<std::size_t>(index)];
			while (size >= lower &&
				cross(hull[static_cast<std::size_t>(size - 2)],
					hull[static_cast<std::size_t>(size - 1)], point) <= 0.0) {
				--size;
			}
			hull[static_cast<std::size_t>(size++)] = point;
		}
		// The last point repeats the first.
		const int count = std::min(size - 1, static_cast<int>(polygon.vertices.size()));
		for (int index = 0; index < count; ++index) {
			polygon.vertices[static_cast<std::size_t>(index)] = Vec2{
				static_cast<float>(hull[static_cast<std::size_t>(index)].x),
				static_cast<float>(hull[static_cast<std::size_t>(index)].y) };
		}
		polygon.count = count;
		return polygon;
	}

}//namespace neon
