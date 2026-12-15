#include "core/RogueliteBossEncounter.h"
#include "core/LineOfSight.h"
#include "core/SpawnPlacement.h"
#include "core/WaveDifficulty.h"
#include <cstdint>
#include <utility>

namespace neon {
namespace {
Vec2 middle(Rect r) { return {r.x + r.w / 2.0f, r.y + r.h / 2.0f}; }
double distance(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
constexpr double epsilon = 1e-9;
}
bool bossEncounterEnabled(const GameplayConfig& c) noexcept {
    return rogueliteContentVersionIsExtended(c.ruleset, c.rogueliteContentVersion) && c.maximumWaves == 10;
}
int bastionHealth(const GameplayConfig& c) noexcept {
    // Saturate malformed/custom extreme configurations rather than overflowing
    // or creating a dead, unkillable Emerging entity. Defaults remain 840.
    const auto base = std::max<std::int64_t>(1, static_cast<std::int64_t>(c.enemyHealth) * 20);
    return static_cast<int>(std::min<std::int64_t>(base + (base * 4 + 5) / 10,
                                                std::numeric_limits<int>::max()));
}
bool bossRageThreshold(int hp, int maximum) noexcept {
    return hp > 0 && maximum > 0 &&
        static_cast<std::int64_t>(hp) * BossTuning::rageDenominator <=
        static_cast<std::int64_t>(maximum) * BossTuning::rageNumerator;
}
bool bossRingContact(Vec2 c, float inner, float outer, Rect box, const std::vector<Obstacle>& obstacles) {
    if (!std::isfinite(c.x) || !std::isfinite(c.y) || !sweepRectIsValid(box) ||
        !std::isfinite(inner) || !std::isfinite(outer) || outer <= inner) return false;
    // Nova cover is defined by obstacle INTERIORS. The existing generic LoS
    // helper treats boundary touches as blocked and must stay unchanged.
    for (const auto& obstacle : obstacles) {
        const Rect r = obstacle.bounds();
        if (segmentOpenBoxContact(c, middle(box), middle(r), r.w / 2.0, r.h / 2.0) >= 0) return false;
    }
    const double dx = std::max({static_cast<double>(box.x) - c.x, 0.0, c.x - static_cast<double>(box.x + box.w)});
    const double dy = std::max({static_cast<double>(box.y) - c.y, 0.0, c.y - static_cast<double>(box.y + box.h)});
    const double near = std::hypot(dx, dy);
    const double far = std::hypot(std::max(std::fabs(box.x - c.x), std::fabs(box.x + box.w - c.x)),
                                  std::max(std::fabs(box.y - c.y), std::fabs(box.y + box.h - c.y)));
    return near < outer && far > inner;
}
void RogueliteBossEncounter::reset() { *this = RogueliteBossEncounter{}; }
bool RogueliteBossEncounter::started() const noexcept { return state_.phase != BossEncounterPhase::Inactive; }
void RogueliteBossEncounter::emit(GameEventType type, int value, EntityId id, Vec2 p) {
    GameEvent e{}; e.type = type; e.value = value; e.position = p;
    if (id != invalidEntityId) { e.sourceKind = GameEntityKind::Enemy; e.sourceId = id; }
    events_.push_back(e);
}
bool RogueliteBossEncounter::placement(Rect& out, float size, Vec2 preferred, bool boss,
    const Rect& world, Rect player, const std::vector<Obstacle>& obstacles,
    const std::vector<Enemy>& enemies, int excludedKey) const {
    if (!sweepRectIsValid(world) || !std::isfinite(size) || size <= 0.0f || size > world.w || size > world.h) return false;
    std::vector<Vec2> candidates;
    if (!boss) {
        for (float radius : {90.0f, 130.0f, 170.0f}) for (int i = 0; i < 12; ++i) {
            const double angle = i * 6.283185307179586 / 12;
            candidates.push_back({preferred.x + radius * static_cast<float>(std::cos(angle)) - size / 2,
                                  preferred.y + radius * static_cast<float>(std::sin(angle)) - size / 2});
        }
    } else {
        for (float y = world.y; y + size <= world.y + world.h && candidates.size() < 16000; y += 40.0f)
            for (float x = world.x; x + size <= world.x + world.w && candidates.size() < 16000; x += 40.0f)
                candidates.push_back({x, y});
        const Vec2 pc = middle(player);
        std::stable_sort(candidates.begin(), candidates.end(), [&](Vec2 a, Vec2 b) {
            return distance({a.x + size / 2, a.y + size / 2}, pc) > distance({b.x + size / 2, b.y + size / 2}, pc);
        });
    }
    for (Vec2 p : candidates) {
        const Rect candidate{p.x, p.y, size, size};
        if (!isSpawnAreaValid(candidate, world, player, obstacles, enemies, 96.0f)) continue;
        bool occupied = false;
        for (const auto& member : members_) if (member.key != excludedKey && member.placed &&
            member.end == BossMemberEnd::Pending && intersects(candidate, member.bounds)) occupied = true;
        if (!occupied) { out = candidate; return true; }
    }
    return false;
}
void RogueliteBossEncounter::begin(const Rect& world, Rect player, const std::vector<Obstacle>& obstacles,
                                      const std::vector<Enemy>& enemies, const GameplayConfig& config) {
    if (started() || !bossEncounterEnabled(config)) return;
    state_.phase = BossEncounterPhase::Marker; state_.maximumHealth = bastionHealth(config);
    elapsed_ = 0.0;
    markerPlaced_ = placement(state_.marker, BossTuning::body, {}, true, world, player, obstacles, enemies);
    emit(GameEventType::BossEncounterStarted);
}
void RogueliteBossEncounter::allocate(bool rage) {
    const int count = rage ? 9 : 3;
    const int batch = rage ? 20 : normalAllocated_ / 3;
    for (int i = 0; i < count; ++i) {
        BossMarker member{}; member.key = batch * 10 + i; member.rage = rage;
        member.kind = i < (rage ? 6 : 2) ? EnemyKind::Chaser : EnemyKind::Shooter;
        members_.push_back(member);
    }
    state_.allocated += count;
    if (!rage) normalAllocated_ += count;
}
void RogueliteBossEncounter::cancel(BossMemberEnd reason) {
    for (auto& member : members_) if (member.end == BossMemberEnd::Pending) {
        member.end = reason;
        if (reason == BossMemberEnd::CancelledRage) ++state_.cancelledRage;
        else if (reason == BossMemberEnd::CancelledDeath) ++state_.cancelledDeath;
        else ++state_.cancelledAbandon;
        if (reason != BossMemberEnd::CancelledAbandon) emit(GameEventType::BossMinionCancelled, member.key);
    }
}
double RogueliteBossEncounter::windupDuration() const { return windup_; }
void RogueliteBossEncounter::recover(double duration) {
    recovery_ = duration; attackElapsed_ = 0; state_.attack = BossAttackPhase::Recover;
}
// Ends the current action without a recovery pause (rage pacing). The next
// action can be chosen on the following Playing step; no recursion here.
void RogueliteBossEncounter::toStalk() {
    recovery_ = 0; attackElapsed_ = 0; obstructedRecovery_ = false; state_.attack = BossAttackPhase::Stalk;
}
void RogueliteBossEncounter::advanceActor(Enemy& boss, float dt, Rect player, Rect hitbox,
                                            const Rect& world, const std::vector<Obstacle>& obstacles) {
    state_.health = boss.health();
    if (state_.phase != BossEncounterPhase::Active || !boss.isAlive() || !std::isfinite(dt) || dt <= 0) return;
    callReady_ = std::max(0.0, callReady_ - dt);
    attackElapsed_ += dt;
    const Vec2 pc = middle(player), bc = boss.center();
    if (state_.attack == BossAttackPhase::Stalk) {
        // Rage removes the attack-free Stalk interval; with nothing eligible the
        // Boss keeps its ordinary legal chase below.
        const double stalk = state_.enraged ? 0.0 : BossTuning::stalkNormal;
        if (attackElapsed_ + epsilon < stalk) { boss.update(pc, dt, world, obstacles); return; }
        const double d = distance(pc, bc);
        std::vector<int> choices;
        int pending = 0;
        for (const auto& m : members_) if (m.end == BossMemberEnd::Pending) ++pending;
        if (!state_.rageTriggered && callReady_ <= 0 && normalAllocated_ < 60) {
            if (state_.liveMinions + pending + 3 <= 15) choices.push_back(2);
            else ++state_.summonsDeferred;
        }
        if (d <= 220.0) {
            if (state_.projectiles.size() + static_cast<std::size_t>(state_.reservedBullets + 12) <= 48) choices.push_back(1);
            else ++state_.volleyDeferred;
        }
        if (d > 180.0 && d <= 340.0 && hasLineOfSight(bc, pc, obstacles)) choices.push_back(0);
        if (choices.empty()) { boss.update(pc, dt, world, obstacles); return; }
        int chosen = choices.front();
        if (repeats_ >= 2 && chosen == lastAction_) for (int other : choices) if (other != chosen) { chosen = other; break; }
        repeats_ = chosen == lastAction_ ? repeats_ + 1 : 1; lastAction_ = chosen;
        state_.origin = bc; state_.obstructed = false; state_.travelled = 0; spent_ = false;
        state_.ringRadius = state_.previousRingRadius = 0;
        if (d > 1e-6) state_.direction = {static_cast<float>((pc.x - bc.x) / d), static_cast<float>((pc.y - bc.y) / d)};
        attackElapsed_ = 0;
        if (chosen == 2) {
            summonCenter_ = bc; allocate(false); state_.attack = BossAttackPhase::CallWindup;
            windup_ = BossTuning::callWindup;
        }
        else if (chosen == 1) {
            state_.attack = BossAttackPhase::NovaWindup; state_.reservedBullets = 12;
            windup_ = state_.enraged ? BossTuning::novaWindupRage : BossTuning::novaWindupNormal;
            state_.ringRadius = state_.previousRingRadius = 0;
        } else {
            state_.attack = BossAttackPhase::RamWindup;
            windup_ = state_.enraged ? BossTuning::ramWindupRage : BossTuning::ramWindupNormal;
            const auto plan = planSweep(boss.bounds(), state_.direction, 360, world, obstacles);
            state_.predictedDistance = static_cast<float>(plan.committed);
        }
        return;
    }
    if (state_.attack == BossAttackPhase::Recover) {
        if (attackElapsed_ + epsilon < recovery_) return;
        if (callRecover_) { callReady_ = BossTuning::callCooldown; callRecover_ = false; }
        toStalk();
        return;
    }
    if (state_.attack == BossAttackPhase::RamWindup || state_.attack == BossAttackPhase::NovaWindup ||
        state_.attack == BossAttackPhase::CallWindup) {
        if (attackElapsed_ + epsilon < windupDuration()) return;
        attackElapsed_ = 0;
        if (state_.attack == BossAttackPhase::RamWindup) { state_.attack = BossAttackPhase::Ram; dashElapsed_ = 0; }
        else if (state_.attack == BossAttackPhase::CallWindup) { callRecover_ = true; recover(BossTuning::callRecovery); }
        else {
            // Release: the ring and the volley originate at the actual Boss
            // centre of this step. The Boss stood still through the windup, so
            // this equals the previewed origin; it then stays fixed for this
            // Nova even though the Boss moves during the expansion.
            state_.attack = BossAttackPhase::Nova; state_.ringOrigin = bc;
            state_.ringRadius = state_.previousRingRadius = BossTuning::ringStart;
            pendingVolley_ = true;
            if (bossRingContact(state_.ringOrigin, BossTuning::ringStart - BossTuning::ringWidth,
                                BossTuning::ringStart, hitbox, obstacles)) {
                spent_ = true; attempts_.push_back({boss.id(), GameEntityKind::Enemy, BossTuning::ringDamage, false, pc});
            }
        }
        return;
    }
    if (state_.attack == BossAttackPhase::Ram) {
        const double effective = std::min(static_cast<double>(dt), std::max(0.0, 0.6 - dashElapsed_));
        const float request = static_cast<float>(std::min(effective * 600, std::max(0.0, 360.0 - state_.travelled)));
        const auto move = boss.sweepMove(state_.direction, request, world, obstacles);
        const Rect bh = boss.hitbox();
        if (!spent_ && segmentOpenBoxContact(move.startCenter, move.endCenter, middle(hitbox),
            (bh.w + hitbox.w) / 2.0, (bh.h + hitbox.h) / 2.0) >= 0) {
            spent_ = true; attempts_.push_back({boss.id(), GameEntityKind::Enemy, 24, false, pc});
        }
        state_.travelled += move.committedDistance; dashElapsed_ += effective;
        if (move.obstructed || move.rejected || state_.travelled + 1e-6 >= 360 || dashElapsed_ + epsilon >= 0.6) {
            state_.obstructed = move.obstructed || move.rejected;
            if (state_.obstructed) {
                // Counted from this obstruction step.
                recover(state_.enraged ? BossTuning::ramObstructedRecoveryRage : BossTuning::ramObstructedRecoveryNormal);
                obstructedRecovery_ = true;
            }
            else if (state_.enraged) toStalk();
            else recover(BossTuning::ramRecoveryNormal);
        }
        return;
    }
    if (state_.attack == BossAttackPhase::Nova) {
        // Time-based swept band around the immutable release origin; the final
        // step clamps exactly to ringEnd and discards the unused time.
        const bool finished = attackElapsed_ + epsilon >= BossTuning::ringDuration;
        state_.previousRingRadius = state_.ringRadius;
        state_.ringRadius = finished ? BossTuning::ringEnd : std::min(BossTuning::ringEnd,
            BossTuning::ringStart + static_cast<float>(static_cast<double>(BossTuning::ringSpeed) * attackElapsed_));
        if (!spent_ && bossRingContact(state_.ringOrigin, state_.previousRingRadius - BossTuning::ringWidth,
                                       state_.ringRadius, hitbox, obstacles)) {
            spent_ = true; attempts_.push_back({boss.id(), GameEntityKind::Enemy, BossTuning::ringDamage, false, pc});
        }
        // Ordinary stalk movement continues while the ring expands; no other
        // action can start until this Nova has finished and recovered.
        boss.update(pc, dt, world, obstacles);
        // The final radii stay readable in the snapshot; the band is drawn only
        // while the attack is Nova and is cleared when the next action starts.
        if (finished) { if (state_.enraged) toStalk(); else recover(BossTuning::novaRecoveryNormal); }
    }
}
void RogueliteBossEncounter::advanceBullets(float dt, const Rect& world, const std::vector<Obstacle>& obstacles, Rect hitbox) {
    state_.impacts.clear();
    for (auto& p : state_.projectiles) {
        const auto result = advanceRicochet(p, dt, world, obstacles, hitbox);
        if (result.invalidStart) ++state_.invalidBullets;
        if (result.segmentLimit) ++state_.segmentLimit;
        for (int i = 0; i < result.wallContacts; ++i)
            state_.impacts.push_back(result.wallPositions[static_cast<std::size_t>(i)]);
        if (result.playerContact) attempts_.push_back({p.id, GameEntityKind::Projectile, 12, true, result.contact});
    }
    state_.projectiles.erase(std::remove_if(state_.projectiles.begin(), state_.projectiles.end(),
        [](const BossProjectile& p) { return p.consumed; }), state_.projectiles.end());
    if (!state_.impacts.empty()) ++state_.impactSerial;
}
void RogueliteBossEncounter::checkRage(const Enemy* boss) {
    if (!boss || !boss->isAlive()) return;
    state_.health = boss->health();
    if (state_.rageTriggered || !bossRageThreshold(boss->health(), state_.maximumHealth)) return;
    // Rage starts immediately: no Roar/Rally stop. Pending normal summons are
    // cancelled, the single 6 + 3 batch is allocated and warns on its own while
    // the Boss keeps acting. A committed Ram/Nova windup keeps its duration and
    // a running Ram/Nova finishes its motion; the rage recovery rules apply at
    // its end. An ordinary Call windup is interrupted; a running recovery loses
    // its remaining wait, except that an obstructed Ram keeps 0.30 s in total
    // from its obstruction step.
    state_.rageTriggered = true; state_.enraged = true;
    cancel(BossMemberEnd::CancelledRage); allocate(true); summonCenter_ = boss->center();
    emit(GameEventType::BossRageTriggered, 9, boss->id(), boss->center());
    callRecover_ = false;
    if (state_.attack == BossAttackPhase::CallWindup) toStalk();
    else if (state_.attack == BossAttackPhase::Recover) {
        // A cancelled recovery ends here, so the next actor step can already
        // select an action; nothing is chosen or executed inside checkRage.
        // An obstructed Ram keeps only the unexpired part of its 0.30 s
        // deadline, measured from the obstruction step (attackElapsed_).
        if (obstructedRecovery_) {
            recovery_ = std::min(recovery_, BossTuning::ramObstructedRecoveryRage);
            if (attackElapsed_ + epsilon >= recovery_) toStalk();
        }
        else toStalk();
    }
}
void RogueliteBossEncounter::bossDied() {
    if (!started() || state_.phase == BossEncounterPhase::Defeated || state_.phase == BossEncounterPhase::Completed) return;
    state_.health = 0; state_.phase = BossEncounterPhase::Defeated;
    pendingVolley_ = false; state_.reservedBullets = 0; state_.projectiles.clear(); state_.impacts.clear();
    state_.ringRadius = state_.previousRingRadius = 0; cancel(BossMemberEnd::CancelledDeath);
}
void RogueliteBossEncounter::abandon() {
    if (!started()) return;
    cancel(BossMemberEnd::CancelledAbandon); pendingVolley_ = false;
    state_.reservedBullets = 0; state_.projectiles.clear(); state_.impacts.clear(); state_.ringRadius = 0;
    state_.phase = BossEncounterPhase::Abandoned; attempts_.clear();
}
void RogueliteBossEncounter::commitVolley(EntityId& nextId) {
    if (!pendingVolley_ || state_.phase == BossEncounterPhase::Defeated || state_.phase == BossEncounterPhase::Abandoned) return;
    constexpr double pi = 3.141592653589793;
    for (int i = 0; i < 12; ++i) {
        const double angle = (state_.novaIndex % 2 ? pi / 12 : 0.0) + i * pi / 6;
        BossProjectile p{}; p.id = nextId++; p.owner = state_.bossId; p.novaIndex = state_.novaIndex;
        p.center = state_.ringOrigin; p.direction = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
        state_.projectiles.push_back(p);
        GameEvent e{}; e.type = GameEventType::EnemyShot; e.sourceKind = GameEntityKind::Enemy; e.sourceId = state_.bossId;
        e.targetKind = GameEntityKind::Projectile; e.targetId = p.id; e.value = state_.novaIndex; e.position = p.center;
        events_.push_back(e);
    }
    ++state_.novaIndex; pendingVolley_ = false; state_.reservedBullets = 0;
}
void RogueliteBossEncounter::advanceSafe(float dt, const Rect& world, Rect player,
    const std::vector<Obstacle>& obstacles, const std::vector<Enemy>& enemies, const GameplayConfig& config,
    const std::function<EntityId(const BossSpawnRequest&)>& spawn) {
    if (!std::isfinite(dt) || dt <= 0 || !started()) return;
    state_.liveMinions = static_cast<int>(std::count_if(enemies.begin(), enemies.end(),
        [](const Enemy& e) { return e.isAlive() && e.kind() != EnemyKind::Boss; }));
    if (state_.phase == BossEncounterPhase::Marker) {
        elapsed_ += dt;
        const double duration = state_.placementRelocations ? 1.0 : 1.5;
        if (elapsed_ + epsilon < duration) return;
        if (markerPlaced_ && isSpawnAreaValid(state_.marker, world, player, obstacles, enemies, 96)) {
            state_.bossId = spawn({0, state_.marker, EnemyKind::Boss, true});
            state_.health = state_.maximumHealth; state_.phase = BossEncounterPhase::Emerging; elapsed_ = 0;
            emit(GameEventType::BossSpawned, 0, state_.bossId, middle(state_.marker)); return;
        }
        if (state_.placementRelocations == 3) {
            state_.phase = BossEncounterPhase::Fault; emit(GameEventType::BossPlacementFailed); return;
        }
        ++state_.placementRelocations; elapsed_ = 0;
        markerPlaced_ = placement(state_.marker, BossTuning::body, {}, true, world, player, obstacles, enemies); return;
    }
    if (state_.phase == BossEncounterPhase::Emerging) {
        elapsed_ += dt;
        if (elapsed_ + epsilon < 1.0) return;
        elapsed_ = 0;
        // Rage crossed during Emerging changes pacing only; emergence keeps its
        // full no-attack time and there is no Roar/Rally stop.
        state_.phase = BossEncounterPhase::Active;
        state_.attack = BossAttackPhase::Stalk; attackElapsed_ = 0; return;
    }
    if (state_.phase != BossEncounterPhase::Active) return;
    // Summon markers advance here, independently of the Boss action: the rage
    // batch keeps its full 1.2 s ground warning while the Boss moves and attacks.
    for (auto& m : members_) if (m.end == BossMemberEnd::Pending) {
        if (m.rage && !state_.enraged) continue;
        if (!m.rage && state_.attack == BossAttackPhase::CallWindup) continue;
        if (!m.warningStarted) {
            m.warningStarted = true; m.elapsed = 0;
            m.placed = placement(m.bounds, config.enemySize, summonCenter_, false,
                                 world, player, obstacles, enemies, m.key);
            continue;
        }
        m.elapsed += dt;
        const double warning = m.rage ? 1.2 : 1.0;
        if (m.elapsed + epsilon < warning) continue;
        bool legal = m.placed && isSpawnAreaValid(m.bounds, world, player, obstacles, enemies, 96);
        for (const auto& other : members_) if (other.key != m.key && other.end == BossMemberEnd::Pending &&
            other.placed && intersects(m.bounds, other.bounds)) legal = false;
        if (legal) {
            const EntityId id = spawn({m.key, m.bounds, m.kind, false});
            m.end = BossMemberEnd::Spawned; ++state_.spawned;
            ++state_.liveMinions;
            emit(GameEventType::BossMinionSpawned, m.key, id, middle(m.bounds));
        } else if (m.warnings >= (m.rage ? 5 : 3)) {
            m.end = BossMemberEnd::Forfeited; ++state_.forfeited; state_.degraded = true;
            emit(GameEventType::BossMinionForfeited, m.key, invalidEntityId, middle(m.bounds));
        } else {
            ++m.warnings; m.elapsed = 0;
            m.placed = placement(m.bounds, config.enemySize, summonCenter_, false, world, player, obstacles, enemies, m.key);
        }
    }
}
bool RogueliteBossEncounter::completeIfReady(int living) {
    if (state_.phase != BossEncounterPhase::Defeated || living != 0) return false;
    for (const auto& m : members_) if (m.end == BossMemberEnd::Pending) return false;
    if (!state_.projectiles.empty() || state_.reservedBullets) return false;
    state_.phase = BossEncounterPhase::Completed; emit(GameEventType::BossEncounterCompleted); return true;
}
void RogueliteBossEncounter::countOrdinarySkip() { if (started()) ++state_.ordinaryProjectileCapSkips; }
BossEncounterSnapshot RogueliteBossEncounter::snapshot() const {
    BossEncounterSnapshot out = state_;
    for (const auto& m : members_) if (m.end == BossMemberEnd::Pending) { ++out.pending; if (m.placed) out.markers.push_back(m); }
    if (state_.phase == BossEncounterPhase::Marker) out.progress = static_cast<float>(std::min(1.0, elapsed_ / (state_.placementRelocations ? 1.0 : 1.5)));
    else if (state_.phase == BossEncounterPhase::Emerging) out.progress = static_cast<float>(std::min(1.0, elapsed_));
    else if (state_.attack == BossAttackPhase::RamWindup || state_.attack == BossAttackPhase::NovaWindup || state_.attack == BossAttackPhase::CallWindup)
        out.progress = static_cast<float>(std::min(1.0, attackElapsed_ / windupDuration()));
    else out.progress = 0;
    return out;
}
std::vector<BossDamageAttempt> RogueliteBossEncounter::takeAttempts() { std::vector<BossDamageAttempt> out; out.swap(attempts_); return out; }
std::vector<GameEvent> RogueliteBossEncounter::takeEvents() { std::vector<GameEvent> out; out.swap(events_); return out; }
} // namespace neon
