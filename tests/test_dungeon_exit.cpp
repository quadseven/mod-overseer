/*
 * Getting a member that is left inside an instance back out of it (#351).
 *
 * This compiles against the pure decision file and nothing from AzerothCore.
 * The world adapter takes the census, writes the aim and lets the game's own
 * areatrigger decide; what is pinned here is who a run may walk out, who it
 * may only name, and the arithmetic that says an aim at a doorway can open it.
 *
 * THE READING THIS EXISTS FOR, measured on the live realm. Two members of a
 * five stood at (-163.5, 132.9, -73.7) on instance map 43 - the entrance
 * trigger's own landing point, to the decimal - for over an hour, with the
 * leader outside on map 1. An instance cannot be reset while anybody is in it,
 * so the campaign wrote twelve consecutive rows reading
 *
 *     ended_reason  the reset never became possible in 5 minutes -
 *                   still on map 43: <three names>
 *     outcome       reset_failed
 *
 * one every five minutes, with run_number never leaving 1. Nothing was aiming
 * those two at anything: the coordinator only ever walks a party out of a door
 * from inside a run it owns, and it could not own this one because adoption
 * asks about the LEADER, who was outside.
 */

#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using OverseerDecisions::ArrivalReachesTrigger;
using OverseerDecisions::DungeonExitMayGoAlone;
using OverseerDecisions::DungeonWrongSide;
using OverseerDecisions::DungeonRunEntryBlockers;
using OverseerDecisions::DungeonRunEntryState;
using OverseerDecisions::TravelAimAtPosition;
using OverseerDecisions::DungeonRunWrongSide;

