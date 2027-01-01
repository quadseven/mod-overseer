// The raid's last yards through its door (#2058).
//
// A raid was sent in and stood outside: the head had left the door before his aim
// through it stood, the walk to the portal was refused at every step, and the run read
// "everyone has crossed" off the empty place at the door. The adapter half is pinned by
// reading the source: no test outside the server can walk its navmesh.
#include "overseer_decisions.h"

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

bool Has(std::string const& text, std::string const& needle)
{
    return text.find(needle) != std::string::npos;
}

std::string Between(std::string const& source, std::string const& start, std::string const& end)
{
    std::string::size_type const first = source.find(start);
    if (first == std::string::npos)
        return {};
    std::string::size_type const last = source.find(end, first + start.size());
    return last == std::string::npos ? std::string() : source.substr(first, last - first);
}

// Nine of ten sent in, the head among them at the door.
RaidRunFacts GoingIn()
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.headAlive = true;
    facts.raidFormed = true;
    facts.inWorld = 10;
    facts.assembled = 9;
    facts.othersAssembled = 8;
    facts.livingOutside = 9;
    facts.headAssembled = true;
    facts.heldSeconds = 5;
    return facts;
}

void AHeadOffTheDoorGoesBackToItFirst()
{
    RaidRunStep const there = StepRaidRun(RaidRunPhase::Enter, GoingIn());
    Check("a head at the door is aimed through it", there.aimDoor && !there.aimStaging);

    RaidRunFacts facts = GoingIn();
    facts.assembled = 8;
    facts.headAssembled = false;
    RaidRunStep const away = StepRaidRun(RaidRunPhase::Enter, facts);
    Check("one that left it walks to the door first", away.aimStaging && !away.aimDoor);
    Check("and is still going in", away.phase == RaidRunPhase::Enter);
    Check("the others are knocked meanwhile", away.knockMembers && !away.knockHead);
    Check("the log says so", Has(away.why, "back to the door"));
}

void CrossedIsReadOffTheMap()
{
    // The eight walked away with him: nobody is at the door and nobody is inside.
    RaidRunFacts facts = GoingIn();
    facts.assembled = 1;
    facts.othersAssembled = 0;
    RaidRunStep const gone = StepRaidRun(RaidRunPhase::Enter, facts);
    Check("nobody at the door is not everybody inside", !gone.knockHead);
    Check("and is not said to be", !Has(gone.why, "has crossed"));

    facts.inside = 8;
    facts.livingOutside = 1;
    RaidRunStep const in = StepRaidRun(RaidRunPhase::Enter, facts);
    Check("with the others inside the head goes last", in.knockHead);
    Check("one that never came does not keep him out", Has(in.why, "has crossed"));

    facts.inside = 0;
    facts.livingOutside = 0;
    Check("a head with nobody else alive goes",
          StepRaidRun(RaidRunPhase::Enter, facts).knockHead);
}

void AnEntryNobodyMakesEnds()
{
    RaidRunFacts facts = GoingIn();
    facts.heldSeconds = RAID_ENTER_GIVE_UP_SECONDS - 1;
    Check("before its time it goes on",
          StepRaidRun(RaidRunPhase::Enter, facts).phase == RaidRunPhase::Enter);
    facts.heldSeconds = RAID_ENTER_GIVE_UP_SECONDS;
    RaidRunStep const ended = StepRaidRun(RaidRunPhase::Enter, facts);
    Check("with nobody inside the raid gathers again", ended.phase == RaidRunPhase::Assemble);
    Check("its seats are walked to the door", ended.aimSeats && !ended.knockMembers);
    Check("a head at the door holds there", ended.headHolds && !ended.aimStaging);
    Check("the order and the raid stay", !ended.release && !ended.quorumEnds);
    Check("the reason is said", Has(ended.why, "nobody crossed"));

    facts.headAssembled = false;
    RaidRunStep const away = StepRaidRun(RaidRunPhase::Enter, facts);
    Check("a head away from it walks there", away.aimStaging && !away.headHolds);

    facts.inside = 1;
    Check("one inside and it is no failed entry",
          StepRaidRun(RaidRunPhase::Enter, facts).phase == RaidRunPhase::Enter);
    Check("the head's own wait is over before the entry is",
          RAID_ENTER_GIVE_UP_SECONDS > RAID_ENTER_WAIT_SECONDS);
}

