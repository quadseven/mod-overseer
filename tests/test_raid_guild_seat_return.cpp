/*
 * Living off-roster guild seats outside a raid that is already inside (HOLD,
 * CLEAR or RECOVER) are walked back to the door by the guild far walk, bounded
 * per seat like ghosts (RAID_RUNBACK_WAIT_SECONDS), and stepped onto the
 * trigger on arrival (Refs #919).
 *
 * Compiled against src/overseer_decisions.cpp and nothing else; run from the
 * repo root.
 */

#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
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

std::string Read(char const* path)
{
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

bool Has(std::string const& body, char const* needle)
{
    return body.find(needle) != std::string::npos;
}

void FollowerWallOpensForInsideReturnPhases()
{
    for (RaidRunPhase const phase :
         {RaidRunPhase::Assemble, RaidRunPhase::Hold, RaidRunPhase::Clear, RaidRunPhase::Recover})
    {
        Check("a seat of this raid passes in assemble/inside phases",
              !FollowerWallStands(true, true, phase));
        Check("a non-member follower still meets the wall",
              FollowerWallStands(true, false, phase));
    }
    for (RaidRunPhase const phase :
         {RaidRunPhase::Idle, RaidRunPhase::Form, RaidRunPhase::Restage, RaidRunPhase::Enter})
        Check("a seat in non-walking phases still meets the wall",
              FollowerWallStands(true, true, phase));
}

void LivingGuildSeatReturnWindowMatchesGhosts()
{
    Check("zero seconds is inside the window", RaidLivingSeatMayBeWalked(0));
    Check("one second short of 15 minutes is inside",
          RaidLivingSeatMayBeWalked(RAID_RUNBACK_WAIT_SECONDS - 1));
    Check("at 15 minutes the window is over",
          !RaidLivingSeatMayBeWalked(RAID_RUNBACK_WAIT_SECONDS));
    Check("past 15 minutes the window is over",
          !RaidLivingSeatMayBeWalked(RAID_RUNBACK_WAIT_SECONDS + 60));
    Check("matches RaidGhostMayBeWalked at the boundary",
          RaidLivingSeatMayBeWalked(RAID_RUNBACK_WAIT_SECONDS - 1) ==
                  RaidGhostMayBeWalked(RAID_RUNBACK_WAIT_SECONDS - 1) &&
              RaidLivingSeatMayBeWalked(RAID_RUNBACK_WAIT_SECONDS) ==
                  RaidGhostMayBeWalked(RAID_RUNBACK_WAIT_SECONDS));
}

void CombatStillRefusesReturnWalk()
{
    MailWalkGateFacts gate;
    gate.hasBotAI = true;
    gate.inWorld = true;
    gate.alive = true;
    gate.inCombat = true;
    gate.groupedFollower = FollowerWallStands(true, true, RaidRunPhase::Clear);
    RaidSeatWayFacts facts;
    facts.onDoorMap = true;
    facts.now = 100000;
    facts.wall = MailWalkGate(gate);
    RaidSeatWayStep const step = DecideRaidSeatWay(facts, RaidSeatWalkMemo{});
    Check("in combat waits to pass instead of walking",
          step.way == RaidSeatWay::WaitsToPass &&
              std::string(step.why) == MailWalkRefusal::InCombat);
}

void LoneSeatDeathCountSurvivesEndRaidSeatWalks()
{
    RaidSeatWalkMemo memo;
    NoteRaidSeatStart(memo);
    NoteRaidSeatEnd(memo, false, true, 100000);
    NoteRaidSeatAssembleEnds(memo);
    Check("first death is preserved across EndRaidSeatWalks", memo.deaths == 1);
    NoteRaidSeatStart(memo);
    NoteRaidSeatEnd(memo, false, true, 100500);
    NoteRaidSeatAssembleEnds(memo);
    Check("second death is preserved across EndRaidSeatWalks", memo.deaths == 2);
    RaidSeatWayFacts facts;
    facts.onDoorMap = true;
    facts.now = 101000;
    Check("two deaths stop further return walks",
          DecideRaidSeatWay(facts, memo).way == RaidSeatWay::GivenUp);
}

void AShortWayBackCostsNoFarWalk()
{
    Check("60 yards spend none of the hour", !RaidSeatWalkSpendsTheHour(60.f));
    Check("100 yards do", RaidSeatWalkSpendsTheHour(100.f));
    Check("a way over the continent does", RaidSeatWalkSpendsTheHour(6000.f));
    Check("no number does", RaidSeatWalkSpendsTheHour(std::nanf("")));
}

void AnArrivalGivesTheTriesBack()
{
    RaidSeatWalkMemo memo;
    for (unsigned i = 0; i < 2 * RAID_SEAT_WALK_TRIES; ++i)
    {
        NoteRaidSeatStart(memo);
        NoteRaidSeatEnd(memo, true, false, 1000 + i);
    }
    RaidSeatWayFacts facts;
    facts.onDoorMap = true;
    facts.now = 2000;
    Check("a seat led off the door again and again is still sent",
          DecideRaidSeatWay(facts, memo).way == RaidSeatWay::Walk);
}

void AdapterWiresGuildSeatReturnToDoor()
{
    std::string const text = Read("src/mod_overseer.cpp");
    Check("mod_overseer.cpp is readable", !text.empty());

    std::string const helper = Body(text, "    void DriveRaidGuildSeatReturn(");
    Check("DriveRaidGuildSeatReturn exists", !helper.empty());
    Check("checks per-seat return window", Has(helper, "RaidLivingSeatMayBeWalked("));
    Check("cancels walk when window expires", Has(helper, "EndRaidSeatWalk(name,"));
    Check("delegates to DriveRaidGuildSeat", Has(helper, "DriveRaidGuildSeat("));

    std::string const walks = Body(text, "    void DriveRaidSeatWalks(");
    std::size_t const door = walks.find("if (toDoor)\n");
    std::size_t const doorEnd =
        walks.find("if (atDoor || member->GetMapId() == door->insideMapId)", door);
    Check("found toDoor block in DriveRaidSeatWalks",
          door != std::string::npos && doorEnd != std::string::npos);
    std::string const doorWalk = walks.substr(door, doorEnd - door);
    Check("toDoor calls DriveRaidGuildSeatReturn for guild seats",
          Has(doorWalk, "if (IsRaidGuildSeat(roster, name))") &&
              Has(doorWalk, "DriveRaidGuildSeatReturn(roster.family, run, door, member, name);"));
    Check("toDoor ends guild seat walk when arriving at staging",
          Has(doorWalk, "EndRaidSeatWalk(name, \"the raider reached the staging point\")"));
    std::size_t const ended =
        doorWalk.find("EndRaidSeatWalk(name, \"the raider reached the staging point\")");
    std::size_t const back = doorWalk.find("seat->second, true, false,");
    Check("and counts it as arrived", ended != std::string::npos &&
                                          back != std::string::npos && ended < back);
    Check("a short walk spends none of the hour's far walks",
          Has(text, "if (D::RaidSeatWalkSpendsTheHour(ev.startYards))\n"
                    "            FarWalkStarts()[name].push_back("));
    Check("nor is it refused for them", Has(Body(text, "    bool DriveRaidGuildSeat("),
                                            "!D::RaidSeatWalkSpendsTheHour(member->GetExactDist("));
    Check("toDoor clears return clock when inside or on trigger",
          Has(doorWalk, "run.guildReturnSince.erase(name);"));

    std::string const drive = Body(text, "    void DriveRaidRun()");
    Check("end-of-poll sweep keeps guild walks alive while seatsToDoor is set",
          Has(drive, "if (run.phase != RaidRunPhase::Assemble && !run.seatsToDoor)"));

    std::string const endWalks = Body(text, "    void EndRaidSeatWalks(");
    Check("EndRaidSeatWalks keeps guildReturnSince during inside phases",
          Has(endWalks, "if (!inside)") && Has(endWalks, "run.guildReturnSince.clear();"));
    std::size_t const deadNote = endWalks.find("D::NoteRaidSeatEnd(memo, false, true, now);");
    std::size_t const cancelWalk = endWalks.find("EndRaidSeatWalk(name, why);");
    std::size_t const resetMemo = endWalks.find("D::NoteRaidSeatAssembleEnds(memo);");
    Check("EndRaidSeatWalks counts a dead under-way walker before cancelling and resetting",
          Has(endWalks, "if (RaidSeatWalkUnderWay(name))") &&
              Has(endWalks, "if (member && !member->IsAlive())") &&
              deadNote != std::string::npos && cancelWalk != std::string::npos &&
              resetMemo != std::string::npos && deadNote < cancelWalk &&
              cancelWalk < resetMemo);
    std::string const releaseRun = Body(text, "    bool ReleaseRaidRun(");
    Check("ReleaseRaidRun clears guildReturnSince when the run ends",
          Has(releaseRun, "run.guildReturnSince.clear();"));
}
}  // namespace

int main()
{
    FollowerWallOpensForInsideReturnPhases();
    LivingGuildSeatReturnWindowMatchesGhosts();
    CombatStillRefusesReturnWalk();
    LoneSeatDeathCountSurvivesEndRaidSeatWalks();
    AShortWayBackCostsNoFarWalk();
    AnArrivalGivesTheTriesBack();
    AdapterWiresGuildSeatReturnToDoor();
    if (failures == 0)
        std::printf("ok\n");
    return failures ? 1 : 0;
}
