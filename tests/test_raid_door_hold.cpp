/*
 * Who has reached a raid's door is held there until the raid goes in
 * (wow-overseer ticket 765). The rule, and the wiring that carries it.
 *
 * The expected answers are the task's: held from the arrival until ASSEMBLE ends,
 * free to fight, eat and be revived, ended by whatever ends ASSEMBLE, and never
 * saved with the character.
 *
 * Compiled against src/overseer_decisions.cpp.
 */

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

RaidDoorHoldFacts AtTheDoor()
{
    RaidDoorHoldFacts facts;
    facts.assembling = true;
    facts.atDoor = true;
    facts.alive = true;
    return facts;
}

void ARaiderAtTheDoorIsHeld()
{
    Check("a living raider at the door is held",
          RaidDoorHoldFor(AtTheDoor()) == RaidDoorHold::Hold);
    RaidDoorHoldFacts away = AtTheDoor();
    away.atDoor = false;
    Check("one on its way is not", RaidDoorHoldFor(away) == RaidDoorHold::LetGo);
    RaidDoorHoldFacts lava = AtTheDoor();
    lava.inLethalLiquid = true;
    Check("one standing in lava is never held there", RaidDoorHoldFor(lava) == RaidDoorHold::LetGo);
    RaidDoorHoldFacts other = AtTheDoor();
    other.heldByAnother = true;
    Check("another job's hold is left alone", RaidDoorHoldFor(other) == RaidDoorHold::LeaveBe);
    RaidDoorHoldFacts person = AtTheDoor();
    person.playedByAPerson = true;
    Check("a person who sits in the raid may walk",
          RaidDoorHoldFor(person) == RaidDoorHold::LetGo);
    RaidDoorHoldFacts flying = AtTheDoor();
    flying.inFlight = true;
    Check("nobody is held in the air", RaidDoorHoldFor(flying) == RaidDoorHold::LeaveBe);
}

void WhoIsAPerson()
{
    // The task's table: a player who sits in the raid must be able to walk, and
    // the streamed family, which has clients too, is the module's to move.
    Check("a character with no bot is a person", PlayedByAPerson(false, true, false));
    Check("on the roster too", PlayedByAPerson(false, true, true));
    Check("a guest at a client is a person, bot or not", PlayedByAPerson(true, true, false));
    Check("the streamed family is not", !PlayedByAPerson(true, true, true));
    Check("a guild bot without a client is not", !PlayedByAPerson(true, false, false));
}

void ItFightsAndIsRevived()
{
    RaidDoorHoldFacts fight = AtTheDoor();
    fight.inCombat = true;
    Check("a fight is not held still", RaidDoorHoldFor(fight) == RaidDoorHold::LeaveBe);
    fight.atDoor = false;
    Check("nor let go in the middle of one that led off the door",
          RaidDoorHoldFor(fight) == RaidDoorHold::LeaveBe);
    fight.inCombat = false;
    Check("after it, a raider off the door is free to walk back",
          RaidDoorHoldFor(fight) == RaidDoorHold::LetGo);
    RaidDoorHoldFacts dead = AtTheDoor();
    dead.alive = false;
    Check("the dead are let go, for release and revival",
          RaidDoorHoldFor(dead) == RaidDoorHold::LetGo);
}

void ItEndsWithAssemble()
{
    RaidDoorHoldFacts over = AtTheDoor();
    over.assembling = false;
    Check("the end of ASSEMBLE lets go", RaidDoorHoldFor(over) == RaidDoorHold::LetGo);
    over.inCombat = true;
    Check("in a fight too", RaidDoorHoldFor(over) == RaidDoorHold::LetGo);
    // Ninety minutes for seats on their way, fifteen short of a quorum, and five in
    // which the head may be missing.
    Check("the ceiling is longer than ASSEMBLE can last",
          RAID_DOOR_HOLD_CEILING_SECONDS > (90 + 15 + 5) * 60);
}

