#include "overseer_decisions.h"
#include "overseer_movement_ownership.h"
#include <cstdint>
#include <ctime>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

using namespace OverseerDecisions;
#define LOG_INFO(...) ((void)0)
#define LOG_ERROR(...) ((void)0)

// OWNER_KIND

constexpr ErrandDeathLimits ERRAND_DEATH_LIMITS{};
constexpr time_t TRAVEL_LANDED_CEILING_SECONDS = 15 * 60;

using ObjectGuid = uint64_t;
using NPCFlags = uint32_t;
constexpr NPCFlags UNIT_NPC_FLAG_NONE = 0;

struct Player
{
    ObjectGuid reachableCounter;
    NPCFlags reachableFlag;
    bool alive{true}, inFlight{false}, teleporting{false};

    bool IsAlive() const { return alive; }
    bool IsInFlight() const { return inFlight; }
    bool IsBeingTeleported() const { return teleporting; }
    Player const* GetNPCIfCanInteractWith(ObjectGuid guid, NPCFlags flag) const
    {
        return guid == reachableCounter && flag == reachableFlag ? this : nullptr;
    }
};

struct Book;
Book* activeBook = nullptr;
// The adapter's one run query, which TravelAimBook::Claim asks too (#1573).
bool anyActiveRun = false;
bool AnyActiveDungeonRun() { return anyActiveRun; }
OverseerMovement::MovementOwnership& MovementOwner();
void LogLeaderAsk(std::string const&, LeaderIntentKind, std::string const&,
                  std::string const&, std::string const&,
                  OverseerMovement::LeaderIntentSnapshot const&,
                  LeaderIntentVerdict const&, time_t)
{
}

// The column is the movement ownership module's in-memory adapter (#1312);
// the real module decides whether a claim or a release writes.
struct Book
{
    // BOOK_TYPES
    struct State { std::string target; };
    std::map<std::string, Refusal> _refused;
    std::map<std::string, LethalStrike> _lethal;
    std::map<std::string, LastWrite> _lastWrite;
    std::map<std::string, State> _state;
    std::map<std::string, ErrandEnd> _lastEnd;
    std::map<std::string, Landing> _landed;
    std::map<std::string, RememberedCounterArrival> _counterArrivals;
    std::map<std::string, LandedPointState> _landedPoints;
    uint64_t _endSerial{0};
    unsigned persisted{0};
    mutable OverseerMovement::InMemoryAimColumn column;
    OverseerMovement::MovementOwnership _wheel{column, 45};
    std::map<std::string, std::string> _claimRefusalSaid, _aimTooLongSaid;
    LeaderIntentKind LeaderIntentNow(std::string const&) const { return LeaderIntentKind::None; }
    void EndLeaderColumnIntent(std::string const&, std::string const&) {}
    void KeepRefusal(std::string const&) { ++persisted; }
    // The adapter reads the column through RosterAimColumn; here it is the
    // in-memory one.
    std::string CurrentTravelNpc(std::string const& name) const { return column.Read(name); }
    Book() { activeBook = this; }
    // BOOK_METHODS
};

OverseerMovement::MovementOwnership& MovementOwner()
{
    return activeBook->_wheel;
}

struct Adapter
{
    Book _travelAims;
    bool active{false}, catching{false}, home{false};
    bool AnyActiveRun() const { return active; }
    bool IsCatchingUp(std::string const&) const { return catching; }
    bool IsWalkingHome(std::string const&) const { return home; }
    ErrandDeathToll Assemble(std::string const& name, std::string const& target,
                            bool guarded)
    {
        // TOLL_ASSEMBLY
        return toll;
    }
};

unsigned failures = 0;
void Check(bool ok, char const* context, TravelOwner owner, bool active)
{
    if (!ok)
    {
        std::cerr << "FAIL " << context << " owner=" << static_cast<int>(owner)
                  << " active=" << active << '\n';
        ++failures;
    }
}

