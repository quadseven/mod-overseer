/*
 * A guild seat this module does not steer does not ground its raid's head.
 *
 * Measured 2026-12-22 at 19:20:11 and 21:12:28 on the dev realm. A raid was in
 * ASSEMBLE and its head was sent to the door. He "could fly node 2 to node 74
 * with its party, but" a guild seat "is not a character this module steers -
 * walking". The first time his four family members flew within 15 seconds of
 * it, on their own aims; the head walked.
 *
 * The rule, from wow-overseer ticket 765 (bring every seated raider to the
 * door): while the raid run is in FORM or ASSEMBLE such a seat neither boards
 * nor grounds. Outside a raid run, for a person and for a family member
 * everything stays as it was. Every expected value below is read off that rule.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using OverseerDecisions::PartyFlightBlock;
using OverseerDecisions::PartyFlightMember;
using OverseerDecisions::PartyFlightPlan;
using OverseerDecisions::PartyFlightVerdict;
using OverseerDecisions::PlanPartyFlight;
using OverseerDecisions::RaidFlightSeatFacts;
using OverseerDecisions::RaidLeavesSeatOutOfFlight;
using OverseerDecisions::RaidRunPhase;
using OverseerDecisions::RaidRunPhaseName;

namespace
{

int failures = 0;

void Check(std::string const& what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what.c_str());
    ++failures;
}

// The seat of the measured refusal: a guild bot in the head's raid.
RaidFlightSeatFacts GuildSeat(RaidRunPhase phase)
{
    RaidFlightSeatFacts facts;
    facts.headPhase = phase;
    facts.inRaidGroup = true;
    facts.rosterKnown = true;
    facts.onRoster = false;
    facts.botSession = true;
    facts.steerable = false;
    return facts;
}

// A member that can board.
PartyFlightMember Boards(std::string const& name, bool leader = false)
{
    PartyFlightMember member;
    member.name = name;
    member.leader = leader;
    member.hasDepartureNode = true;
    member.masterInReach = true;
    member.routeKnown = true;
    member.canPayFare = true;
    return member;
}

// A member the module does not steer. ReadPartyFlightSeat reads nothing more
// about it, so the four halves of "in reach" stay false.
PartyFlightMember Unsteered(std::string const& name, bool leftOut)
{
    PartyFlightMember member;
    member.name = name;
    member.steerable = false;
    member.raidLeavesOut = leftOut;
    return member;
}

// The raid of the measured refusal, as far as it stood on the head's map: the
// head, a family member and one guild seat.
std::vector<PartyFlightMember> TheRaid(bool leftOut)
{
    return {Boards("Head", true), Unsteered("Seat", leftOut), Boards("Family")};
}

void OnlyFormAndAssembleLeaveASeatOut()
{
    struct Row
    {
        RaidRunPhase phase;
        bool leftOut;
    };
    Row const rows[] = {
        {RaidRunPhase::Idle, false},    {RaidRunPhase::Form, true},
        {RaidRunPhase::Assemble, true}, {RaidRunPhase::Restage, false},
        {RaidRunPhase::Enter, false},   {RaidRunPhase::Hold, false},
        {RaidRunPhase::Clear, false},   {RaidRunPhase::Recover, false},
    };
    for (Row const& row : rows)
        Check(std::string("a guild seat in ") + RaidRunPhaseName(row.phase),
              RaidLeavesSeatOutOfFlight(GuildSeat(row.phase)) == row.leftOut);
}

void EverybodyElseKeepsTheRuleTheyHad()
{
    for (RaidRunPhase const phase : {RaidRunPhase::Form, RaidRunPhase::Assemble})
    {
        std::string const in = std::string(" in ") + RaidRunPhaseName(phase);

        RaidFlightSeatFacts person = GuildSeat(phase);
        person.botSession = false;
        Check("a person is not left out" + in, !RaidLeavesSeatOutOfFlight(person));

        RaidFlightSeatFacts family = GuildSeat(phase);
        family.onRoster = true;
        Check("a roster character is not left out" + in, !RaidLeavesSeatOutOfFlight(family));

        // A failed roster read empties the list, and a family member then reads
        // as somebody who is not on it.
        RaidFlightSeatFacts unread = GuildSeat(phase);
        unread.rosterKnown = false;
        Check("nobody is left out while the roster is not known" + in,
              !RaidLeavesSeatOutOfFlight(unread));

        RaidFlightSeatFacts steered = GuildSeat(phase);
        steered.steerable = true;
        Check("a seat the module steers is not left out" + in,
              !RaidLeavesSeatOutOfFlight(steered));

        RaidFlightSeatFacts party = GuildSeat(phase);
        party.inRaidGroup = false;
        Check("a member of a party that is no raid is not left out" + in,
              !RaidLeavesSeatOutOfFlight(party));
    }
    Check("nothing read leaves nobody out", !RaidLeavesSeatOutOfFlight(RaidFlightSeatFacts{}));
}

void TheHeadFliesWithHisFamilyAndWithoutTheSeat()
{
    PartyFlightPlan const plan = PlanPartyFlight(TheRaid(true));
    Check("the head flies", plan.verdict == PartyFlightVerdict::Fly);
    Check("he and his family board, and the guild seat does not",
          plan.boarding == std::vector<std::string>{"Head", "Family"});
    Check("nobody is blamed", plan.blockedBy.empty() && plan.block == PartyFlightBlock::None);
    Check("one seat is counted", plan.raidSeatsLeftOut == 1);
}

void TheSameMemberOutsideARaidRunStillGroundsHim()
{
    PartyFlightPlan const plan = PlanPartyFlight(TheRaid(false));
    Check("the party walks", plan.verdict == PartyFlightVerdict::Walk);
    Check("for that member", plan.blockedBy == "Seat");
    Check("because it is not steered", plan.block == PartyFlightBlock::NotSteerable);
    Check("nobody boards", plan.boarding.empty());
    Check("and nobody is counted as left out", plan.raidSeatsLeftOut == 0);
}

void AFamilyMemberWhoCannotBoardStillGroundsTheRaidsHead()
{
    std::vector<PartyFlightMember> raid = TheRaid(true);
    raid[2].canPayFare = false;
    PartyFlightPlan const plan = PlanPartyFlight(raid);
    Check("a family member without the fare grounds the head",
          plan.verdict == PartyFlightVerdict::Walk && plan.blockedBy == "Family" &&
              plan.block == PartyFlightBlock::TooPoor);

    raid = TheRaid(true);
    raid[2].inCombat = true;
    PartyFlightPlan const fight = PlanPartyFlight(raid);
    Check("a family member in a fight is waited for",
          fight.verdict == PartyFlightVerdict::WaitForIt && fight.blockedBy == "Family");
}

void APersonInTheRaidStillGroundsTheHead()
{
    std::vector<PartyFlightMember> raid = TheRaid(true);
    raid.push_back(Unsteered("Person", false));
    PartyFlightPlan const plan = PlanPartyFlight(raid);
    Check("a person beside the guild seat grounds the head",
          plan.verdict == PartyFlightVerdict::Walk && plan.blockedBy == "Person");
}

void ASeatInAFightIsNotWaitedFor()
{
    std::vector<PartyFlightMember> raid = TheRaid(true);
    raid[1].inCombat = true;
    Check("a left out seat in a fight does not hold the departure",
          PlanPartyFlight(raid).verdict == PartyFlightVerdict::Fly);
}

// The number in the log is of seats that would have grounded him. One on
// another map, dead, in the air or at the landing never did.
void OnlySeatsBehindTheHeadAreCounted()
{
    std::vector<PartyFlightMember> raid = TheRaid(true);
    PartyFlightMember elsewhere = Unsteered("Elsewhere", true);
    elsewhere.onSameMap = false;
    PartyFlightMember dead = Unsteered("Dead", true);
    dead.alive = false;
    PartyFlightMember flying = Unsteered("Flying", true);
    flying.inFlight = true;
    PartyFlightMember landed = Unsteered("Landed", true);
    landed.atArrival = true;
    raid.insert(raid.end(), {elsewhere, dead, flying, landed, Unsteered("Second", true)});
    PartyFlightPlan const plan = PlanPartyFlight(raid);
    Check("the head flies past them all", plan.verdict == PartyFlightVerdict::Fly);
    Check("two seats stand behind him", plan.raidSeatsLeftOut == 2);
}

void TheHeadCannotBeLeftOutOfHisOwnFlight()
{
    std::vector<PartyFlightMember> raid = TheRaid(true);
    raid[0].raidLeavesOut = true;
    PartyFlightPlan const plan = PlanPartyFlight(raid);
    Check("the head boards whatever that field says",
          plan.boarding == std::vector<std::string>{"Head", "Family"});
    Check("and is not counted", plan.raidSeatsLeftOut == 1);
}

}  // namespace

int main()
{
    OnlyFormAndAssembleLeaveASeatOut();
    EverybodyElseKeepsTheRuleTheyHad();
    TheHeadFliesWithHisFamilyAndWithoutTheSeat();
    TheSameMemberOutsideARaidRunStillGroundsHim();
    AFamilyMemberWhoCannotBoardStillGroundsTheRaidsHead();
    APersonInTheRaidStillGroundsTheHead();
    ASeatInAFightIsNotWaitedFor();
    OnlySeatsBehindTheHeadAreCounted();
    TheHeadCannotBeLeftOutOfHisOwnFlight();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("a guild seat the module does not steer does not ground its raid's head\n");
    return EXIT_SUCCESS;
}