namespace
{

int failures = 0;

// TRAVEL_ARRIVED_POSITION_YARDS, copied from src/mod_overseer.cpp rather than
// shared with it. Not a dependency on the adapter's shape: the point of writing
// it here is that the decision below is true of the number this module actually
// walks on, and a copy that drifts is a test that stops describing the module -
// which is why the two triggers it is checked against are quoted from the world
// database in the same breath.
constexpr float ARRIVED_YARDS = 5.0f;

void CheckBool(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, want %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

void CheckNames(char const* what, std::vector<std::string> const& got,
                std::vector<std::string> const& want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got [", what);
    for (std::string const& name : got)
        std::printf("%s ", name.c_str());
    std::printf("], want [");
    for (std::string const& name : want)
        std::printf("%s ", name.c_str());
    std::printf("]\n");
    ++failures;
}

// A member of the census, in the shape the adapter hands over. The distance is
// measured from the EXIT door, which stands on the inside map, so a member that
// carries one is a member standing in the instance.
DungeonRunEntryState Outside(char const* name)
{
    DungeonRunEntryState state;
    state.name = name;
    state.seen = true;
    state.alive = true;
    state.through = true;
    return state;
}

DungeonRunEntryState Inside(char const* name, float fromDoor)
{
    DungeonRunEntryState state;
    state.name = name;
    state.seen = true;
    state.alive = true;
    state.distanceFromDoor = fromDoor;
    return state;
}

DungeonRunEntryState DeadInside(char const* name, float fromDoor)
{
    DungeonRunEntryState state = Inside(name, fromDoor);
    state.alive = false;
    return state;
}

DungeonRunEntryState Elsewhere(char const* name)
{
    // Seen, alive, not through this door and not on its map either: the
    // negative sentinel the crossing predicates already read as "not measured".
    DungeonRunEntryState state;
    state.name = name;
    state.seen = true;
    state.alive = true;
    return state;
}

DungeonRunEntryState NotSeen(char const* name)
{
    DungeonRunEntryState state;
    state.name = name;
    return state;
}

// ---------------------------------------------------------------------------

// THE MEASURED SHAPE. Three of the five out on the map outside, two standing at
// the landing point inside. The two inside are the whole of what holds the
// reset, and they are exactly who gets walked.
void TheTwoLeftInsideAreTheOnesWalkedOut()
{
    std::vector<DungeonRunEntryState> const census = {
        Outside("Leader"), Outside("Second"), Outside("Third"),
        Inside("Straggler", 12.7f), Inside("OtherStraggler", 12.7f),
    };

    DungeonWrongSide const evacuation = DungeonRunWrongSide(census);
    CheckNames("who is walked out", evacuation.walk, {"Straggler", "OtherStraggler"});
    CheckNames("who is only named", evacuation.wait, {});
}

// A MEMBER ALREADY OUT IS NEVER AIMED AT A DOOR IT HAS LEFT. This is not
// tidiness: an aim naming a map the character is not on is one
// ResolveTravelTarget refuses outright, so writing it would spend an errand on
// a refusal and log it as a fault.
void NobodyThatIsAlreadyOutIsWalkedAnywhere()
{
    std::vector<DungeonRunEntryState> const census = {
        Outside("Leader"), Outside("Second"), Outside("Third"),
        Outside("Fourth"), Outside("Fifth"),
    };

    DungeonWrongSide const evacuation = DungeonRunWrongSide(census);
    CheckNames("nobody to walk", evacuation.walk, {});
    CheckNames("nobody to name", evacuation.wait, {});
}

void ExitingUsesAnEvacuationClaimBeforeMarkingTheEscort()
{
    std::ifstream input("src/mod_overseer.cpp");
    std::string source((std::istreambuf_iterator<char>(input)),
                       std::istreambuf_iterator<char>());
    std::size_t const start = source.find("void EscortToward(");
    std::size_t const end = source.find("// THE CATCH-UP WALK", start);
    std::string const body = source.substr(start, end - start);
    std::size_t const exitOwner = body.find("purpose == EscortPurpose::LeaveInstance");
    std::size_t const exitClaimOwner =
        body.find("OverseerDecisions::TravelOwner::Exit", exitOwner);
    std::size_t const claim = body.find("if (!_travelAims.Claim(name, aim, owner))");
    std::size_t const markWanted = body.find("escort.wanted = true;");
    CheckBool("exit purpose selects its claim before an escort is marked",
              exitOwner != std::string::npos && exitClaimOwner != std::string::npos &&
                  claim != std::string::npos && markWanted != std::string::npos &&
                  exitOwner < exitClaimOwner && exitClaimOwner < claim && claim < markWanted,
              true);
}

// A CORPSE WALKS NOWHERE, AND IT HOLDS THE INSTANCE OPEN JUST AS HARD. Naming
// it separately is the point: an aim would do nothing for it, and leaving it
// silently out of the answer would make the reset's own hold line read as if
// the map were empty.
void ADeadMemberIsNamedRatherThanWalked()
{
    std::vector<DungeonRunEntryState> const census = {
        Outside("Leader"),
        Inside("Straggler", 40.f),
        DeadInside("Corpse", 300.f),
    };

    DungeonWrongSide const evacuation = DungeonRunWrongSide(census);
    CheckNames("the living one is walked", evacuation.walk, {"Straggler"});
    CheckNames("the dead one is named", evacuation.wait, {"Corpse"});
}

// TWO WAYS OF NOT BEING IN THERE, AND NEITHER IS WALKED. A member on some third
// map is not what holds this reset; a member this poll could not find is not in
// the world and therefore not on the map, which is the same reading the
// adapter's own reset blockers already take.
void AMemberSomewhereElseIsNotAStraggler()
{
    std::vector<DungeonRunEntryState> const census = {
        Outside("Leader"), Elsewhere("Wanderer"), NotSeen("LoggedOut"),
        Inside("Straggler", 12.7f),
    };

    DungeonWrongSide const evacuation = DungeonRunWrongSide(census);
    CheckNames("only the one inside", evacuation.walk, {"Straggler"});
    CheckNames("and nobody is waited for", evacuation.wait, {});
}

// AN EMPTY CENSUS ANSWERS "NOBODY", AND THAT IS NOT THE FAIL-CLOSED THE ENTRY
// PREDICATES USE. DungeonRunEntryReady refuses an empty roster because knocking
// for a party that is not all there is the tank entering alone. This question is
// the other way round: the answer feeds a walk, and walking nobody is the right
// thing to do when there is nobody to walk.
void AnEmptyCensusWalksNobody()
{
    DungeonWrongSide const evacuation = DungeonRunWrongSide({});
    CheckNames("no walkers", evacuation.walk, {});
    CheckNames("no waiters", evacuation.wait, {});
}

// EVERYBODY THE EVACUATION NAMES IS SOMEBODY THE CROSSING ALREADY CALLS A
// BLOCKER. The invariant rather than the assertion: these two read the same
// census for different purposes, and a member walked out of a door that the
// crossing does not think is holding anything would mean one of them is wrong
// about who is where.
void EverybodyWalkedIsSomebodyTheCrossingIsWaitingOn()
{
    std::vector<DungeonRunEntryState> const census = {
        Outside("Leader"), Outside("Second"),
        Inside("Straggler", 12.7f), DeadInside("Corpse", 300.f),
        Elsewhere("Wanderer"),
    };

    std::string const blockers = DungeonRunEntryBlockers(census, 5.f);
    DungeonWrongSide const evacuation = DungeonRunWrongSide(census);
    for (std::string const& name : evacuation.walk)
        CheckBool("walked member is a named blocker",
                  blockers.find(name) != std::string::npos, true);
    for (std::string const& name : evacuation.wait)
        CheckBool("waited member is a named blocker",
                  blockers.find(name) != std::string::npos, true);
    CheckBool("and somebody out is not", blockers.find("Leader") == std::string::npos,
              true);
}

// ---------------------------------------------------------------------------

// THE HALF THAT IS NOT THE AIM, pinned here because writing the aim by hand
// looks like the whole fix and is not one at all: set on the measured pair by
// hand, the exit trigger's own coordinates moved neither of them in an hour.
//
// A cut-off follower may drive itself only on an errand that needs nobody else,
// and every aim shape this coordinator writes for a door is a coordinate, which
// SplitErrand deliberately calls one the family owns. So the exit aim walks
// nobody on its own: what makes it legal is the ESCORT, which is the other
// exemption. Widening this refusal instead would let any follower that has lost
// its family walk to any point anybody wrote, which is the scatter the refusal
// exists to prevent.
void TheExitAimAloneWouldNotWalkACutOffFollower()
{
    CheckBool("a trigger aim is one the family owns",
              OverseerDecisions::SplitFollowerDrivesItself("trigger:226"), false);
    CheckBool("and so is a point aim",
              OverseerDecisions::SplitFollowerDrivesItself("at:43:-172.2,139,-66.6"),
              false);
    CheckBool("while an errand that needs nobody is not",
              OverseerDecisions::SplitFollowerDrivesItself("innkeeper"), true);
}

// ---------------------------------------------------------------------------

// THE RULE THE WHOLE FIX TURNS ON. An arrival tolerance is where a walk STOPS,
// and an areatrigger fires on the server's own radius and nothing else, so a
// tolerance that is not strictly tighter than the radius is a character parked
// outside its own door with the errand reported as a success.
void AnAimOnlyOpensADoorItStopsInside()
{
    // The two doors this module aims at, quoted from the pinned core's own base
    // world DB (data/sql/base/db_world/areatrigger.sql):
    //   (78,0,-11208.5,1685.34,25.7612,7,0,0,0,0)     Deadmines, the way in
    //   (119,36,-14.3628,-393.38,64.5605,6,0,0,0,0)   Deadmines, the way out
    //   (226,43,-172.181,138.98,-66.6471,12,0,0,0,0)  Wailing Caverns, the way out
    CheckBool("5y inside a radius of 7", ArrivalReachesTrigger(ARRIVED_YARDS, 7.f), true);
    CheckBool("5y inside a radius of 6", ArrivalReachesTrigger(ARRIVED_YARDS, 6.f), true);
    CheckBool("5y inside a radius of 12", ArrivalReachesTrigger(ARRIVED_YARDS, 12.f),
              true);
}

// THE DEFECT THE TOLERANCE CONSTANT WAS WRITTEN FOR, pinned as a rule rather
// than left in a comment: twelve yards was once the tolerance for every aim,
// and arriving within twelve yards of a seven yard trigger is arriving OUTSIDE
// it - a clean-looking success at a door that never opens.
void ATooLooseToleranceArrivesOutsideTheDoor()
{
    CheckBool("12y against a radius of 7", ArrivalReachesTrigger(12.f, 7.f), false);
    CheckBool("12y against a radius of 6", ArrivalReachesTrigger(12.f, 6.f), false);
    // Equal is refused too, and deliberately: standing exactly on the edge of a
    // radius is a coin toss decided by the last step's pathing noise.
    CheckBool("exactly the radius", ArrivalReachesTrigger(12.f, 12.f), false);
}

// A TRIGGER WITH NO RADIUS IS A BOX, NOT A CIRCLE - the areatrigger table
// carries both shapes, and the Stockades entrance (101) is one of the boxes. The
// question has no answer for it, so it is refused rather than guessed at, and
// the caller's remedy is to aim nobody and say why.
void ADoorWithNoRadiusIsRefusedRatherThanGuessed()
{
    CheckBool("a box trigger", ArrivalReachesTrigger(ARRIVED_YARDS, 0.f), false);
    CheckBool("a negative radius", ArrivalReachesTrigger(ARRIVED_YARDS, -1.f), false);
    CheckBool("no tolerance at all", ArrivalReachesTrigger(0.f, 12.f), false);
}

// AND THE MEASUREMENT ITSELF, AS ARITHMETIC. This is the sharpest fact in the
// whole defect, it is not what it first looks like, and it deserves to be a
// number a test checks rather than a sentence in a comment.
//
// Quoted from the pinned core's own base world DB:
//   areatrigger.sql
//     (226,43,-172.181,138.98,-66.6471,12,0,0,0,0)
//   areatrigger_teleport.sql
//     (228,'The Barrens - Wailing Caverns',43,-163.49,132.9,-73.66,5.83)
//
// So a member that walks in through trigger 228 lands at
// (-163.49, 132.9, -73.66) - which is where the two measured members stood -
// and trigger 226 with its radius of 12 is the way back out.
void TheLandingPointIsAlreadyInsideTheWayOutOnceTheServersCheckIsUsed()
{
    float const landingX = -163.49f, landingY = 132.9f, landingZ = -73.66f;
    float const doorX = -172.181f, doorY = 138.98f, doorZ = -66.6471f;
    float const radius = 12.f;

    float const dx = landingX - doorX;
    float const dy = landingY - doorY;
    float const dz = landingZ - doorZ;
    float const stood = std::sqrt(dx * dx + dy * dy + dz * dz);

    // STRAIGHT LINE: outside, by seven tenths of a yard. This is the reading
    // that made the defect look like a walking problem, and it is the wrong
    // reading.
    CheckBool("the straight line is outside the radius", stood > radius, true);
    CheckBool("and only just", stood - radius < 1.f, true);

    // WHAT THE SERVER ACTUALLY COMPARES. Player::IsInAreaTriggerRadius
    // (Player.cpp:2216) measures with WorldObject::GetDistance
    // (Object.cpp:1311), which is the exact distance MINUS the character's own
    // size - GetObjectSize, Object.cpp:2892, which for a player is
    // scale * DEFAULT_COMBAT_REACH (Player.h:1104, ObjectDefines.h:45) and so
    // 1.5 at scale 1. Under that reading the pair were standing INSIDE their
    // own exit for the whole hour. Nothing had ever asked the door.
    float const combatReach = 1.5f;
    CheckBool("the server's own reading is inside the radius",
              stood - combatReach <= radius, true);

    // WHICH IS WHY THE FIX KNOCKS AT POLL RATE AND NOT ONLY ON ARRIVAL. An
    // errand only reports arriving at ARRIVED_YARDS, so a walk would not think
    // to ask for another eight yards. The door was open the whole time.
    CheckBool("the walk would not have asked yet", stood > ARRIVED_YARDS, true);

    // And when a straggler genuinely is far away, arriving at the aim still
    // puts it inside the door with room to spare, so the walk's own knock
    // lands too. Both halves, not one or the other.
    CheckBool("arriving at the aim is inside the door",
              ArrivalReachesTrigger(ARRIVED_YARDS, radius), true);
}

void APositionAimFitsTheRosterColumnAtDungeonCoordinates()
{
    std::string const aim = TravelAimAtPosition(389, 2.58019f, -0.013587f, -13.3668f);
    CheckBool("door aim has the travel_npc prefix", aim.rfind("at:389:", 0) == 0, true);
    CheckBool("door aim preserves useful coordinate precision",
              aim == "at:389:2.6,-0.0,-13.4", true);
    CheckBool("door aim fits the roster column", aim.size() <= 32, true);

    std::string const large = TravelAimAtPosition(12345, -17000.6f, -17000.6f, -17000.6f);
    CheckBool("large door coordinates use whole-yard precision",
              large == "at:12345:-17001,-17001,-17001", true);
    CheckBool("large door aim still fits the roster column", large.size() <= 32, true);
}

void DungeonAndRaidDoorWalksUseTheBoundedFormatter()
{
    std::ifstream input("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());
    std::size_t count = 0;
    for (std::size_t position = source.find("TravelAimAtPosition(");
         position != std::string::npos;
         position = source.find("TravelAimAtPosition(", position + 1))
        ++count;
    CheckBool("crossing, straggler, and raid doors share the bounded formatter",
              count >= 3, true);
}

void AnUnformattableDoorAimIsRefusedByEveryAdapter()
{
    std::ifstream input("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());

    std::size_t const crossingCall =
        source.find("TravelAimAtPosition(", source.find("DriveDungeonCrossing("));
    std::size_t const crossingGuard = source.find("if (doorAim.empty())", crossingCall);
    std::size_t const crossingRefusal =
        source.find("return DungeonCrossingResult::GaveUp;", crossingGuard);
    CheckBool("crossing refuses an unformattable aim",
              crossingCall != std::string::npos && crossingGuard != std::string::npos &&
                  crossingRefusal != std::string::npos &&
                  crossingRefusal - crossingGuard < 500,
              true);

    std::size_t const stragglerCall =
        source.find("TravelAimAtPosition(", source.find("WalkStragglersOut("));
    std::size_t const stragglerGuard = source.find("if (doorAim.empty())", stragglerCall);
    std::size_t const stragglerRefusal = source.find("return 0;", stragglerGuard);
    CheckBool("straggler exit refuses an unformattable aim",
              stragglerCall != std::string::npos &&
                  stragglerGuard != std::string::npos &&
                  stragglerRefusal != std::string::npos &&
                  stragglerRefusal - stragglerGuard < 500,
              true);

    std::size_t const raidCall =
        source.find("TravelAimAtPosition(", source.find("void DriveRaidRun()"));
    std::size_t const raidGuard = source.find("if (aim.empty())", raidCall);
    std::size_t const raidRefusal = source.find("continue;", raidGuard);
    std::size_t const raidTimeline = source.find("WriteRaidTimeline(", raidGuard);
    CheckBool("raid door refuses an unformattable aim",
              raidCall != std::string::npos && raidGuard != std::string::npos &&
                  raidRefusal != std::string::npos && raidTimeline != std::string::npos &&
                  raidTimeline < raidRefusal && raidRefusal - raidGuard < 500,
              true);
}

// THE DOOR ONCE THE LEADER IS OUT (#1427). A leader was out of a dungeon twelve
// seconds after its EXIT began. Three members stood at the door and a guest
// eight yards from it, and none of the four was let through for five minutes,
// twice.
DungeonRunEntryState AtTheDoor(char const* name, float yards, bool insideDoor)
{
    DungeonRunEntryState state;
    state.name = name;
    state.seen = true;
    state.alive = true;
    state.distanceFromDoor = yards;
    state.insideDoor = insideDoor;
    return state;
}

std::vector<DungeonRunEntryState> LeaderOutAndAGuestShortOfTheDoor()
{
    DungeonRunEntryState leader;
    leader.name = "Lead";
    leader.seen = true;
    leader.alive = true;
    leader.through = true;
    return {leader, AtTheDoor("One", 1.f, true), AtTheDoor("Guest", 8.f, false),
            AtTheDoor("Two", 7.f, true), AtTheDoor("Three", 1.f, true)};
}

void OnceTheLeaderIsOutEachGoesThroughAlone()
{
    std::vector<DungeonRunEntryState> party = LeaderOutAndAGuestShortOfTheDoor();
    CheckNames("the three at the door go, the guest short of it does not",
               DungeonExitMayGoAlone(party, "Lead", ARRIVED_YARDS), {"One", "Two", "Three"});

    party[1].inCombat = true;
    party[3].alive = false;
    CheckNames("nobody who fights or is dead", DungeonExitMayGoAlone(party, "Lead", ARRIVED_YARDS),
               {"Three"});

    party[4].insideDoor.reset();
    party[4].distanceFromDoor = ARRIVED_YARDS + 1.f;
    CheckNames("a door whose shape was not read keeps the doorstep's yards",
               DungeonExitMayGoAlone(party, "Lead", ARRIVED_YARDS), {});
}

void WhileTheLeaderIsInsideNobodyLeavesAlone()
{
    std::vector<DungeonRunEntryState> party = LeaderOutAndAGuestShortOfTheDoor();
    party[0].through = false;
    party[0].distanceFromDoor = 40.f;
    CheckNames("the leader is still on his way to the door",
               DungeonExitMayGoAlone(party, "Lead", ARRIVED_YARDS), {});
    party[0].alive = false;
    CheckNames("a leader dead inside is not left there",
               DungeonExitMayGoAlone(party, "Lead", ARRIVED_YARDS), {});
}

void ALeaderNobodyCanFindHoldsNobody()
{
    std::vector<DungeonRunEntryState> party = LeaderOutAndAGuestShortOfTheDoor();
    party[0].through = false;
    party[0].seen = false;
    CheckNames("a leader out of the world", DungeonExitMayGoAlone(party, "Lead", ARRIVED_YARDS),
               {"One", "Two", "Three"});
    party.erase(party.begin());
    CheckNames("a leader who is no longer of the party",
               DungeonExitMayGoAlone(party, "Lead", ARRIVED_YARDS), {"One", "Two", "Three"});
    CheckNames("an empty census", DungeonExitMayGoAlone({}, "Lead", ARRIVED_YARDS), {});
}

// ENTER keeps the whole party together: the crossing asks the rule on the way
// out alone.
void OnlyTheWayOutIsTakenAlone()
{
    std::ifstream input("src/mod_overseer.cpp");
    std::string const source{std::istreambuf_iterator<char>(input),
                             std::istreambuf_iterator<char>()};
    std::size_t const crossing = source.find("DungeonCrossingResult DriveDungeonCrossing(");
    std::size_t const guard =
        source.find("if (purpose == EscortPurpose::LeaveInstance)", crossing);
    std::size_t const asked = source.find("DungeonExitMayGoAlone(", crossing);
    std::size_t const together = source.find("for the whole \"", crossing);
    CheckBool("the crossing asks it behind the way-out guard, before the whole-party knock",
              crossing != std::string::npos && guard != std::string::npos &&
                  asked != std::string::npos && together != std::string::npos && guard < asked &&
                  asked - guard < 400 && asked < together,
              true);
    CheckBool("and nothing else asks it",
              source.find("DungeonExitMayGoAlone(", asked + 1) == std::string::npos, true);
}

// EXIT STEP MODULE INTERFACE (#1313): a scripted adapter feeds one poll in.

// A member standing inside, able to cast, whose stone lands beside the leader's.
OverseerDecisions::ExitMemberReading ReadyMember(char const* name)
{
    OverseerDecisions::ExitMemberReading m;
    m.name = name;
    m.facts.inWorld = true;
    m.facts.onInsideMap = true;
    m.facts.alive = true;
    m.facts.carriesStone = true;
    m.bind = {true, 0, 0, 10.f, 0.f, 0.f};
    return m;
}

OverseerDecisions::ExitReading ReadingWithLeaderCasting()
{
    OverseerDecisions::ExitReading reading;
    reading.leaderName = "Lead";
    reading.leaderBind = {true, 0, 0, 0.f, 0.f, 0.f};
    reading.leaderStanding = {true, 43, 7, 5000.f, 0.f, 0.f};
    reading.maxWalkYards = 100.f;
    reading.episodeSeconds = 100;
    reading.members.push_back(ReadyMember("Lead"));
    return reading;
}

void ACastMemberIsCastFor()
{
    OverseerDecisions::ExitReading reading = ReadingWithLeaderCasting();
    reading.members.push_back(ReadyMember("Follower"));
    OverseerDecisions::ExitEffects const effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a member whose stone lands by the casting leader is cast for",
              effects.members[1].step == OverseerDecisions::ExitHearthStep::Cast, true);
    CheckBool("a new step is a change", effects.members[1].changed, true);
    CheckBool("the episode holds adoption while a hearth is in play", effects.holdsAdoption, true);
}

void AStoneBoundAwayFromTheLeadersLandingIsWithheld()
{
    OverseerDecisions::ExitReading reading = ReadingWithLeaderCasting();
    OverseerDecisions::ExitMemberReading far = ReadyMember("Far");
    far.bind = {true, 0, 0, 9000.f, 0.f, 0.f};
    reading.members.push_back(far);
    OverseerDecisions::ExitEffects const effects = OverseerDecisions::ExitStep(reading);
    CheckBool("the landing is the member's bind, not where it stands",
              effects.members[1].step == OverseerDecisions::ExitHearthStep::Impossible, true);
    CheckBool("a reason is given", !effects.members[1].impossibleReason.empty(), true);
}

// A guildmate stood in for a family member and was left inside when the walk to
// the exit door failed: the stone was refused because the guest's inn is far
// from where the leader had come out, on the same continent (#1427).
void AStandinGuestGoesHomeWhereverTheLeaderComesOut()
{
    OverseerDecisions::ExitReading reading;
    reading.leaderName = "Lead";
    reading.leaderBind = {true, 0, 0, 0.f, 0.f, 0.f};
    reading.leaderStanding = {true, 0, 0, 0.f, 0.f, 0.f};
    reading.maxWalkYards = 1500.f;
    reading.episodeSeconds = 0;
    reading.doorMapKnown = true;
    reading.doorMapId = 0;
    reading.members.push_back(ReadyMember("Lead"));
    reading.members[0].facts.onInsideMap = false;
    reading.members.push_back(ReadyMember("Guest"));
    reading.members[1].bind = {true, 0, 0, 6500.f, 0.f, 0.f};
    reading.members[1].facts.standinGuest = true;
    reading.members.push_back(ReadyMember("Follower"));
    reading.members[2].bind = {true, 0, 0, 6500.f, 0.f, 0.f};

    OverseerDecisions::ExitEffects const effects = OverseerDecisions::ExitStep(reading);
    CheckBool("the guest's stone is cast, however far its inn is from the leader",
              effects.members[1].step == OverseerDecisions::ExitHearthStep::Cast, true);
    CheckBool("a family member bound at the same inn is still held for the walk",
              effects.members[2].step == OverseerDecisions::ExitHearthStep::Impossible, true);
}

void ALeaderWhoStaysIsMeasuredWhereItStands()
{
    OverseerDecisions::ExitReading reading = ReadingWithLeaderCasting();
    reading.members[0].facts.inCombat = true;
    reading.members.push_back(ReadyMember("Follower"));
    OverseerDecisions::ExitEffects const effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a follower is not hearthed away from a leader who stays",
              effects.members[1].step == OverseerDecisions::ExitHearthStep::Impossible, true);
}

void TheDoorsContinentReachesEveryMember()
{
    OverseerDecisions::ExitReading reading = ReadingWithLeaderCasting();
    reading.doorMapKnown = true;
    reading.doorMapId = 1;
    OverseerDecisions::ExitEffects effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a stone bound off the door's continent is withheld",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::Impossible, true);
    CheckBool("the episode does not hold adoption with no hearth in play",
              effects.holdsAdoption, false);

    reading.members[0].facts.failedWalkSeconds =
        OverseerDecisions::SEALED_WALK_HEARTH_AFTER_SECONDS;
    effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a party sealed in is let through",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::Cast, true);
}

// The reading of 2026-12-23: a finder group left Dire Maul East, whose door
// leads to map 1, and came out on map 0. The two left inside are bound there.
void AFinderMembersStoneIsMeasuredWhereItComesOut()
{
    OverseerDecisions::ExitReading reading = ReadingWithLeaderCasting();
    reading.doorMapKnown = true;
    reading.doorMapId = 1;
    reading.members.push_back(ReadyMember("Follower"));
    for (OverseerDecisions::ExitMemberReading& member : reading.members)
    {
        member.facts.ownLandingKnown = true;
        member.facts.ownLandingMapId = 0;
    }
    OverseerDecisions::ExitEffects effects = OverseerDecisions::ExitStep(reading);
    CheckBool("the leader's stone is cast for the map he comes out on",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::Cast, true);
    CheckBool("and so is the follower's",
              effects.members[1].step == OverseerDecisions::ExitHearthStep::Cast, true);
    CheckBool("a hearth is in play, so the run is not adopted again", effects.holdsAdoption,
              true);

    // Each member has its own entry point, so one answer is not the other's.
    reading.members[1].facts.ownLandingMapId = 1;
    effects = OverseerDecisions::ExitStep(reading);
    CheckBool("the leader's answer is his own",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::Cast, true);
    CheckBool("a member the finder took in from map 1 keeps its stone for map 0 withheld",
              effects.members[1].step == OverseerDecisions::ExitHearthStep::Impossible, true);
}

// The reading of 2026-12-22 (#1472): the leader and three more fought on inside
// map 230 while the fifth stood outside on map 0 with a stone bound 2300 yards
// from the door. The landing was measured to the leader, who is on another map,
// so the stone was refused 18 times in 13 minutes and the run was closed.
void AMemberWalkingBackToTheDoorIsNotMeasuredToItsLeaderInside()
{
    OverseerDecisions::ExitReading reading;
    reading.leaderName = "Lead";
    reading.leaderBind = {true, 0, 0, 0.f, 0.f, 0.f};
    reading.leaderStanding = {true, 230, 7, 450.f, 0.f, 0.f};
    reading.maxWalkYards = 1500.f;
    reading.episodeSeconds = 200;
    reading.doorMapKnown = true;
    reading.doorMapId = 0;
    reading.members.push_back(ReadyMember("Stranded"));
    reading.members[0].bind = {true, 0, 0, 2300.f, 0.f, 0.f};

    OverseerDecisions::ExitEffects effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a walk OUT still keeps the member by its leader",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::Impossible, true);

    reading.membersGoOnToDoor = true;
    effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a walk back to the door is cast for, wherever its leader stands inside",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::Cast, true);

    // Everything else that withholds a stone still does.
    reading.members[0].facts.bindMapId = 1;
    effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a stone bound off the door's continent stays withheld",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::Impossible, true);
    reading.members[0].facts.bindMapId = 0;
    reading.members[0].facts.onCooldown = true;
    effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a stone on cooldown is not cast",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::Impossible, true);
    reading.members[0].facts.onCooldown = false;
    reading.members[0].facts.attempts = OverseerDecisions::EXIT_HEARTH_ATTEMPTS;
    effects = OverseerDecisions::ExitStep(reading);
    CheckBool("the attempts are still bounded",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::Impossible, true);
}

void AMovingMemberIsHeldStillFirst()
{
    OverseerDecisions::ExitReading reading = ReadingWithLeaderCasting();
    reading.members[0].facts.moving = true;
    reading.members[0].lastStep = "stop_first";
    OverseerDecisions::ExitEffects const effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a moving member is held still first",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::StopFirst, true);
    CheckBool("a step already said is not a change", effects.members[0].changed, false);
}

void AMemberNotInsideIsNotTouched()
{
    OverseerDecisions::ExitReading reading;
    OverseerDecisions::ExitMemberReading away;
    away.name = "Elsewhere";
    away.facts.inWorld = true;
    reading.members.push_back(away);
    OverseerDecisions::ExitEffects const effects = OverseerDecisions::ExitStep(reading);
    CheckBool("a member not inside takes no step",
              effects.members[0].step == OverseerDecisions::ExitHearthStep::NotInside, true);
    CheckBool("and says nothing", effects.members[0].changed, false);
    CheckBool("and holds nothing", effects.holdsAdoption, false);
}

} // namespace

int main()
{
    TheTwoLeftInsideAreTheOnesWalkedOut();
    NobodyThatIsAlreadyOutIsWalkedAnywhere();
    ExitingUsesAnEvacuationClaimBeforeMarkingTheEscort();
    ADeadMemberIsNamedRatherThanWalked();
    AMemberSomewhereElseIsNotAStraggler();
    AnEmptyCensusWalksNobody();
    EverybodyWalkedIsSomebodyTheCrossingIsWaitingOn();
    TheExitAimAloneWouldNotWalkACutOffFollower();
    AnAimOnlyOpensADoorItStopsInside();
    ATooLooseToleranceArrivesOutsideTheDoor();
    ADoorWithNoRadiusIsRefusedRatherThanGuessed();
    TheLandingPointIsAlreadyInsideTheWayOutOnceTheServersCheckIsUsed();
    APositionAimFitsTheRosterColumnAtDungeonCoordinates();
    DungeonAndRaidDoorWalksUseTheBoundedFormatter();
    AnUnformattableDoorAimIsRefusedByEveryAdapter();
    OnceTheLeaderIsOutEachGoesThroughAlone();
    WhileTheLeaderIsInsideNobodyLeavesAlone();
    ALeaderNobodyCanFindHoldsNobody();
    OnlyTheWayOutIsTakenAlone();
    ACastMemberIsCastFor();
    AStoneBoundAwayFromTheLeadersLandingIsWithheld();
    AStandinGuestGoesHomeWhereverTheLeaderComesOut();
    ALeaderWhoStaysIsMeasuredWhereItStands();
    TheDoorsContinentReachesEveryMember();
    AFinderMembersStoneIsMeasuredWhereItComesOut();
    AMemberWalkingBackToTheDoorIsNotMeasuredToItsLeaderInside();
    AMovingMemberIsHeldStillFirst();
    AMemberNotInsideIsNotTouched();
    if (!failures)
        std::printf("a member left inside is walked out, and an aim only opens a door it "
                    "stops inside\n");
    return failures ? 1 : 0;
}
