#include "core/RogueliteReinforcementSystem.h"

#include <algorithm>
#include <cstddef>

#include "core/Collision.h"
#include "core/SpawnPlacement.h"
#include "core/WaveManager.h"

namespace neon {

	namespace {

		// Approved table B. Every group is made of ordinary chasers.
		constexpr std::array<ReinforcementWaveAuthoring, 7> tableB{ {
			//  wave initial total  groups     count cap thr deadline
			{ 4,  6,  8, { 2, 0 }, 1,  8, 3, 8.0 },
			{ 5,  7, 10, { 3, 0 }, 1,  9, 3, 8.0 },
			{ 6,  8, 11, { 3, 0 }, 1, 10, 4, 8.0 },
			{ 7,  9, 12, { 3, 0 }, 1, 11, 4, 7.0 },
			{ 8, 10, 13, { 3, 0 }, 1, 12, 5, 7.0 },
			{ 9, 11, 14, { 3, 0 }, 1, 13, 5, 7.0 },
			{ 10, 12, 16, { 2, 2 }, 2, 14, 6, 6.0 }
		} };

		Vec2 rectCenter(const Rect& rect) noexcept {
			return Vec2{
				rect.x + rect.w * 0.5f,
				rect.y + rect.h * 0.5f
			};
		}

		// One deterministic fallback candidate. Candidates are inserted with
		// the initial positions first, in spawn order, then the grid in
		// row-major order; a stable sort keeps that order for equal distances.
		struct FallbackCandidate {
			Vec2 position{};
			double distanceSquared = 0.0;
		};

	}//namespace

	const std::array<ReinforcementWaveAuthoring, 7>&
		reinforcementTableB() noexcept {
		return tableB;
	}

	const ReinforcementWaveAuthoring* findReinforcementAuthoring(
		int wave) noexcept {

		for (const ReinforcementWaveAuthoring& row : tableB) {
			if (row.wave == wave) {
				return &row;
			}
		}
		return nullptr;
	}

	ReinforcementWavePlan planReinforcementWave(
		int wave,
		const GameplayConfig& config) noexcept {

		ReinforcementWavePlan plan{};
		plan.wave = wave;
		plan.plannedInitial =
			WaveManager::plannedInitialEnemyCount(wave, config);

		const ReinforcementWaveAuthoring* authoring =
			findReinforcementAuthoring(wave);
		if (authoring == nullptr) {
			return plan;
		}

		plan.authored = true;
		plan.livingCap = authoring->livingCap;
		plan.countThreshold = authoring->countThreshold;
		plan.deadlineSeconds = authoring->deadlineSeconds;

		const int limitedTotal = std::min(
			authoring->authoredTotal,
			config.maximumEnemiesPerWave);
		plan.budget = std::max(
			0,
			limitedTotal - plan.plannedInitial);

		// Allocate the budget to the authored groups in order. The last
		// retained group may be partial; empty groups are omitted.
		int remaining = plan.budget;
		for (int index = 0;
			index < authoring->groupCount &&
			index < ReinforcementTuning::maximumGroupsPerWave;
			++index) {

			const int size = std::min(
				authoring->groupSizes[static_cast<std::size_t>(index)],
				remaining);
			if (size <= 0) {
				break;
			}

			plan.groupSizes[static_cast<std::size_t>(plan.groupCount)] =
				size;
			++plan.groupCount;
			remaining -= size;
		}

		return plan;
	}

	void RogueliteReinforcementSystem::resetRun(
		std::uint32_t runSeed) {

		// Its own stream, derived from the run seed with constants no other
		// engine uses, so placement never shifts the map, spread or offer
		// draws of the run.
		std::seed_seq seed{
			runSeed,
			0x7F4A7C15u,
			0xB5297A4Du
		};
		randomEngine_.seed(seed);

		runSpawned_ = 0;
		runForfeited_ = 0;
		runDegraded_ = false;

		abandonWave();
	}

