/*
 * A revival hold that ends under another hold hands its debt on.
 *
 * wow-dev 2026-10-04: 50 of 132 guild members stood in place after a
 * spirit-healer revival with `stay` on and `new rpg` off until the next
 * restart, because the revival hold deferred to the revived-sickness hold and
 * dropped what it owed, and that hold had recorded taking nothing.
 *
 * A quest party that ends under a hold owes its leader the same way (#1965). A
 * leader whose party ended in mid walk on 2026-12-17 was still without `new rpg`
 * a day later.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using OverseerDecisions::HandPartyDebtOn;
using OverseerDecisions::HandRevivalDebtOn;
using OverseerDecisions::HoldDebt;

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

void TheDecision()
{
    HoldDebt const none{};
    HoldDebt const leader = HandRevivalDebtOn(none, true, false);
    Check("the leader's stay is owed", leader.addedStay);
    Check("the leader's new rpg is owed", leader.removedNewRpg);
    Check("the leader is owed no follow", !leader.removedFollow);

    HoldDebt const follower = HandRevivalDebtOn(none, false, true);
    Check("a follower's stay is owed", follower.addedStay);
    Check("a follower's follow is owed", follower.removedFollow);
    Check("a follower is owed no new rpg", !follower.removedNewRpg);

    HoldDebt const alone = HandRevivalDebtOn(none, false, false);
    Check("a masterless non-leader is owed stay only",
          alone.addedStay && !alone.removedFollow && !alone.removedNewRpg);

    HoldDebt took{};
    took.removedFollow = true;
    HoldDebt const kept = HandRevivalDebtOn(took, true, false);
    Check("what the hold in force already owed is kept", kept.removedFollow && kept.removedNewRpg);
}

void AQuestPartysDebt()
{
    // The walk's hold: it added `stay` and found `new rpg` already off.
    HoldDebt walk{};
    walk.addedStay = true;
    HoldDebt const owed = HandPartyDebtOn(walk, true);
    Check("the walk's hold owes what forming took", owed.removedNewRpg);
    Check("...and still its own stay, and no follow", owed.addedStay && !owed.removedFollow);

    Check("a party that took nothing adds no debt", !HandPartyDebtOn(walk, false).removedNewRpg);
    HoldDebt took{};
    took.removedNewRpg = true;
    Check("...and drops none the hold had", HandPartyDebtOn(took, false).removedNewRpg);
}

std::string Body(std::string const& source, char const* start)
{
    std::size_t const at = source.find(start);
    if (at == std::string::npos)
        return "";
    std::size_t const end = source.find("\n    }\n", at);
    return source.substr(at, end == std::string::npos ? end : end - at);
}

void ThePartysEndIsWired()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::stringstream buffer;
    buffer << in.rdbuf();
    std::string const source = buffer.str();

    std::string const give = Body(source, "static void GiveLeaderItsMoverBack(");
    std::size_t const free = give.find("if (!HeldStill(party.leader))");
    std::size_t const back = give.find("ChangeStrategy(\"+new rpg\"");
    std::size_t const debt = give.find("OverseerDecisions::HandPartyDebtOn(");
    Check("a leader nothing holds gets `new rpg` at once",
          free != std::string::npos && back != std::string::npos && free < back);
    Check("a held one gets it from the hold in force, whichever verb placed it",
          debt != std::string::npos && back < debt &&
              give.find("record.removedNewRpg =") != std::string::npos);

    std::string const end = Body(source, "    void EndQuestParty(QuestParty& party");
    std::size_t const hand = end.find("GiveLeaderItsMoverBack(party, ai);");
    std::size_t const release = end.find("ReleaseHold(party.leader, leader,");
    Check("the debt is handed on before the party releases its walk's hold",
          hand != std::string::npos && release != std::string::npos && hand < release);
}

void TheAdapterIsWired()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::stringstream buffer;
    buffer << in.rdbuf();
    std::string const source = buffer.str();
    Check("the module source is readable (run from the repo root)", !source.empty());
    std::size_t const release = source.find("void ReleaseRevivalHold(");
    Check("ReleaseRevivalHold exists", release != std::string::npos);
    if (release == std::string::npos)
        return;
    std::size_t next = source.find("\n    }\n", release);
    if (next == std::string::npos)
        next = source.size();
    std::string const body = source.substr(release, next - release);
    Check("the deferral hands the debt on",
          body.find("OverseerDecisions::HandRevivalDebtOn(") != std::string::npos);
}

}  // namespace

int main()
{
    TheDecision();
    AQuestPartysDebt();
    TheAdapterIsWired();
    ThePartysEndIsWired();
    if (failures)
        return 1;
    std::printf("ok test_revival_debt\n");
    return 0;
}
