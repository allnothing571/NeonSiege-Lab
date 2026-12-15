#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <random>
#include <vector>

#include "core/Enemy.h"
#include "core/EntityId.h"
#include "core/GameSnapshot.h"
#include "core/GameplayConfig.h"
#include "core/Obstacle.h"
#include "core/Types.h"

namespace neon {

	// Authored timing and limits of extended-content reinforcements.
	//
	// Every duration is measured in active Playing time: the scheduler only
	// advances inside Simulation's genuine Playing path, so a pause, a
	// selection panel, an intermission or a pause-toggle step never moves any
	// of these clocks. Elapsed time is accumulated from the actual step length,
	// so a different positive step size gets the same active-time bounds
	// instead of a fixed number of arbitrarily long steps.
	struct ReinforcementTuning {
		static constexpr int firstReinforcedWave = 4;

		// Every member warns for this long before it can appear.
		static constexpr double warningSeconds = 1.0;

		// Gap before a later group of the same wave may become eligible,
		// measured from the complete resolution of the previous group. A
		// living count of zero skips it.
		static constexpr double minimumGroupGapSeconds = 2.0;

		// Wait after a placement pass that found nothing before the member
		// tries again.
		static constexpr double placementRetrySeconds = 0.5;

		// Cumulative per-member allowances. Neither counter is ever reset while
		// the member moves between Placing and Warning.
		static constexpr int maximumPlacementPasses = 5;
		static constexpr int maximumWarnings = 3;

		// Hard active-time bound per group, measured from group activation:
		// 307 Playing steps at 60 Hz. Any member still unresolved when it is
		// reached is forfeited; it is never spawned early or unsafely.
		static constexpr double hardActiveBudgetSeconds = 307.0 / 60.0;

		// Boundary policy of the hard bound. An update whose end time lies
		// within this tolerance of the bound is "at the deadline": a member
		// whose full warning completes on that update may still be released
		// if safe, then every unresolved member is forfeited. An update ending
		// later than bound + tolerance is "past the deadline": nothing is
		// released and every unresolved member is forfeited. The tolerance
		// only absorbs accumulated rounding of the step sum.
		static constexpr double hardDeadlineTolerance = 1e-6;

		// Spacing of the deterministic fallback grid, in pixels.
		static constexpr float fallbackGridStep = 16.0f;

		// Logical member keys are wave * stride + member ordinal.
		static constexpr int memberKeyStride = 100;

		static constexpr int maximumGroupsPerWave = 2;

		// Elapsed-time comparisons tolerate accumulated rounding of this size.
		static constexpr double timeEpsilon = 1e-9;
	};

	// One authored row of reinforcement table B. Every reinforcement member is
	// an ordinary chaser; the initial enemy composition is not changed.
	struct ReinforcementWaveAuthoring {
		int wave = 0;
		// The existing initial count (wave + 2), kept here so the table can be
		// checked against the wave manager's own formula.
		int initialCount = 0;
		// Authored total of the wave: initial enemies plus reinforcements.
		int authoredTotal = 0;
		std::array<int, ReinforcementTuning::maximumGroupsPerWave>
			groupSizes{};
		int groupCount = 0;
		int livingCap = 0;
		int countThreshold = 0;
		double deadlineSeconds = 0.0;
	};

	// Approved table B, waves 4 to 10. Waves 1 to 3 have no reinforcements.
	const std::array<ReinforcementWaveAuthoring, 7>&
		reinforcementTableB() noexcept;

	// The authored row of a wave, or nullptr when the wave has none.
	const ReinforcementWaveAuthoring* findReinforcementAuthoring(
		int wave) noexcept;

