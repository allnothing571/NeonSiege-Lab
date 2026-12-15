#pragma once

#include <functional>
#include <vector>
#include "core/Enemy.h"
#include "core/GameEvent.h"
#include "core/GameplayConfig.h"
#include "core/RicochetSweep.h"

namespace neon {
// Roar and Rally are kept for enum stability; the rage-pacing revision no
// longer enters them.
enum class BossEncounterPhase { Inactive, Marker, Emerging, Active, Roar, Rally,
                                Defeated, Completed, Fault, Abandoned };
enum class BossAttackPhase { Stalk, RamWindup, Ram, NovaWindup, Nova, CallWindup, Recover };
enum class BossMemberEnd { Pending, Spawned, CancelledRage, CancelledDeath, CancelledAbandon, Forfeited };
struct BossTuning {
    // Actual body and collision size (hitbox = 60 % of it at the default inset).
    static constexpr float body = 72.0f, stalkSpeed = 55.0f;
    static constexpr float ramDistance = 360.0f, ramSpeed = 600.0f;
    // Nova band: a 28 px band whose outer edge grows from ringStart to ringEnd.
    static constexpr float ringStart = 32.0f, ringEnd = 1200.0f, ringSpeed = 950.0f, ringWidth = 28.0f;
    static constexpr int ringDamage = 19;
    // Expansion time in seconds of Playing time: (1200 - 32) / 950 ~ 1.229474 s.
    static constexpr double ringDuration =
        (static_cast<double>(ringEnd) - static_cast<double>(ringStart)) / static_cast<double>(ringSpeed);
    // Rage: once, when the living Boss first reaches <= 40 % of its actual
    // maximum health (health * 10 <= maximum * 4, in 64-bit arithmetic).
    static constexpr int rageNumerator = 4, rageDenominator = 10;
    // Normal-mode action timings (seconds of Playing time), unchanged.
    static constexpr double stalkNormal = 1.2, ramWindupNormal = 0.9, novaWindupNormal = 1.2;
    static constexpr double callWindup = 0.8, callRecovery = 0.8, callCooldown = 9.0;
    static constexpr double ramRecoveryNormal = 1.4, ramObstructedRecoveryNormal = 2.4, novaRecoveryNormal = 1.3;
    // Rage pacing: only these pauses remain. No Stalk interval, no
    // unobstructed Ram recovery, no Nova recovery, no Roar/Rally stop.
    static constexpr double ramWindupRage = 0.75, novaWindupRage = 1.0, ramObstructedRecoveryRage = 0.30;
    static constexpr int minionCap = 24, normalLiveCap = 15, normalBudget = 60, rageBudget = 9;
    static constexpr int bulletCap = 48, volley = 12;
};
struct BossMarker {
    int key = 0;
    EnemyKind kind = EnemyKind::Chaser;
    Rect bounds{};
    double elapsed = 0.0;
    int warnings = 1;
    bool rage = false, placed = false, warningStarted = false;
    BossMemberEnd end = BossMemberEnd::Pending;
};
struct BossDamageAttempt {
    EntityId source = invalidEntityId;
    GameEntityKind sourceKind = GameEntityKind::Enemy;
    int damage = 0;
    bool projectileHit = false;
    Vec2 position{};
};
struct BossSpawnRequest { int key = 0; Rect bounds{}; EnemyKind kind = EnemyKind::Chaser; bool boss = false; };
struct BossEncounterSnapshot {
    BossEncounterPhase phase = BossEncounterPhase::Inactive;
    BossAttackPhase attack = BossAttackPhase::Stalk;
    EntityId bossId = invalidEntityId;
    Rect marker{};
    float progress = 0.0f;
    int health = 0, maximumHealth = 0;
    bool enraged = false, rageTriggered = false, obstructed = false, degraded = false;
    // origin: Boss centre when the current action was chosen (Ram lane start,
    // Nova windup preview). ringOrigin: the Boss centre captured on the Nova
    // release step; immutable for that Nova while the Boss keeps moving, and
    // the single centre of the ring damage, cover test, drawing and volley.
    Vec2 origin{}, direction{1.0f, 0.0f}, ringOrigin{};
    float predictedDistance = 0.0f, travelled = 0.0f;
    float ringRadius = 0.0f, previousRingRadius = 0.0f;
    int novaIndex = 0, reservedBullets = 0, liveMinions = 0;
    int allocated = 0, spawned = 0, cancelledRage = 0, cancelledDeath = 0, cancelledAbandon = 0, forfeited = 0;
    int pending = 0, summonsDeferred = 0, volleyDeferred = 0, ordinaryProjectileCapSkips = 0;
    int invalidBullets = 0, segmentLimit = 0, placementRelocations = 0;
    int impactSerial = 0;
    std::vector<Vec2> impacts{};
    std::vector<BossMarker> markers{};
    std::vector<BossProjectile> projectiles{};
};

bool bossEncounterEnabled(const GameplayConfig& config) noexcept;
int bastionHealth(const GameplayConfig& config) noexcept;
bool bossRageThreshold(int health, int maximumHealth) noexcept;
bool bossRingContact(Vec2 center, float inner, float outer, Rect hitbox,
                     const std::vector<Obstacle>& obstacles);

// No RNG, no test setters. Simulation owns entities, damage settlement and ids;
// the encounter owns timers, reservations, member conservation and flight state.
class RogueliteBossEncounter {
public:
    void reset();
    bool started() const noexcept;
    void begin(const Rect& world, Rect player, const std::vector<Obstacle>& obstacles,
               const std::vector<Enemy>& enemies, const GameplayConfig& config);
    void advanceActor(Enemy& boss, float dt, Rect player, Rect hitbox, const Rect& world,
                      const std::vector<Obstacle>& obstacles);
    void advanceBullets(float dt, const Rect& world, const std::vector<Obstacle>& obstacles, Rect hitbox);
    void checkRage(const Enemy* boss);
    void bossDied();
    void abandon();
    void commitVolley(EntityId& nextId);
    void advanceSafe(float dt, const Rect& world, Rect player, const std::vector<Obstacle>& obstacles,
                     const std::vector<Enemy>& enemies, const GameplayConfig& config,
                     const std::function<EntityId(const BossSpawnRequest&)>& spawn);
    bool completeIfReady(int living);
    void countOrdinarySkip();
    BossEncounterSnapshot snapshot() const;
    std::vector<BossDamageAttempt> takeAttempts();
    std::vector<GameEvent> takeEvents();
private:
    bool placement(Rect& out, float size, Vec2 preferred, bool boss, const Rect& world,
                   Rect player, const std::vector<Obstacle>& obstacles, const std::vector<Enemy>& enemies,
                   int excludedKey = -1) const;
    void allocate(bool rage);
    void cancel(BossMemberEnd reason);
    void emit(GameEventType type, int value = 0, EntityId id = invalidEntityId, Vec2 position = {});
    void recover(double duration);
    void toStalk();
    double windupDuration() const;
    BossEncounterSnapshot state_{};
    double elapsed_ = 0.0, attackElapsed_ = 0.0, recovery_ = 0.0, callReady_ = 0.0;
    double dashElapsed_ = 0.0;
    // Warning duration committed when the current windup started; a later
    // rage transition never shortens it.
    double windup_ = 0.0;
    // The current Recover follows an obstructed Ram (rage keeps 0.30 s of it,
    // counted from the obstruction step).
    bool obstructedRecovery_ = false;
    bool markerPlaced_ = false, spent_ = false, pendingVolley_ = false;
    Vec2 summonCenter_{};
    bool callRecover_ = false;
    int normalAllocated_ = 0, lastAction_ = -1, repeats_ = 0;
    std::vector<BossMarker> members_{};
    std::vector<BossDamageAttempt> attempts_{};
    std::vector<GameEvent> events_{};
};
} // namespace neon
