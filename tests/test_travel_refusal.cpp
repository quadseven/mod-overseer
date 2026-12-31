/*
 * Characterization tests for the Travel Refusal and Circuit-Breaker Ledger (#1839).
 *
 * Refusals, consecutive lethal strikes, planned route ratios, no-progress
 * backoff, poison-aim streaks, and economy errand spend are one failure-memory
 * concept that used to sit across six maps and inline SQL inside
 * TravelAimBook. This file drives those rules through
 * OverseerTravelRefusal::TravelRefusalBook against InMemoryRefusalStore, and
 * pins that no overseer_travel_refusal SQL lives outside DatabaseRefusalStore.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_travel_refusal.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using OverseerDecisions::ErrandBudgetLimits;
using OverseerDecisions::ErrandDeathLimits;
using OverseerDecisions::POISON_AIM_LIMITS;
using OverseerDecisions::TravelOwner;
using OverseerTravelRefusal::ClaimRefusalCheck;
using OverseerTravelRefusal::InMemoryRefusalStore;
using OverseerTravelRefusal::RestoredNotice;
using OverseerTravelRefusal::StoredRefusalRow;
using OverseerTravelRefusal::TravelRefusalBook;

namespace
{

int failures = 0;
constexpr std::int64_t T0 = 1000000;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

std::string Read(char const* path)
{
    std::ifstream source(path);
    std::stringstream text;
    text << source.rdbuf();
    return text.str();
}

// A REFUSAL ABOUT THE GROUND ENDS WHERE THE GROUND DOES (mod-overseer#1534). A
// member called off its errand for falling through the air or standing under a city
// used its hearthstone, stood in the city again, and was still refused its errand for
// the rest of the quarter hour; `follow` had it meanwhile and took it to the same edge.
void ALandedStoneLiftsOnlyWhatWasAboutTheGround()
{
    for (char const* reason :
         {OverseerDecisions::ErrandCarriedThroughAir, OverseerDecisions::ErrandOntoThePlane,
          OverseerDecisions::ErrandBelowTheWorld})
    {
        InMemoryRefusalStore store;
        TravelRefusalBook ledger(store);
        ledger.Refuse("Zug", "at:0:1.0,2.0,3.0", reason, T0);
        ledger.NoteLethal("Zug", "vendor", T0);
        Check("before the stone: refused",
              ledger.CheckClaim("Zug", "at:0:1.0,2.0,3.0", TravelOwner::TownTrip, false, T0 + 60)
                  .refuse);
        Check("the lifted errand is named",
              ledger.LiftGroundRefusal("Zug") == "at:0:1.0,2.0,3.0");
        Check("after the stone: claimed again",
              !ledger.CheckClaim("Zug", "at:0:1.0,2.0,3.0", TravelOwner::TownTrip, false, T0 + 61)
                   .refuse);
        Check("the deaths it counted stay", ledger.LethalStrikes("Zug", "vendor", T0 + 61) == 1);
        Check("lifted once", ledger.LiftGroundRefusal("Zug").empty());
        TravelRefusalBook after(store);
        after.Restore(T0 + 62);
        Check("a restart does not bring it back", !after.HasRefusal("Zug"));
        Check("nor lose the deaths", after.LethalStrikes("Zug", "vendor", T0 + 62) == 1);
    }

    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);
    Check("nothing refused: nothing lifted", ledger.LiftGroundRefusal("Grug").empty());
    for (char const* reason :
         {"it was killing this character", OverseerDecisions::ErrandLethalRoad,
          OverseerDecisions::PortalRoomGateRefused})
    {
        ledger.Refuse("Grug", "vendor", reason, T0);
        Check("a refusal about the errand itself is kept",
              ledger.LiftGroundRefusal("Grug").empty() && ledger.HasRefusal("Grug"));
    }
}

void ClaimLogsFollowTheLastFencePerCharacter()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);
    ledger.Refuse("Ann", "vendor", "lethal", T0);
    ledger.Refuse("Ben", "vendor", "lethal", T0);
    auto poll = [&](char const* name, int elapsed) {
        return ledger.CheckClaim(name, "vendor", TravelOwner::TownTrip, false, T0 + elapsed);
    };

    Check("first refusal is logged", poll("Ann", 1).shouldLog);
    Check("another character has independent logging", poll("Ben", 2).shouldLog);
    auto const repeat = poll("Ann", 3);
    Check("repeat is blocked quietly", repeat.refuse && !repeat.shouldLog);
    Check("a different fence replaces the diagnostic",
          ledger.NoteClaimRefused("Ann", "errand 'banker'") &&
          ledger.ClaimRefusal("Ann") == "errand 'banker' is outstanding");
    Check("unchanged fence is quiet", !ledger.NoteClaimRefused("Ann", "errand 'banker'"));
    Check("returning to the drive refusal logs again", poll("Ann", 4).shouldLog);
    auto const allowed = ledger.CheckClaim("Ann", "banker", TravelOwner::TownTrip, false, T0 + 5);
    Check("passing the check alone does not clear the last fence",
          !allowed.refuse && !allowed.shouldLog &&
          ledger.ClaimRefusal("Ann") == "the drive's refusal of 'vendor' is outstanding");
    ledger.NoteClaimWritten("Ann");
    Check("writing resets only this character's diagnostic",
          ledger.ClaimRefusal("Ann").empty() && poll("Ann", 6).shouldLog && !poll("Ben", 6).shouldLog);
}

void ARefusalBlocksReClaimAndPersistsRow()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);
    ErrandDeathLimits const limits{};

    Check("starts with no refusal", !ledger.HasRefusal("Ann"));
    Check("seconds since refused is -1 before any refusal",
          ledger.SecondsSinceRefused("Ann", "vendor", T0) == -1);
    Check("reason is empty before any refusal", ledger.RefusedReason("Ann", "vendor").empty());

    ledger.Refuse("Ann", "vendor", "it was killing this character", T0);
    Check("refusal is recorded and persisted once",
          ledger.HasRefusal("Ann") && store.saves == 1);
    Check("persisted row carries target, reason, refusedAt and refusedUntil",
          store.rows["Ann"].refusedTarget == "vendor" &&
              store.rows["Ann"].reason == "it was killing this character" &&
              store.rows["Ann"].refusedAt == T0 &&
              store.rows["Ann"].refusedUntil == T0 + limits.cooloffSeconds);
    Check("refused reason is target-scoped",
          ledger.RefusedReason("Ann", "vendor") == "it was killing this character" &&
              ledger.RefusedReason("Ann", "banker").empty());
    Check("seconds since refused advances with the clock",
          ledger.SecondsSinceRefused("Ann", "vendor", T0 + 120) == 120 &&
              ledger.SecondsSinceRefused("Ann", "banker", T0 + 120) == -1);

    ClaimRefusalCheck const blocked =
        ledger.CheckClaim("Ann", "vendor", TravelOwner::TownTrip, false, T0 + 120);
    Check("claim of the refused aim is blocked inside cool-off",
          blocked.refuse && blocked.reason == "it was killing this character" &&
              blocked.coolOffRemaining == limits.cooloffSeconds - 120);

    ClaimRefusalCheck const otherTarget =
        ledger.CheckClaim("Ann", "banker", TravelOwner::TownTrip, false, T0 + 120);
    Check("claim of another aim is not blocked", !otherTarget.refuse);

    ClaimRefusalCheck const lifted = ledger.CheckClaim(
        "Ann", "vendor", TravelOwner::TownTrip, false, T0 + limits.cooloffSeconds);
    Check("claim succeeds once the cool-off lifts", !lifted.refuse);
}

void AMapScopedRefusalIsScopedToItsOriginMapAndDeferredFromClaim()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);

    ledger.Refuse("Ben", "at:0:10,20,30", "unreachable from Eastern Kingdoms", T0, 0u);
    Check("same-map query sees the refusal age",
          ledger.SecondsSinceRefused("Ben", "at:0:10,20,30", T0 + 60, 0u) == 60);
    Check("unspecified-map query still sees the refusal age",
          ledger.SecondsSinceRefused("Ben", "at:0:10,20,30", T0 + 60) == 60);
    Check("other-map query does not see a map-scoped refusal",
          ledger.SecondsSinceRefused("Ben", "at:0:10,20,30", T0 + 60, 1u) == -1);

    ClaimRefusalCheck const check =
        ledger.CheckClaim("Ben", "at:0:10,20,30", TravelOwner::TownTrip, false, T0 + 60);
    Check("map-scoped refusal is left to the drive instead of blocked at claim time",
          !check.refuse);
}

void LethalStrikesEscalateCooloffSurviveEconomyRefusalAndExpire()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);
    ErrandDeathLimits const limits{};

    std::uint32_t const first = ledger.NoteLethal("Cora", "vendor", T0);
    Check("first lethal strike counts as 1 and persists",
          first == 1 && ledger.LethalStrikes("Cora", "vendor", T0 + 10) == 1 &&
              store.rows["Cora"].strikes == 1 && store.rows["Cora"].strikeTarget == "vendor");

    std::uint32_t const second = ledger.NoteLethal("Cora", "vendor", T0 + 600);
    ledger.Refuse("Cora", "vendor", "it was killing this character", T0 + 600);
    Check("second lethal strike on same target escalates to 2",
          second == 2 && ledger.LethalStrikes("Cora", "vendor", T0 + 610) == 2);

    // Default single-strike cool-off is 15 min (900s); second strike doubles it to 30 min (1800s).
    ClaimRefusalCheck const escalated =
        ledger.CheckClaim("Cora", "vendor", TravelOwner::TownTrip, false, T0 + 600 + 900);
    Check("escalated second strike keeps claim blocked past single-strike cool-off",
          escalated.refuse && escalated.coolOffRemaining == 900);

    // An economy refusal overwrites the refusal entry without forgetting the lethal strike.
    ledger.Refuse("Cora", "banker", "economy budget", T0 + 700);
    Check("economy refusal keeps the previous lethal strike intact",
          ledger.LethalStrikes("Cora", "vendor", T0 + 710) == 2 &&
              store.rows["Cora"].strikeTarget == "vendor" && store.rows["Cora"].strikes == 2);

    // Strikes expire at strikeMemorySeconds.
    Check("lethal strike ages out at strikeMemorySeconds",
          ledger.LethalStrikes("Cora", "vendor", T0 + 600 + limits.strikeMemorySeconds) == 0);
    std::uint32_t const afterExpiry =
        ledger.NoteLethal("Cora", "vendor", T0 + 600 + limits.strikeMemorySeconds);
    Check("a lethal strike after memory expiry restarts at 1", afterExpiry == 1);

    std::uint32_t const switched = ledger.NoteLethal("Cora", "repair", T0 + 600 + limits.strikeMemorySeconds + 10);
    Check("a lethal strike on a different target restarts at 1",
          switched == 1 && ledger.LethalStrikes("Cora", "vendor", T0 + 600 + limits.strikeMemorySeconds + 20) == 0);
}

void AGuardAimAndActiveRunOwnersReceiveExpectedClaimDeference()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);

    ledger.Refuse("Dan", "guard:0:1,2,3", "operator guard", T0);
    Check("a guard aim is never refused at claim time",
          !ledger.CheckClaim("Dan", "guard:0:1,2,3", TravelOwner::TownTrip, false, T0 + 10).refuse);

    ledger.Refuse("Dan", "at:0:5,6,7", "deaths on approach", T0);
    for (TravelOwner owner : {TravelOwner::Run, TravelOwner::WalkBackIn, TravelOwner::Exit,
                              TravelOwner::CatchUp, TravelOwner::HomeErrand})
    {
        Check("answered-for owner gets run deference while a run is active",
              !ledger.CheckClaim("Dan", "at:0:5,6,7", owner, true, T0 + 10).refuse);
        Check("answered-for owner is refused when no run is active",
              ledger.CheckClaim("Dan", "at:0:5,6,7", owner, false, T0 + 10).refuse);
    }
    Check("town trip does not receive run deference even while a run is active",
          ledger.CheckClaim("Dan", "at:0:5,6,7", TravelOwner::TownTrip, true, T0 + 10).refuse);

    // Lazy run probe: anyActiveRun must only be called for a matching, non-map-scoped
    // refusal whose owner is eligible for run deference.
    unsigned runQueries = 0;
    auto probe = [&]() {
        ++runQueries;
        return true;
    };
    Check("unrefused character skips active-run probe",
          !ledger.CheckClaim("Nobody", "at:0:5,6,7", TravelOwner::Run, probe, T0 + 10).refuse &&
              runQueries == 0);
    Check("non-run owner skips active-run probe",
          ledger.CheckClaim("Dan", "at:0:5,6,7", TravelOwner::TownTrip, probe, T0 + 10).refuse &&
              runQueries == 0);
    ledger.Refuse("DanMap", "at:0:5,6,7", "cross-map", T0, 0u);
    Check("map-scoped refusal skips active-run probe",
          !ledger.CheckClaim("DanMap", "at:0:5,6,7", TravelOwner::Run, probe, T0 + 10).refuse &&
              runQueries == 0);
    Check("run-eligible owner on matching refusal invokes active-run probe once",
          !ledger.CheckClaim("Dan", "at:0:5,6,7", TravelOwner::Run, probe, T0 + 10).refuse &&
              runQueries == 1);
}

void RestartRestoreRebuildsLiveRefusalsAndStrikesAndResetsSayThrottle()
{
    InMemoryRefusalStore store;
    ErrandDeathLimits const limits{};
    {
        TravelRefusalBook beforeRestart(store);
        beforeRestart.NoteLethal("Eve", "vendor", T0);
        beforeRestart.Refuse("Eve", "vendor", "lethal road", T0);
        Check("initial say returns true before restart", beforeRestart.SayRefusalAgain("Eve", T0));
        Check("second say inside throttle returns false",
              !beforeRestart.SayRefusalAgain("Eve", T0 + 30));

        // Add an expired row and a future-dated row directly into the store.
        StoredRefusalRow expired;
        expired.name = "Old";
        expired.refusedTarget = "vendor";
        expired.reason = "stale";
        expired.refusedAt = T0 - limits.strikeMemorySeconds - 10;
        expired.strikeTarget = "vendor";
        expired.strikes = 2;
        expired.struckAt = T0 - limits.strikeMemorySeconds - 10;
        store.rows["Old"] = expired;

        StoredRefusalRow future;
        future.name = "ClockSkew";
        future.refusedTarget = "vendor";
        future.reason = "future";
        future.refusedAt = T0 + 500;
        store.rows["ClockSkew"] = future;
    }

    TravelRefusalBook afterRestart(store);
    std::vector<RestoredNotice> const restored = afterRestart.Restore(T0 + 60);
    Check("restore loads from the store once", store.loads == 1);
    Check("restore returns exactly the one live refusal",
          restored.size() == 1 && restored[0].name == "Eve" && restored[0].target == "vendor" &&
              restored[0].reason == "lethal road" && restored[0].ageSeconds == 60);
    Check("restored strike and refusal block claim after restart",
          afterRestart.LethalStrikes("Eve", "vendor", T0 + 60) == 1 &&
              afterRestart.CheckClaim("Eve", "vendor", TravelOwner::TownTrip, false, T0 + 60).refuse);
    Check("restored refusal resets say throttle so first re-issue after restart is logged",
          afterRestart.SayRefusalAgain("Eve", T0 + 60));
    Check("expired and future rows are not restored",
          !afterRestart.HasRefusal("Old") && afterRestart.LethalStrikes("Old", "vendor", T0 + 60) == 0 &&
              !afterRestart.HasRefusal("ClockSkew"));
}

void RouteRatioDeduplicatesUnchangedWritesAndTruncatesLongStrings()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);

    ledger.NoteRouteRatio("Fay", "vendor", 4.5f);
    Check("first route ratio writes once",
          store.saves == 1 && store.rows["Fay"].routeRatioTarget == "vendor" &&
              std::fabs(store.rows["Fay"].routeRatio - 4.5f) < 0.001f);

    ledger.NoteRouteRatio("Fay", "vendor", 4.5f);
    Check("unchanged route ratio skips store write", store.saves == 1);

    ledger.NoteRouteRatio("Fay", "vendor", 6.25f);
    Check("changed route ratio writes again",
          store.saves == 2 && std::fabs(store.rows["Fay"].routeRatio - 6.25f) < 0.001f);

    std::string const huge(300, 'x');
    ledger.Refuse("Fay", huge, huge, T0);
    Check("persisted target and reason are truncated to 255 chars",
          store.rows["Fay"].refusedTarget.size() == 255 && store.rows["Fay"].reason.size() == 255);
}

void SayRefusalAgainThrottlesLoggingPerCharacter()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);

    Check("say returns false when character has no refusal", !ledger.SayRefusalAgain("Gus", T0));
    ledger.Refuse("Gus", "vendor", "lethal", T0);
    Check("first say returns true", ledger.SayRefusalAgain("Gus", T0));
    Check("say within 120s returns false", !ledger.SayRefusalAgain("Gus", T0 + 119));
    Check("say at 120s returns true", ledger.SayRefusalAgain("Gus", T0 + 120));

    ledger.Refuse("Gus", "vendor", "lethal", T0 + 125);
    Check("a fresh refusal resets the say throttle", ledger.SayRefusalAgain("Gus", T0 + 125));
}

void NoProgressBackoffPreservesStateUnderSameUrgencyAndSameSpot()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);
    ErrandDeathLimits const limits{};

    ledger.NoteUrgency("Hal", "vendor", "town trip");
    Check("release 1 does not back off", !ledger.NoteNoProgressRelease("Hal", "vendor", 10.f, 20.f, T0));
    // Repeated urgency note for the same target preserves accumulated release count.
    ledger.NoteUrgency("Hal", "vendor", "town trip");
    Check("release 2 does not back off", !ledger.NoteNoProgressRelease("Hal", "vendor", 10.f, 20.f, T0 + 30));
    Check("release 3 triggers backoff", ledger.NoteNoProgressRelease("Hal", "vendor", 10.f, 20.f, T0 + 60));

    // After cooldown lapses under the same urgency on the same spot, one release backs off again.
    std::int64_t const afterCooldown = T0 + 60 + limits.cooloffSeconds + 1;
    ledger.NoteUrgency("Hal", "vendor", "town trip");
    Check("first release after cooldown lapse under same urgency backs off at once",
          ledger.NoteNoProgressRelease("Hal", "vendor", 10.f, 20.f, afterCooldown));

    // Switching target resets the backoff state.
    Check("switching to a new target restarts count at 1",
          !ledger.NoteNoProgressRelease("Hal", "banker", 10.f, 20.f, afterCooldown + 10));
}

void PoisonAimBreakerTripsOnlyOnSustainedUnclaimedLoop()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);

    std::string const poison = "at:36:1,2,3";
    Check("claimed aim never trips poison breaker",
          !ledger.NoteUnresolvedAim("Ivy", poison, true, 0u, T0));

    bool tripped = false;
    std::int64_t t = T0;
    for (std::uint32_t i = 0; i < POISON_AIM_LIMITS.refusals; ++i)
    {
        tripped = ledger.NoteUnresolvedAim("Ivy", poison, false, 0u, t);
        if (i + 1 < POISON_AIM_LIMITS.refusals)
            Check("does not trip before refusal threshold", !tripped);
        t += 20;  // 19 * 20 = 380s >= minSeconds (300s), step 20s <= gapSeconds (120s)
    }
    Check("trips on sustained unclaimed refusal loop", tripped);
}

void EconomySpendDrainsAcrossIdleGapsAndTripsAtBudget()
{
    InMemoryRefusalStore store;
    TravelRefusalBook ledger(store);
    ErrandBudgetLimits const budget{};

    Check("small spend is within budget", !ledger.NoteEconomySpend("Jo", 60, T0));
    Check("reaching spendSeconds trips overspend",
          ledger.NoteEconomySpend("Jo", budget.spendSeconds, T0 + 15));
    // After two full windows idle, spend drains back to zero.
    Check("idle gap drains bucket back below budget",
          !ledger.NoteEconomySpend("Jo", 15, T0 + 15 + budget.windowSeconds * 2));
}

void OnlyTheDatabaseRefusalAdapterTouchesTheTableAndBookHoldsNoDuplicateMaps()
{
    std::string const source = Read("src/mod_overseer.cpp");
    Check("src/mod_overseer.cpp is readable", !source.empty());
    if (source.empty())
        return;

    std::size_t const adapterStart = source.find("class DatabaseRefusalStore final");
    std::size_t const adapterEnd =
        adapterStart == std::string::npos ? adapterStart : source.find("\n};\n", adapterStart);
    Check("DatabaseRefusalStore exists in src/mod_overseer.cpp",
          adapterStart != std::string::npos && adapterEnd != std::string::npos);
    if (adapterStart == std::string::npos || adapterEnd == std::string::npos)
        return;

    std::string const adapterBody = source.substr(adapterStart, adapterEnd - adapterStart);
    Check("DatabaseRefusalStore reads from overseer_travel_refusal",
          adapterBody.find("FROM overseer_travel_refusal") != std::string::npos);
    Check("DatabaseRefusalStore writes synchronously via DirectExecute",
          adapterBody.find("REPLACE INTO overseer_travel_refusal") != std::string::npos &&
              adapterBody.find("CharacterDatabase.DirectExecute(") != std::string::npos);
    Check("DatabaseRefusalStore guards absent table",
          adapterBody.find("if (!_tablePresent)") != std::string::npos);

    // Every SQL statement naming overseer_travel_refusal must live inside DatabaseRefusalStore.
    for (char const* sql : {"FROM overseer_travel_refusal", "INTO overseer_travel_refusal"})
    {
        std::size_t pos = 0;
        int inside = 0;
        while ((pos = source.find(sql, pos)) != std::string::npos)
        {
            if (pos >= adapterStart && pos < adapterEnd)
            {
                ++inside;
            }
            else
            {
                std::printf("FAIL %s appears outside DatabaseRefusalStore\n", sql);
                ++failures;
            }
            pos += 1;
        }
        Check("SQL clause appears exactly once inside DatabaseRefusalStore", inside == 1);
    }
    for (char const* forbiddenSql : {"UPDATE overseer_travel_refusal",
                                     "DELETE FROM overseer_travel_refusal",
                                     "JOIN overseer_travel_refusal",
                                     "FROM `overseer_travel_refusal`",
                                     "INTO `overseer_travel_refusal`",
                                     "UPDATE `overseer_travel_refusal`",
                                     "JOIN `overseer_travel_refusal`"})
    {
        std::size_t pos = 0;
        while ((pos = source.find(forbiddenSql, pos)) != std::string::npos)
        {
            if (pos < adapterStart || pos >= adapterEnd)
            {
                std::printf("FAIL %s appears outside DatabaseRefusalStore\n", forbiddenSql);
                ++failures;
            }
            pos += 1;
        }
    }

    std::size_t const bookStart = source.find("class TravelAimBook\n{");
    std::size_t const bookEnd =
        bookStart == std::string::npos ? bookStart : source.find("\n};\n", bookStart);
    Check("TravelAimBook exists", bookStart != std::string::npos && bookEnd != std::string::npos);
    if (bookStart == std::string::npos || bookEnd == std::string::npos)
        return;
    std::string const bookBody = source.substr(bookStart, bookEnd - bookStart);
    Check("TravelAimBook owns TravelRefusalBook and no duplicate failure-memory maps",
          bookBody.find("OverseerTravelRefusal::TravelRefusalBook") != std::string::npos &&
              bookBody.find("std::map<std::string, Refusal> _refused;") == std::string::npos &&
              bookBody.find("std::unordered_map<std::string, LethalStrike> _lethal;") ==
                  std::string::npos &&
              bookBody.find("std::map<std::string, RouteRatio> _routeRatio;") ==
                  std::string::npos &&
              bookBody.find("std::map<std::string, NoProgressBackoff> _noProgressBackoff;") ==
                  std::string::npos &&
              bookBody.find("std::map<std::string, OverseerDecisions::PoisonAimState> _poisonAims;") ==
                  std::string::npos &&
              bookBody.find("std::map<std::string, OverseerDecisions::ErrandSpend> _spend;") ==
                  std::string::npos &&
              bookBody.find("bool _keepRefusals") == std::string::npos);
}

}  // namespace

int main()
{
    ALandedStoneLiftsOnlyWhatWasAboutTheGround();
    ClaimLogsFollowTheLastFencePerCharacter();
    ARefusalBlocksReClaimAndPersistsRow();
    AMapScopedRefusalIsScopedToItsOriginMapAndDeferredFromClaim();
    LethalStrikesEscalateCooloffSurviveEconomyRefusalAndExpire();
    AGuardAimAndActiveRunOwnersReceiveExpectedClaimDeference();
    RestartRestoreRebuildsLiveRefusalsAndStrikesAndResetsSayThrottle();
    RouteRatioDeduplicatesUnchangedWritesAndTruncatesLongStrings();
    SayRefusalAgainThrottlesLoggingPerCharacter();
    NoProgressBackoffPreservesStateUnderSameUrgencyAndSameSpot();
    PoisonAimBreakerTripsOnlyOnSustainedUnclaimedLoop();
    EconomySpendDrainsAcrossIdleGapsAndTripsAtBudget();
    OnlyTheDatabaseRefusalAdapterTouchesTheTableAndBookHoldsNoDuplicateMaps();
    if (failures)
    {
        std::printf("test_travel_refusal: %d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("test_travel_refusal: all cases passed\n");
    return EXIT_SUCCESS;
}
