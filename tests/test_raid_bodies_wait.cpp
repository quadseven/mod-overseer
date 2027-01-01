/*
 * A raider who falls while the raid stands is left lying for the healers (#2079).
 *
 * The dungeon module raises the dead once the fight is over, and gives a raid up to
 * six minutes for it. The module's two revivals released a body 45 to 120 seconds
 * after the death, fight or no fight, and set the ghost down at the graveyard
 * outside. In a long fight the first to fall were gone before a healer was free.
 *
 * WHAT THIS FILE PROTECTS:
 *
 *   1. A BODY WAITS while the raid holds or clears inside and somebody inside can
 *      raise it, all through the fight and for the healers' whole time after it.
 *   2. IT DOES NOT WAIT FOR EVER: not without a living raiser, not past the time
 *      after the fight, and not past the ceiling.
 *   3. BOTH REVIVALS ASK, the family's and the guild's.
 *
 * It compiles src/overseer_decisions.cpp and this file and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::RaidBodyFacts;
using OverseerDecisions::RaidBodyWaits;
using OverseerDecisions::RaidRunPhase;
using OverseerDecisions::RAID_BODY_CEILING_SECONDS;
using OverseerDecisions::RAID_BODY_RAISE_SECONDS;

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

constexpr std::time_t DIED = 1000000;

// Dead for `dead` seconds, the last blow inside struck `quiet` seconds ago.
RaidBodyFacts Body(long dead, long quiet)
{
    RaidBodyFacts facts;
    facts.phase = RaidRunPhase::Clear;
    facts.livingResurrector = true;
    facts.diedAt = DIED;
    facts.now = DIED + dead;
    facts.foughtAt = facts.now - quiet;
    return facts;
}

void TheFightIsLong()
{
    Check("past the family's 45 seconds", RaidBodyWaits(Body(48, 0)));
    Check("past the guild's 120 seconds", RaidBodyWaits(Body(121, 0)));
    Check("through a fight of ten minutes", RaidBodyWaits(Body(600, 0)));
    Check("and while the raid holds at the entrance", [] {
        RaidBodyFacts facts = Body(200, 10);
        facts.phase = RaidRunPhase::Hold;
        return RaidBodyWaits(facts);
    }());
}

void TheHealersHaveTheirTime()
{
    // The dungeon module's raid budget is 180 seconds and 30 for each further body,
    // at most twice the 180 (DcRezRecovery).
    Check("the time covers the dungeon module's longest", RAID_BODY_RAISE_SECONDS >= 360);
    Check("the fight won, the body waits for its turn",
          RaidBodyWaits(Body(900, RAID_BODY_RAISE_SECONDS - 1)));
    Check("the time over, the revival has it",
          !RaidBodyWaits(Body(900, RAID_BODY_RAISE_SECONDS)));
    RaidBodyFacts quiet = Body(RAID_BODY_RAISE_SECONDS - 1, 0);
    quiet.foughtAt = 0;
    Check("a death with no fight seen is timed from the death", RaidBodyWaits(quiet));
    quiet.now += 1;
    Check("and no longer", !RaidBodyWaits(quiet));
}

void ItDoesNotWaitForEver()
{
    RaidBodyFacts alone = Body(60, 0);
    alone.livingResurrector = false;
    Check("nobody left who can raise it", !RaidBodyWaits(alone));
    Check("a fight without an end", RaidBodyWaits(Body(RAID_BODY_CEILING_SECONDS - 1, 0)));
    Check("ends the waiting at the ceiling", !RaidBodyWaits(Body(RAID_BODY_CEILING_SECONDS, 0)));
    RaidBodyFacts unseen = Body(60, 0);
    unseen.diedAt = 0;
    Check("a body without a clock is not kept", !RaidBodyWaits(unseen));
    for (RaidRunPhase phase : {RaidRunPhase::Idle, RaidRunPhase::Form, RaidRunPhase::Assemble,
                               RaidRunPhase::Enter, RaidRunPhase::Restage, RaidRunPhase::Recover})
    {
        RaidBodyFacts facts = Body(60, 0);
        facts.phase = phase;
        Check("only a raid that holds or clears keeps its bodies", !RaidBodyWaits(facts));
    }
}

std::string Function(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    return text.substr(start, text.find("\n    }\n", start) - start);
}

void BothRevivalsAsk()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::string const family = Function(text, "    void DriveStuckRevival()");
    std::size_t const asks = family.find("_raidBodiesWait.count(name)");
    std::size_t const offer = family.find("AnswerResurrectOffer(bot, botAI, name)");
    std::size_t const release = family.find("bot->BuildPlayerRepop();");
    Check("the family's revival asks", asks != std::string::npos);
    Check("after a healer's offer is answered", offer != std::string::npos && offer < asks);
    Check("and before it releases", release != std::string::npos && asks < release);
    std::string const guild = Function(text, "    void DriveGuildGhostRecovery()");
    Check("the guild's revival asks",
          guild.find("_raidBodiesWait.count(name)") != std::string::npos);
    std::string const run = Function(text, "    void DriveRaidRun()");
    Check("the run names them anew each poll",
          run.find("_raidBodiesWait.clear();") != std::string::npos &&
              run.find("KeepRaidBodies(") != std::string::npos);
    std::string const keep = Function(text, "    void KeepRaidBodies(");
    Check("a raiser is alive, inside and of a class that can",
          keep.find("IsResurrectorClass(") != std::string::npos &&
              keep.find("insideMapId") != std::string::npos);
}
}  // namespace

int main()
{
    TheFightIsLong();
    TheHealersHaveTheirTime();
    ItDoesNotWaitForEver();
    BothRevivalsAsk();
    if (failures)
        std::printf("%d FAILED\n", failures);
    else
        std::printf("all good\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
