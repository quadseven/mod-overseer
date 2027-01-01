/*
 * Source contract for #1753: the raid run walks a living raider outside back
 * to its door while the raid is inside.
 *
 * The decision (seatsToDoor) is pinned by test_raid_living_outside.cpp. What
 * this file pins is the wiring around it:
 *
 *  - DriveRaidRun counts the living raiders off the raid map into the facts;
 *  - it hands the step's seatsToDoor and the door's mis-saved seats to
 *    DriveRaidSeatWalks;
 *  - in that walk, a raider on the trigger or inside is let go, a mis-saved
 *    seat is left out, one at the staging point gets a grounded point step onto
 *    the trigger, and the rest are walked to the staging point;
 *  - those raiders are named for RaidAssembleHolds, so the follow drive's
 *    catch-up does not write the same aim column.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int Fail(char const* what)
{
    std::cerr << "FAIL " << what << "\n";
    return EXIT_FAILURE;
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
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::string const drive = Body(text, "    void DriveRaidRun()");
    if (drive.empty())
        return Fail("cannot find DriveRaidRun");
    std::size_t const count = drive.find("++facts.livingOutside");
    if (count == std::string::npos)
        return Fail("DriveRaidRun must count the living raiders outside");
    std::size_t const guard = drive.rfind("member->GetMapId() != door->insideMapId", count);
    std::size_t const alive = drive.rfind("member->IsAlive()", count);
    if (guard == std::string::npos || alive == std::string::npos || count - guard > 200 ||
        count - alive > 200)
        return Fail("the count must be of living raiders off the raid map");
    std::size_t const misSavedSkip = drive.find("misSavedNow.count(member->GetName()))");
    if (misSavedSkip == std::string::npos || misSavedSkip > count)
        return Fail("a seat saved to another copy must be skipped before the count");
    if (!Has(drive, "step.seatsToDoor,") || !Has(drive, "misSavedNow);"))
        return Fail("DriveRaidRun must hand seatsToDoor and the mis-saved seats to the walk");
    if (!Has(drive, "_raidDoorWalkers.clear();"))
        return Fail("the door walkers must be rebuilt on every poll");

    std::string const walks = Body(text, "    void DriveRaidSeatWalks(");
    if (walks.empty())
        return Fail("cannot find DriveRaidSeatWalks");
    std::size_t const door = walks.find("if (toDoor)\n");
    if (door == std::string::npos)
        return Fail("DriveRaidSeatWalks must have the inside phases' door walk");
    std::size_t const doorEnd =
        walks.find("if (atDoor || member->GetMapId() == door->insideMapId)", door);
    if (doorEnd == std::string::npos)
        return Fail("cannot find the end of the door walk");
    std::string const doorWalk = walks.substr(door, doorEnd - door);
    if (!Has(doorWalk, "IsInAreaTriggerRadius(trigger)"))
        return Fail("a raider already on the trigger must be left to the knock");
    if (!Has(doorWalk, "misSaved.count(name)"))
        return Fail("a seat saved to another copy must not be walked to the door");
    if (!Has(doorWalk, "_raidDoorWalkers.insert(name)"))
        return Fail("a raider walked back to the door must be named for the catch-up guard");
    std::size_t const asks =
        doorWalk.find("StepOntoRaidTrigger(roster.family, run, door, trigger, member);");
    if (asks == std::string::npos)
        return Fail("the door walk must hand the last step to StepOntoRaidTrigger");
    std::string const onto = Body(text, "    bool StepOntoRaidTrigger(");
    std::size_t const step = onto.find("motion->MovePoint(");
    if (step == std::string::npos)
        return Fail("a raider at the staging point must be stepped onto the trigger");
    std::size_t const grounded = onto.find("GroundedStep(member, want, step)");
    if (grounded == std::string::npos || grounded > step)
        return Fail("the trigger step must pass the grounded-step safety gate");
    std::size_t const refuse =
        onto.rfind("if (!GroundedStep(member, want, step))", grounded);
    std::size_t const refusedReturn = onto.find("return false;", grounded);
    if (refuse == std::string::npos || refusedReturn == std::string::npos ||
        refusedReturn > step)
        return Fail("a refused trigger step must leave the seat standing this poll");
    std::size_t const wanted = onto.rfind(
        "WorldPosition const want(door->outsideMapId, trigger->x, trigger->y,", grounded);
    if (wanted == std::string::npos || wanted > grounded ||
        !Has(onto.substr(wanted, grounded - wanted), "RaidDoorFloor(member->GetMap()"))
        return Fail("the grounded step must target the trigger floor");
    std::size_t const moveEnd = onto.find(");", step);
    if (moveEnd == std::string::npos)
        return Fail("the grounded trigger point move must be complete");
    std::string const move = onto.substr(step, moveEnd - step);
    if (!Has(move, "step.GetPositionX()") || !Has(move, "step.GetPositionY()") ||
        !Has(move, "step.GetPositionZ()") || Has(move, "trigger->x, trigger->y"))
        return Fail("the trigger move must use only the grounded point");
    std::size_t const claim = doorWalk.find("_travelAims.Claim(name, aim,");
    if (claim == std::string::npos || claim < asks)
        return Fail("a raider away from the staging point must be walked there");
    if (Has(doorWalk, "\"+stay\""))
        return Fail("the door walk must not hold a seat with +stay");

    std::string const holds = Body(text, "    bool RaidAssembleHolds(");
    if (holds.empty())
        return Fail("cannot find RaidAssembleHolds");
    if (!Has(holds, "_raidDoorWalkers.count(name)"))
        return Fail("RaidAssembleHolds must hold the catch-up off a raider walked to the door");

    std::cout << "ok\n";
    return EXIT_SUCCESS;
}
