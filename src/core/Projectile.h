#pragma once

#include <cstddef>
#include <vector>

#include "core/Types.h"
#include "core/ProjectileFaction.h"
#include "core/EntityId.h"

namespace neon {
	class Projectile {
	public:
		// `damage` keeps its original meaning: the integer damage the legacy
		// path applies. `baseDamage` carries the unrounded derived damage the
		// roguelite path needs so core multipliers are never applied to an
		// already rounded value. It defaults to the integer damage, so every
		// existing caller keeps its exact behaviour.
		Projectile(
			Vec2 position,
			Vec2 direction,
			float size,
			float speed,
			ProjectileFaction faction,
			int damage,
			float lifetime,
			EntityId id = invalidEntityId,
			float baseDamage = -1.0f)
			: id_(id),
			position_(position),
			previousPosition_(position),
			direction_(direction),
			size_(size),
			speed_(speed),
			faction_(faction),
			damage_(
				damage > 0
				? damage
				: 0),
			baseDamage_(
				baseDamage >= 0.0f
				? baseDamage
				: static_cast<float>(damage > 0 ? damage : 0)),
			remainingLifetime_(lifetime),
			consumed_(lifetime <= 0.0f) {
		}

		void update(float dt) {
			if (consumed_ || dt <= 0.0f) {
				return;
			}

			// The previous position is kept so the roguelite sweep can test the
			// whole path travelled this step instead of a single sample.
			previousPosition_ = position_;

			position_.x += direction_.x * speed_ * dt;
			position_.y += direction_.y * speed_ * dt;

			remainingLifetime_ -= dt;

			if (remainingLifetime_ <= 0.0f) {
				consumed_ = true;
			}
		}

		bool isOutside(const Rect& worldBounds) const {
			return
				position_.x < worldBounds.x - size_ ||
				position_.x > worldBounds.x + worldBounds.w ||
				position_.y < worldBounds.y - size_ ||
				position_.y > worldBounds.y + worldBounds.h;
		}

		Rect bounds() const {
			return Rect{ position_.x, position_.y, size_, size_ };
		}

		void consume() {
			consumed_ = true;
		}

		bool isConsumed() const {
			return consumed_;
		}

		ProjectileFaction faction() const {
			return faction_;
		}

		int damage() const {
			return damage_;
		}

		// Unrounded damage derived from the base configuration and the current
		// build. Core multipliers are applied to this value.
		float baseDamage() const {
			return baseDamage_;
		}

		float size() const {
			return size_;
		}

		Vec2 center() const {
			return Vec2{
				position_.x + size_ * 0.5f,
				position_.y + size_ * 0.5f
			};
		}

		// Read-only flight direction for presentation; never derived from aim.
		Vec2 direction() const {
			return direction_;
		}

		// Where this projectile stood before the current update. Equal to the
		// current position until the first update runs.
		Vec2 previousCenter() const {
			return Vec2{
				previousPosition_.x + size_ * 0.5f,
				previousPosition_.y + size_ * 0.5f
			};
		}

		// A projectile may only damage a given enemy once, even when it keeps
		// overlapping it across several frames or re-enters it after piercing.
		bool hasHit(EntityId enemyId) const {
			for (const EntityId recorded : hitEnemies_) {
				if (recorded == enemyId) {
					return true;
				}
			}
			return false;
		}

		void recordHit(EntityId enemyId) {
			if (!hasHit(enemyId)) {
				hitEnemies_.push_back(enemyId);
			}
		}

		std::size_t hitCount() const {
			return hitEnemies_.size();
		}

		EntityId id() const {
			return id_;
		}

	private:
		Vec2 position_;
		Vec2 previousPosition_;
		Vec2 direction_;
		float size_;
		float speed_;
		ProjectileFaction faction_;
		int damage_;
		float baseDamage_;
		float remainingLifetime_;
		bool consumed_ = false;
		EntityId id_;
		std::vector<EntityId> hitEnemies_{};
	};
}