	void RogueliteReinforcementSystem::beginWave(
		int wave,
		const GameplayConfig& config,
		const std::vector<Enemy>& initialEnemies) {

		plan_ = planReinforcementWave(wave, config);
		waveOpen_ = true;
		members_.clear();
		groups_ = {};
		nextGroup_ = 0;
		activeGroup_ = -1;
		groupsResolved_ = 0;
		sinceReference_ = 0.0;
		holding_ = false;

		worldBounds_ = config.worldBounds;
		enemySize_ = config.enemySize;
		playerSpawnSafeMargin_ = config.playerSpawnSafeMargin;
		randomAttemptsPerPass_ =
			std::max(0, config.spawnMaxAttemptsPerEnemy);

		initialPositions_.clear();
		initialPositions_.reserve(initialEnemies.size());
		for (const Enemy& enemy : initialEnemies) {
			const Rect bounds = enemy.bounds();
			initialPositions_.push_back(Vec2{ bounds.x, bounds.y });
		}

		members_.reserve(static_cast<std::size_t>(plan_.budget));
		int ordinal = 0;
		for (int groupIndex = 0;
			groupIndex < plan_.groupCount;
			++groupIndex) {

			Group& group =
				groups_[static_cast<std::size_t>(groupIndex)];
			group.size =
				plan_.groupSizes[static_cast<std::size_t>(groupIndex)];
			group.firstOrdinal = ordinal;

			for (int index = 0; index < group.size; ++index) {
				Member member{};
				member.ordinal = ordinal;
				member.group = groupIndex;
				members_.push_back(member);
				++ordinal;
			}
		}
	}

	void RogueliteReinforcementSystem::update(
		float dt,
		const ReinforcementWorld& world,
		const SpawnFunction& spawn,
		const ForfeitFunction& forfeit) {

		if (!waveOpen_ ||
			dt <= 0.0f ||
			world.obstacles == nullptr ||
			world.enemies == nullptr) {
			return;
		}

		const double step = static_cast<double>(dt);
		sinceReference_ += step;

		if (activeGroup_ >= 0) {
			Group& group =
				groups_[static_cast<std::size_t>(activeGroup_)];
			group.activeElapsed += step;

			// Hard-deadline precedence. Every transition of this update happens
			// at its end time, group.activeElapsed, measured from activation.
			//
			// - Before the deadline (end time + tolerance < budget): ordinary
			//   transitions only.
			// - At the deadline (end time within the tolerance of the budget):
			//   a member whose full 1.0 s warning completes on this update may
			//   still be released if its position is safe. Nothing else
			//   happens: no new placement pass and no new warning start.
			// - Past the deadline (end time > budget + tolerance): no member is
			//   released, even if its warning has completed.
			//
			// In both of the last two cases every member still unresolved
			// afterwards is forfeited, exactly once. The tolerance only absorbs
			// accumulated floating-point rounding (307 float steps of 1/60 s
			// sum to about 2.7e-7 s more than 307/60 s); it never shortens a
			// warning.
			const double budget =
				ReinforcementTuning::hardActiveBudgetSeconds;
			const bool deadlineReached =
				group.activeElapsed +
				ReinforcementTuning::hardDeadlineTolerance >= budget;
			const bool pastDeadline =
				group.activeElapsed >
				budget + ReinforcementTuning::hardDeadlineTolerance;

			for (int index = 0; index < group.size; ++index) {
				Member& member = members_[static_cast<std::size_t>(
					group.firstOrdinal + index)];

				if (!deadlineReached) {
					advanceMember(member, step, world, spawn, forfeit);
					continue;
				}

				if (!pastDeadline &&
					member.state == ReinforcementMemberState::Warning) {
					member.warningElapsed += step;
					if (reached(
						member.warningElapsed,
						ReinforcementTuning::warningSeconds)) {
						tryRelease(member, world, spawn);
					}
				}
			}

			if (deadlineReached) {
				for (int index = 0; index < group.size; ++index) {
					Member& member = members_[static_cast<std::size_t>(
						group.firstOrdinal + index)];
					if (!memberResolved(member)) {
						forfeitMember(member, forfeit);
					}
				}
			}

			bool allResolved = true;
			for (int index = 0; index < group.size; ++index) {
				if (!memberResolved(members_[static_cast<std::size_t>(
					group.firstOrdinal + index)])) {
					allResolved = false;
					break;
				}
			}

			if (allResolved) {
				group.active = false;
				group.resolved = true;
				activeGroup_ = -1;
				++nextGroup_;
				++groupsResolved_;

				// The deadline and the minimum gap of the next group are both
				// measured from this complete resolution.
				sinceReference_ = 0.0;
			}
		}

		tryActivateNextGroup(world, forfeit);
	}

