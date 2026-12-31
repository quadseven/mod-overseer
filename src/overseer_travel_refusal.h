#ifndef OVERSEER_TRAVEL_REFUSAL_H
#define OVERSEER_TRAVEL_REFUSAL_H

// TRAVEL REFUSAL AND CIRCUIT-BREAKER LEDGER (#1839).
//
// Refusals, consecutive lethal strikes, planned route ratios, no-progress
// backoff, unresolved poison-aim streaks, and economy errand spend are one
// failure-memory concept. They outlive any single travel errand and used to
// live across six maps and inline SQL inside TravelAimBook in
// src/mod_overseer.cpp.
//
// This header puts that concept behind one interface with no AzerothCore
// include, matching src/overseer_movement_ownership.h (#1312). The decisions
// runner compiles it directly and drives it through InMemoryRefusalStore; the
// production SQL adapter (DatabaseRefusalStore) lives in src/mod_overseer.cpp
// and is the sole code touching overseer_travel_refusal.
//
// World thread only, like every per-character map in the module.

#include "overseer_decisions.h"

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <map>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace OverseerTravelRefusal
{

// One character's persisted refusal, strike, and route-ratio snapshot.
struct StoredRefusalRow
{
    std::string name;
    std::string refusedTarget;
    std::string reason;
    std::int64_t refusedAt{0};
    std::int64_t refusedUntil{0};
    std::string strikeTarget;
    std::uint32_t strikes{0};
    std::int64_t struckAt{0};
    float routeRatio{0.f};
    std::string routeRatioTarget;
};

// THE SEAM. Every read and write of overseer_travel_refusal crosses these two
// calls; nothing else in the module names that table in SQL.
class RefusalStore
{
public:
    virtual ~RefusalStore() = default;
    // Read all persisted rows at startup. Empty when the table is absent.
    virtual std::vector<StoredRefusalRow> LoadAll() = 0;
    // Persist one character's snapshot synchronously so same-poll writes
    // (strike followed by refusal) land in order. No-op when table is absent.
    virtual void Save(StoredRefusalRow const& row) = 0;
};

// THE TEST ADAPTER. Keeps one row per character in memory and counts loads and
// saves so tests can prove deduplication and simulate worldserver restarts.
class InMemoryRefusalStore final : public RefusalStore
{
public:
    std::map<std::string, StoredRefusalRow> rows;
    unsigned loads{0};
    unsigned saves{0};

    std::vector<StoredRefusalRow> LoadAll() override
    {
        ++loads;
        std::vector<StoredRefusalRow> out;
        out.reserve(rows.size());
        for (auto const& entry : rows)
            out.push_back(entry.second);
        return out;
    }

    void Save(StoredRefusalRow const& row) override
    {
        ++saves;
        rows[row.name] = row;
    }
};

struct Config
{
    OverseerDecisions::ErrandDeathLimits deathLimits{};
    OverseerDecisions::ErrandBudgetLimits budgetLimits{};
    std::int64_t saySeconds{120};
    std::uint32_t noProgressReleaseLimit{3};
    // A test-facing default only, so the header needs no adapter constant. The
    // production backoff cooldown is a separate knob (TRAVEL_STUCK_BACKOFF_SECONDS
    // in src/mod_overseer.cpp) and is not the refusal cool-off this borrows.
    std::int64_t noProgressCooldownSeconds{OverseerDecisions::ErrandDeathLimits{}.cooloffSeconds};
};

// A refusal kept across a worldserver restart, returned so the adapter can log
// it once at startup.
struct RestoredNotice
{
    std::string name;
    std::string target;
    std::string reason;
    std::int64_t ageSeconds{0};
};

// Verdict of checking whether claiming `target` would immediately re-arm an
// active travel refusal.
struct ClaimRefusalCheck
{
    bool refuse{false};
    std::string reason;
    std::int64_t coolOffRemaining{0};
    bool shouldLog{false};
};

class TravelRefusalBook
{
public:
    explicit TravelRefusalBook(RefusalStore& store, Config config = Config{})
        : _store(store), _config(config)
    {
    }

    // Read persisted rows and restore every strike and refusal that
    // RestoreTravelRefusal judges still live at `now`. Restored refusals start
    // with `said = 0` so the first re-issue after restart is logged again.
    std::vector<RestoredNotice> Restore(std::int64_t now)
    {
        std::vector<RestoredNotice> restored;
        for (StoredRefusalRow const& row : _store.LoadAll())
        {
            OverseerDecisions::KeptTravelRefusal keptRow;
            keptRow.refusedTarget = row.refusedTarget;
            keptRow.reason = row.reason;
            keptRow.refusedAt = row.refusedAt;
            keptRow.strikeTarget = row.strikeTarget;
            keptRow.strikes = row.strikes;
            keptRow.struckAt = row.struckAt;
            OverseerDecisions::RestoredTravelRefusal const kept =
                OverseerDecisions::RestoreTravelRefusal(keptRow, now, _config.deathLimits);
            if (kept.strike)
            {
                LethalStrike& strike = _lethal[row.name];
                strike.target = row.strikeTarget;
                strike.count = row.strikes;
                strike.at = row.struckAt;
            }
            if (kept.refusal)
            {
                Refusal& refusal = _refused[row.name];
                refusal.target = row.refusedTarget;
                refusal.reason = row.reason;
                refusal.at = row.refusedAt;
                refusal.said = 0;
                refusal.fromMap.reset();
                restored.push_back(RestoredNotice{row.name, row.refusedTarget, row.reason,
                                                  now - row.refusedAt});
            }
        }
        return restored;
    }

    // Record that `target` was called off for `name` because `reason` and
    // persist the updated row synchronously.
    void Refuse(std::string const& name, std::string const& target, std::string const& reason,
                std::int64_t now, std::optional<std::uint32_t> fromMap = std::nullopt)
    {
        Refusal& refusal = _refused[name];
        refusal.target = target;
        refusal.reason = reason;
        refusal.at = now;
        refusal.said = 0;
        refusal.fromMap = fromMap;
        Persist(name);
    }

    // The character was set down somewhere else by its hearthstone: end a refusal
    // that was about the ground it stood on, and answer the errand it held off, or
    // nothing. Deaths and every other refusal are kept.
    std::string LiftGroundRefusal(std::string const& name)
    {
        auto const it = _refused.find(name);
        if (it == _refused.end() ||
            !OverseerDecisions::ErrandRefusedForTheGround(it->second.reason))
            return {};
        std::string const target = it->second.target;
        _refused.erase(it);
        Persist(name);
        return target;
    }

    // Record the planned walk's length over the straight line to its aim,
    // persisting only when the target or ratio changes.
    void NoteRouteRatio(std::string const& name, std::string const& target, float ratio)
    {
        RouteRatio& kept = _routeRatio[name];
        if (kept.target == target && kept.ratio == ratio)
            return;
        kept.target = target;
        kept.ratio = ratio;
        Persist(name);
    }

    // Record one more lethal release of `target` for `name` and return the
    // updated strike count.
    std::uint32_t NoteLethal(std::string const& name, std::string const& target,
                             std::int64_t now,
                             OverseerDecisions::ErrandDeathLimits const& limits)
    {
        LethalStrike& strike = _lethal[name];
        bool const again = strike.target == target && strike.at != 0 &&
                           now - strike.at < limits.strikeMemorySeconds;
        strike.count = again ? strike.count + 1 : 1;
        strike.target = target;
        strike.at = now;
        std::uint32_t const count = strike.count;
        Persist(name);
        return count;
    }

    std::uint32_t NoteLethal(std::string const& name, std::string const& target, std::int64_t now)
    {
        return NoteLethal(name, target, now, _config.deathLimits);
    }

    // All claim fences share one diagnostic per character. A new fence
    // replaces the previous one, even when the movement owner refused it.
    bool NoteClaimRefused(std::string const& name, std::string const& why)
    {
        auto [it, inserted] = _claimRefusalSaid.try_emplace(name, why);
        if (inserted)
            return true;
        if (it->second == why)
            return false;
        it->second = why;
        return true;
    }

    void NoteClaimWritten(std::string const& name)
    {
        _claimRefusalSaid.erase(name);
    }

    std::string ClaimRefusal(std::string const& name) const
    {
        auto const it = _claimRefusalSaid.find(name);
        return it == _claimRefusalSaid.end() ? std::string() : it->second + " is outstanding";
    }

    // Would claiming `target` for `owner` immediately re-arm an active refusal
    // on the next travel poll? Map-scoped refusals are left to the travel
    // drive, which knows where the character currently stands. `anyActiveRun`
    // is invoked only when a matching refusal exists and `owner` is eligible
    // for run deference, avoiding unnecessary database reads on unrefused aims.
    template <typename ActiveRunFn,
              std::enable_if_t<std::is_invocable_r_v<bool, ActiveRunFn&>, int> = 0>
    ClaimRefusalCheck CheckClaim(std::string const& name, std::string const& target,
                                 OverseerDecisions::TravelOwner owner, ActiveRunFn&& anyActiveRun,
                                 std::int64_t now)
    {
        auto const refused = _refused.find(name);
        if (refused == _refused.end() || refused->second.target != target ||
            refused->second.fromMap)
            return ClaimRefusalCheck{};
        OverseerDecisions::ErrandDeathToll toll;
        toll.sinceRefused = SecondsSinceRefused(name, target, now);
        toll.strikes = LethalStrikes(name, target, now);
        toll.guard = OverseerDecisions::IsTravelGuardAim(target);
        bool const answeredFor = OverseerDecisions::TravelOwnerIsALiveRun(owner) ||
                                 owner == OverseerDecisions::TravelOwner::CatchUp ||
                                 owner == OverseerDecisions::TravelOwner::HomeErrand;
        toll.runOwned = answeredFor && anyActiveRun();
        OverseerDecisions::RefusedAimClaim const verdict =
            OverseerDecisions::ReadRefusedAimClaim(toll, _config.deathLimits);
        if (!verdict.refuse)
            return ClaimRefusalCheck{};
        bool const shouldLog = NoteClaimRefused(name, "the drive's refusal of '" + target + "'");
        return ClaimRefusalCheck{true, refused->second.reason, verdict.coolOffRemaining, shouldLog};
    }

    ClaimRefusalCheck CheckClaim(std::string const& name, std::string const& target,
                                 OverseerDecisions::TravelOwner owner, bool anyActiveRun,
                                 std::int64_t now)
    {
        return CheckClaim(
            name, target, owner, [anyActiveRun]() { return anyActiveRun; }, now);
    }

    // Current strike count for `target`, or 0 when another target was struck or
    // the strike aged out of memory.
    std::uint32_t LethalStrikes(std::string const& name, std::string const& target,
                                std::int64_t now) const
    {
        auto const it = _lethal.find(name);
        if (it == _lethal.end() || it->second.target != target)
            return 0;
        if (now - it->second.at >= _config.deathLimits.strikeMemorySeconds)
            return 0;
        return it->second.count;
    }

    // Why `target` was called off for `name`, or empty when another target (or
    // nothing) is refused.
    std::string RefusedReason(std::string const& name, std::string const& target) const
    {
        auto const it = _refused.find(name);
        return it == _refused.end() || it->second.target != target ? std::string()
                                                                   : it->second.reason;
    }

    // Seconds since `target` was refused for `name`, or -1 when unrefused or
    // scoped to a different map.
    std::int64_t SecondsSinceRefused(std::string const& name, std::string const& target,
                                     std::int64_t now,
                                     std::optional<std::uint32_t> map = std::nullopt) const
    {
        auto const it = _refused.find(name);
        if (it == _refused.end() || it->second.target != target ||
            (map && it->second.fromMap && map != it->second.fromMap))
            return -1;
        return now - it->second.at;
    }

    bool HasRefusal(std::string const& name) const { return _refused.count(name) != 0; }

    // Rate-limit refusal log lines without changing refusal enforcement.
    bool SayRefusalAgain(std::string const& name, std::int64_t now)
    {
        auto const it = _refused.find(name);
        if (it == _refused.end())
            return false;
        if (it->second.said && now - it->second.said < _config.saySeconds)
            return false;
        it->second.said = now;
        return true;
    }

    // Record the leader intent urgency holding `target` off `name`. Keeps
    // accumulated no-progress state intact while `target` stays the same.
    void NoteUrgency(std::string const& name, std::string const& target,
                     std::string const& urgency)
    {
        NoProgressBackoff& backoff = _noProgressBackoff[name];
        if (backoff.target != target)
        {
            backoff.target = target;
            backoff.state = OverseerDecisions::TravelNoProgressBackoffState{};
        }
        backoff.urgency = urgency;
    }

    // Record one no-progress release at `(x, y)` and return true when the
    // backoff ceiling triggers.
    bool NoteNoProgressRelease(std::string const& name, std::string const& target, float x,
                               float y, std::int64_t now)
    {
        NoProgressBackoff& backoff = _noProgressBackoff[name];
        if (backoff.target != target)
        {
            backoff.target = target;
            backoff.state = OverseerDecisions::TravelNoProgressBackoffState{};
            backoff.urgency.clear();
        }
        OverseerDecisions::TravelFeet const feet{x, y};
        return OverseerDecisions::TravelNoProgressBackoffStep(
                   backoff.state, static_cast<time_t>(now), _config.noProgressReleaseLimit,
                   static_cast<time_t>(_config.noProgressCooldownSeconds), backoff.urgency,
                   &feet) == OverseerDecisions::TravelNoProgressBackoffAction::Backoff;
    }

    // Count one unresolvable refusal of `target` on `mapId` and return true
    // when the poison-aim breaker trips.
    bool NoteUnresolvedAim(std::string const& name, std::string const& target, bool runOwned,
                           std::uint32_t mapId, std::int64_t now)
    {
        return OverseerDecisions::PoisonAimStep(_poisonAims[name], target, runOwned, mapId, now);
    }

    // Charge one poll of economy errand time and return whether the character
    // has overspent its rolling budget.
    bool NoteEconomySpend(std::string const& name, std::int64_t heldSeconds, std::int64_t now)
    {
        OverseerDecisions::ErrandSpend& spend = _spend[name];
        spend = OverseerDecisions::ErrandSpendAfter(spend, static_cast<time_t>(now), heldSeconds,
                                                    _config.budgetLimits);
        return OverseerDecisions::ErrandOverspent(spend, _config.budgetLimits);
    }

private:
    static constexpr std::size_t MAX_COLUMN_LEN = 255;

    void Persist(std::string const& name)
    {
        StoredRefusalRow row;
        row.name = name;
        auto const refused = _refused.find(name);
        if (refused != _refused.end())
        {
            row.refusedTarget = refused->second.target.substr(0, MAX_COLUMN_LEN);
            row.reason = refused->second.reason.substr(0, MAX_COLUMN_LEN);
            row.refusedAt = refused->second.at;
        }
        auto const lethal = _lethal.find(name);
        if (lethal != _lethal.end())
        {
            row.strikeTarget = lethal->second.target.substr(0, MAX_COLUMN_LEN);
            row.strikes = lethal->second.count;
            row.struckAt = lethal->second.at;
        }
        auto const kept = _routeRatio.find(name);
        if (kept != _routeRatio.end())
        {
            row.routeRatioTarget = kept->second.target.substr(0, MAX_COLUMN_LEN);
            row.routeRatio = kept->second.ratio;
        }
        row.refusedUntil = OverseerDecisions::TravelRefusalEndsAt(
            row.refusedAt, _config.deathLimits.cooloffSeconds);
        _store.Save(row);
    }

    struct Refusal
    {
        std::string target;
        std::string reason;
        std::int64_t at{0};
        std::int64_t said{0};
        std::optional<std::uint32_t> fromMap;
    };

    struct RouteRatio
    {
        std::string target;
        float ratio{0.f};
    };

    struct LethalStrike
    {
        std::string target;
        std::uint32_t count{0};
        std::int64_t at{0};
    };

    struct NoProgressBackoff
    {
        std::string target;
        std::string urgency;
        OverseerDecisions::TravelNoProgressBackoffState state;
    };

    RefusalStore& _store;
    Config _config;
    std::map<std::string, std::string> _claimRefusalSaid;
    std::map<std::string, Refusal> _refused;
    std::unordered_map<std::string, LethalStrike> _lethal;
    std::map<std::string, RouteRatio> _routeRatio;
    std::map<std::string, NoProgressBackoff> _noProgressBackoff;
    std::map<std::string, OverseerDecisions::PoisonAimState> _poisonAims;
    std::map<std::string, OverseerDecisions::ErrandSpend> _spend;
};

}  // namespace OverseerTravelRefusal

#endif
