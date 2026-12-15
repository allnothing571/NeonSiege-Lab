#pragma once

#include <algorithm>
#include <cmath>

#include "core/Types.h"

namespace neon {
	inline bool intersects(const Rect& first, const Rect& second) {
		return
			first.x < second.x + second.w &&
			second.x < first.x + first.w &&
			first.y < second.y + second.h &&
			second.y < first.y + first.h;
	}

	// Expands a rectangle outwards by `padding` on every side. The roguelite
	// sweep uses it to turn the moving projectile box into a moving point
	// against an inflated target, which keeps the projectile size part of the
	// collision test instead of ignoring it.
	inline Rect inflateRect(const Rect& rect, float padding) {
		return Rect{
			rect.x - padding,
			rect.y - padding,
			rect.w + padding * 2.0f,
			rect.h + padding * 2.0f
		};
	}

	// Earliest normalised time in [0, 1] at which a point travelling from
	// `start` to `end` first touches `rect`, or a negative value when the path
	// never touches it.
	//
	// The slab test is used rather than a single sample so a fast projectile
	// cannot step over an obstacle or an enemy between two frames. Because a
	// perpendicular slab touch is a graze rather than an overlap, parallel
	// travel only counts when the path already lies on the boundary inside the
	// other slab; that keeps grazing contacts from consuming a projectile.
	inline float sweptPointContact(
		Vec2 start,
		Vec2 end,
		const Rect& rect) {

		const float deltaX = end.x - start.x;
		const float deltaY = end.y - start.y;

		float enter = 0.0f;
		float exit = 1.0f;

		{
			const float minimum = rect.x;
			const float maximum = rect.x + rect.w;

			if (std::fabs(deltaX) <= 1e-6f) {
				if (start.x <= minimum || start.x >= maximum) {
					return -1.0f;
				}
			}
			else {
				float first = (minimum - start.x) / deltaX;
				float second = (maximum - start.x) / deltaX;
				if (first > second) {
					std::swap(first, second);
				}
				enter = std::max(enter, first);
				exit = std::min(exit, second);
				if (enter > exit) {
					return -1.0f;
				}
			}
		}

		{
			const float minimum = rect.y;
			const float maximum = rect.y + rect.h;

			if (std::fabs(deltaY) <= 1e-6f) {
				if (start.y <= minimum || start.y >= maximum) {
					return -1.0f;
				}
			}
			else {
				float first = (minimum - start.y) / deltaY;
				float second = (maximum - start.y) / deltaY;
				if (first > second) {
					std::swap(first, second);
				}
				enter = std::max(enter, first);
				exit = std::min(exit, second);
				if (enter > exit) {
					return -1.0f;
				}
			}
		}

		if (exit < 0.0f || enter > 1.0f) {
			return -1.0f;
		}

		return enter < 0.0f ? 0.0f : enter;
	}
}