	void RogueliteReinforcementSystem::advanceMember(
		Member& member,
		double dt,
		const ReinforcementWorld& world,
		const SpawnFunction& spawn,
		const ForfeitFunction& forfeit) {

		if (member.state == ReinforcementMemberState::Placing) {
			member.retryElapsed += dt;
			if (reached(
				member.retryElapsed,
				ReinforcementTuning::placementRetrySeconds)) {
				placeOrForfeit(member, world, forfeit);
			}
			return;
		}

		if (member.state != ReinforcementMemberState::Warning) {
			return;
		}

		member.warningElapsed += dt;
		if (!reached(
			member.warningElapsed,
			ReinforcementTuning::warningSeconds)) {
			return;
		}

		if (tryRelease(member, world, spawn)) {
			return;
		}

		// Unsafe now (or not inserted): relocate and re-warn while the slot
		// stays reserved, within the cumulative allowances.
		placeOrForfeit(member, world, forfeit);
	}

	bool RogueliteReinforcementSystem::tryRelease(
		Member& member,
		const ReinforcementWorld& world,
		const SpawnFunction& spawn) {

		// The full warning has elapsed. The position is checked again against
		// the live run, so a player, an enemy or another reservation that
		// moved onto it in the meantime is respected.
		if (!positionIsSafe(member.bounds, member, world)) {
			return false;
		}

		ReinforcementRelease release{};
		release.memberKey = reinforcementMemberKey(
			plan_.wave,
			member.ordinal);
		release.memberOrdinal = member.ordinal;
		release.wave = plan_.wave;
		release.speedIndex = plan_.plannedInitial + member.ordinal;
		release.position = Vec2{ member.bounds.x, member.bounds.y };

		const EntityId id = spawn
			? spawn(release)
			: invalidEntityId;

		if (id == invalidEntityId) {
			return false;
		}

		// Only an enemy that was actually inserted counts as spawned, and
		// only then is the reserved slot released.
		member.state = ReinforcementMemberState::Spawned;
		member.spawnedId = id;
		++runSpawned_;
		return true;
	}

	void RogueliteReinforcementSystem::placeOrForfeit(
		Member& member,
		const ReinforcementWorld& world,
		const ForfeitFunction& forfeit) {

		// Another placement pass and another warning are both needed to make
		// progress; once either allowance is spent the member is forfeited
		// instead of waiting forever.
		if (member.passesUsed >=
				ReinforcementTuning::maximumPlacementPasses ||
			member.warningsUsed >=
				ReinforcementTuning::maximumWarnings) {
			forfeitMember(member, forfeit);
			return;
		}

		++member.passesUsed;

		Rect bounds{};
		if (findPosition(member, world, bounds)) {
			member.state = ReinforcementMemberState::Warning;
			member.bounds = bounds;
			member.hasPosition = true;
			member.warningElapsed = 0.0;
			member.retryElapsed = 0.0;
			++member.warningsUsed;
			return;
		}

		if (member.passesUsed >=
			ReinforcementTuning::maximumPlacementPasses) {
			forfeitMember(member, forfeit);
			return;
		}

		member.state = ReinforcementMemberState::Placing;
		member.retryElapsed = 0.0;
	}

	void RogueliteReinforcementSystem::forfeitMember(
		Member& member,
		const ForfeitFunction& forfeit) {

		if (memberResolved(member)) {
			return;
		}

		// The state change is the single point that releases the reservation
		// and moves the member into the wave-local loss count, so each happens
		// exactly once together with the run-wide count and the event.
		member.state = ReinforcementMemberState::Forfeited;
		++runForfeited_;
		runDegraded_ = true;

		if (forfeit) {
			ReinforcementForfeit report{};
			report.memberKey = reinforcementMemberKey(
				plan_.wave,
				member.ordinal);
			report.memberOrdinal = member.ordinal;
			report.wave = plan_.wave;
			report.hasPosition = member.hasPosition;
			report.position = member.hasPosition
				? rectCenter(member.bounds)
				: Vec2{};
			forfeit(report);
		}
	}

	void RogueliteReinforcementSystem::tryActivateNextGroup(
		const ReinforcementWorld& world,
		const ForfeitFunction& forfeit) {

		holding_ = false;

		if (activeGroup_ >= 0 ||
			nextGroup_ >= plan_.groupCount) {
			return;
		}

		Group& group = groups_[static_cast<std::size_t>(nextGroup_)];
		const int living =
			static_cast<int>(world.enemies->size());

		if (!group.eligible) {
			if (living == 0) {
				// An empty arena skips the minimum gap and the deadline. The
				// group still has to place and warn; nothing appears at once.
				group.eligible = true;
			}
			else {
				const bool gapPassed =
					nextGroup_ == 0 ||
					reached(
						sinceReference_,
						ReinforcementTuning::minimumGroupGapSeconds);
				const bool countMet =
					living <= plan_.countThreshold;
				const bool deadlineMet =
					reached(sinceReference_, plan_.deadlineSeconds);

				if (gapPassed && (countMet || deadlineMet)) {
					group.eligible = true;
				}
			}
		}

		if (!group.eligible) {
			return;
		}

		// Eligibility never bypasses capacity. Only one group is ever active,
		// so its own size is the whole reservation.
		if (living + group.size > plan_.livingCap) {
			holding_ = true;
			return;
		}

		activeGroup_ = nextGroup_;
		group.active = true;
		group.activeElapsed = 0.0;

		for (int index = 0; index < group.size; ++index) {
			Member& member = members_[static_cast<std::size_t>(
				group.firstOrdinal + index)];
			member.state = ReinforcementMemberState::Placing;
			member.retryElapsed = 0.0;
			placeOrForfeit(member, world, forfeit);
		}
	}

