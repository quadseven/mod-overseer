/*
 * A dead member at the door is not a seat the raid can enter with (#1950).
 *
 * The census added whoever stood within RAID_ASSEMBLE_YARDS, alive or not, and
 * a dead tank or healer filled that duty. The quorum could then be met by
 * corpses. CountRaidMemberAtDoor is the count. The census in mod_overseer.cpp
 * calls it with the member's own IsAlive.
 *
 * It compiles src/overseer_decisions.cpp and this file and nothing else.
 * mod_overseer.cpp is read as text and not compiled.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::CountRaidMemberAtDoor;
using OverseerDecisions::GearRole;
using OverseerDecisions::RAID_ASSEMBLE_WAIT_SECONDS;
using OverseerDecisions::RaidAtDoorCount;
using OverseerDecisions::RaidRunFacts;
using OverseerDecisions::RaidRunPhase;
using OverseerDecisions::RaidRunStep;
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

void ADeadMemberCountsAsNothing()
{
    RaidAtDoorCount const deadTank = CountRaidMemberAtDoor(false, true, GearRole::Tank, true);
    Check("a dead tank at the door is not a seat", deadTank.seats == 0);
    Check("a dead tank does not fill the tank duty", deadTank.tanks == 0);
    Check("a dead head is not assembled", !deadTank.head);

    RaidAtDoorCount const deadHealer =
        CountRaidMemberAtDoor(false, true, GearRole::Healer, false);
    Check("a dead healer is not a seat", deadHealer.seats == 0);
    Check("a dead healer does not fill the healer duty", deadHealer.healers == 0);

    RaidAtDoorCount const deadDamage =
        CountRaidMemberAtDoor(false, true, GearRole::Melee, false);
    Check("a dead damage dealer is not a seat", deadDamage.seats == 0);

    RaidAtDoorCount const livingTank =
        CountRaidMemberAtDoor(true, true, GearRole::Tank, false);
    Check("a living tank counts as a seat and a tank",
          livingTank.seats == 1 && livingTank.tanks == 1 && livingTank.healers == 0 &&
              !livingTank.head);

    RaidAtDoorCount const livingHealer =
        CountRaidMemberAtDoor(true, true, GearRole::Healer, true);
    Check("a living healer who is the head counts as both",
          livingHealer.seats == 1 && livingHealer.healers == 1 && livingHealer.head);

    RaidAtDoorCount const notThere =
        CountRaidMemberAtDoor(true, false, GearRole::Tank, false);
    Check("a living tank away from the door does not count",
          notThere.seats == 0 && notThere.tanks == 0);
}

void TheDoorStaysShutWhenTheTankIsDead()
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.raidFormed = true;
    facts.headAssembled = true;
    facts.inWorld = 2;
    facts.seatsTotal = 2;
    facts.assembled = 1;
    facts.assembledHealers = 1;
    facts.quorumSeats = 2;
    facts.quorumTanks = 1;
    facts.quorumHealers = 1;
    facts.heldSeconds = RAID_ASSEMBLE_WAIT_SECONDS;

    RaidRunStep const held = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("the raid holds while its tank is dead at the door",
          held.phase == RaidRunPhase::Assemble);
    Check("the shortfall names the tank", held.shortfall.find("tank") != std::string::npos);

    // The old count would have added that corpse and walked in.
    facts.assembled = 2;
    facts.assembledTanks = 1;
    RaidRunStep const counted = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("counting the dead tank would have entered",
          counted.phase == RaidRunPhase::Enter);
}

void TheCensusAsksTheDecision()
{
    std::ifstream source("src/mod_overseer.cpp");
    Check("the census file is readable", source.good());
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::string const call = "CountRaidMemberAtDoor(\n"
                             "                                member->IsAlive(), true, duty, "
                             "member == head)";
    Check("the census counts a door seat through the decision, alive only",
          text.find(call) != std::string::npos);
}

}  // namespace

int main()
{
    ADeadMemberCountsAsNothing();
    TheDoorStaysShutWhenTheTankIsDead();
    TheCensusAsksTheDecision();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("a dead member at the door is not a seat\n");
    return EXIT_SUCCESS;
}
