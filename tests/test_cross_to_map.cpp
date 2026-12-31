/*
 * cross-to-map: one bot, any bot, sails to another continent by its faction's
 * own boat or zeppelin.
 *
 * The row grammar, one check per gate row (in the order the gate reads them),
 * which refusals a later ask can pass, the result JSON, and the route filter
 * the gate's `routeKnown` fact comes from: PriceCrossings over the module's own
 * crossing catalogue, one case per transport the dev realm's catalogue holds.
 *
 * Compiles against the pure decision file and nothing from AzerothCore.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace D = OverseerDecisions;

namespace
{

int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

bool Is(char const* got, char const* want)
{
    return std::strcmp(got, want) == 0;
}

void TheRowIsRoutedOnItsFirstWord()
{
    Check("routed", D::IsCrossRow("cross-to-map map:1"));
    Check("tabs and padding", D::IsCrossRow("  cross-to-map\tmap:0 "));
    Check("walk-to-spawn is not a cross row", !D::IsCrossRow("walk-to-spawn creature:5"));
    Check("party-walk is not a cross row", !D::IsCrossRow("party-walk creature:5"));
    Check("empty is no row", !D::IsCrossRow(""));
}

void TheRowNamesOneMap()
{
    D::CrossRequest r = D::ParseCrossRequest("cross-to-map map:1");
    Check("map 1 parses", !*r.error && r.map == 1);
    Check("no leave", r.leaveMinutes == 0);
    r = D::ParseCrossRequest("cross-to-map map:1 leave:75");
    Check("leave", !*r.error && r.map == 1 && r.leaveMinutes == 75 && !r.ride);
    r = D::ParseCrossRequest("cross-to-map map:1 leave:90");
    Check("leave max", !*r.error && r.leaveMinutes == 90);
    for (char const* bad : {"cross-to-map map:1 leave:91", "cross-to-map map:1 leave:0",
                            "cross-to-map map:1 leave:", "cross-to-map map:1 leave:-5",
                            "cross-to-map map:1 leave:100", "cross-to-map leave:75 map:1",
                            "cross-to-map map:1 leave:75 more"})
        Check(bad, Is(D::ParseCrossRequest(bad).error, D::CrossRefusal::Malformed));
    r = D::ParseCrossRequest("cross-to-map map:0");
    Check("map 0 (Eastern Kingdoms) parses", !*r.error && r.map == 0);
    r = D::ParseCrossRequest("cross-to-map   map:571");
    Check("spacing parses", !*r.error && r.map == 571);
    for (char const* bad : {"cross-to-map", "cross-to-map 1", "cross-to-map map:", "cross-to-map map:x",
                            "cross-to-map map:-1", "cross-to-map map:123456",
                            "cross-to-map map:1 map:0", "cross-to-map map:1 extra",
                            "cross-to-map MAP:1", "walk-to-spawn map:1", ""})
    {
        r = D::ParseCrossRequest(bad);
        Check(bad, Is(r.error, D::CrossRefusal::Malformed));
    }
}

D::CrossFacts Fine()
{
    return D::CrossFacts{};
}

void EachGateRowRefusesByName()
{
    namespace R = D::CrossRefusal;
    Check("a fine bot passes", Is(D::CrossGate(Fine()), ""));

    D::CrossFacts f = Fine();
    f.enabled = false;
    Check("master switch off", Is(D::CrossGate(f), R::Disabled));
    f = Fine();
    f.isBot = false;
    Check("not a bot", Is(D::CrossGate(f), R::NotABot));
    f = Fine();
    f.inWorld = false;
    Check("not in world", Is(D::CrossGate(f), R::NotInWorld));
    f = Fine();
    f.alive = false;
    Check("dead", Is(D::CrossGate(f), R::Dead));
    f = Fine();
    f.inCombat = true;
    Check("in combat", Is(D::CrossGate(f), R::InCombat));
    f = Fine();
    f.inInstance = true;
    Check("in an instance", Is(D::CrossGate(f), R::InInstance));
    f = Fine();
    f.inFlight = true;
    Check("in flight", Is(D::CrossGate(f), R::InFlight));
    f = Fine();
    f.onTargetMap = true;
    Check("already on that map", Is(D::CrossGate(f), R::AlreadyThere));
    f = Fine();
    f.alreadyCrossing = true;
    Check("already crossing", Is(D::CrossGate(f), R::AlreadyCrossing));
    f = Fine();
    f.busy = true;
    Check("on another verb's walk or hold", Is(D::CrossGate(f), R::Busy));
    f = Fine();
    f.routeKnown = false;
    Check("no route", Is(D::CrossGate(f), R::NoRoute));
    f = Fine();
    f.campaignArmed = true;
    Check("campaign armed or running", Is(D::CrossGate(f), R::Campaign));
    f = Fine();
    f.leaveRefused = true;
    Check("a leave for one who can have none", Is(D::CrossGate(f), R::NoLeave));
    f = Fine();
    f.crossingsUnderWay = 2;
    Check("realm cap of two reached", Is(D::CrossGate(f), R::AtCap));
    f.crossingsUnderWay = 1;
    Check("one under way, two allowed", Is(D::CrossGate(f), ""));
    f = Fine();
    f.atOnce = 0;
    Check("AtOnce 0 refuses every crossing", Is(D::CrossGate(f), R::AtCap));
    Check("default cap is two", D::CROSS_AT_ONCE == 2);
}

void TheGateReadsItsRowsInOrder()
{
    namespace R = D::CrossRefusal;
    D::CrossFacts f;
    f.enabled = false;
    f.isBot = false;
    Check("switch before bot", Is(D::CrossGate(f), R::Disabled));
    f = Fine();
    f.isBot = false;
    f.inWorld = false;
    Check("bot before world", Is(D::CrossGate(f), R::NotABot));
    f = Fine();
    f.campaignArmed = true;
    f.crossingsUnderWay = 9;
    Check("campaign before cap", Is(D::CrossGate(f), R::Campaign));
    f = Fine();
    f.routeKnown = false;
    f.campaignArmed = true;
    Check("route before campaign", Is(D::CrossGate(f), R::NoRoute));
    f = Fine();
    f.busy = true;
    f.routeKnown = false;
    Check("busy before route", Is(D::CrossGate(f), R::Busy));
    f = Fine();
    f.onTargetMap = true;
    f.routeKnown = false;
    Check("already there before route", Is(D::CrossGate(f), R::AlreadyThere));
}

void ADeathKnightStartingZoneExitNeedsQuests()
{
    D::CrossFacts facts = Fine();
    facts.originMap = D::DEATH_KNIGHT_START_MAP_ID;
    facts.routeKnown = false;

    char const* reason = D::CrossGate(facts);
    Check("leaving the enclave names the quest exit",
          Is(reason, "no transport is known that serves both maps. "
                     "Finish the death knight starting quests to leave the Scarlet Enclave."));
    Check("the quest exit refusal is permanent", !D::CrossRefusalRetryable(reason));

    facts.rideRequest = true;
    Check("a ride inside the enclave keeps the ordinary no-route refusal",
          Is(D::CrossGate(facts), D::CrossRefusal::NoRoute));
}

void AFailedBoatCrossingNamesTheDarkPortalLevel()
{
    std::string const priced = "no transport's path names both maps";
    Check("a level 53 character gets the Dark Portal requirement after a failed boat search",
          D::CrossNoRouteReason(priced, 530, 53) ==
              priced + ". For Outland, the Dark Portal requires level 58.");
    Check("a character at level 58 keeps the boat diagnostic",
          D::CrossNoRouteReason(priced, 530, 58) == priced);
    Check("other maps keep the boat diagnostic",
          D::CrossNoRouteReason(priced, 0, 53) == priced);
}

void ARefusalSaysWhetherAskingAgainCanHelp()
{
    namespace R = D::CrossRefusal;
    for (char const* soon : {R::NotInWorld, R::Busy, R::Dead, R::InCombat, R::InFlight, R::Campaign,
                             R::AtCap, R::GroundGaveUp, R::TimedOut, R::Died, R::Gone})
        Check(soon, D::CrossRefusalRetryable(soon));
    for (char const* never : {R::Malformed, R::Disabled, R::NotABot, R::InInstance,
                              R::AlreadyThere, R::AlreadyCrossing, R::NoRoute, R::LastYards})
        Check(never, !D::CrossRefusalRetryable(never));
    Check("unknown is not retryable", !D::CrossRefusalRetryable("something else"));
}

void TheResultCarriesFiveFields()
{
    std::string j = D::CrossResultJson(D::CrossEnd::Arrived, "", false, 1, 42);
    Check("arrived json", j == "{\"outcome\":\"arrived\",\"reason\":\"\",\"retry\":false,"
                               "\"map\":1,\"steps\":42}");
    j = D::CrossResultJson(D::CrossEnd::Refused, D::CrossRefusal::NoRoute, false, 0, 0);
    Check("refused json", j.find("\"outcome\":\"refused\"") != std::string::npos &&
                              j.find("\"retry\":false") != std::string::npos &&
                              j.find("\"map\":0") != std::string::npos);
    j = D::CrossResultJson(D::CrossEnd::TimedOut, D::CrossRefusal::TimedOut, true, 1, 360);
    Check("timeout json", j.find("\"outcome\":\"timeout\"") != std::string::npos &&
                              j.find("\"retry\":true") != std::string::npos &&
                              j.find("\"steps\":360") != std::string::npos);
    j = D::CrossResultJson(D::CrossEnd::Refused, "a \"quoted\" \\ reason\n", false, 1, 1);
    Check("reason is escaped", j.find("a \\\"quoted\\\" \\\\ reason ") != std::string::npos);
    Check("words", Is(D::CrossEndWord(D::CrossEnd::Arrived), "arrived") &&
                       Is(D::CrossEndWord(D::CrossEnd::Refused), "refused") &&
                       Is(D::CrossEndWord(D::CrossEnd::TimedOut), "timeout"));
}

// #1960: a crossing that ran out of time names the phase (on the way to the
// berth, waiting there, aboard) and the yards to the berth. The yards are the
// ticket's: the member watched there was 2,800 short when its time ran out.
void ATimeoutSaysWhereItStood()
{
    using L = D::CrossingLeg;
    auto const at = [](L leg, float yards)
    {
        D::CrossPlace place;
        place.leg = leg;
        place.berthYards = yards;
        return D::CrossTimeoutJson(D::CrossRefusal::TimedOut, true, 0, 360, place);
    };
    Check("on the road",
          at(L::WalkToBerth, 2800.f) ==
              "{\"outcome\":\"timeout\",\"reason\":\"the crossing took longer than it is "
              "allowed\",\"retry\":true,\"map\":0,\"steps\":360,"
              "\"phase\":\"on the way to the berth\",\"berth_yards\":2800}");
    Check("at the berth", at(L::WaitForTransport, 0.f).find(
                              "\"phase\":\"waiting at the berth\",\"berth_yards\":0}") !=
                              std::string::npos);
    Check("aboard, and the berth on another map",
          at(L::Aboard, -1.f).find("\"phase\":\"aboard\",\"berth_yards\":null}") !=
              std::string::npos);
    Check("still a passenger at the far dock", Is(D::CrossPhaseWord(L::Disembark), "aboard"));
    Check("never read", at(D::CrossPlace{}.leg, -1.f).find("\"phase\":\"not known\"") !=
                            std::string::npos);
}

// THE ROUTE TABLE. The realm's own crossing catalogue as the dev worldserver's
// log lists it, one case per transport that calls on two maps: whose crew it
// carries (the faction filter, from ReadCrewWelcome over the crew's reaction
// toward the walker), and whether each end has a berth level with the deck.
// The gate's `routeKnown` is "PriceCrossings picked one".
//
// THE WORLD MOVES UNDER A PINNED TABLE (#1813). The rows below carry the
// measurement of the dev worldserver's start-up "crossing catalogue" line of
// 2026-12-09, where three boats the 2026-10 survey left with one berth now
// read both ("The Iron Eagle", "The Bravery", "Elune's Blessing": each "has 2
// stop(s), 2 of them with a surveyed berth level with its deck"). With that,
// an Alliance walker on Kalimdor asking for map 530 prices Elune's Blessing
// (Auberdine to Valaar's Berth on Azuremyst, whose Exodar holds the Alliance
// shaman trainers), which is the route #1813 asked about; the case is checked
// below. When the catalogue changes again, the test fails here first: re-read
// the start-up lines and re-pin the rows with their date.
struct Boat
{
    char const* name;
    std::uint32_t entry;
    bool hordeCrew;      // friendly to the Horde, hostile to the Alliance
    bool berthAtOrigin;  // a surveyed berth at the stop on the walker's map
    bool landing;        // and at the far stop
};

D::CrossingOffer OfferFor(Boat const& b, bool walkerIsHorde)
{
    D::CrossingOffer o;
    o.entry = b.entry;
    bool const mine = b.hordeCrew == walkerIsHorde;
    o.crew = D::ReadCrewWelcome(10, mine ? 0 : 10);
    o.berthKnown = b.berthAtOrigin;
    o.landingKnown = b.landing;
    o.toBerthYards = 100.f;
    o.landingToGoalYards = 0.f;
    o.rideSeconds = 60.f;
    o.periodSeconds = 240.f;
    return o;
}

bool RouteKnown(Boat const& b, bool walkerIsHorde)
{
    D::CrossingPriceLimits limits;
    limits.yardsPerSecond = 7.f;
    return D::PriceCrossings({OfferFor(b, walkerIsHorde)}, limits).pick >= 0;
}

void EachTransportInTheCatalogueIsARouteForItsOwnFactionOnly()
{
    // Which end lacks a berth is not in the log, only how many ends have one;
    // pricing reads both ends alike. The Ratchet to Booty Bay boat is neutral
    // and is checked below, apart from the two sides.
    Boat const table[] = {
        {"Zeppelin (The Thundercaller)", 164871, true, true, true},
        {"Zeppelin (The Iron Eagle)", 175080, true, true, true},
        {"Ship (The Lady Mehley)", 176231, true, true, true},
        {"Ship (The Bravery)", 176310, false, true, true},
        {"Ship, Night Elf (Elune's Blessing)", 181646, false, true, true},
        {"Zeppelin, Horde (The Mighty Wind)", 186238, true, true, true},
    };
    for (Boat const& b : table)
    {
        bool const bothBerths = b.berthAtOrigin && b.landing;
        std::string const n = b.name;
        Check((n + ": its own side may take it only with both berths surveyed").c_str(),
              RouteKnown(b, b.hordeCrew) == bothBerths);
        Check((n + ": the other side's crew refuses the walker").c_str(),
              !RouteKnown(b, !b.hordeCrew));
    }
    // The neutral Ratchet to Booty Bay boat: a goblin crew has no quarrel with either side.
    // Built from its own values (both berths surveyed, goblin crew), not from a zeppelin's.
    D::CrossingOffer neutral;
    neutral.entry = 20808;
    neutral.crew = D::ReadCrewWelcome(8, 0);
    neutral.berthKnown = true;
    neutral.landingKnown = true;
    neutral.toBerthYards = 100.f;
    neutral.landingToGoalYards = 0.f;
    neutral.rideSeconds = 60.f;
    neutral.periodSeconds = 240.f;
    D::CrossingPriceLimits limits;
    limits.yardsPerSecond = 7.f;
    Check("Maiden's Fancy (neutral crew) is a route for either side",
          D::PriceCrossings({neutral}, limits).pick >= 0);
    Check("no offers is no route", D::PriceCrossings({}, limits).pick < 0);
}

// The half hour of a crossing counts its walk too. One that is at the berth or on
// the deck when it ends has the time of one more ship; one still walking has not.
void TheClockLeavesTimeForOneMoreShip()
{
    using L = D::CrossingLeg;
    constexpr std::int64_t limit = 1800;
    constexpr std::int64_t last = limit + D::CROSS_LAST_SHIP_SECONDS;
    for (L leg : {L::Unknown, L::OffRoute, L::WalkToBerth, L::WaitForTransport, L::Aboard,
                  L::Disembark, L::Ashore})
    {
        Check("nobody is ended inside the limit", !D::CrossClockEnds(limit, limit, leg));
        Check("nobody is left past the last ship", D::CrossClockEnds(last + 1, limit, leg));
    }
    // Ashore too: it is held there until the ship has left, and has arrived.
    for (L leg : {L::WaitForTransport, L::Aboard, L::Disembark, L::Ashore})
    {
        Check("at the berth, on the deck or ashore beside it the crossing goes on",
              !D::CrossClockEnds(limit + 1, limit, leg));
        Check("until the last ship's time is over", !D::CrossClockEnds(last, limit, leg));
    }
    for (L leg : {L::Unknown, L::OffRoute, L::WalkToBerth})
        Check("elsewhere the limit ends it", D::CrossClockEnds(limit + 1, limit, leg));
}

// THE TICKET'S CASE (#1813): an Alliance character crossing from Kalimdor to
// map 530. The row is carried in two legs: the Rut'theran boat first, a
// same-map ride to the Auberdine stop (test_crossing_island.cpp holds that
// decision), then the asked-for map crossed from there - which now prices
// Elune's Blessing, the world's own Auberdine to Valaar's Berth boat, on the
// 2026-12-09 survey the route table above pins. A Horde walker on the same
// offer is refused by name, and a level 53 character whose boat search still
// fails keeps #1852's Dark Portal sentence (checked by
// AFailedBoatCrossingNamesTheDarkPortalLevel above).
void AnAllianceCharacterCrossesFromKalimdorToMap530()
{
    Boat const elunesBlessing{"Ship, Night Elf (Elune's Blessing)", 181646, false, true, true};

    D::CrossRequest const toOutland = D::ParseCrossRequest("cross-to-map map:530");
    Check("the ticket's row parses", !*toOutland.error && toOutland.map == 530);
    D::IslandFirstLeg const island =
        D::CrossIslandFirst(1, D::DARNASSUS_ZONE, toOutland);
    Check("a Darnassus character rides the Rut'theran boat first",
          island.first && island.leg.ride && island.leg.map == 1);

    Check("the Alliance crossing prices the Azuremyst boat",
          RouteKnown(elunesBlessing, false));
    D::CrossingPriceLimits limits;
    limits.yardsPerSecond = 7.f;
    D::CrossingPrice const horde =
        D::PriceCrossings({OfferFor(elunesBlessing, true)}, limits);
    Check("the Horde walker is refused the Alliance boat", horde.pick < 0);
    Check("the refusal names whose boat it is",
          horde.verdicts.size() == 1 &&
              std::string(D::OfferVerdictName(horde.verdicts[0])) ==
                  "the other side's transport");
}

}  // namespace

int main()
{
    TheRowIsRoutedOnItsFirstWord();
    TheRowNamesOneMap();
    EachGateRowRefusesByName();
    TheGateReadsItsRowsInOrder();
    ADeathKnightStartingZoneExitNeedsQuests();
    AFailedBoatCrossingNamesTheDarkPortalLevel();
    ARefusalSaysWhetherAskingAgainCanHelp();
    TheResultCarriesFiveFields();
    ATimeoutSaysWhereItStood();
    TheClockLeavesTimeForOneMoreShip();
    EachTransportInTheCatalogueIsARouteForItsOwnFactionOnly();
    AnAllianceCharacterCrossesFromKalimdorToMap530();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