	bool RogueliteReinforcementSystem::findPosition(
		const Member& member,
		const ReinforcementWorld& world,
		Rect& boundsOut) {

		if (enemySize_ <= 0.0f ||
			worldBounds_.w < enemySize_ ||
			worldBounds_.h < enemySize_) {
			return false;
		}

		const float maximumX =
			worldBounds_.x + worldBounds_.w - enemySize_;
		const float maximumY =
			worldBounds_.y + worldBounds_.h - enemySize_;

		// Random search with the scheduler's own engine and the same safety
		// rules as the initial spawns.
		if (randomAttemptsPerPass_ > 0) {
			std::uniform_real_distribution<float> xDistribution(
				worldBounds_.x,
				maximumX);
			std::uniform_real_distribution<float> yDistribution(
				worldBounds_.y,
				maximumY);

			for (int attempt = 0;
				attempt < randomAttemptsPerPass_;
				++attempt) {

				const Rect candidate{
					xDistribution(randomEngine_),
					yDistribution(randomEngine_),
					enemySize_,
					enemySize_
				};

				if (positionIsSafe(candidate, member, world)) {
					boundsOut = candidate;
					return true;
				}
			}
		}

		// Deterministic fallback: the wave's initial positions and a 16 px
		// grid, farthest from the player first. The stable sort keeps the
		// insertion order for equal distances, which makes the tie order fixed.
		const Vec2 playerCenter = rectCenter(world.playerBounds);
		std::vector<FallbackCandidate> candidates{};

		const float step = ReinforcementTuning::fallbackGridStep;
		const int columns = static_cast<int>(
			(maximumX - worldBounds_.x) / step) + 1;
		const int rows = static_cast<int>(
			(maximumY - worldBounds_.y) / step) + 1;

		candidates.reserve(
			initialPositions_.size() +
			static_cast<std::size_t>(std::max(0, columns)) *
			static_cast<std::size_t>(std::max(0, rows)));

		const auto addCandidate =
			[&candidates, &playerCenter, this](Vec2 position) {
				const double deltaX =
					static_cast<double>(position.x) +
					static_cast<double>(enemySize_) * 0.5 -
					static_cast<double>(playerCenter.x);
				const double deltaY =
					static_cast<double>(position.y) +
					static_cast<double>(enemySize_) * 0.5 -
					static_cast<double>(playerCenter.y);
				candidates.push_back(FallbackCandidate{
					position,
					deltaX * deltaX + deltaY * deltaY
				});
			};

		for (const Vec2& position : initialPositions_) {
			addCandidate(position);
		}

		for (int row = 0; row < rows; ++row) {
			for (int column = 0; column < columns; ++column) {
				addCandidate(Vec2{
					worldBounds_.x + static_cast<float>(column) * step,
					worldBounds_.y + static_cast<float>(row) * step
				});
			}
		}

		std::stable_sort(
			candidates.begin(),
			candidates.end(),
			[](const FallbackCandidate& first,
				const FallbackCandidate& second) {
					return first.distanceSquared >
						second.distanceSquared;
			});

		for (const FallbackCandidate& entry : candidates) {
			const Rect candidate{
				entry.position.x,
				entry.position.y,
				enemySize_,
				enemySize_
			};

			if (positionIsSafe(candidate, member, world)) {
				boundsOut = candidate;
				return true;
			}
		}

		return false;
	}

	bool RogueliteReinforcementSystem::positionIsSafe(
		const Rect& candidate,
		const Member& member,
		const ReinforcementWorld& world) const {

		// World bounds, obstacles, the player's safety margin and every living
		// enemy, exactly as for an initial spawn.
		if (!isSpawnAreaValid(
			candidate,
			worldBounds_,
			world.playerBounds,
			*world.obstacles,
			*world.enemies,
			playerSpawnSafeMargin_)) {
			return false;
		}

		// Other members' active warnings are reservations of their own.
		for (const Member& other : members_) {
			if (other.ordinal == member.ordinal ||
				other.state != ReinforcementMemberState::Warning) {
				continue;
			}
			if (intersects(candidate, other.bounds)) {
				return false;
			}
		}

		return true;
	}