void ThePortalIsNotTheDoorsOwnPlace()
{
    RaidDoor const* const door = RaidDoorFor("ubrs");
    Check("there is a door", door != nullptr);
    if (!door)
        return;
    Check("the point on the trigger is the portal",
          SpirePortalAim(-7518.19f, -1239.13f, 286.7f));
    Check("the staging point is not",
          !SpirePortalAim(door->stageX, door->stageY, door->stageZ));
    Check("nor is a place under it", !SpirePortalAim(-7518.19f, -1239.13f, 246.f));
    Check("nor is another place", !SpirePortalAim(-7508.63f, -1039.84f, 287.f));

    // The length, then how far off the staging point he is in the plane and in height.
    Check("from 45 yards along the floor before it, it is the last yards",
          SpirePortalLastYards(45.f, 42.f, 1.f));
    Check("from the foot of the ramp it is not", !SpirePortalLastYards(225.f, 40.f, 40.f));
    Check("nor without a whole path to the door", !SpirePortalLastYards(-1.f, 45.f, 0.f));
    // AT THE DOOR THERE IS NO LENGTH: a path of under four yards has two points, and that
    // reads as none. It is where the walk to the door ends.
    for (float const beside : {0.f, 2.f, 3.9f, 8.f})
        Check("who stands at the staging point is on the last yards",
              SpirePortalLastYards(-1.f, beside, 0.f));
    Check("on the ramp under it he is not", !SpirePortalLastYards(-1.f, 3.f, -20.f));
    Check("nor over it", !SpirePortalLastYards(-1.f, 3.f, 20.f));
}

void TheAdapterDoesIt()
{
    std::ifstream file("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
    Check("the adapter is there", !source.empty());

    std::string const step =
        Between(source, "static bool GroundedStep(", "// Standing on it already.");
    std::string::size_type const portal = step.find("SpirePortalAim(wx, wy, wz)");
    std::string::size_type const lastYards = step.find("SpirePortalLastYards(");
    std::string::size_type const wide = step.find("SpireDoorWay(bot, wx, wy, wz, coreHasIt);");
    Check("an aim on the portal is told apart before the search",
          portal != std::string::npos && portal < lastYards && lastYards < wide &&
              wide != std::string::npos);
    Check("its last yards are not the search's", Has(step, "spireDoor = false;"));
    Check("from farther off it is walked to the door", Has(step, "wx = door->stageX;"));

    std::string const holds =
        Between(source, "    void DriveRaidDoorHolds()", "    void HoldAtRaidDoor(");
    Check("the hold lasts until the raid is through",
          Has(source, "run.phase == D::RaidRunPhase::Assemble || "
                      "run.phase == D::RaidRunPhase::Enter;"));
    Check("and is not asserted again over a last step",
          Has(holds, "!(entering && HasRaidDoorHold(name))"));

    std::string const run = Between(source, "RaidRunPhase const was = run.phase;",
                                    "if (step.aimStaging || step.aimDoor)");
    Check("an entry that ended takes its aim through the door back",
          Has(run, "was == RaidRunPhase::Enter && run.phase == RaidRunPhase::Assemble") &&
              Has(run, "\"nobody crossed\""));

    // EVERYBODY AT THE DOOR TAKES THE LAST STEP HIMSELF. Molten Core's is 4.1 yards, and
    // an aimed walk counts anything under seven as arrived; the Spire's is 12.6.
    std::string const last = Between(source, "    void StepRaidThroughDoor(", "\n    }\n");
    Check("there is a last step for the raid", !last.empty());
    Check("it is for who stands at the door and not yet in it",
          Has(last, "AtRaidDoor(member, door)") && Has(last, "IsInAreaTriggerRadius(trigger)"));
    Check("the head takes it too", !Has(last, "member == head"));
    Check("under the door's hold, so nothing else moves him",
          Has(last, "!HasRaidDoorHold(name)") && Has(last, "IsAlive()"));
    std::string::size_type const steps = last.find("StepOntoRaidTrigger(");
    std::string::size_type const lets = last.find("LetHeldCharacterWalk(name");
    std::string::size_type const lends = last.find("LeaseStayForTheLeg(member, name)");
    Check("and the hold's own stop is off while he walks",
          steps < lets && lets < lends && lends != std::string::npos);
    Check("which it allows for the door's hold",
          Has(Between(source, "static void LeaseStayForTheLeg(", "\n    }\n"),
              "RAID_DOOR_HOLD_VERB"));

    std::string const onto = Between(source, "    bool StepOntoRaidTrigger(", "\n    }\n");
    std::string::size_type const proved = onto.find("if (!GroundedStep(member, want, step))");
    std::string::size_type const moves = onto.find("motion->MovePoint(");
    Check("the step is proved before it is walked",
          proved != std::string::npos && proved < moves && moves != std::string::npos);
    std::string::size_type const stands = onto.find("SetStandState(UNIT_STAND_STATE_STAND)");
    Check("a raider who sat and ate stands up first", proved < stands && stands < moves);
    Check("and never forced past its path", Has(onto, "/*forceDestination*/ false"));

    Check("ENTER gives the last step",
          Has(source, "if (run.phase == RaidRunPhase::Enter)\n"
                      "                StepRaidThroughDoor("));
}
}  // namespace

int main()
{
    AHeadOffTheDoorGoesBackToItFirst();
    CrossedIsReadOffTheMap();
    AnEntryNobodyMakesEnds();
    ThePortalIsNotTheDoorsOwnPlace();
    TheAdapterDoesIt();
    if (!failures)
        std::printf("a raid sent in goes through its door\n");
    return failures ? 1 : 0;
}