	// The plan actually played for one wave under a configuration.
	//
	//   I = max(0, min(wave + 2, M))
	//   R = max(0, min(T, M) - I)
	//
	// where T is the authored total and M is maximumEnemiesPerWave, which
	// stays the maximum actually spawned per wave, reinforcements included.
	// R is allocated to the authored groups in order; the last retained group
	// may be partial and zero-size groups are omitted. R is planned from I,
	// so an initial enemy that the wave manager failed to place is never
	// backfilled by an extra reinforcement.
	struct ReinforcementWavePlan {
		int wave = 0;
		bool authored = false;
		int plannedInitial = 0;
		int budget = 0;
		int groupCount = 0;
		std::array<int, ReinforcementTuning::maximumGroupsPerWave>
			groupSizes{};
		int livingCap = 0;
		int countThreshold = 0;
		double deadlineSeconds = 0.0;
	};

	ReinforcementWavePlan planReinforcementWave(
		int wave,
		const GameplayConfig& config) noexcept;

	// Logical member identifiers. They name a planned member, which may never
	// become an entity; they are never entity ids.
	constexpr int reinforcementMemberKey(
		int wave,
		int memberOrdinal) noexcept {
		return wave * ReinforcementTuning::memberKeyStride +
			memberOrdinal;
	}

	constexpr int reinforcementMemberKeyWave(int key) noexcept {
		return key / ReinforcementTuning::memberKeyStride;
	}

	constexpr int reinforcementMemberKeyOrdinal(int key) noexcept {
		return key % ReinforcementTuning::memberKeyStride;
	}

	enum class ReinforcementMemberState {
		Queued,
		Placing,
		Warning,
		Spawned,
		Forfeited
	};

	// A member whose full warning ended at a position that is still safe.
	// The host instantiates the enemy and returns its real entity id, or
	// invalidEntityId if nothing was inserted.
	struct ReinforcementRelease {
		int memberKey = 0;
		int memberOrdinal = 0;
		int wave = 0;
		// Index fed to the wave manager's speed formula: planned initial
		// count plus member ordinal, continuing the wave's spawn order.
		int speedIndex = 0;
		// Top-left corner, like every enemy position.
		Vec2 position{};
	};

	// A member that ran out of its bounded allowance.
	struct ReinforcementForfeit {
		int memberKey = 0;
		int memberOrdinal = 0;
		int wave = 0;
		bool hasPosition = false;
		// Centre of the last warned position, or the origin without one.
		Vec2 position{};
	};

	// What the scheduler reads from the live run on one update. Pointers keep
	// the vectors live: an enemy inserted by the host during the update is
	// seen by every later check of the same update.
	struct ReinforcementWorld {
		Rect playerBounds{};
		const std::vector<Obstacle>* obstacles = nullptr;
		const std::vector<Enemy>* enemies = nullptr;
	};

	// Extended-content reinforcement scheduler.
	//
	// Lifecycle of one wave: every member starts Queued in its group. Only one
	// group is active at a time. A group becomes eligible when the living
	// count is at or below its threshold or its deadline has passed (and, for
	// a later group, the minimum gap has passed), or immediately when the
	// living count is zero. Eligibility never bypasses capacity: the group
	// activates only when living + group size <= living cap, and activation
	// reserves all of its slots at once. Each member then resolves on its own:
	// Placing (looking for a safe position) -> Warning (a full 1.0 s marker)
	// -> Spawned, or Forfeited when its bounded allowance runs out. A member
	// keeps its reserved slot while it relocates or re-warns and frees it only
	// when it spawns or is forfeited. The next group cannot activate until
	// every member of the active group has resolved.
	//
	// Conservation, for a planned wave with budget B:
	//   queued + placing + warning + spawned + forfeited == B
	//   reserved == placing + warning
	//   living + reserved <= living cap
	// where spawned is cumulative, not the current living count.
	class RogueliteReinforcementSystem {
	public:
		using SpawnFunction =
			std::function<EntityId(const ReinforcementRelease&)>;
		using ForfeitFunction =
			std::function<void(const ReinforcementForfeit&)>;

		// New run: reseeds the scheduler's own engine from the run seed and
		// clears every wave-local and run-wide value. Wave-local clearing below
		// never reseeds the engine.
		void resetRun(std::uint32_t runSeed);

		// Starts the plan of a freshly started wave. The enemies passed in are
		// the wave's initial enemies; their positions become deterministic
		// fallback candidates. Consumes no randomness.
		void beginWave(
			int wave,
			const GameplayConfig& config,
			const std::vector<Enemy>& initialEnemies);

