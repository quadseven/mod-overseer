/*
 * A raid whose clearing the dungeon module switched off on a party wait is
 * armed again (#640's CLEAR).
 *
 * WHAT THIS FILE PROTECTS:
 *
 *   1. A RAID IN CLEAR DOES NOT STAND THERE STOPPED. A minute after the stop
 *      was first seen the brain is armed again, and after every later stop too:
 *      there is no count that runs out.
 *   2. NOTHING ELSE IS ARMED. Not in HOLD or RECOVER, not after the raid ended,
 *      not on the poll that regroups, not with the head dead, and not for a stop
 *      that is no party wait.
 *   3. A CLEAR THAT IS RUNNING IS NEVER RESET. The adapter sends the idempotent
 *      `dc ensure`, never `dc on`, neither itself nor through the arming drive:
 *      a member who led earlier can still carry the text of an old stop.
 *
 * It compiles src/overseer_decisions.cpp and this file and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::RAID_CLEAR_REARM_SECONDS;
using OverseerDecisions::RaidClearRearmFacts;
using OverseerDecisions::RaidClearRearmNext;
using OverseerDecisions::RaidClearRearmStep;
using OverseerDecisions::RaidRunPhase;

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

char const* const PARTY_WAIT =
    "Dungeon clear stopped: the party never became ready after 180s "
    "(Waiting on Healer (low mana)).";

RaidClearRearmFacts Stopped(long secondsAgo)
{
    RaidClearRearmFacts facts;
    facts.was = RaidRunPhase::Clear;
    facts.next = RaidRunPhase::Clear;
    facts.armClear = true;
    facts.headAlive = true;
    facts.stopReason = PARTY_WAIT;
    facts.now = 1000000;
    facts.stopSeenAt = facts.now - secondsAgo;
    return facts;
}

void AStoppedRaidIsArmedAgain()
{
    RaidClearRearmFacts first = Stopped(0);
    first.stopSeenAt = 0;
    Check("the first sight of a stop starts the minute",
          RaidClearRearmNext(first) == RaidClearRearmStep::Wait);
    Check("a second short of the minute waits",
          RaidClearRearmNext(Stopped(RAID_CLEAR_REARM_SECONDS - 1)) == RaidClearRearmStep::Wait);
    Check("the minute arms",
          RaidClearRearmNext(Stopped(RAID_CLEAR_REARM_SECONDS)) == RaidClearRearmStep::Rearm);
    RaidClearRearmFacts back = Stopped(0);
    back.stopSeenAt = back.now + 5;
    Check("a clock that ran backwards waits",
          RaidClearRearmNext(back) == RaidClearRearmStep::Wait);
}

void NothingElseIsArmed()
{
    RaidClearRearmFacts facts = Stopped(600);
    facts.stopReason.clear();
    Check("a brain that is running", RaidClearRearmNext(facts) == RaidClearRearmStep::None);
    facts = Stopped(600);
    facts.stopReason = "All bosses cleared!";
    Check("a brain that finished", RaidClearRearmNext(facts) == RaidClearRearmStep::None);
    facts = Stopped(600);
    facts.armClear = false;
    Check("a raid with every boss down", RaidClearRearmNext(facts) == RaidClearRearmStep::None);
    facts = Stopped(600);
    facts.headAlive = false;
    Check("a dead head", RaidClearRearmNext(facts) == RaidClearRearmStep::None);
    for (RaidRunPhase phase : {RaidRunPhase::Hold, RaidRunPhase::Recover, RaidRunPhase::Idle})
    {
        facts = Stopped(600);
        facts.next = phase;
        Check("the poll that leaves CLEAR", RaidClearRearmNext(facts) == RaidClearRearmStep::None);
        facts = Stopped(600);
        facts.was = phase;
        Check("the poll that enters CLEAR", RaidClearRearmNext(facts) == RaidClearRearmStep::None);
    }
}

void OnlyThePartyWaitCounts()
{
    using OverseerDecisions::RaidStopIsPartyWait;
    Check("the party wait counts", RaidStopIsPartyWait(PARTY_WAIT));
    Check("no text does not", !RaidStopIsPartyWait(""));
    Check("the words of a wipe do not", !RaidStopIsPartyWait("The raid wiped."));
    Check("nor of a finished clear", !RaidStopIsPartyWait("All bosses cleared!"));
}

// What only the adapter can get wrong.
void TheAdapterSendsTheIdempotentVerb()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::size_t const start = text.find("    void RearmStoppedRaidClear(");
    std::size_t const end = start == std::string::npos ? start : text.find("\n    }\n", start);
    Check("the adapter is there", end != std::string::npos);
    if (end == std::string::npos)
        return;
    std::string const body = text.substr(start, end - start);
    Check("it asks the decision", body.find("RaidClearRearmNext(") != std::string::npos);
    Check("the verb is the idempotent one",
          std::string(OverseerDecisions::GUILD_RUN_REARM_VERB) == "dc ensure" &&
              body.find("DoSpecificAction(OverseerDecisions::GUILD_RUN_REARM_VERB") !=
                  std::string::npos);
    Check("no plain arming, here or through the drive",
          body.find("DoSpecificAction(\"dc on\"") == std::string::npos &&
              body.find("_dcOnIssued") == std::string::npos);
    // An old text of another kind on the head must not hide the tank's wait, and
    // a guild seat the module elected is asked beside the family.
    std::size_t const members = body.find("group->GetFirstMember()");
    std::size_t const kind = body.find("RaidStopIsPartyWait(reason)");
    Check("every member is read, and only the party wait is taken",
          members != std::string::npos && kind != std::string::npos && members < kind &&
              body.find("DungeonBrainStopReason(head)") == std::string::npos);
    Check("whoever carries the wait is asked",
          body.find("asked(stopped.begin(), stopped.end())") != std::string::npos);
    // The raid step runs with the head out of the world too.
    Check("a head who is away is not read",
          body.find("facts.headAlive = head && head->IsInWorld()") != std::string::npos);
    Check("it leaves the stall clock alone", body.find("clearProgress") == std::string::npos);
    std::size_t const call = text.find("RearmStoppedRaidClear(roster,");
    std::size_t const standDown = text.find("StandDownRaidBrain(roster, head, step.why)");
    Check("it is asked after the raid let go of the brain",
          call != std::string::npos && standDown != std::string::npos && standDown < call);
}
}  // namespace

int main()
{
    AStoppedRaidIsArmedAgain();
    NothingElseIsArmed();
    OnlyThePartyWaitCounts();
    TheAdapterSendsTheIdempotentVerb();
    if (failures)
        return EXIT_FAILURE;
    std::printf("test_raid_clear_rearm: ok\n");
    return EXIT_SUCCESS;
}
