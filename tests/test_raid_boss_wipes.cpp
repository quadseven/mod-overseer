/*
 * Five wipes without another boss dead end a raid's order (#2079).
 *
 * Nothing counted a raid's wipes at one boss. The dungeon module's tries count the
 * bosses it passed, and two wipes end an attempt only within ten minutes, which the
 * way back from the graveyard takes longer than.
 *
 * WHAT THIS FILE PROTECTS:
 *
 *   1. THE FIFTH WIPE ENDS THE ORDER, in the words the bridge reads, and the four
 *      before it do not.
 *   2. A DEAD BOSS SETS THE COUNT BACK, and an attempt that ends does not.
 *   3. ONE WIPE COUNTS ONCE, whatever it ends and however long its bodies lie.
 *
 * It compiles src/overseer_decisions.cpp and this file and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using namespace OverseerDecisions;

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

bool EndsTheOrder(std::string const& why)
{
    std::string const words = "the order ends";
    return why.size() >= words.size() &&
           why.compare(why.size() - words.size(), words.size(), words) == 0;
}

// Forty dead inside, `before` wipes at this boss already, the last an hour ago.
RaidRunFacts Wiped(unsigned before)
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.headInside = true;
    facts.headAlive = false;
    facts.inWorld = 40;
    facts.inside = 40;
    facts.insideDead = 40;
    facts.insideAlive = 0;
    facts.wipes = before;
    facts.samePlace = before > 0;
    facts.lastWipeAt = before > 0 ? 1000 : 0;
    facts.now = 1000 + 3600;
    facts.wipesSinceBoss = before;
    return facts;
}

void TheFifthEndsIt()
{
    for (unsigned before = 0; before + 1 < RAID_BOSS_WIPE_LIMIT; ++before)
    {
        RaidRunStep const step = StepRaidRun(RaidRunPhase::Clear, Wiped(before));
        Check("an earlier wipe is run back from",
              step.phase == RaidRunPhase::Recover && step.releaseDead && step.runBack &&
                  !step.triesSpentEnds && !step.release);
    }
    RaidRunStep const last = StepRaidRun(RaidRunPhase::Clear, Wiped(RAID_BOSS_WIPE_LIMIT - 1));
    Check("the fifth lets the raid go",
          last.phase == RaidRunPhase::Idle && last.release && last.triesSpentEnds);
    Check("its dead are released, and nobody is walked back",
          last.releaseDead && !last.runBack && !last.seatsToDoor && !last.knockMembers);
    Check("the brain is stood down", last.standDown);
    Check("in the words the bridge reads", EndsTheOrder(last.why));

    RaidRunFacts quick = Wiped(RAID_BOSS_WIPE_LIMIT - 1);
    quick.now = quick.lastWipeAt + 60;
    Check("also when it comes within ten minutes of the fourth",
          StepRaidRun(RaidRunPhase::Clear, quick).triesSpentEnds);

    RaidRunFacts ended = Wiped(RAID_BOSS_WIPE_LIMIT);
    ended.triesSpentEnded = true;
    ended.attemptEnding = true;
    Check("a release that takes several polls keeps the words",
          EndsTheOrder(StepRaidRun(RaidRunPhase::Clear, ended).why));
}

void ADeadBossSetsItBack()
{
    RaidBossWipes wipes;
    RaidBossWipesSeen(wipes, 3);  // three were dead when the raid came in
    wipes.count = 4;
    RaidBossWipesSeen(wipes, 3);
    Check("the same bosses dead keep the count", wipes.count == 4);
    RaidBossWipesSeen(wipes, 0);
    Check("a poll that cannot read the instance does too", wipes.count == 4);
    RaidBossWipesSeen(wipes, 3);
    Check("and the bosses read again are no new ones", wipes.count == 4);
    RaidBossWipesSeen(wipes, 4);
    Check("the next one dead sets it back", wipes.count == 0);
}

void OneWipeCountsOnce()
{
    RaidRunFacts facts = Wiped(1);
    RaidRunStep step = StepRaidRun(RaidRunPhase::Clear, facts);
    Check("a wipe the raid runs back from counts",
          RaidBossWipeIsNew(RaidRunPhase::Clear, step, facts));
    Check("its bodies, a poll later, do not",
          !RaidBossWipeIsNew(RaidRunPhase::Recover, StepRaidRun(RaidRunPhase::Recover, facts),
                             facts));
    facts.now = facts.lastWipeAt + 60;
    step = StepRaidRun(RaidRunPhase::Clear, facts);
    Check("one that ends the attempt counts too",
          step.release && RaidBossWipeIsNew(RaidRunPhase::Clear, step, facts));
    facts.attemptEnding = true;
    Check("but not again while its release waits",
          !RaidBossWipeIsNew(RaidRunPhase::Clear, StepRaidRun(RaidRunPhase::Clear, facts),
                             facts));
    RaidRunFacts standing = Wiped(1);
    standing.headAlive = true;
    standing.insideDead = 5;
    standing.insideAlive = 35;
    Check("five dead of forty are no wipe",
          !RaidBossWipeIsNew(RaidRunPhase::Clear, StepRaidRun(RaidRunPhase::Clear, standing),
                             standing));
}

void TheOrderKeepsIt()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::size_t const keep = text.find("RaidBossWipes const bossWipes = run.bossWipes;");
    std::size_t const fresh = text.find("run = RaidRunState();", keep);
    Check("the count is carried across the release",
          keep != std::string::npos && fresh != std::string::npos &&
              text.find("run.bossWipes = bossWipes;", fresh) != std::string::npos);
    // Keyed on the raid ordered, and not on a poll without any order: one raid's order
    // can take the place of another's between two polls.
    std::size_t const other = text.find("if (keyword != run.orderedKeyword)");
    std::size_t const clean = text.find("run.bossWipes = OverseerDecisions::RaidBossWipes();");
    std::size_t const spent = text.find("run.triesSpentEnded = false;");
    std::size_t const read = text.find("facts.triesSpentEnded = run.triesSpentEnded;");
    Check("and another raid's order starts clean",
          other != std::string::npos && clean != std::string::npos &&
              spent != std::string::npos && other < spent && other < clean && clean < read);
    Check("the raid it belongs to is carried across the release",
          text.find("run.orderedKeyword = orderedKeyword;", fresh) != std::string::npos);
}
}  // namespace

int main()
{
    TheFifthEndsIt();
    ADeadBossSetsItBack();
    OneWipeCountsOnce();
    TheOrderKeepsIt();
    if (failures)
        std::printf("%d FAILED\n", failures);
    else
        std::printf("all good\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