		// Advances the active-time clocks by one Playing step and performs
		// every transition due in it. Must only be called on the genuine
		// Playing path, after dead enemies have been removed.
		void update(
			float dt,
			const ReinforcementWorld& world,
			const SpawnFunction& spawn,
			const ForfeitFunction& forfeit);

		// The wave completed. Nothing can be outstanding at this point. The
		// wave-local counts stay readable until the next wave begins.
		void closeWave();

		// A terminal state ended the wave early: pending groups and warning
		// markers are dropped without being counted as forfeits. Run-wide
		// values are kept.
		void abandonWave();

		bool hasOutstanding() const noexcept;

		int budget() const noexcept;
		int queuedCount() const noexcept;
		int placingCount() const noexcept;
		int warningCount() const noexcept;
		int spawnedCount() const noexcept;
		int forfeitedCount() const noexcept;
		int reservedCount() const noexcept;

		int runSpawned() const noexcept;
		int runForfeited() const noexcept;
		bool runDegraded() const noexcept;

		void fillSnapshot(ReinforcementSnapshot& snapshot) const;

	private:
		struct Member {
			ReinforcementMemberState state =
				ReinforcementMemberState::Queued;
			int ordinal = 0;
			int group = 0;
			bool hasPosition = false;
			Rect bounds{};
			double warningElapsed = 0.0;
			double retryElapsed = 0.0;
			int passesUsed = 0;
			int warningsUsed = 0;
			EntityId spawnedId = invalidEntityId;
		};

		struct Group {
			int size = 0;
			int firstOrdinal = 0;
			bool eligible = false;
			bool active = false;
			bool resolved = false;
			double activeElapsed = 0.0;
		};

		static bool reached(double elapsed, double limit) noexcept;

		int countInState(ReinforcementMemberState state) const noexcept;
		bool memberResolved(const Member& member) const noexcept;

		void advanceMember(
			Member& member,
			double dt,
			const ReinforcementWorld& world,
			const SpawnFunction& spawn,
			const ForfeitFunction& forfeit);

		// Releases a member whose full warning has completed if its position
		// is still safe and the host inserted the enemy. Returns false and
		// changes nothing otherwise.
		bool tryRelease(
			Member& member,
			const ReinforcementWorld& world,
			const SpawnFunction& spawn);

		// Starts a new warning if the allowances permit and a safe position is
		// found, otherwise waits for a retry or forfeits.
		void placeOrForfeit(
			Member& member,
			const ReinforcementWorld& world,
			const ForfeitFunction& forfeit);

		void forfeitMember(
			Member& member,
			const ForfeitFunction& forfeit);

		void tryActivateNextGroup(
			const ReinforcementWorld& world,
			const ForfeitFunction& forfeit);

		// One placement pass: the scheduler's random search first, then the
		// deterministic farthest-first candidates. A pass that finds nothing
		// means "not found this time", never "impossible".
		bool findPosition(
			const Member& member,
			const ReinforcementWorld& world,
			Rect& boundsOut);

		bool positionIsSafe(
			const Rect& candidate,
			const Member& member,
			const ReinforcementWorld& world) const;

		std::mt19937 randomEngine_{};

		ReinforcementWavePlan plan_{};
		bool waveOpen_ = false;
		std::vector<Member> members_{};
		std::array<Group, ReinforcementTuning::maximumGroupsPerWave>
			groups_{};
		int nextGroup_ = 0;
		int activeGroup_ = -1;
		int groupsResolved_ = 0;
		double sinceReference_ = 0.0;
		bool holding_ = false;
		std::vector<Vec2> initialPositions_{};

		Rect worldBounds_{};
		float enemySize_ = 0.0f;
		float playerSpawnSafeMargin_ = 0.0f;
		int randomAttemptsPerPass_ = 0;

		int runSpawned_ = 0;
		int runForfeited_ = 0;
		bool runDegraded_ = false;
	};

}//namespace neon