	void RogueliteReinforcementSystem::closeWave() {
		waveOpen_ = false;
		activeGroup_ = -1;
		holding_ = false;
	}

	void RogueliteReinforcementSystem::abandonWave() {
		plan_ = ReinforcementWavePlan{};
		waveOpen_ = false;
		members_.clear();
		groups_ = {};
		nextGroup_ = 0;
		activeGroup_ = -1;
		groupsResolved_ = 0;
		sinceReference_ = 0.0;
		holding_ = false;
		initialPositions_.clear();
	}

	bool RogueliteReinforcementSystem::reached(
		double elapsed,
		double limit) noexcept {
		return elapsed + ReinforcementTuning::timeEpsilon >= limit;
	}

	int RogueliteReinforcementSystem::countInState(
		ReinforcementMemberState state) const noexcept {

		int count = 0;
		for (const Member& member : members_) {
			if (member.state == state) {
				++count;
			}
		}
		return count;
	}

	bool RogueliteReinforcementSystem::memberResolved(
		const Member& member) const noexcept {
		return member.state == ReinforcementMemberState::Spawned ||
			member.state == ReinforcementMemberState::Forfeited;
	}

	bool RogueliteReinforcementSystem::hasOutstanding() const noexcept {
		for (const Member& member : members_) {
			if (!memberResolved(member)) {
				return true;
			}
		}
		return false;
	}

	int RogueliteReinforcementSystem::budget() const noexcept {
		return plan_.budget;
	}

	int RogueliteReinforcementSystem::queuedCount() const noexcept {
		return countInState(ReinforcementMemberState::Queued);
	}

	int RogueliteReinforcementSystem::placingCount() const noexcept {
		return countInState(ReinforcementMemberState::Placing);
	}

	int RogueliteReinforcementSystem::warningCount() const noexcept {
		return countInState(ReinforcementMemberState::Warning);
	}

	int RogueliteReinforcementSystem::spawnedCount() const noexcept {
		return countInState(ReinforcementMemberState::Spawned);
	}

	int RogueliteReinforcementSystem::forfeitedCount() const noexcept {
		return countInState(ReinforcementMemberState::Forfeited);
	}

	int RogueliteReinforcementSystem::reservedCount() const noexcept {
		return placingCount() + warningCount();
	}

	int RogueliteReinforcementSystem::runSpawned() const noexcept {
		return runSpawned_;
	}

	int RogueliteReinforcementSystem::runForfeited() const noexcept {
		return runForfeited_;
	}

	bool RogueliteReinforcementSystem::runDegraded() const noexcept {
		return runDegraded_;
	}

	void RogueliteReinforcementSystem::fillSnapshot(
		ReinforcementSnapshot& snapshot) const {

		snapshot = ReinforcementSnapshot{};

		snapshot.planned = plan_.authored;
		snapshot.wave = plan_.wave;
		snapshot.budget = plan_.budget;
		snapshot.queued = queuedCount();
		snapshot.placing = placingCount();
		snapshot.warning = warningCount();
		snapshot.spawned = spawnedCount();
		snapshot.forfeited = forfeitedCount();
		snapshot.reserved = snapshot.placing + snapshot.warning;
		snapshot.livingCap = plan_.livingCap;
		snapshot.groupCount = plan_.groupCount;
		snapshot.groupsResolved = groupsResolved_;
		snapshot.activeGroup = activeGroup_;
		snapshot.holding = holding_;
		snapshot.deploying = snapshot.placing > 0;

		for (const Member& member : members_) {
			if (member.state != ReinforcementMemberState::Warning) {
				continue;
			}
			ReinforcementMarkerSnapshot marker{};
			marker.memberKey = reinforcementMemberKey(
				plan_.wave,
				member.ordinal);
			marker.bounds = member.bounds;
			marker.progress = static_cast<float>(std::min(
				1.0,
				member.warningElapsed /
					ReinforcementTuning::warningSeconds));
			marker.warningNumber = member.warningsUsed;
			snapshot.markers.push_back(marker);
		}

		snapshot.runSpawned = runSpawned_;
		snapshot.runForfeited = runForfeited_;
		snapshot.runDegraded = runDegraded_;
	}

}//namespace neon
