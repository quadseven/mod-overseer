/* Source contract for the raid head's ASSEMBLE door-walk stall watch (wow-overseer
 * issue #1788).
 *
 * The verdict and cause are tested in test_raid_door_walk_stall.cpp; this pins
 * what the adapter does with it: the watch call sits in DriveRaidRun immediately
 * after the head-aim claim block, the re-issue flag is set only on the Reissue
 * verdict, both log phrases are present, the cause classifier is called, and the
 * gate (ASSEMBLE, head not yet assembled, aiming at staging or door) is as
 * planned. Deliberately no refusal fence write.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

namespace
{
int Fail(char const* what)
{
    std::cerr << what << "\n";
    return EXIT_FAILURE;
}

bool InOrder(std::string const& text, std::initializer_list<char const*> needles)
{
    std::size_t at = 0;
    for (char const* needle : needles)
    {
        at = text.find(needle, at);
        if (at == std::string::npos)
            return false;
        ++at;
    }
    return true;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    // The watch starts at the claim line in the aimStaging/aimDoor claim block.
    std::size_t const driveRaidRun = text.find("    void DriveRaidRun()");
    std::size_t const claimLine = text.find(
        "bool const claimed =", driveRaidRun);
    std::size_t const seatWalks = text.find(
        "if (!run.seatsWalking.empty() || run.seatsToDoor || step.aimSeats ||",
        claimLine);
    if (driveRaidRun == std::string::npos || claimLine == std::string::npos ||
        seatWalks == std::string::npos || !(claimLine < seatWalks))
        return Fail("the watch must start at the claim line of DriveRaidRun's aimStaging/aimDoor block");

    std::string const watch = text.substr(claimLine, seatWalks - claimLine);

    // The gate: the claim must succeed, run in ASSEMBLE, head not yet assembled.
    if (!InOrder(watch, {"bool const claimed =",
                         "_travelAims.Claim(roster.leader, aim, OverseerDecisions::TravelOwner::Run);",
                         "claimed && run.phase == OverseerDecisions::RaidRunPhase::Assemble",
                         "!facts.headAssembled"}))
        return Fail("the watch must be gated on a successful claim, ASSEMBLE, and head not assembled");

    // The re-issue flag is set only on the Reissue verdict, spent by the next travel poll.
    if (!InOrder(watch, {"state.reissue = true;", "run.doorWalkReissued = true;"}))
        return Fail("the re-issue exception must be set only on the Reissue verdict");

    // After re-issue the clock and anchor reset for a fresh second window, and
    // the refusal latch is cleared so the new window can earn its own refusal.
    if (!InOrder(watch, {"run.doorWalkSince = now;",
                         "run.doorWalkAnchorX = head->GetPositionX();",
                         "run.doorWalkRefusalSaid = false;"}))
        return Fail("the re-issue verdict must reset the anchor, clock, and refusal latch");

    // The sent witness is the owned claim plus the pinned dispatch.
    if (!InOrder(watch, {"state.pinned", "_travelAims.RunOwns("}))
        return Fail("the sent witness must be the pinned aim plus the owned claim via RunOwns");

    // Both log phrases are present (each string is split across lines, so check
    // contiguous fragments): the WARN re-issue line and the WARN refusal line.
    if (!InOrder(watch, {"re-issuing once this",
                         "refusal pointing at the run's own"}))
        return Fail("both log phrases must be present");

    // The refusal diagnostic names the cause before the elapsed seconds.
    if (!InOrder(watch, {"(int)cause, stillSeconds"}))
        return Fail("the refusal WARN must pass cause before stillSeconds");

    // The cause classifier is called.
    if (!InOrder(watch, {"RaidDoorWalkStallCauseOf("}))
        return Fail("the cause classifier must be called");

    // The verdict is called with the stall seconds constant.
    if (!InOrder(watch, {"RaidDoorWalkStallVerdict(",
                         "OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS"}))
        return Fail("the verdict must be called with the stall seconds constant");

    // Deliberately no refusal fence write: no Refuse call on the travel aim book.
    if (watch.find("_travelAims.Refuse(") != std::string::npos ||
        watch.find("Refuse(name,") != std::string::npos)
        return Fail("the watch must not write a refusal fence");

    // The watch state fields exist on RaidRunState.
    std::size_t const raidRunState = text.find("struct RaidRunState");
    if (raidRunState == std::string::npos)
        return Fail("RaidRunState must exist");
    std::string const stateText = text.substr(raidRunState, 1200);
    if (!InOrder(stateText, {"doorWalkAim", "doorWalkAnchorX", "doorWalkAnchorY",
                             "doorWalkAnchorZ", "doorWalkSince", "doorWalkReissued",
                             "doorWalkRefusalSaid"}))
        return Fail("RaidRunState must carry the watch state fields");

    // The constants exist in the decisions header.
    std::ifstream header("src/overseer_decisions.h");
    if (!header)
        return Fail("cannot read src/overseer_decisions.h");
    std::string const htext((std::istreambuf_iterator<char>(header)),
                            std::istreambuf_iterator<char>());
    if (!InOrder(htext, {"RAID_DOOR_WALK_STALL_SECONDS", "RAID_DOOR_WALK_STALL_MOVE_YARDS",
                         "RaidDoorWalkStall", "RaidDoorWalkStallFacts",
                         "RaidDoorWalkStallVerdict", "RaidDoorWalkStallCause",
                         "RaidDoorWalkStallCauseOf"}))
        return Fail("the decisions header must declare the stall watch seam");

    std::cout << "raid door walk stall source: ok\n";
    return EXIT_SUCCESS;
}