void AnAssemblyWithoutItsHeadEnds()
{
    // The task's cases: his client goes in ASSEMBLE, for good, in turns, and he is back
    // after the end. Without a head there is no group to count, so nobody is counted.
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headAwaySeconds = 299;
    facts.heldSeconds = 4000;
    RaidRunStep step = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("under five minutes the raid holds", step.phase == RaidRunPhase::Assemble);

    facts.headAwaySeconds = 300;
    step = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("at five minutes ASSEMBLE ends", step.phase == RaidRunPhase::Restage);
    Check("the order and the raid stay", !step.release && !step.quorumEnds);
    Check("and it is no missed approach of his", !step.releaseHeadAim);
    std::string const named = step.why;
    Check("the end is named", named.find("head has been away") != std::string::npos);

    RaidDoorHoldFacts held = AtTheDoor();
    held.assembling = step.phase == RaidRunPhase::Assemble;
    Check("so a raider at the door is let go", RaidDoorHoldFor(held) == RaidDoorHold::LetGo);
    Check("and a family member no longer walks there by itself",
          !RaidWalkSteers(step.phase, true, true, false));

    facts.headAwaySeconds = 9000;
    step = StepRaidRun(RaidRunPhase::Restage, facts);
    Check("while he stays away nothing assembles again", step.phase == RaidRunPhase::Restage);
    Check("and the end is named once", named != step.why);
    for (RaidRunPhase const phase : {RaidRunPhase::Idle, RaidRunPhase::Form, RaidRunPhase::Enter})
        Check("no other phase ends by it", StepRaidRun(phase, facts).phase == phase);

    // He is back, the five minutes of the rest long over.
    facts.headStreaming = true;
    facts.headAwaySeconds = 0;
    facts.raidFormed = true;
    facts.heldSeconds = 9000;
    Check("his return assembles the same raid again",
          StepRaidRun(RaidRunPhase::Restage, facts).phase == RaidRunPhase::Assemble);

    // In turns: each absence is short, and ASSEMBLE's own clock ran on.
    facts.heldSeconds = 90 * 60;
    facts.seatsComingAt = 90 * 60 - 5;
    Check("one look at him past the ceiling ends it",
          StepRaidRun(RaidRunPhase::Assemble, facts).phase == RaidRunPhase::Restage);
}

void AnAssemblyNobodyStepsEnds()
{
    // The task's cases: the leader's row is switched off, or the family is gone.
    Check("one roster that was not read changes nothing",
          !RaidAssemblyIsAbandoned(RaidRunPhase::Assemble, 5));
    Check("nor does anything under five minutes",
          !RaidAssemblyIsAbandoned(RaidRunPhase::Assemble, 299));
    Check("at five minutes it ends", RaidAssemblyIsAbandoned(RaidRunPhase::Assemble, 300));
    Check("a run that is stepped again counts anew",
          !RaidAssemblyIsAbandoned(RaidRunPhase::Assemble, 0));
    for (RaidRunPhase const phase :
         {RaidRunPhase::Idle, RaidRunPhase::Form, RaidRunPhase::Restage, RaidRunPhase::Enter,
          RaidRunPhase::Hold, RaidRunPhase::Clear, RaidRunPhase::Recover})
        Check("no other phase is touched", !RaidAssemblyIsAbandoned(phase, 9000));
}

void WhatWasTakenIsGivenBack()
{
    Check("a raider still held keeps waiting for it",
          RaidDoorGiveBackFor(true, true, true) == RaidDoorGiveBack::Keep);
    Check("a raider let go in the world gets it back",
          RaidDoorGiveBackFor(false, true, true) == RaidDoorGiveBack::Give);
    // The task's case: the raid goes in, and the door's own teleport has the raider.
    Check("one between two maps is asked again, not forgotten",
          RaidDoorGiveBackFor(false, true, false) == RaidDoorGiveBack::Keep);
    Check("one that logged out is forgotten",
          RaidDoorGiveBackFor(false, false, false) == RaidDoorGiveBack::Forget);
}

void AStrategyChangeIsNotSavedUnderTheHold()
{
    Check("`nc` waits", !RaidDoorCommandRefusal(true, "bridge", "nc +gather").empty());
    Check("`co` waits", !RaidDoorCommandRefusal(true, "bridge", " CO +flee").empty());
    Check("another command passes", RaidDoorCommandRefusal(true, "bridge", "stats").empty());
    Check("a word that only begins like one passes",
          RaidDoorCommandRefusal(true, "bridge", "ncx").empty());
    Check("a character that is not held is not refused",
          RaidDoorCommandRefusal(false, "bridge", "nc +gather").empty());
    // The operator's sources as test_leader_command_refusal.cpp reads them.
    Check("the operator's own passes",
          RaidDoorCommandRefusal(true, "web:overseer", "nc +gather").empty());
}

