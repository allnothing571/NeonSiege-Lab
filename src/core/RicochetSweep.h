#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>
#include "core/Collision.h"
#include "core/EntityId.h"
#include "core/SweptAabb.h"

namespace neon {
struct BossProjectile {
    EntityId id = invalidEntityId;
    EntityId owner = invalidEntityId;
    int novaIndex = 0;
    Vec2 center{};
    Vec2 direction{1.0f, 0.0f};
    int reflections = 0;
    Vec2 lastReflection{};
    double age = 0.0;
    bool consumed = false;
    static constexpr float size = 12.0f;
    static constexpr float speed = 200.0f;
    static constexpr double lifetime = 6.0;
    Rect bounds() const { return {center.x - 6.0f, center.y - 6.0f, 12.0f, 12.0f}; }
};

struct RicochetWall {
    double distance = std::numeric_limits<double>::infinity();
    bool x = false;
    bool y = false;
};
struct RicochetResult {
    bool playerContact = false;
    bool invalidStart = false;
    bool segmentLimit = false;
    Vec2 contact{};
    int segments = 0;
    std::array<Vec2,4> wallPositions{};
    int wallContacts = 0;
};

// Distances, including the simultaneous-contact tolerance, are pixels along
// a unit ray. This helper does not change the accepted Lancer sweep contract.
inline RicochetWall ricochetWall(Vec2 p, Vec2 d, const Rect& world,
                                const std::vector<Obstacle>& obstacles) {
    constexpr double epsilon = 1e-6;
    RicochetWall result;
    const auto include = [&](double entry, bool x, bool y) {
        if (!std::isfinite(entry) || entry < 0.0) return;
        if (entry < result.distance - epsilon) result = {entry, x, y};
        else if (std::fabs(entry - result.distance) <= epsilon) {
            result.distance = std::min(result.distance, entry);
            result.x = result.x || x; result.y = result.y || y;
        }
    };
    if (d.x > 1e-12f) include((world.x + world.w - 6.0 - p.x) / d.x, true, false);
    if (d.x < -1e-12f) include((world.x + 6.0 - p.x) / d.x, true, false);
    if (d.y > 1e-12f) include((world.y + world.h - 6.0 - p.y) / d.y, false, true);
    if (d.y < -1e-12f) include((world.y + 6.0 - p.y) / d.y, false, true);
    for (const auto& obstacle : obstacles) {
        const Rect r = obstacle.bounds();
        const double lo[2]{r.x - 6.0, r.y - 6.0};
        const double hi[2]{r.x + r.w + 6.0, r.y + r.h + 6.0};
        const double origin[2]{p.x, p.y}, delta[2]{d.x, d.y};
        double entries[2]{-std::numeric_limits<double>::infinity(),
                          -std::numeric_limits<double>::infinity()};
        double enter = -std::numeric_limits<double>::infinity();
        double exit = std::numeric_limits<double>::infinity();
        bool valid = true;
        for (int axis = 0; axis < 2; ++axis) {
            if (std::fabs(delta[axis]) <= 1e-12) {
                if (!(origin[axis] > lo[axis] && origin[axis] < hi[axis])) valid = false;
            } else {
                double a = (lo[axis] - origin[axis]) / delta[axis];
                double b = (hi[axis] - origin[axis]) / delta[axis];
                if (a > b) std::swap(a, b);
                entries[axis] = a; enter = std::max(enter, a); exit = std::min(exit, b);
            }
        }
        if (valid && enter < exit && exit > 0.0) {
            include(std::max(0.0, enter), std::fabs(entries[0] - enter) <= epsilon,
                    std::fabs(entries[1] - enter) <= epsilon);
        }
    }
    return result;
}

inline bool ricochetPositionLegal(const BossProjectile& bullet, const Rect& world,
                                 const std::vector<Obstacle>& obstacles) {
    const Rect b = bullet.bounds();
    if (!sweepRectIsValid(world) || !sweepRectIsValid(b) ||
        !sweepDirectionIsValid(bullet.direction) ||
        b.x < world.x || b.y < world.y || b.x + b.w > world.x + world.w ||
        b.y + b.h > world.y + world.h) return false;
    for (const auto& obstacle : obstacles)
        if (!sweepRectIsValid(obstacle.bounds()) || intersects(b, obstacle.bounds())) return false;
    return true;
}

inline RicochetResult advanceRicochet(BossProjectile& bullet, float dt, const Rect& world,
                                      const std::vector<Obstacle>& obstacles, Rect playerHitbox) {
    RicochetResult result;
    if (bullet.consumed || !std::isfinite(dt) || dt <= 0.0f) return result;
    if (!std::isfinite(bullet.age) || bullet.age < 0.0 ||
        !ricochetPositionLegal(bullet, world, obstacles)) {
        bullet.consumed = true; result.invalidStart = true; return result;
    }
    if (bullet.age + 1e-9 >= BossProjectile::lifetime) {
        bullet.consumed = true; return result;
    }
    const double tau = std::min(static_cast<double>(dt), BossProjectile::lifetime - bullet.age);
    double remaining = BossProjectile::speed * tau;
    const Vec2 playerCenter{playerHitbox.x + playerHitbox.w / 2.0f,
                            playerHitbox.y + playerHitbox.h / 2.0f};
    while (!bullet.consumed) {
        if (++result.segments > 6) {
            result.segmentLimit = true; bullet.consumed = true; break;
        }
        const RicochetWall wall = ricochetWall(bullet.center, bullet.direction, world, obstacles);
        const bool obstructed = wall.distance <= remaining;
        const double committed = obstructed ? std::max(0.0, wall.distance - 0.01) : remaining;
        const Vec2 end{bullet.center.x + static_cast<float>(committed * bullet.direction.x),
                       bullet.center.y + static_cast<float>(committed * bullet.direction.y)};
        BossProjectile candidate = bullet;
        candidate.center = end;
        if (!ricochetPositionLegal(candidate, world, obstacles)) {
            bullet.consumed = true; result.invalidStart = true; break;
        }
        // Includes strict initial overlap even when committed == 0.
        const double hit = segmentOpenBoxContact(bullet.center, end, playerCenter,
                                                 playerHitbox.w / 2.0 + 6.0,
                                                 playerHitbox.h / 2.0 + 6.0);
        if (hit >= 0.0) {
            bullet.center = {bullet.center.x + static_cast<float>(hit * bullet.direction.x),
                             bullet.center.y + static_cast<float>(hit * bullet.direction.y)};
            result.playerContact = true; result.contact = bullet.center;
            bullet.consumed = true; break;
        }
        bullet.center = end;
        if (!ricochetPositionLegal(bullet, world, obstacles)) {
            bullet.consumed = true; result.invalidStart = true; break;
        }
        remaining = std::max(0.0, remaining - committed);
        if (!obstructed) break;
        if (result.wallContacts < 4) result.wallPositions[static_cast<std::size_t>(result.wallContacts++)] = bullet.center;
        if (bullet.reflections == 3) { bullet.consumed = true; break; }
        ++bullet.reflections;
        bullet.lastReflection = bullet.center;
        if (wall.x) bullet.direction.x = -bullet.direction.x;
        if (wall.y) bullet.direction.y = -bullet.direction.y;
        if (!wall.x && !wall.y) { bullet.consumed = true; result.invalidStart = true; break; }
        if (remaining <= 1e-9) break;
    }
    // Sweep the final partial-lifetime segment before expiry, never after it.
    bullet.age += tau;
    if (bullet.age + 1e-9 >= BossProjectile::lifetime) bullet.consumed = true;
    return result;
}
} // namespace neon
