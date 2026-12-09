/*
 * Binding a home, and the read-back that decides whether one moved.
 *
 * mod-overseer#286. All five members of the family read map 0, area 12, in
 * character_homebind, within 0.68 yards of each other, because nothing in this
 * module or upstream could ever change a home for a character with no client
 * for the answer to be shown to. Upstream's `home` command returns false on
 * its second decision for a masterless bot and the row still reads
 * `delivered`, which is the exact shape AGENTS.md warns about: a call that
 * reports its failure to a client, to a character that has no client.
 *
 * So the rule this file pins is not "the packet was sent". It is that a bind
 * is judged by comparing the home before, the home after, and the place the
 * character was standing - and that "the home did not move" splits into good
 * news and bad news depending on whether it was already here.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using OverseerDecisions::BindOutcome;
using OverseerDecisions::BindOutcomeWord;
using OverseerDecisions::BindReadBack;
using OverseerDecisions::BindRefusalRetry;
using OverseerDecisions::BindRequest;
using OverseerDecisions::BindVerb;
using OverseerDecisions::ChooseInnkeeper;
using OverseerDecisions::HomeBind;
using OverseerDecisions::ParseBindRequest;
using OverseerDecisions::TownRetryWord;
using OverseerDecisions::BIND_SAME_SPOT_YARDS;

namespace
{

int failures = 0;

void Check(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

void CheckOutcome(char const* what, BindOutcome got, BindOutcome want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, BindOutcomeWord(got),
                BindOutcomeWord(want));
    ++failures;
}

void CheckWord(char const* what, char const* got, char const* want)
{
    if (std::string(got) == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, got, want);
    ++failures;
}

// Pins the tolerance the adapter passes to BindReadBack. If the shared
// constant moves, this test fails to compile instead of silently passing with
// the wrong number.
static_assert(OverseerDecisions::BIND_SAME_SPOT_YARDS == 10.f,
              "BIND_SAME_SPOT_YARDS moved; the test that pins it must move with it");

// The one bind every member of the family carries, read from
// character_homebind: map 0, area 12, the same doorway in the human starting
// zone for all five, with 0.68 yards between the furthest apart of them. It is
// here because it is why this verb exists - five characters, one home between
// them, and nothing able to choose it - and because "send everybody home"
// against this row gathers the whole party on the continent the dungeon is not
// on.
HomeBind TheFamilyBind()
{
    HomeBind home;
    home.known = true;
    home.mapId = 0;
    home.areaId = 12;
    home.x = -8949.95f;
    home.y = -132.493f;
    home.z = 83.5312f;
    return home;
}

// A second inn, far away on the SAME map. Not a bind anybody carries - it is
// here only to separate "the home did not move and we are standing at it" from
// "the home did not move and we are a continent's width away", without letting
// a map comparison do the work.
HomeBind AnotherInnOnTheSameMap()
{
    HomeBind home;
    home.known = true;
    home.mapId = 0;
    home.areaId = 1;
    home.x = -6240.32f;
    home.y = 331.033f;
    home.z = 382.758f;
    return home;
}

// The nearest innkeeper to the dungeon this family is meant to run that an
// Alliance character may actually interact with. The one at the crossroads
// nearby belongs to the other faction, and GetNPCIfCanInteractWith turns that
// one down however close the character stands.
HomeBind NeutralPortTown()
{
    HomeBind home;
    home.known = true;
    home.mapId = 1;
    home.areaId = 17;
    home.x = -1050.04f;
    home.y = -3664.80f;
    home.z = 23.97f;
    return home;
}

void TheOnlyFormIsHereAndNothingAtAllMeansIt()
{
    Check("an empty command is a bind here", ParseBindRequest("").verb == BindVerb::Here, true);
    Check("blanks alone are a bind here", ParseBindRequest("   \t ").verb == BindVerb::Here, true);
    Check("the word here is a bind here", ParseBindRequest("here").verb == BindVerb::Here, true);
    Check("surrounding blanks are tolerated",
          ParseBindRequest("  here  ").verb == BindVerb::Here, true);

    BindRequest const withArgument = ParseBindRequest("here 1234");
    Check("here takes no arguments", withArgument.verb == BindVerb::None, true);
    CheckWord("the argument refusal is the literal the table keys on",
              withArgument.error.c_str(), "malformed bind: here takes no arguments");

    BindRequest const unknown = ParseBindRequest("stormwind");
    Check("a place name is not a bind request", unknown.verb == BindVerb::None, true);
    CheckWord("the unknown-verb refusal is the literal the table keys on",
              unknown.error.c_str(),
              "malformed bind: unknown verb (want here, or nothing at all)");
}

void AHomeThatMovedIsTheOnlyChange()
{
    HomeBind const standing = NeutralPortTown();
    CheckOutcome("a home that crossed a map moved",
                 BindReadBack(TheFamilyBind(), standing, standing, BIND_SAME_SPOT_YARDS), BindOutcome::Moved);

    HomeBind after = TheFamilyBind();
    after.x += 40.f;
    CheckOutcome("a home that moved across one town moved",
                 BindReadBack(TheFamilyBind(), after, after, BIND_SAME_SPOT_YARDS), BindOutcome::Moved);

    HomeBind upstairs = TheFamilyBind();
    upstairs.z += 25.f;
    CheckOutcome("an inn has floors, so height alone is a move",
                 BindReadBack(TheFamilyBind(), upstairs, upstairs, BIND_SAME_SPOT_YARDS), BindOutcome::Moved);
}

void AHomeThatDidNotMoveSplitsTwoWays()
{
    // Standing at the inn the character was already bound at. Nothing needed
    // to happen, so nothing happening is the right answer and not a failure.
    HomeBind standing = TheFamilyBind();
    standing.x += 3.f;
    CheckOutcome("already bound here is not a failure",
                 BindReadBack(TheFamilyBind(), TheFamilyBind(), standing, BIND_SAME_SPOT_YARDS),
                 BindOutcome::SameSpot);

    // THE ONE THIS EXECUTOR EXISTS FOR. The packet went out beside an
    // innkeeper on another continent and the home is still where it was born.
    CheckOutcome("a home still on the other continent is the failure, not a success",
                 BindReadBack(TheFamilyBind(), TheFamilyBind(), NeutralPortTown(), BIND_SAME_SPOT_YARDS),
                 BindOutcome::Unchanged);

    // Same map, far away: still nothing happened.
    CheckOutcome("a home unchanged while standing at another inn on the same map is a failure",
                 BindReadBack(TheFamilyBind(), TheFamilyBind(), AnotherInnOnTheSameMap(),
                              BIND_SAME_SPOT_YARDS),
                 BindOutcome::Unchanged);
}

void AReadingNobodyTookIsNeitherOutcome()
{
    HomeBind const unread;
    Check("an unread home defaults to unknown rather than to map zero", unread.known, false);

    CheckOutcome("no home before is unreadable",
                 BindReadBack(unread, TheFamilyBind(), TheFamilyBind(), BIND_SAME_SPOT_YARDS),
                 BindOutcome::Unreadable);
    CheckOutcome("no home after is unreadable",
                 BindReadBack(TheFamilyBind(), unread, TheFamilyBind(), BIND_SAME_SPOT_YARDS),
                 BindOutcome::Unreadable);
    CheckOutcome("nowhere standing is unreadable",
                 BindReadBack(TheFamilyBind(), TheFamilyBind(), unread, BIND_SAME_SPOT_YARDS),
                 BindOutcome::Unreadable);
}

void TheNearestInnkeeperWins()
{
    Check("no innkeeper in reach answers nobody", ChooseInnkeeper({}) == -1, true);
    Check("one innkeeper is the one", ChooseInnkeeper({4.1f}) == 0, true);
    Check("the nearest of three wins", ChooseInnkeeper({4.1f, 2.0f, 5.4f}) == 1, true);
    Check("a tie breaks on the first, not on the sweep order",
          ChooseInnkeeper({3.0f, 3.0f}) == 0, true);
}

void EveryRefusalCarriesWhereToTryAgain()
{
    CheckWord("a malformed line is never retried",
              TownRetryWord(BindRefusalRetry("malformed bind: here takes no arguments")),
              "never");
    CheckWord("an unknown verb is never retried",
              TownRetryWord(
                  BindRefusalRetry("malformed bind: unknown verb (want here, or nothing at all)")),
              "never");
    CheckWord("no innkeeper in reach is answered somewhere else",
              TownRetryWord(BindRefusalRetry("innkeeper not in range")), "elsewhere");
    CheckWord("an instance is answered somewhere else",
              TownRetryWord(BindRefusalRetry("character is inside an instance")), "elsewhere");
    CheckWord("being dead is answered here, in a moment",
              TownRetryWord(BindRefusalRetry("character is dead")), "later");
    CheckWord("a wall this table has never heard of is a transient until proven otherwise",
              TownRetryWord(BindRefusalRetry("something nobody has written down yet")), "later");
}

void TheOutcomeWordsAreTheOnesARowCarries()
{
    CheckWord("moved", BindOutcomeWord(BindOutcome::Moved), "moved");
    CheckWord("same spot", BindOutcomeWord(BindOutcome::SameSpot), "same-spot");
    CheckWord("unchanged", BindOutcomeWord(BindOutcome::Unchanged), "unchanged");
    CheckWord("unreadable", BindOutcomeWord(BindOutcome::Unreadable), "unreadable");
}

}  // namespace

int main()
{
    TheOnlyFormIsHereAndNothingAtAllMeansIt();
    AHomeThatMovedIsTheOnlyChange();
    AHomeThatDidNotMoveSplitsTwoWays();
    AReadingNobodyTookIsNeitherOutcome();
    TheNearestInnkeeperWins();
    EveryRefusalCarriesWhereToTryAgain();
    TheOutcomeWordsAreTheOnesARowCarries();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("ok: a bind is judged by the home that came back, not by the packet\n");
    return EXIT_SUCCESS;
}