int main()
{
    for (auto owner : {TravelOwner::TownTrip, TravelOwner::Respec,
                       TravelOwner::TrainingStop, TravelOwner::Run,
                       TravelOwner::WalkBackIn, TravelOwner::Exit,
                       TravelOwner::CatchUp, TravelOwner::HomeErrand})
    {
        for (bool active : {false, true})
        {
            Adapter a;
            a.active = active;
            anyActiveRun = active;
            a.catching = owner == TravelOwner::CatchUp;
            a.home = owner == TravelOwner::HomeErrand;
            auto& book = a._travelAims;
            auto claim = [&] {
                book.column.columns["Leader"].clear();
                Check(book.Claim("Leader", "vendor", owner), "fixture claim accepted", owner, active);
                book._state["Leader"] = {"vendor"};
            };
            claim();
            // The production cache can reuse an accepted claim without another
            // intent request; it must retain the previously recorded owner.
            TravelOwner held = TravelOwner::TownTrip;
            Check(book.Claim("Leader", "vendor", owner) &&
                      book.ClaimedBy("Leader", "vendor", held) && held == owner,
                  "cached accepted claim retains owner", owner, active);
            auto toll = a.Assemble("Leader", "vendor", false);
            toll.deaths = 3;
            bool const run = TravelOwnerIsALiveRun(owner);
            auto const wanted = active
                ? (run ? ErrandDeathRemedy::DeclineRunOwned
                       : (a.catching || a.home ? ErrandDeathRemedy::EndCatchUp
                                              : ErrandDeathRemedy::Release))
                : ErrandDeathRemedy::Release;
            Check(ErrandDeathBreaker(toll, {}).remedy == wanted,
                  "three-death remedy", owner, active);
            auto guarded = a.Assemble("Leader", "vendor", true);
            guarded.deaths = 3;
            Check(ErrandDeathBreaker(guarded, {}).remedy == ErrandDeathRemedy::Continue,
                  "guard remains", owner, active);
            auto different = a.Assemble("Leader", "banker", false);
            different.deaths = 3;
            Check(ErrandDeathBreaker(different, {}).remedy == ErrandDeathRemedy::Release,
                  "changed target is not owned", owner, active);
            // A claim without an owner cannot exist any more: the module
            // keeps the aim and its owner as one record (#1312), so the
            // legacy missing-claimant case is unrepresentable.
            claim();
            if (run || a.catching || a.home)
                continue;
            book.Refuse("Leader", "vendor", "it was killing this character");
            book.Release("Leader", "death-breaker replay");
            Check(book.column.columns["Leader"].empty() && !book.RunOwns("Leader", "vendor") &&
                  book._state.empty(),
                  "release clears claim and column", owner, active);
            Check(book.persisted == 1 && book.SecondsSinceRefused("Leader", "vendor") >= 0,
                  "release retains persisted refusal", owner, active);
            // The book itself no longer claims an aim its drive refuses
            // (#1573): the claim is not written and the leader is not taken.
            book.column.columns["Leader"].clear();
            Check(!book.Claim("Leader", "vendor", owner) &&
                      book.column.columns["Leader"].empty(),
                  "the book does not claim a refused aim again", owner, active);
            // Simulate another writer claiming the same aim on the next poll,
            // through the module's own lease.
            book.column.columns["Leader"].clear();
            MovementOwner().Claim("Leader", "vendor", owner, false, std::time(nullptr));
            book._state["Leader"] = {"vendor"};
            auto reissued = a.Assemble("Leader", "vendor", false);
            reissued.sinceRefused = book.SecondsSinceRefused("Leader", "vendor");
            reissued.strikes = 1;
            Check(ErrandDeathBreaker(reissued, {}).remedy == ErrandDeathRemedy::RefuseReissue,
                  "reissue is refused before any new death", owner, active);
            book.Release("Leader", "refused reissue");
            Check(book.column.columns["Leader"].empty(),
                  "refused reissue clears column again", owner, active);
        }
    }
    // AI-REVIEW 2026-11-01 [claude-haiku-5-5] EO-CLAIM-HEAD (PR #1306):
    // Run the full Claim, including its early refusals, before replaying death handling.
    for (unsigned refusal = 0; refusal < 4; ++refusal)
    {
        Adapter a;
        auto& book = a._travelAims;
        book.column.columns["Leader"] = refusal == 1 ? "banker" : "";
        auto const before = book.column.columns["Leader"];
        book.column.learnSkills["Leader"] = refusal == 2 ? 1 : 0;
        if (refusal == 3)
        {
            book._wheel.ConfigureLeaderIntents(true, LeaderIntentLimits{});
            book._wheel.SetLeaders({"Leader"});
            book._wheel.AskForLeader("Leader", LeaderIntentKind::OperatorOrder,
                                     "operator", "stay", "operator pin", std::time(nullptr));
        }
        auto const aim = refusal == 0 ? std::string(33, 'x') : "vendor";
        TravelOwner held = TravelOwner::TownTrip;
        Check(!book.Claim("Leader", aim, TravelOwner::TownTrip) &&
              !book.ClaimedBy("Leader", aim, held) && book.column.writes == 0 &&
              book.column.columns["Leader"] == before,
              "refused claim leaves owner and column untouched", TravelOwner::TownTrip, false);
    }
    // (DriveTravel skips a row only on `LandedStep(...) == StandDown` and
    // otherwise goes on to claim and walk it, in src/mod_overseer.cpp; so
    // "claimed as before" is asserted only as "not StandDown". The exact value
    // is not pinned here; tests/test_counter_arrival_memory.cpp pins NotLanded
    // for the resumed case.)
    // #1708: a leader that arrived at a counter and took the counter hold is not
    // re-claimed for the same counter while the hold stands. The arrival is the
    // real Claim then Release then MarkCounterLanding; the release clears the
    // column because the book claimed the aim, so no landing exists.
    {
        Adapter a;
        auto& book = a._travelAims;
        constexpr ObjectGuid counter = 1, anotherCounter = 2;
        constexpr NPCFlags vendorFlag = 4;
        Player bot{counter, vendorFlag};
        auto arrive = [&] {
            bot.reachableCounter = counter;
            book.column.columns["Leader"].clear();
            Check(book.Claim("Leader", "vendor", TravelOwner::TownTrip),
                  "arrival claim accepted", TravelOwner::TownTrip, false);
            book._state["Leader"] = {"vendor"};
            book.Release("Leader", "the travel drive (arrived)");
            book.MarkCounterLanding("Leader", "vendor", counter, vendorFlag);
        };
        arrive();
        Check(book.column.columns["Leader"].empty() && !book._landed.count("Leader"),
              "arrival: column cleared and no landing", TravelOwner::TownTrip, false);
        // The writer puts the same counter up again.
        book.column.columns["Leader"] = "vendor";
        unsigned standing = 0;
        for (unsigned poll = 0; poll < 100; ++poll)
            standing += book.LandedStep("Leader", "vendor", true, &bot) == LandedErrand::StandDown;
        Check(standing == 100, "same counter under the hold: no re-claim over 100 polls",
              TravelOwner::TownTrip, false);
        Check(book.LandedStep("Leader", "banker", true, &bot) != LandedErrand::StandDown,
              "another aim is claimed as before", TravelOwner::TownTrip, false);
        arrive();
        Check(book.LandedStep("Leader", "at:0:1,2,3", true, &bot) != LandedErrand::StandDown,
              "an at: aim is claimed as before", TravelOwner::TownTrip, false);
        arrive();
        Check(book.LandedStep("Leader", "vendor", false, &bot) != LandedErrand::StandDown,
              "the hold ending claims the same aim again", TravelOwner::TownTrip, false);
        arrive();
        bot.reachableCounter = anotherCounter;
        Check(book.LandedStep("Leader", "vendor", true, nullptr) == LandedErrand::StandDown,
              "an unavailable player does not prove departure", TravelOwner::TownTrip, false);
        bot.teleporting = true;
        Check(book.LandedStep("Leader", "vendor", true, &bot) == LandedErrand::StandDown,
              "transient teleport state does not prove departure", TravelOwner::TownTrip, false);
        bot.teleporting = false;
        Check(book.LandedStep("Leader", "vendor", true, &bot) != LandedErrand::StandDown,
              "another reachable vendor does not keep the departed hold", TravelOwner::TownTrip, false);
    }
    if (!failures)
        std::cout << "PASS 16 owner/run combinations with guard, target, release and reissue controls\n";
    return failures ? 1 : 0;
}