// WHERE THESE TEXTS COME FROM. The rules above are driven as functions. What is left
// is the wiring, and that cannot be compiled without the whole core, so it is read as
// text. Each check is one sentence of the task: a hold ends with ASSEMBLE for whatever
// reason, what was taken is given back, a raider may sit and eat, a strategy command
// waits. The names searched for are this module's; the order between them is the claim.
void TheAdapterCarriesItOut()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Check("the adapter was read", !text.empty());

    std::string const run = Body(text, "    void DriveRaidRun()");
    std::size_t const holds = run.find("\n        DriveRaidDoorHolds();");
    Check("the holds are driven after every run has stepped", holds != std::string::npos);

    std::string const drive = Body(text, "    void DriveRaidDoorHolds()");
    Check("the holds ask the rule", Has(drive, "D::RaidDoorHoldFor("));
    // The arrival asks the same facts, and says that its walk is over.
    std::string const read =
        Body(text, "    OverseerDecisions::RaidDoorHoldFacts RaidDoorFactsOf(");
    Check("the facts ask who is a person", Has(read, "PlayedByAPerson("));
    Check("and for lava", Has(read, "FeetInLethalLiquid(member)"));
    std::string const ended = Body(text, "    void RaidSeatWalkEnded(");
    std::size_t const asks =
        ended.find("D::RaidDoorHoldFor(RaidDoorFactsOf(run, *door, member, name, false))");
    std::size_t const holdsIt = ended.find("HoldAtRaidDoor(");
    Check("an arrival is held only when the rule says so",
          asks != std::string::npos && holdsIt != std::string::npos && asks < holdsIt);
    // Without a head the seats' own drive is not reached, so the end is carried out there.
    std::size_t const gone = run.find("            if (!head)\n");
    std::size_t const ends = run.find("DriveRaidSeatWalks(roster, run, group, head, door, false");
    std::size_t const forms = run.find("            if (step.form)\n");
    Check("the family's walks end without a head too",
          gone != std::string::npos && gone < ends && ends < forms);
    std::size_t const settles = run.find("\n        SettleRaidWalkLoans();");
    Check("and the strategy lent for them comes off after the holds gave it back",
          settles != std::string::npos && holds < settles);
    // A family without its leader is not stepped, so its end comes after the families.
    std::size_t const stepped = run.find("run.steppedAt = std::time(nullptr);");
    std::size_t const abandoned = run.find("EndAbandonedAssembly(family, run);");
    Check("a run nobody steps ends before the holds are driven",
          stepped != std::string::npos && stepped < abandoned && abandoned < holds);
    std::string const ending = Body(text, "    void EndAbandonedAssembly(");
    std::size_t const leaves = ending.find("run.phase = OverseerDecisions::RaidRunPhase::Restage;");
    Check("it leaves ASSEMBLE before its walks are ended",
          leaves != std::string::npos && leaves < ending.find("DriveRaidSeatWalks(gone, run,") &&
              Has(ending, "DriveRaidSeatWalks(gone, run,"));
    std::size_t const headAim = run.find("\"the raid's head has been away too long\"");
    Check("his own walk ends before that way out too",
          headAim != std::string::npos && headAim < gone);
    std::size_t const kept = drive.find("!keep.count(name)");
    std::size_t const released = drive.find("ReleaseHold(name");
    std::size_t const given = drive.find("ChangeStrategy((\"+\" + strategy)");
    Check("a hold this pass did not name is released in it",
          kept != std::string::npos && released != std::string::npos && kept < released);
    Check("and what it took is given back after that",
          given != std::string::npos && released < given);

    std::size_t const looks = drive.find("FindPlayerByName(it->first, false)");
    std::size_t const decides = drive.find("D::RaidDoorGiveBackFor(");
    Check("the give-back sees a raider between two maps, and asks the rule first",
          looks != std::string::npos && looks < decides && decides < given);

    std::string const hold = Body(text, "    void HoldAtRaidDoor(");
    Check("the module's own register holds", Has(hold, "HoldCharacterStill("));
    Check("a sitting raider stays seated",
          Has(hold, "OverseerDecisions::RAID_DOOR_HOLD_CEILING_SECONDS, false);"));
    std::size_t const refused = hold.find("if (!HasRaidDoorHold(name))");
    std::size_t const takes = hold.find("ESCORT_DIVERT_STRATEGIES");
    Check("nothing is taken from a raider the hold was refused for",
          refused != std::string::npos && takes != std::string::npos && refused < takes);

    std::size_t const gate = text.find("OverseerDecisions::RaidDoorCommandRefusal(\n");
    std::size_t const hand = text.find("botAI->HandleCommand(CHAT_MSG_WHISPER, command, player);");
    Check("a strategy command meets the refusal before it is handed over",
          gate != std::string::npos && hand != std::string::npos && gate < hand);
}
}  // namespace

int main()
{
    ARaiderAtTheDoorIsHeld();
    WhoIsAPerson();
    ItFightsAndIsRevived();
    ItEndsWithAssemble();
    WhatWasTakenIsGivenBack();
    AnAssemblyWithoutItsHeadEnds();
    AnAssemblyNobodyStepsEnds();
    AStrategyChangeIsNotSavedUnderTheHold();
    TheAdapterCarriesItOut();
    if (failures == 0)
        std::printf("ok\n");
    return failures ? 1 : 0;
}
