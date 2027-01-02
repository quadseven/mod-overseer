/*
 * The raid run's first slice: which door, which job arms it, how one poll
 * moves FORM -> ASSEMBLE -> ENTER -> INSIDE, who is knocked through the door in
 * which order, that the dungeon brain is never armed on a raid map this
 * slice did not order cleared, and who is summoned at the mountain's meeting
 * stones once the raid has walked in (#922).
 *
 * WHAT THIS FILE PROTECTS, because "the machine steps" is not it:
 *
 *   1. ONLY AN ORDER STARTS IT. A job that is not exactly `raid:<known door>`
 *      is Idle, and an order that ends releases whatever the run held.
 *   2. NOTHING WALKS WITHOUT A STREAMING HEAD. The operator's rule for any
 *      instance run; a head with no client holds the run where it is.
 *   3. THE HEAD GOES LAST. Crossing first takes the anchor the raid follows
 *      away from it, which is the dungeon coordinator's measured lesson.
 *   4. A RAID MAP IS NOT CLEARED BY ACCIDENT. DriveDungeonClear arms any
 *      instance map; this slice walks forty characters into one.
 *
 * It compiles src/overseer_decisions.cpp and this file and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

using OverseerDecisions::ChooseRaidStoneSummon;
using OverseerDecisions::DungeonClearMayArmHere;
using OverseerDecisions::RAID_ASSEMBLE_WAIT_SECONDS;
using OverseerDecisions::RAID_ASSEMBLE_CROSSING_EXTRA_SECONDS;
using OverseerDecisions::RAID_ENTER_WAIT_SECONDS;
using OverseerDecisions::RaidAssembleWaitSeconds;
using OverseerDecisions::RAID_FORM_WAIT_SECONDS;
using OverseerDecisions::RAID_STONE_SUMMON_AFTER_SECONDS;
using OverseerDecisions::RAID_STONE_SUMMON_TRIES;
using OverseerDecisions::RaidClearCount;
using OverseerDecisions::RaidClearProgress;
using OverseerDecisions::RaidDoor;
using OverseerDecisions::RaidDoorFor;
using OverseerDecisions::RaidKeywordForJob;
using OverseerDecisions::RaidKnockOrder;
using OverseerDecisions::RaidRunFacts;
using OverseerDecisions::RaidSeatNeedsRepair;
using OverseerDecisions::RAID_FREE_SLOT_FLOOR_DEFAULT;
using OverseerDecisions::RAID_HOLD_WAIT_SECONDS;
using OverseerDecisions::RaidBagHold;
using OverseerDecisions::RaidBagStep;
using OverseerDecisions::RaidSeatBagStep;
using OverseerDecisions::RaidSeatNeedsRoom;
using OverseerDecisions::RaidPullRepairAction;
using OverseerDecisions::RaidPullRepairDecision;
using OverseerDecisions::RaidPullRepairForSeats;
using OverseerDecisions::RaidPullSeatRepairStep;
using OverseerDecisions::RaidPullSeatStep;
using OverseerDecisions::RAID_CONSUMABLE_MIN_REMAINING_SECONDS;
using OverseerDecisions::RaidConsumableDecision;
using OverseerDecisions::RaidConsumableHoldsPull;
using OverseerDecisions::RaidConsumableSeatFacts;
using OverseerDecisions::RaidConsumableStep;
using OverseerDecisions::RaidPullBossName;
using OverseerDecisions::RaidSeatConsumableStep;
using OverseerDecisions::RaidRunPhase;
using OverseerDecisions::RaidRunPhaseName;
using OverseerDecisions::RaidRunStep;
using OverseerDecisions::RaidStone;
using OverseerDecisions::RaidStoneSeat;
using OverseerDecisions::RaidStoneSummon;
using OverseerDecisions::StepRaidRun;

namespace
{

int failures = 0;

void Check(char const* what, bool held)
{
    if (held)
        return;
    ++failures;
    std::printf("FAIL %s\n", what);
}

void TheFreeSlotFloorDecidesWhoIsSentToFreeRoom()
{
    unsigned const floor = RAID_FREE_SLOT_FLOOR_DEFAULT;
    Check("the default floor covers a boss's drops", floor >= 5);
    Check("under the floor needs room", RaidSeatNeedsRoom(floor - 1, floor));
    Check("at the floor needs no room", !RaidSeatNeedsRoom(floor, floor));
    Check("zero free slots needs room", RaidSeatNeedsRoom(0, floor));
    Check("a zero floor disables the gate", !RaidSeatNeedsRoom(0, 0));

    Check("a seat at the floor is ready",
          RaidSeatBagStep(floor, floor, 0, false) == RaidBagStep::Ready);
    Check("a seat under the floor with no vendor near walks to one",
          RaidSeatBagStep(2, floor, 10, false) == RaidBagStep::Walk);
    Check("a seat under the floor at a vendor stands for the sales",
          RaidSeatBagStep(2, floor, 10, true) == RaidBagStep::Stand);
    Check("a seat that cannot sell is let go at the hold wait and named",
          RaidSeatBagStep(2, floor, RAID_HOLD_WAIT_SECONDS, true) == RaidBagStep::TimedOut);
    Check("a ready seat stays ready after the hold wait",
          RaidSeatBagStep(floor, floor, RAID_HOLD_WAIT_SECONDS + 1, false) == RaidBagStep::Ready);

    Check("one seat under the floor holds the pull",
          RaidBagHold({floor, 0, floor}, floor, 10));
    Check("every seat at the floor releases the pull",
          !RaidBagHold({floor, floor + 4}, floor, 10));
    Check("no readable seat does not hold the pull", !RaidBagHold({}, floor, 10));
    Check("a seat under the floor never holds the pull past the hold wait",
          !RaidBagHold({0}, floor, RAID_HOLD_WAIT_SECONDS) &&
              RaidBagHold({0}, floor, RAID_HOLD_WAIT_SECONDS - 1));
}

void TheRepairFloorIsStrictAndConfigurable()
{
    Check("below the floor needs repair", RaidSeatNeedsRepair(69, 70));
    Check("at the floor does not need repair", !RaidSeatNeedsRepair(70, 70));
    Check("above the floor does not need repair", !RaidSeatNeedsRepair(100, 70));
    Check("zero floor disables this gate", !RaidSeatNeedsRepair(0, 0));
}

void OnlyMajordomoAndRagnarosPullsWaitForRepair()
{
    Check("Majordomo pull holds below-floor seats",
          RaidPullRepairDecision(8, true, 10, 300) == RaidPullRepairAction::Hold);
    Check("Ragnaros pull holds below-floor seats",
          RaidPullRepairDecision(9, true, 10, 300) == RaidPullRepairAction::Hold);
    Check("Majordomo resumes when all seats meet floor",
          RaidPullRepairDecision(8, false, 10, 300) == RaidPullRepairAction::Resume);
    Check("Ragnaros resumes at the time limit",
          RaidPullRepairDecision(9, true, 300, 300) == RaidPullRepairAction::TimedOut);
    Check("other boss pulls do not hold",
          RaidPullRepairDecision(7, true, 10, 300) == RaidPullRepairAction::Ignore);
    Check("first boss pull does not hold",
          RaidPullRepairDecision(0, true, 10, 300) == RaidPullRepairAction::Ignore);
}

// The run feeds each readable seat's lowest durability to the gate; this is
// the decision the pull acts on, including the timeout that must be logged as
// a timeout and not as every seat having repaired.
void ThePullHoldReadsEverySeat()
{
    std::vector<unsigned> const mixed = {100, 69, 90};
    std::vector<unsigned> const healthy = {100, 70, 90};
    Check("one seat under the floor holds Majordomo",
          RaidPullRepairForSeats(8, mixed, 70, 10, 300) == RaidPullRepairAction::Hold);
    Check("one seat under the floor holds Ragnaros",
          RaidPullRepairForSeats(9, mixed, 70, 10, 300) == RaidPullRepairAction::Hold);
    Check("seats at the floor resume the pull",
          RaidPullRepairForSeats(9, healthy, 70, 10, 300) == RaidPullRepairAction::Resume);
    Check("the time limit ends the hold as TimedOut",
          RaidPullRepairForSeats(9, mixed, 70, 300, 300) == RaidPullRepairAction::TimedOut);
    Check("a mid-raid boss never holds",
          RaidPullRepairForSeats(4, mixed, 70, 10, 300) == RaidPullRepairAction::Ignore);
    Check("no readable seats resume",
          RaidPullRepairForSeats(8, {}, 70, 10, 300) == RaidPullRepairAction::Resume);
}

// Each seat's step inside the hold, as the run's seat loop acts on it: a seat
// under the floor walks or repairs and holds the pull, is charged once, and is
// let go (not walked) once the hold has timed out.
void EachSeatInThePullHoldWalksRepairsOrWaits()
{
    Check("a seat at the floor is ready",
          RaidPullSeatRepairStep(70, 70, false, false, false) == RaidPullSeatStep::Ready);
    Check("a seat under the floor with no repairer walks",
          RaidPullSeatRepairStep(69, 70, false, false, false) == RaidPullSeatStep::Walk);
    Check("a seat under the floor at a repairer repairs",
          RaidPullSeatRepairStep(69, 70, false, false, true) == RaidPullSeatStep::Repair);
    Check("a seat already sent through repair is not charged again",
          RaidPullSeatRepairStep(69, 70, false, true, true) == RaidPullSeatStep::Attempted);
    Check("a timed-out hold stops walking the seat",
          RaidPullSeatRepairStep(69, 70, true, false, false) == RaidPullSeatStep::TimedOut);
    Check("a timed-out hold leaves a ready seat ready",
          RaidPullSeatRepairStep(90, 70, true, false, false) == RaidPullSeatStep::Ready);
}

bool Has(std::string const& text, char const* needle)
{
    return text.find(needle) != std::string::npos;
}

// The decisions above only matter if the raid run acts on them. This reads the
// run's pre-pull block in src/mod_overseer.cpp (run from the repo root) and
// checks it logs every pull, gates the hold on the decision, repairs through
// the ordinary verb, logs an unpaid seat, and pauses the brain only while held.
void ThePrePullHoldIsWiredIntoTheRun()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::stringstream text;
    text << in.rdbuf();
    std::string const source = text.str();
    if (source.empty())
    {
        std::printf("FAIL could not read src/mod_overseer.cpp (run from the repo root)\n");
        ++failures;
        return;
    }
    std::size_t const at = source.find("// Read the seats before every next encounter.");
    Check("the pre-pull block exists", at != std::string::npos);
    std::size_t const end = at == std::string::npos ? at : source.find("RaidClearStall(", at);
    std::string const body = end == std::string::npos ? "" : source.substr(at, end - at);
    Check("every pull logs the lowest durability line",
          Has(body, "overseer: raid run for family '{}': lowest durability {} {}%"));
    Check("a pull with no readable seat is logged, not skipped",
          Has(body, "cannot log pre-pull"));
    Check("the hold is gated on the boss decision",
          Has(body, "RaidPullRepairDecision(bossesDone, false, 0, 300) !=\n"
                    "                                  OverseerDecisions::RaidPullRepairAction::Ignore"));
    Check("the run delegates the hold to the prep gates module (#1840)",
          Has(body, "OverseerDecisions::RaidPrepGateKind::PrePull") &&
              Has(body, "StepPrepGates(run.prep, pull)"));
    Check("the brain change is the module's answer",
          Has(body, "bool const shouldPause = pullEffects.pauseBrain;"));
    Check("a seat at a repairer pays through the ordinary verb",
          Has(source, "answer = DoRepair(member, \"all\", status, evidence);"));
    Check("a seat that cannot pay is logged", Has(source, "could not repair '{}'"));

    // The pull's decisions live in the module: the hold reads every seat, each
    // seat steps through the seat decision, the clock is read once per poll,
    // and the brain pauses only while held and not timed out.
    std::ifstream moduleIn("src/overseer_raid_prep_gates.h");
    std::stringstream moduleText;
    moduleText << moduleIn.rdbuf();
    std::string const module = moduleText.str();
    std::size_t const pullAt = module.find("inline RaidPrepEffects StepPrePullGates(");
    Check("the module's pre-pull gate exists", pullAt != std::string::npos);
    std::string const pull = pullAt == std::string::npos ? "" : module.substr(pullAt);
    Check("the hold reads every seat", Has(pull, "RaidPullRepairForSeats("));
    Check("each seat steps through the seat decision", Has(pull, "RaidPullSeatRepairStep("));
    Check("the wall clock is read once per poll",
          Has(pull, "long const held = long(reading.now - state.prePullSince);"));
    Check("the end of the hold is logged as a timeout or as complete",
          Has(pull, "timed out after 300 seconds") &&
              Has(pull, "complete - every seat is at or above"));
    Check("the brain pauses only while held and not timed out",
          Has(pull, "effects.pullHoldTimedOut = holdTimedOut;") &&
              Has(pull, "bool const shouldPause = RaidPrepHoldsPull(effects);") &&
              Has(module, "return effects.hold && !effects.pullHoldTimedOut;"));
}

void CheckString(char const* what, std::string const& got, std::string const& want)
{
    if (got == want)
        return;
    ++failures;
    std::printf("FAIL %s: expected '%s', got '%s'\n", what, want.c_str(), got.c_str());
}

// The pre-pull consumable decision (#1460): a carried fire protection potion or
// flask is used when its aura is missing or under the floor, never in combat,
// never twice for one pull, and a seat with nothing listed never holds the pull.
void ASeatUsesItsCarriedConsumableBeforeThePull()
{
    long const floor = RAID_CONSUMABLE_MIN_REMAINING_SECONDS;
    unsigned const potion = 13457;
    unsigned const titans = 13510;
    unsigned const supreme = 13512;

    RaidConsumableSeatFacts none;
    RaidConsumableDecision d = RaidSeatConsumableStep(none, floor);
    Check("nothing carried is nothing to use", d.step == RaidConsumableStep::NothingToUse);
    Check("nothing to use does not hold the pull", !RaidConsumableHoldsPull(d.step));

    RaidConsumableSeatFacts missing;
    missing.carried[potion] = 2;
    d = RaidSeatConsumableStep(missing, floor);
    Check("a carried potion with no aura is used",
          d.step == RaidConsumableStep::Use && d.item && d.item->itemEntry == potion);
    Check("a use holds the pull", RaidConsumableHoldsPull(d.step));

    RaidConsumableSeatFacts fresh = missing;
    fresh.auraSecondsLeft[17543] = floor;
    d = RaidSeatConsumableStep(fresh, floor);
    Check("an aura at the floor is satisfied", d.step == RaidConsumableStep::Satisfied);
    Check("a satisfied seat does not hold the pull", !RaidConsumableHoldsPull(d.step));

    RaidConsumableSeatFacts low = missing;
    low.auraSecondsLeft[17543] = floor - 1;
    d = RaidSeatConsumableStep(low, floor);
    Check("an aura under the floor is used again",
          d.step == RaidConsumableStep::Use && d.item && d.item->itemEntry == potion);

    RaidConsumableSeatFacts fighting = missing;
    fighting.inCombat = true;
    d = RaidSeatConsumableStep(fighting, floor);
    Check("in combat nothing is used", d.step == RaidConsumableStep::Combat && !d.item);
    Check("in combat still holds the pull", RaidConsumableHoldsPull(d.step));

    RaidConsumableSeatFacts tried = missing;
    tried.tried.insert(potion);
    d = RaidSeatConsumableStep(tried, floor);
    Check("a tried item is not repeated", d.step == RaidConsumableStep::Satisfied);

    RaidConsumableSeatFacts empty;
    empty.carried[potion] = 0;
    d = RaidSeatConsumableStep(empty, floor);
    Check("a zero count is not carried", d.step == RaidConsumableStep::NothingToUse);

    RaidConsumableSeatFacts flasks;
    flasks.carried[titans] = 1;
    flasks.carried[supreme] = 1;
    flasks.auraSecondsLeft[17628] = 3600;
    d = RaidSeatConsumableStep(flasks, floor);
    Check("one flask aura covers every other flask", d.step == RaidConsumableStep::Satisfied);

    RaidConsumableSeatFacts elixir;
    elixir.carried[13452] = 1;
    elixir.auraSecondsLeft[17626] = 3600;
    d = RaidSeatConsumableStep(elixir, floor);
    Check("a live flask covers the elixirs", d.step == RaidConsumableStep::Satisfied);
    elixir.auraSecondsLeft.clear();
    d = RaidSeatConsumableStep(elixir, floor);
    Check("an elixir with no flask is used", d.step == RaidConsumableStep::Use);

    if (std::string(RaidPullBossName(8)) != "Majordomo Executus" ||
        std::string(RaidPullBossName(9)) != "Ragnaros" || *RaidPullBossName(3) != '\0')
        Check("the pull names its boss", false);
}

void TheConsumableUseIsWiredIntoThePullHold()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::stringstream text;
    text << in.rdbuf();
    std::string const source = text.str();
    std::size_t const at = source.find("// CONSUMABLES (#1460).");
    Check("the consumable pass exists", at != std::string::npos);
    std::size_t const end = at == std::string::npos ? at : source.find("RaidClearStall(", at);
    std::string const body = end == std::string::npos ? "" : source.substr(at, end - at);
    Check("a use is logged with the boss",
          Has(body, "overseer: raid run for family '{}': {} used {} before {}"));
    Check("a busy seat has not tried the item",
          Has(body, "run.prep.consumableTried[effect.name].insert(effect.itemEntry);"));
    // The decision, the hold, and the once-only line live in the module (#1840).
    std::ifstream moduleIn("src/overseer_raid_prep_gates.h");
    std::stringstream moduleText;
    moduleText << moduleIn.rdbuf();
    std::string const module = moduleText.str();
    Check("the pass reads the decision", Has(module, "RaidSeatConsumableStep("));
    Check("the pass holds the pull", Has(module, "consumableHold = true;"));
    Check("nothing to use is logged", Has(module, "has nothing to use"));
    Check("the hold includes the consumable pass", Has(module, "consumableHold;"));
    Check("the use goes through the core handler",
          source.find("session->HandleUseItemOpcode(raw);",
                      source.find("static char const* UseRaidConsumable")) != std::string::npos);
}

void CheckPhase(char const* what, RaidRunPhase got, RaidRunPhase want)
{
    CheckString(what, RaidRunPhaseName(got), RaidRunPhaseName(want));
}

// A streaming head, an ordered raid, formed, everyone in the world at the door.
RaidRunFacts Ready()
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.raidFormed = true;
    facts.addable = 0;
    facts.inWorld = 38;
    facts.assembled = 38;
    facts.othersAssembled = 37;
    facts.assembledTanks = 4;
    facts.assembledHealers = 10;
    facts.seatsTotal = 40;
    facts.headAssembled = true;
    return facts;
}

void TheMoltenCoreDoorIsTheWorldsOwnNumbers()
{
    RaidDoor const* door = RaidDoorFor("moltencore");
    Check("molten core has a door", door != nullptr);
    if (!door)
        return;
    Check("entered from Blackrock Mountain's own map", door->outsideMapId == 0);
    Check("through the window trigger", door->entryTriggerId == 3529);
    Check("onto the Molten Core map", door->insideMapId == 409);
    Check("and out by the exit trigger", door->exitTriggerId == 2890);
    Check("staged on the exit's landing", door->stageX == -7508.32f &&
                                              door->stageY == -1039.74f &&
                                              door->stageZ == 180.912f);
    Check("the access row's level", door->minLevel == 50);
    Check("no other spelling is a door", RaidDoorFor("molten-core") == nullptr);
    Check("nor a dungeon keyword", RaidDoorFor("blackrock-depths") == nullptr);
}

void OnlyAnExactRaidJobNamesADoor()
{
    CheckString("the ordered job", RaidKeywordForJob("raid:moltencore"), "moltencore");
    CheckString("a dungeon job is not a raid", RaidKeywordForJob("dungeon:ragefire"), "");
    CheckString("a raid with no door", RaidKeywordForJob("raid:onyxia"), "");
    CheckString("the bare prefix", RaidKeywordForJob("raid:"), "");
    CheckString("quest", RaidKeywordForJob("quest"), "");
    CheckString("raid prep is a job mode, not a raid", RaidKeywordForJob("raid prep"), "");
}

void NoOrderIsIdleAndAnEndedOrderReleases()
{
    RaidRunFacts facts = Ready();
    facts.ordered = false;
    RaidRunStep const idle = StepRaidRun(RaidRunPhase::Idle, facts);
    CheckPhase("no order stays idle", idle.phase, RaidRunPhase::Idle);
    Check("and releases nothing it never held", !idle.release);
    Check("and forms nothing", !idle.form && !idle.aimStaging && !idle.knockMembers);

    RaidRunStep const ended = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("an ended order goes idle", ended.phase, RaidRunPhase::Idle);
    Check("and releases what it held", ended.release);
}

void AHeadWithoutAClientHoldsTheRunWhereItIs()
{
    RaidRunFacts facts = Ready();
    facts.headStreaming = false;
    RaidRunStep const idle = StepRaidRun(RaidRunPhase::Idle, facts);
    CheckPhase("an order with no streaming head does not start", idle.phase,
               RaidRunPhase::Idle);
    Check("and forms nothing", !idle.form);

    RaidRunStep const held = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("a run in progress holds its phase", held.phase, RaidRunPhase::Assemble);
    Check("and walks nobody", !held.aimStaging && !held.aimDoor && !held.knockMembers &&
                                  !held.knockHead);
}

void AnOrderFormsFirstAndKeepsFormingWhileSeatsCanJoin()
{
    RaidRunFacts facts = Ready();
    facts.raidFormed = false;
    RaidRunStep const start = StepRaidRun(RaidRunPhase::Idle, facts);
    CheckPhase("an order starts in FORM", start.phase, RaidRunPhase::Form);
    Check("and forms", start.form);

    RaidRunStep const notYet = StepRaidRun(RaidRunPhase::Form, facts);
    CheckPhase("not a raid yet stays in FORM", notYet.phase, RaidRunPhase::Form);

    facts.raidFormed = true;
    facts.addable = 3;
    RaidRunStep const more = StepRaidRun(RaidRunPhase::Form, facts);
    CheckPhase("seats still addable stay in FORM", more.phase, RaidRunPhase::Form);
    Check("and keep inviting", more.form);

    facts.heldSeconds = RAID_FORM_WAIT_SECONDS;
    RaidRunStep const stuck = StepRaidRun(RaidRunPhase::Form, facts);
    CheckPhase("a seat that will not join does not hold the raid in FORM for ever",
               stuck.phase, RaidRunPhase::Assemble);
    Check("but is still asked while the head walks", stuck.form && stuck.aimStaging);

    facts.heldSeconds = 0;
    facts.addable = 0;
    RaidRunStep const done = StepRaidRun(RaidRunPhase::Form, facts);
    CheckPhase("formed with everyone addable moves to ASSEMBLE", done.phase,
               RaidRunPhase::Assemble);
    Check("and walks the head to the door", done.aimStaging);
    Check("and invites nobody more", !done.form);
    Check("and knocks nobody yet", !done.knockMembers && !done.knockHead);
}

void AFormedRaidUnderTheQuorumHoldsInFormAndSaysSo()
{
    RaidRunFacts facts = Ready();
    facts.raidFormed = true;
    facts.addable = 0;
    facts.inWorld = 31;
    facts.heldSeconds = 0;
    RaidRunStep const held = StepRaidRun(RaidRunPhase::Form, facts);
    CheckPhase("31 seats in the world hold in FORM", held.phase, RaidRunPhase::Form);
    Check("and walk nobody to the door", !held.aimStaging && !held.aimSeats);
    Check("and say why", !held.shortfall.empty());

    facts.heldSeconds = RAID_FORM_WAIT_SECONDS;
    CheckPhase("after the wait the raid goes on, as before",
               StepRaidRun(RaidRunPhase::Form, facts).phase, RaidRunPhase::Assemble);

    facts.heldSeconds = 0;
    facts.inWorld = 36;
    CheckPhase("a raid at the floor does not hold",
               StepRaidRun(RaidRunPhase::Form, facts).phase, RaidRunPhase::Assemble);
}

void AssembleWaitsForTheRaidThenForNobodyForever()
{
    RaidRunFacts facts = Ready();
    facts.assembled = 20;
    facts.heldSeconds = 60;
    RaidRunStep const waiting = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("half the raid at the door waits", waiting.phase, RaidRunPhase::Assemble);
    Check("with the head held where it stands, not walked again",
          !waiting.aimStaging && waiting.headHolds);

    facts.headAssembled = false;
    facts.assembled = 38;
    RaidRunStep const walking = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("the raid without its head does not enter", walking.phase,
               RaidRunPhase::Assemble);

    facts.headAssembled = true;
    RaidRunStep const all = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("everyone at the door enters", all.phase, RaidRunPhase::Enter);
    Check("the head walks onto the door", all.aimDoor);
    Check("and the members are knocked", all.knockMembers);
    Check("but not the head, on the first poll", !all.knockHead);

    facts.assembled = 36;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    RaidRunStep const late = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("after the wait, the raid goes with who is there", late.phase,
               RaidRunPhase::Enter);

    facts.raidFormed = false;
    RaidRunStep const broken = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("a group that stopped being a raid goes back to FORM", broken.phase,
               RaidRunPhase::Form);

    facts.raidFormed = true;
    facts.addable = 2;
    facts.assembled = 20;
    facts.heldSeconds = 60;
    RaidRunStep const latecomers = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("a seat that logged in during ASSEMBLE is still invited", latecomers.form);
}

void AHeadThatNeverReachesStagingLeavesAssembleWithoutEndingTheOrder()
{
    RaidRunFacts facts = Ready();
    facts.headAssembled = false;
    facts.assembled = 37;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS - 1;
    RaidRunStep const walking = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("the head still has the ordinary approach window", walking.phase,
               RaidRunPhase::Assemble);
    Check("the approach is still aimed at staging", walking.aimStaging);

    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    RaidRunStep const timedOut = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("the missed approach enters the recovery phase", timedOut.phase,
               RaidRunPhase::Restage);
    Check("a head missing the staging deadline leaves ASSEMBLE without ending the order",
          timedOut.phase != RaidRunPhase::Assemble && timedOut.phase != RaidRunPhase::Idle &&
              !timedOut.release && !timedOut.quorumEnds);
    Check("only the failed head travel aim is retired", timedOut.releaseHeadAim);
    Check("the failed approach stops walking the head and seats",
          !timedOut.aimStaging && !timedOut.aimSeats);
    Check("the recovery reason names the missing head and staging point",
          std::string(timedOut.why).find("head") != std::string::npos &&
              std::string(timedOut.why).find("staging") != std::string::npos);

    facts.awayOnOtherMap = 1;
    facts.heldSeconds = RaidAssembleWaitSeconds(1) - 1;
    CheckPhase("an overseas seat extends the head approach window",
               StepRaidRun(RaidRunPhase::Assemble, facts).phase,
               RaidRunPhase::Assemble);
    facts.heldSeconds = RaidAssembleWaitSeconds(1);
    CheckPhase("the extended deadline is still bounded",
               StepRaidRun(RaidRunPhase::Assemble, facts).phase,
               RaidRunPhase::Restage);

    facts.awayOnOtherMap = 0;
    facts.headApproachFailures = 1; // the adapter counted the first deadline
    facts.heldSeconds = OverseerDecisions::RAID_HEAD_RESTAGE_WAIT_SECONDS - 1;
    RaidRunStep const resting = StepRaidRun(RaidRunPhase::Restage, facts);
    CheckPhase("restaging waits before retrying the failed route", resting.phase,
               RaidRunPhase::Restage);
    Check("the quiet recovery has no repeated aim or raid release",
          !resting.aimStaging && !resting.aimSeats && !resting.releaseHeadAim &&
              !resting.release);
    Check("the raid does not own its party while it rests",
          !OverseerDecisions::RaidRunOwnsTheParty(RaidRunPhase::Restage));
    CheckString("the timeline names the recovery phase",
                OverseerDecisions::RaidRunPhaseName(RaidRunPhase::Restage), "RESTAGE");

    facts.heldSeconds = OverseerDecisions::RAID_HEAD_RESTAGE_WAIT_SECONDS;
    RaidRunStep const retry = StepRaidRun(RaidRunPhase::Restage, facts);
    CheckPhase("the retry returns to assembly after the recovery wait", retry.phase,
               RaidRunPhase::Assemble);
    Check("the same raid begins a fresh head and seat approach",
          retry.aimStaging && retry.aimSeats && !retry.release);

    facts.headApproachFailures =
        OverseerDecisions::RAID_HEAD_APPROACH_MAX_FAILURES - 1;
    facts.now = 86340; // 23:59 UTC: the capped retry is named on the next day
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    RaidRunStep const lastMiss = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("the last missed approach still leaves ASSEMBLE", lastMiss.phase,
               RaidRunPhase::Restage);
    Check("the last miss keeps the order and lineup without another aim",
          !lastMiss.release && !lastMiss.aimStaging && !lastMiss.aimSeats);
    CheckString("the budget's last miss names the cap and the next retry",
                lastMiss.why,
                "the head missed staging on all 3 walks the cap allows; the raid "
                "order and lineup stand and the door walk retries after a two-hour rest");

    facts.headApproachFailures =
        OverseerDecisions::RAID_HEAD_APPROACH_MAX_FAILURES;
    facts.now = 86640; // entered RESTAGE when the budget was spent at 86340
    facts.heldSeconds = 5 * 60;
    RaidRunStep const held = StepRaidRun(RaidRunPhase::Restage, facts);
    CheckPhase("the capped hold still rests before it retries", held.phase,
               RaidRunPhase::Restage);
    Check("the capped hold keeps the order and raid without another aim",
          !held.release && !held.releaseHeadAim && !held.aimStaging &&
              !held.aimSeats);
    CheckString("the capped hold says the entry poll's words, so the log says it once",
                held.why, std::string(lastMiss.why));

    facts.now = 93540;
    facts.heldSeconds = OverseerDecisions::RAID_HEAD_RESTAGE_CAP_WAIT_SECONDS;
    RaidRunStep const cappedRetry = StepRaidRun(RaidRunPhase::Restage, facts);
    CheckPhase("the capped rest ends and the door walk retries", cappedRetry.phase,
               RaidRunPhase::Assemble);
    Check("the capped retry walks the same raid and keeps the order",
          cappedRetry.aimStaging && cappedRetry.aimSeats && !cappedRetry.release &&
              !cappedRetry.releaseHeadAim && !cappedRetry.quorumEnds);

    facts.now = 129540;
    facts.heldSeconds = 12 * 60 * 60; // hours past the capped rest
    RaidRunStep const retried = StepRaidRun(RaidRunPhase::Restage, facts);
    CheckPhase("a bad route still retries on a longer rest after its retry budget",
               retried.phase, RaidRunPhase::Assemble);
    Check("the retry after the long rest aims the same walk with the order kept",
          retried.aimStaging && retried.aimSeats && !retried.release &&
              !retried.releaseHeadAim);

    facts.headAssembled = true;
    facts.assembled = facts.inWorld;
    facts.heldSeconds = 12 * 60 * 60;
    CheckPhase("a head manually reaching staging resumes the capped raid",
               StepRaidRun(RaidRunPhase::Restage, facts).phase,
               RaidRunPhase::Assemble);
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS - 1;
    RaidRunStep const arrived = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("a head arriving before the deadline enters normally", arrived.phase,
               RaidRunPhase::Enter);
    Check("the ordinary entry knocks members and keeps the raid", arrived.knockMembers &&
          !arrived.release && !arrived.releaseHeadAim);
}

// #1703: a head already at the staging point is not re-claimed every poll.
void AHeadAtTheStagingPointIsNotWalkedAgain()
{
    RaidRunFacts facts = Ready();
    facts.inWorld = 40;
    facts.assembled = 6;
    facts.headAssembled = true;
    facts.heldSeconds = 60;
    bool claimed = false;
    bool holds = true;
    for (int poll = 0; poll < 100; ++poll)
    {
        facts.heldSeconds = 60 + poll * 5;
        RaidRunStep const step = StepRaidRun(RaidRunPhase::Assemble, facts);
        claimed = claimed || step.aimStaging;
        holds = holds && step.headHolds && step.phase == RaidRunPhase::Assemble;
    }
    Check("a head inside the radius is never claimed over 100 polls", !claimed);
    Check("and the run says it holds for seats on each", holds);

    facts.headAssembled = false;
    facts.heldSeconds = 60;
    RaidRunStep const away = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("a head outside the radius is walked to the staging point",
          away.aimStaging && !away.headHolds);
    facts.headAssembled = true;
    Check("and once arrived it is not claimed again",
          !StepRaidRun(RaidRunPhase::Assemble, facts).aimStaging);
    facts.headAssembled = false;
    Check("and when it leaves the radius the aim is claimed again",
          StepRaidRun(RaidRunPhase::Assemble, facts).aimStaging);

    facts.headAssembled = true;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    RaidRunStep const late = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("short of the quorum after the wait it still holds, unclaimed",
          !late.aimStaging && late.headHolds);
}

void TheHeadWaitLogNamesTheQuorumAndResetsAfterEachWait()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::regex const oncePerWait(
        R"(if\s*\(\s*step\.headHolds\s*\)\s*\{\s*if\s*\(\s*!\s*run\.headHoldSaid\s*\)\s*)"
        R"(LOG_INFO\s*\(([^;]*)\)\s*;\s*run\.headHoldSaid\s*=\s*true\s*;\s*\}\s*)"
        R"(else\s*run\.headHoldSaid\s*=\s*false\s*;)");
    std::size_t const start = text.find("if (step.headHolds)");
    std::smatch notice;
    bool const loggedOnce = start != std::string::npos &&
        std::regex_search(text.cbegin() + start, text.cend(), notice, oncePerWait,
                          std::regex_constants::match_continuous);
    Check("the wait log is guarded and the guard resets when the head stops holding", loggedOnce);

    std::string const message = loggedOnce ? notice[1].str() : "";
    std::regex const quorumFloors(R"(facts\.quorumSeats\s*,\s*facts\.quorumTanks\s*,\s*facts\.quorumHealers)");
    Check("the first wait log names the configured seat, tank, and healer floors",
          message.find("and is waiting for seats:") != std::string::npos &&
              message.find("{} seats, {} tanks, {} healers required") != std::string::npos &&
              std::regex_search(message, quorumFloors));
}

void FarHeldSeatsDoNotKeepAnOtherwiseAssembledRaidWaiting()
{
    RaidRunFacts facts = Ready();
    facts.inWorld = 40;
    facts.assembled = 36;
    facts.heldTooFar = 4;
    facts.heldSeconds = RAID_STONE_SUMMON_AFTER_SECONDS;
    RaidRunStep const enter = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("the quorum enters when every missing seat is far-held", enter.phase,
               RaidRunPhase::Enter);
    Check("the assembled raid uses the usual entry path", enter.aimDoor && enter.knockMembers);

    facts.heldTooFar = 3;
    CheckPhase("a seat whose walk is still possible keeps its assembly window",
               StepRaidRun(RaidRunPhase::Assemble, facts).phase, RaidRunPhase::Assemble);

    facts.heldTooFar = 4;
    facts.assembledHealers = 7;
    RaidRunStep const waiting = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("a held healer cannot satisfy the floor", waiting.phase, RaidRunPhase::Assemble);
    Check("the ordinary wait can still summon a held seat", waiting.summonStragglers);

    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    RaidRunStep const ended = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("only far-held seats are missing at the deadline", ended.phase, RaidRunPhase::Idle);
    Check("the attempt ends for want of a quorum", ended.release && ended.quorumEnds);
    CheckString("the shortfall still names the missing duty", ended.shortfall.c_str(),
                "36 of 40, short 1 healers");

    facts.stoneSummonPending = true;
    CheckPhase("an in-flight summon keeps its chance to arrive",
               StepRaidRun(RaidRunPhase::Assemble, facts).phase, RaidRunPhase::Assemble);
    facts.stoneSummonPending = false;
    facts.addable = 1;
    RaidRunStep const addable = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("an addable seat still gets its invitation",
          addable.phase == RaidRunPhase::Assemble && addable.form);
}

void TheRaidEntersOnlyWithAQuorumAtTheDoor()
{
    RaidRunFacts facts = Ready();
    facts.inWorld = 12;
    facts.assembled = 12;
    facts.othersAssembled = 11;
    facts.assembledTanks = 2;
    facts.assembledHealers = 3;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    RaidRunStep const few = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("12 at the door after the wait stays ASSEMBLE", few.phase,
               RaidRunPhase::Assemble);
    Check("and holds the head where it stands", !few.aimStaging && few.headHolds);
    Check("and does not knock anybody through", !few.knockMembers);
    CheckString("and names the shortfall by duty", few.shortfall.c_str(),
                "12 of 40, short 24 seats, 1 tanks, 5 healers");
    Check("everyone in the world there is still not a quorum", !OverseerDecisions::RaidQuorumMet(facts));

    facts = Ready();
    facts.inWorld = 38;
    facts.assembled = 38;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    RaidRunStep const quorum = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("38 with 4 tanks and 10 healers enters", quorum.phase, RaidRunPhase::Enter);
    Check("with no shortfall to log", quorum.shortfall.empty());

    facts.assembledTanks = 1;
    RaidRunStep const noTanks = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("38 with one tank stays ASSEMBLE", noTanks.phase, RaidRunPhase::Assemble);
    CheckString("and the shortfall is the tanks", noTanks.shortfall.c_str(),
                "38 of 40, short 2 tanks");

    facts = Ready();
    facts.assembledHealers = 7;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    CheckPhase("one healer under the floor stays ASSEMBLE",
               StepRaidRun(RaidRunPhase::Assemble, facts).phase, RaidRunPhase::Assemble);

    facts = Ready();
    facts.assembled = 35;
    facts.inWorld = 35;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    CheckPhase("35 of 40 is one under the floor", StepRaidRun(RaidRunPhase::Assemble, facts).phase,
               RaidRunPhase::Assemble);
    facts.assembled = 36;
    facts.inWorld = 36;
    CheckPhase("36 of 40 is the floor", StepRaidRun(RaidRunPhase::Assemble, facts).phase,
               RaidRunPhase::Enter);

    facts.assembled = 20;
    facts.inWorld = 38;
    facts.heldSeconds = 60;
    CheckPhase("before the wait ends a short raid waits quietly",
               StepRaidRun(RaidRunPhase::Assemble, facts).phase, RaidRunPhase::Assemble);
    Check("with nothing to log yet", StepRaidRun(RaidRunPhase::Assemble, facts).shortfall.empty());

    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS + OverseerDecisions::RAID_QUORUM_EXTRA_WAIT_SECONDS - 1;
    CheckPhase("inside the second wait it still holds",
               StepRaidRun(RaidRunPhase::Assemble, facts).phase, RaidRunPhase::Assemble);
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS + OverseerDecisions::RAID_QUORUM_EXTRA_WAIT_SECONDS;
    RaidRunStep const ended = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("after the second wait the run is Idle", ended.phase, RaidRunPhase::Idle);
    Check("the raid is released", ended.release);
    Check("and the quorum is the named reason", ended.quorumEnds);

    RaidRunFacts after = Ready();
    after.quorumEnded = true;
    RaidRunStep const idle = StepRaidRun(RaidRunPhase::Idle, after);
    CheckPhase("an order ended for want of a quorum does not re-form", idle.phase,
               RaidRunPhase::Idle);
    Check("and forms nothing", !idle.form);
}

// -- a raid smaller than forty (#1950) ----------------------------------------

using RolesByName = std::map<std::string, std::string>;

// The dev realm's setting, and the Upper Spire order as `overseer_raid_seat`
// held it on 2026-12-21: ten seats, one tank, two healers. Only the family's five
// have a roster row, so Bonk, a guild healer, has no reading of his own.
OverseerDecisions::RaidQuorum RealmQuorum()
{
    OverseerDecisions::RaidQuorum quorum;
    quorum.seats = 30;
    quorum.tanks = 3;
    quorum.healers = 8;
    return quorum;
}

RolesByName UpperSpireOrder()
{
    return {{"Bork", "dps"},  {"Grog", "dps"},    {"Grug", "tank"},  {"Og", "dps"},
            {"Ugga", "healer"}, {"Bonk", "healer"}, {"Booga", "dps"},  {"Brakk", "dps"},
            {"Bromli", "dps"}, {"Chukk", "dps"}};
}

RolesByName Order(unsigned tanks, unsigned healers, unsigned dps)
{
    RolesByName roles;
    for (unsigned i = 0; i < tanks; ++i)
        roles["Tank" + std::to_string(i)] = "tank";
    for (unsigned i = 0; i < healers; ++i)
        roles["Healer" + std::to_string(i)] = "healer";
    for (unsigned i = 0; i < dps; ++i)
        roles["Dps" + std::to_string(i)] = "dps";
    return roles;
}

// One poll of an order with every seat at the door but `missing`, the duties
// counted as the adapter counts them. All ten are in the world.
RaidRunFacts AtTheUpperSpireDoor(std::string const& missing)
{
    using OverseerDecisions::GearRole;
    std::map<std::string, GearRole> const roster = {{"Grug", GearRole::Tank},
                                                    {"Ugga", GearRole::Healer},
                                                    {"Bork", GearRole::Melee},
                                                    {"Grog", GearRole::Melee},
                                                    {"Og", GearRole::Caster}};
    RolesByName const order = UpperSpireOrder();
    RaidRunFacts facts = Ready();
    facts.seatsTotal = unsigned(order.size());
    facts.inWorld = unsigned(order.size());
    facts.assembled = 0;
    facts.assembledTanks = 0;
    facts.assembledHealers = 0;
    for (auto const& [name, role] : order)
    {
        if (name == missing)
            continue;
        auto const known = roster.find(name);
        GearRole const duty = OverseerDecisions::RaidDutyAtDoor(
            role, known == roster.end() ? GearRole::Unknown : known->second);
        ++facts.assembled;
        facts.assembledTanks += duty == GearRole::Tank ? 1 : 0;
        facts.assembledHealers += duty == GearRole::Healer ? 1 : 0;
    }
    facts.othersAssembled = facts.assembled - 1;
    OverseerDecisions::RaidQuorum const quorum =
        OverseerDecisions::RaidQuorumForOrder(RealmQuorum(), RaidDoorFor("ubrs"), order);
    facts.quorumSeats = quorum.seats;
    facts.quorumTanks = quorum.tanks;
    facts.quorumHealers = quorum.healers;
    return facts;
}

void ATenSeatRaidEntersWithItsOwnSeats()
{
    RaidRunFacts facts = AtTheUpperSpireDoor("");
    facts.heldSeconds = 60;
    CheckPhase("ten of ten at the Upper Spire's door enter",
               StepRaidRun(RaidRunPhase::Assemble, facts).phase, RaidRunPhase::Enter);
    Check("the guild healer is counted with the family's", facts.assembledHealers == 2);

    facts.heldSeconds = 0;
    CheckPhase("ten in the world leave FORM for the door",
               StepRaidRun(RaidRunPhase::Form, facts).phase, RaidRunPhase::Assemble);
    facts.inWorld = 9;
    CheckPhase("nine in the world hold in FORM first",
               StepRaidRun(RaidRunPhase::Form, facts).phase, RaidRunPhase::Form);

    facts = AtTheUpperSpireDoor("Booga");
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    RaidRunStep step = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("nine of ten hold at the door", step.phase, RaidRunPhase::Assemble);
    CheckString("and the log names the one seat", step.shortfall.c_str(),
                "9 of 10, short 1 seats");

    facts = AtTheUpperSpireDoor("Bonk");
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    step = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("without its second healer it holds", step.phase, RaidRunPhase::Assemble);
    CheckString("and the log names the healer", step.shortfall.c_str(),
                "9 of 10, short 1 seats, 1 healers");
}

void CheckQuorum(char const* what, OverseerDecisions::RaidQuorum const& got, unsigned seats,
                 unsigned tanks, unsigned healers)
{
    Check(what, got.seats == seats && got.tanks == tanks && got.healers == healers);
}

void AFortySeatRaidKeepsTheConfiguredQuorum()
{
    using OverseerDecisions::RaidQuorumForOrder;
    RaidDoor const* const core = RaidDoorFor("moltencore");
    // The two orders of 2026-12-05: 31 and 36 seats.
    CheckQuorum("a 31-seat Molten Core order asks 30, 3 and 8",
                RaidQuorumForOrder(RealmQuorum(), core, Order(6, 11, 14)), 30, 3, 8);
    CheckQuorum("a 36-seat one asks the same",
                RaidQuorumForOrder(RealmQuorum(), core, Order(8, 9, 19)), 30, 3, 8);
    CheckQuorum("the module's own 36 is not cut to a 31-seat order",
                RaidQuorumForOrder(OverseerDecisions::RaidQuorum(), core, Order(6, 11, 14)), 36, 3,
                8);
    CheckQuorum("a short Molten Core lineup is not a smaller raid",
                RaidQuorumForOrder(RealmQuorum(), core, Order(1, 2, 7)), 30, 3, 8);
}

void AnOrderIsNeverReadyWithNobodyThere()
{
    using OverseerDecisions::RaidQuorumForOrder;
    RaidDoor const* const spire = RaidDoorFor("ubrs");
    CheckQuorum("an order with no seats read keeps the configured quorum",
                RaidQuorumForOrder(RealmQuorum(), spire, {}), 30, 3, 8);
    CheckQuorum("so does a keyword with no door",
                RaidQuorumForOrder(RealmQuorum(), nullptr, UpperSpireOrder()), 30, 3, 8);

    OverseerDecisions::RaidQuorum const dpsOnly =
        RaidQuorumForOrder(RealmQuorum(), spire, Order(0, 0, 10));
    CheckQuorum("an order that names no tank and no healer still asks for one of each", dpsOnly,
                10, 1, 1);
    RaidRunFacts facts = Ready();
    facts.seatsTotal = 10;
    facts.inWorld = 10;
    facts.assembled = 10;
    facts.assembledTanks = 0;
    facts.assembledHealers = 0;
    facts.quorumSeats = dpsOnly.seats;
    facts.quorumTanks = dpsOnly.tanks;
    facts.quorumHealers = dpsOnly.healers;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    RaidRunStep const held = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("ten damage dealers hold at the door", held.phase, RaidRunPhase::Assemble);
    CheckString("and the log says which duties nobody does", held.shortfall.c_str(),
                "10 of 10, short 1 tanks, 1 healers");

    OverseerDecisions::RaidQuorum off = RealmQuorum();
    off.tanks = 0;
    off.healers = 0;
    CheckQuorum("a floor configured off stays off",
                RaidQuorumForOrder(off, spire, UpperSpireOrder()), 10, 0, 0);
}

void TheOrdersJobIsWhatAMemberCountsAs()
{
    using OverseerDecisions::GearRole;
    using OverseerDecisions::RaidDutyAtDoor;
    Check("a guild healer with no roster reading heals",
          RaidDutyAtDoor("healer", GearRole::Unknown) == GearRole::Healer);
    Check("a guild tank with no roster reading tanks",
          RaidDutyAtDoor("tank", GearRole::Unknown) == GearRole::Tank);
    Check("the order's job is taken over the roster's spec",
          RaidDutyAtDoor("tank", GearRole::Melee) == GearRole::Tank);
    Check("a damage seat keeps the roster's reading",
          RaidDutyAtDoor("dps", GearRole::Tank) == GearRole::Tank);
    Check("and so does a member with no seat",
          RaidDutyAtDoor("", GearRole::Healer) == GearRole::Healer);
}

void TheAdapterCutsTheQuorumToTheOrder()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::size_t const setting = text.find("\"Overseer.Raid.QuorumHealers\"");
    std::size_t const cut = text.find("RaidQuorumForOrder(", setting);
    std::size_t const duty = text.find("RaidDutyAtDoor(", setting);
    std::size_t const step = text.find("OverseerDecisions::StepRaidRun(run.phase, facts)", setting);
    Check("the poll cuts the configured quorum to the order before it steps",
          setting != std::string::npos && cut < step && step != std::string::npos);
    Check("and counts each member by its seat's job", duty < step && step != std::string::npos);
    Check("the seats are read with their role",
          text.find("SELECT name, subgroup, role FROM overseer_raid_seat") != std::string::npos);
}

void TheHeadCrossesLast()
{
    RaidRunFacts facts = Ready();
    facts.assembled = 12;   // the head and eleven still outside
    facts.othersAssembled = 11;
    facts.inside = 23;
    facts.heldSeconds = 30;
    RaidRunStep const waiting = StepRaidRun(RaidRunPhase::Enter, facts);
    CheckPhase("members still outside keep ENTER", waiting.phase, RaidRunPhase::Enter);
    Check("members are knocked", waiting.knockMembers);
    Check("the head waits for them", !waiting.knockHead);

    facts.assembled = 1;   // only the head
    facts.othersAssembled = 0;
    facts.inside = 34;
    RaidRunStep const last = StepRaidRun(RaidRunPhase::Enter, facts);
    Check("the head crosses once he is the last one out", last.knockHead);

    // THE HEAD NOT COUNTED AT THE DOOR (out of the world, or walked off) is not
    // subtracted from the others: one member still outside keeps him waiting.
    facts.assembled = 1;
    facts.othersAssembled = 1;
    facts.headAssembled = false;
    RaidRunStep const notHim = StepRaidRun(RaidRunPhase::Enter, facts);
    Check("a member still outside is not mistaken for the head", !notHim.knockHead);
    facts.headAssembled = true;

    facts.assembled = 12;
    facts.othersAssembled = 11;
    facts.heldSeconds = RAID_ENTER_WAIT_SECONDS;
    RaidRunStep const waited = StepRaidRun(RaidRunPhase::Enter, facts);
    Check("and after the wait at the door, whatever is left", waited.knockHead);

    std::vector<std::string> const order =
        RaidKnockOrder({"Grug", "Annian", "Selie"}, "Grug", true);
    Check("three knocked", order.size() == 3);
    if (order.size() == 3)
    {
        CheckString("members first", order[0], "Annian");
        CheckString("in the order they stand", order[1], "Selie");
        CheckString("the head last", order[2], "Grug");
    }
    std::vector<std::string> const held =
        RaidKnockOrder({"Grug", "Annian"}, "Grug", false);
    Check("a head who may not cross is not knocked", held.size() == 1 && held[0] == "Annian");
    std::vector<std::string> const away = RaidKnockOrder({"Annian"}, "Grug", true);
    Check("a head not in the door is not knocked", away.size() == 1 && away[0] == "Annian");
}

void InsideHoldsAndLetsStragglersThrough()
{
    RaidRunFacts facts = Ready();
    facts.headInside = true;
    facts.headAlive = true;
    facts.headAssembled = false;
    RaidRunStep const inside = StepRaidRun(RaidRunPhase::Enter, facts);
    CheckPhase("the head inside is HOLD", inside.phase, RaidRunPhase::Hold);
    Check("stragglers at the door are still knocked", inside.knockMembers);
    Check("nothing walks the head anywhere", !inside.aimDoor && !inside.aimStaging);
    Check("and nothing forms", !inside.form);
    Check("and the brain is not armed on arrival", !inside.armClear);
}

// A raid member in the world, alive, movable, nowhere near the door.
RaidStoneSeat Seat(char const* name, unsigned level)
{
    RaidStoneSeat seat;
    seat.name = name;
    seat.inWorld = true;
    seat.alive = true;
    seat.summonable = true;
    seat.level = level;
    return seat;
}

RaidStoneSeat AtStone(char const* name, unsigned level, int stone)
{
    RaidStoneSeat seat = Seat(name, level);
    seat.atStone = stone;
    return seat;
}

// Two stones with different minimum levels: the choice logic is level-driven,
// so the fixture keeps a high and a low floor whatever the real stones read.
std::vector<RaidStone> Stones()
{
    RaidStone high;
    high.entry = 179587;
    high.minLevel = 55;
    RaidStone low;
    low.entry = 179586;
    low.minLevel = 48;
    return {high, low};
}

void TheDoorNamesTheMountainsTwoStones()
{
    RaidDoor const* door = RaidDoorFor("moltencore");
    if (!door)
        return;
    // 179586 and 179587 have templates but no spawn in the world's data; the
    // spawned pair is 179584 (Blackrock Depths) and 179585 (Blackrock Spire).
    Check("the spawned depths stone", door->meetingStones[0] == 179584);
    Check("the spawned spire stone", door->meetingStones[1] == 179585);
    Check("never the unspawned level 55 stone",
          door->meetingStones[0] != 179587 && door->meetingStones[1] != 179587);
    Check("never the unspawned level 48 stone",
          door->meetingStones[0] != 179586 && door->meetingStones[1] != 179586);
    CheckString("named for the log", door->stonesName, "Blackrock Mountain");
}

void StragglersAreSummonedOnlyAfterTheWalk()
{
    RaidRunFacts facts = Ready();
    facts.assembled = 30;
    facts.heldSeconds = RAID_STONE_SUMMON_AFTER_SECONDS - 1;
    RaidRunStep const walking = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("still assembling", walking.phase, RaidRunPhase::Assemble);
    Check("nobody is summoned while the raid is still walking in", !walking.summonStragglers);

    facts.heldSeconds = RAID_STONE_SUMMON_AFTER_SECONDS;
    RaidRunStep const late = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("after the walk it still assembles", late.phase, RaidRunPhase::Assemble);
    Check("and the stragglers are summoned", late.summonStragglers);

    facts.headAssembled = false;
    RaidRunStep const headAway = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("not while the head is still walking to the door", !headAway.summonStragglers);
    facts.headAssembled = true;

    facts.assembled = facts.inWorld;
    RaidRunStep const all = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("everyone there enters", all.phase, RaidRunPhase::Enter);
    Check("and nobody is summoned at ENTER", !all.summonStragglers);
}

void EveryRaiderIsWalkedToTheDoorAndTheWaitScalesWithTheFarthest()
{
    RaidRunFacts facts = Ready();
    facts.assembled = 20;
    facts.heldSeconds = 60;
    RaidRunStep const waiting = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("ASSEMBLE walks every raider, not only the head", waiting.aimSeats);

    facts.heldSeconds = 0;
    facts.raidFormed = true;
    facts.addable = 0;
    RaidRunStep const form = StepRaidRun(RaidRunPhase::Form, facts);
    CheckPhase("a formed raid assembles", form.phase, RaidRunPhase::Assemble);
    Check("and the raiders are walked from the first poll", form.aimSeats);

    facts.assembled = facts.inWorld;
    RaidRunStep const enter = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("everyone there enters", enter.phase, RaidRunPhase::Enter);
    Check("and nobody is walked to a door the raid has gone through", !enter.aimSeats);

    Check("the wait is the base wait with nobody abroad",
          RaidAssembleWaitSeconds(0) == RAID_ASSEMBLE_WAIT_SECONDS);
    Check("and longer with a raider still on another continent",
          RaidAssembleWaitSeconds(3) ==
              RAID_ASSEMBLE_WAIT_SECONDS + RAID_ASSEMBLE_CROSSING_EXTRA_SECONDS);

    facts.assembled = 36;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;
    facts.awayOnOtherMap = 5;
    RaidRunStep const abroad = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("the base wait does not end it while a raider crosses", abroad.phase,
               RaidRunPhase::Assemble);
    facts.heldSeconds = RaidAssembleWaitSeconds(5);
    RaidRunStep const gone = StepRaidRun(RaidRunPhase::Assemble, facts);
    CheckPhase("the scaled wait does", gone.phase, RaidRunPhase::Enter);
}

void AStragglerIsSummonedByASeatAtTheStone()
{
    RaidStoneSeat head = AtStone("Grug", 60, 0);
    head.head = true;
    RaidStoneSeat atDoor = Seat("Annian", 60);
    atDoor.assembled = true;
    std::vector<RaidStoneSeat> seats{head, atDoor, Seat("Selie", 60),
                                     AtStone("Bork", 60, 0), AtStone("Og", 52, 0)};
    RaidStoneSummon const choice = ChooseRaidStoneSummon(seats, Stones());
    Check("a summon is chosen", choice.summon);
    CheckString("the seat away from the door", choice.straggler, "Selie");
    CheckString("clicked by a seat at the stone, never the head", choice.clicker, "Bork");
    CheckString("the portal by another seat there", choice.helper, "Og");
    Check("at the stone they stand by", choice.stone == 0);

    // One seat at the stone is not a ritual.
    std::vector<RaidStoneSeat> alone{head, Seat("Selie", 60), AtStone("Bork", 60, 0)};
    RaidStoneSummon const one = ChooseRaidStoneSummon(alone, Stones());
    Check("one clicker summons nobody", !one.summon);

    // Nobody away is nobody to summon.
    std::vector<RaidStoneSeat> there{head, atDoor, AtStone("Bork", 60, 0),
                                     AtStone("Og", 60, 0)};
    Check("everyone at the door is nothing to do",
          !ChooseRaidStoneSummon(there, Stones()).summon);

    // A seat that cannot be moved is skipped for the next.
    RaidStoneSeat dead = Seat("Annian", 60);
    dead.alive = false;
    RaidStoneSeat noAi = Seat("Selie", 60);
    noAi.summonable = false;
    RaidStoneSeat tried = Seat("Kaz", 60);
    tried.tries = RAID_STONE_SUMMON_TRIES;
    std::vector<RaidStoneSeat> skips{dead, noAi, tried, Seat("Mog", 60),
                                     AtStone("Bork", 60, 0), AtStone("Og", 60, 0)};
    RaidStoneSummon const next = ChooseRaidStoneSummon(skips, Stones());
    CheckString("the dead, the unmovable and the tried out are passed over", next.straggler,
                "Mog");
}

void TheStonesMinimumIsKeptForBothEnds()
{
    // A level 50 straggler cannot use the level 55 stone; at the 48 stone he can.
    std::vector<RaidStoneSeat> high{Seat("Selie", 50), AtStone("Bork", 60, 0),
                                    AtStone("Og", 60, 0)};
    RaidStoneSummon const below = ChooseRaidStoneSummon(high, Stones());
    Check("a seat below the stone's minimum is not summoned", !below.summon);
    Check("and the reason says it keeps walking",
          below.why.find("minimum") != std::string::npos);

    // The minimum itself is enough, at either stone.
    std::vector<RaidStoneSeat> atFloor{Seat("Selie", 55), AtStone("Bork", 60, 0),
                                       AtStone("Og", 60, 0)};
    RaidStoneSummon const exact = ChooseRaidStoneSummon(atFloor, Stones());
    Check("a level 55 seat is summoned at the 55 stone", exact.summon && exact.stone == 0);
    std::vector<RaidStoneSeat> atLowFloor{Seat("Selie", 48), AtStone("Bork", 60, 1),
                                          AtStone("Og", 60, 1)};
    RaidStoneSummon const lowExact = ChooseRaidStoneSummon(atLowFloor, Stones());
    Check("a level 48 seat is summoned at the 48 stone",
          lowExact.summon && lowExact.stone == 1);

    std::vector<RaidStoneSeat> low{Seat("Selie", 50), AtStone("Bork", 60, 1),
                                   AtStone("Og", 60, 1)};
    RaidStoneSummon const lowStone = ChooseRaidStoneSummon(low, Stones());
    Check("the 48 stone takes him", lowStone.summon && lowStone.stone == 1);

    std::vector<RaidStoneSeat> floor{Seat("Selie", 47), AtStone("Bork", 60, 1),
                                     AtStone("Og", 60, 1)};
    Check("below every stone, he keeps walking",
          !ChooseRaidStoneSummon(floor, Stones()).summon);

    // The clicker is checked too; the portal's second clicker is not.
    std::vector<RaidStoneSeat> clickers{Seat("Selie", 60), AtStone("Og", 52, 0),
                                        AtStone("Bork", 60, 0)};
    RaidStoneSummon const picked = ChooseRaidStoneSummon(clickers, Stones());
    CheckString("a clicker below the stone does not click it", picked.clicker, "Bork");
    CheckString("but may click the portal", picked.helper, "Og");

    std::vector<RaidStoneSeat> lowClickers{Seat("Selie", 60), AtStone("Og", 52, 0),
                                           AtStone("Kaz", 50, 0)};
    Check("no clicker who meets the stone is no summon",
          !ChooseRaidStoneSummon(lowClickers, Stones()).summon);
}

void ARaidMapIsNotArmedUntilClearingIsOrdered()
{
    Check("a dungeon map arms as before", DungeonClearMayArmHere(false, false));
    Check("a raid map with no clearing order does not", !DungeonClearMayArmHere(true, false));
    Check("a raid map with a clearing order does", DungeonClearMayArmHere(true, true));
}

void TheInFlightSummonVerdictIsReadIndependentOfGroup()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::stringstream text;
    text << in.rdbuf();
    std::string const source = text.str();
    if (source.empty())
    {
        std::printf("FAIL could not read src/mod_overseer.cpp (run from the repo root)\n");
        ++failures;
        return;
    }

    std::size_t const relAt = source.find("bool ReleaseRaidRun(");
    Check("ReleaseRaidRun exists", relAt != std::string::npos);
    std::size_t const relEnd =
        relAt == std::string::npos ? relAt : source.find("return true;", relAt);
    std::string const relBody =
        relEnd == std::string::npos ? "" : source.substr(relAt, relEnd - relAt);
    Check("ReleaseRaidRun clears in-flight stone summon state",
          Has(relBody, "run.stoneRowSource.clear();") &&
              Has(relBody, "run.stoneRowTarget.clear();"));

    std::size_t const driveAt =
        source.find("// A row already in flight still has its verdict read");
    Check("DriveRaidStoneSummon dispatch block exists", driveAt != std::string::npos);
    std::size_t const driveEnd =
        driveAt == std::string::npos ? driveAt : source.find("WriteRaidTimeline(", driveAt);
    std::string const driveBody =
        driveEnd == std::string::npos ? "" : source.substr(driveAt, driveEnd - driveAt);
    Check("in-flight summon row reading is not gated on group being a valid raid",
          !Has(driveBody, "!run.stoneRowSource.empty()) && group && group->isRaidGroup()"));
    Check("in-flight summon row is read even if group is not a raid group",
          Has(driveBody, "maySummon || !run.stoneRowSource.empty()"));

    std::size_t const summonAt = source.find("void DriveRaidStoneSummon(");
    Check("DriveRaidStoneSummon exists", summonAt != std::string::npos);
    std::size_t const summonEnd =
        summonAt == std::string::npos
            ? summonAt
            : source.find("std::vector<OverseerDecisions::RaidStone> facts;", summonAt);
    std::string const summonBody =
        summonEnd == std::string::npos ? "" : source.substr(summonAt, summonEnd - summonAt);
    Check("DriveRaidStoneSummon guards group before querying seats",
          Has(summonBody, "if (!mayAsk || !group || !group->isRaidGroup())"));
}

}  // namespace

void TheUpperSpireDoorIsTheLowerSpiresTriggerWithAWing()
{
    RaidDoor const* door = RaidDoorFor("ubrs");
    Check("the upper spire has a door", door != nullptr);
    if (!door)
        return;
    Check("entered from the mountain's own map", door->outsideMapId == 0);
    Check("through the spire's only portal", door->entryTriggerId == 1468);
    Check("onto the spire's map", door->insideMapId == 229);
    Check("and out by the spire's exit", door->exitTriggerId == 1470);
    Check("staged on the exit's landing", door->stageX == -7524.7f &&
                                              door->stageY == -1228.41f &&
                                              door->stageZ == 287.204f);
    Check("the access row's level", door->minLevel == 45);
    CheckString("the brain is armed on the upper wing", door->clearWing, "ubrs");
    Check("no bot strategy exists for the map", *door->fightStrategy == '\0');
    Check("the mountain's stones serve this door too",
          door->meetingStones[0] == 179585 && door->meetingStones[1] == 179584);
    Check("the job names it", RaidKeywordForJob("raid:ubrs") == "ubrs");
}

void MoltenCoreStaysAWholeMapRun()
{
    RaidDoor const* door = RaidDoorFor("moltencore");
    Check("molten core keeps its door", door != nullptr);
    if (!door)
        return;
    CheckString("no wing", door->clearWing, "");
    std::vector<bool> const slots = {true, true, false};
    RaidClearCount const count = RaidClearProgress(*door, slots);
    Check("every slot counts", count.done == 2 && count.total == 3);
}

void TheUpperSpireIsClearedByItsOwnBossesOnly()
{
    RaidDoor const* door = RaidDoorFor("ubrs");
    Check("the upper spire's door for its clear", door != nullptr);
    if (!door)
        return;
    // The instance keeps 23 slots: nine Lower Spire bosses, five Upper Spire
    // bosses, Valthalak, and eight hall flags no boss ever sets.
    std::vector<bool> slots(23, false);
    for (unsigned lower = 0; lower <= 8; ++lower)
        slots[lower] = true;
    RaidClearCount count = RaidClearProgress(*door, slots);
    Check("a cleared Lower Spire credits nothing", count.done == 0 && count.total == 4);
    slots[9] = slots[10] = slots[12] = true;
    count = RaidClearProgress(*door, slots);
    Check("three of four is not a clear", count.done == 3 && count.total == 4);
    slots[13] = true;
    count = RaidClearProgress(*door, slots);
    Check("Drakkisath ends it", count.done == 4 && count.total == 4);
    Check("a short read counts no slot it does not have",
          RaidClearProgress(*door, std::vector<bool>(5, true)).done == 0);
}

void ADungeonTypeRaidDoorHoldsTheBrainUntilClear()
{
    Check("off the order's map a dungeon map arms as ever",
          DungeonClearMayArmHere(false, false, false));
    Check("on the order's map it holds", !DungeonClearMayArmHere(false, false, true));
    Check("until the run is in CLEAR", DungeonClearMayArmHere(false, true, true));
}

void TheAdapterLogsAndWalksTheBagGate()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::stringstream text;
    text << in.rdbuf();
    std::string const source = text.str();
    Check("the adapter reads the gate's floor from config",
          Has(source, "Overseer.Raid.FreeSlotFloor"));
    Check("the adapter delegates the bag gate to the prep gates module (#1840)",
          Has(source, "OverseerDecisions::RaidPrepGateKind::BagRoom"));
    std::ifstream moduleIn("src/overseer_raid_prep_gates.h");
    std::stringstream moduleText;
    moduleText << moduleIn.rdbuf();
    std::string const module = moduleText.str();
    Check("the gate logs each seat's free slots",
          Has(module, "\"': free slots \" + seat.name + \" \" +"));
    Check("each seat steps through the bag decision", Has(module, "RaidSeatBagStep("));
    Check("the pull hold reads every seat", Has(module, "RaidBagHold("));
}

void TheAdapterArmsTheRunsWing()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::stringstream source;
    source << in.rdbuf();
    std::string const text = source.str();
    Check("dc on carries the wing",
          Has(text, "DoSpecificAction(\"dc on\", Event(\"dc\", raidWing, issuer), true)"));
    Check("the wing is the order's door's, on that door's map only",
          Has(text, "onRaidDoorMap ? raidDoor->second->clearWing : \"\""));
    Check("the hold is scoped to the door's map",
          Has(text, "raidDoor->second->insideMapId == bot->GetMapId()"));
    Check("every member's door is marked each poll, order standing or run past Idle",
          Has(text, "if (door && (inRun || !ordered.empty()))") &&
              Has(text, "doorByMember[member.name] = door;"));
    Check("the encounter read goes through the door's own count",
          Has(text, "RaidClearProgress(*door, slots)"));
}

// RaidRunOwnsTheParty: false for IDLE, FORM and RESTAGE, true for every
// phase past FORM. This must fail on current main, where RESTAGE still owns
// the party.
void RaidRunOwnsThePartyIsFalseInRestage()
{
    Check("IDLE does not own the party", !RaidRunOwnsTheParty(RaidRunPhase::Idle));
    Check("FORM does not own the party", !RaidRunOwnsTheParty(RaidRunPhase::Form));
    Check("RESTAGE does not own the party",
          !RaidRunOwnsTheParty(RaidRunPhase::Restage));
    Check("ASSEMBLE owns the party", RaidRunOwnsTheParty(RaidRunPhase::Assemble));
    Check("ENTER owns the party", RaidRunOwnsTheParty(RaidRunPhase::Enter));
    Check("HOLD owns the party", RaidRunOwnsTheParty(RaidRunPhase::Hold));
    Check("CLEAR owns the party", RaidRunOwnsTheParty(RaidRunPhase::Clear));
    Check("RECOVER owns the party", RaidRunOwnsTheParty(RaidRunPhase::Recover));
}

int main()
{
    TheRepairFloorIsStrictAndConfigurable();
    OnlyMajordomoAndRagnarosPullsWaitForRepair();
    ThePullHoldReadsEverySeat();
    EachSeatInThePullHoldWalksRepairsOrWaits();
    ThePrePullHoldIsWiredIntoTheRun();
    ASeatUsesItsCarriedConsumableBeforeThePull();
    TheConsumableUseIsWiredIntoThePullHold();
    TheMoltenCoreDoorIsTheWorldsOwnNumbers();
    OnlyAnExactRaidJobNamesADoor();
    NoOrderIsIdleAndAnEndedOrderReleases();
    AHeadWithoutAClientHoldsTheRunWhereItIs();
    AnOrderFormsFirstAndKeepsFormingWhileSeatsCanJoin();
    AFormedRaidUnderTheQuorumHoldsInFormAndSaysSo();
    AssembleWaitsForTheRaidThenForNobodyForever();
    AHeadThatNeverReachesStagingLeavesAssembleWithoutEndingTheOrder();
    AHeadAtTheStagingPointIsNotWalkedAgain();
    TheHeadWaitLogNamesTheQuorumAndResetsAfterEachWait();
    FarHeldSeatsDoNotKeepAnOtherwiseAssembledRaidWaiting();
    TheRaidEntersOnlyWithAQuorumAtTheDoor();
    ATenSeatRaidEntersWithItsOwnSeats();
    AFortySeatRaidKeepsTheConfiguredQuorum();
    AnOrderIsNeverReadyWithNobodyThere();
    TheOrdersJobIsWhatAMemberCountsAs();
    TheAdapterCutsTheQuorumToTheOrder();
    TheHeadCrossesLast();
    InsideHoldsAndLetsStragglersThrough();
    ARaidMapIsNotArmedUntilClearingIsOrdered();
    TheDoorNamesTheMountainsTwoStones();
    StragglersAreSummonedOnlyAfterTheWalk();
    EveryRaiderIsWalkedToTheDoorAndTheWaitScalesWithTheFarthest();
    AStragglerIsSummonedByASeatAtTheStone();
    TheStonesMinimumIsKeptForBothEnds();
    TheInFlightSummonVerdictIsReadIndependentOfGroup();
    TheUpperSpireDoorIsTheLowerSpiresTriggerWithAWing();
    MoltenCoreStaysAWholeMapRun();
    TheUpperSpireIsClearedByItsOwnBossesOnly();
    ADungeonTypeRaidDoorHoldsTheBrainUntilClear();
    TheAdapterArmsTheRunsWing();
    TheFreeSlotFloorDecidesWhoIsSentToFreeRoom();
    TheAdapterLogsAndWalksTheBagGate();
    RaidRunOwnsThePartyIsFalseInRestage();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("the raid run decisions hold\n");
    return EXIT_SUCCESS;
}
