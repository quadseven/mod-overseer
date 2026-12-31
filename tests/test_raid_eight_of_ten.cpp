// A ten-seat raid goes in with eight once its ordinary wait is over, and who stands
// in the head's group without a seat is not one of the ten (wow-overseer#2571).
//
// An Upper Spire order asked for all ten at the door, so one raider that could not
// come ended every try. The names are invented.

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

using namespace OverseerDecisions;

namespace
{
int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    ++failures;
    std::printf("FAIL %s\n", what);
}

std::map<std::string, std::string> Order()
{
    std::map<std::string, std::string> order{{"Head", "tank"}, {"Hea", "healer"},
                                             {"Heb", "healer"}};
    for (char c = 'a'; c <= 'g'; ++c)
        order[std::string("Dps") + c] = "dps";
    return order;
}

RaidRunFacts AtTheDoor(unsigned there, unsigned tanks, unsigned healers, long held,
                       char const* keyword = "ubrs")
{
    RaidRunFacts facts;
    facts.ordered = facts.headStreaming = facts.raidFormed = true;
    facts.headAlive = facts.headAssembled = true;
    facts.seatsTotal = facts.inWorld = 10;
    facts.assembled = there;
    facts.othersAssembled = there - 1;
    facts.assembledTanks = tanks;
    facts.assembledHealers = healers;
    facts.heldSeconds = held;
    RaidQuorum configured;
    configured.seats = 30;
    configured.tanks = 3;
    configured.healers = 8;
    RaidQuorum const full = RaidQuorumForOrder(configured, RaidDoorFor(keyword), Order());
    facts.quorumSeats = full.seats;
    facts.quorumTanks = full.tanks;
    facts.quorumHealers = full.healers;
    RaidQuorum const few = RaidShortQuorumForOrder(RaidDoorFor(keyword), Order());
    facts.shortSeats = few.seats;
    facts.shortTanks = few.tanks;
    facts.shortHealers = few.healers;
    return facts;
}

RaidRunPhase Next(RaidRunFacts const& facts)
{
    return StepRaidRun(RaidRunPhase::Assemble, facts).phase;
}

void EightOfTen()
{
    long const over = RAID_ASSEMBLE_WAIT_SECONDS;
    Check("ten go in at once", Next(AtTheDoor(10, 1, 2, 60)) == RaidRunPhase::Enter);
    Check("eight wait for the ordinary wait",
          Next(AtTheDoor(8, 1, 2, over - 1)) == RaidRunPhase::Assemble);
    RaidRunStep const in = StepRaidRun(RaidRunPhase::Assemble, AtTheDoor(8, 1, 2, over));
    Check("and go in when it is over", in.phase == RaidRunPhase::Enter && in.aimDoor);
    Check("with nothing held short", in.shortfall.empty() && !in.quorumEnds);
    Check("seven do not", Next(AtTheDoor(7, 1, 2, over)) == RaidRunPhase::Assemble);
    Check("nor eight without a tank", Next(AtTheDoor(8, 0, 2, over)) == RaidRunPhase::Assemble);
    Check("nor eight with one healer", Next(AtTheDoor(8, 1, 1, over)) == RaidRunPhase::Assemble);

    RaidRunFacts coming = AtTheDoor(8, 1, 2, over);
    coming.seatsComingAt = over + 1200;
    Check("a seat on its way does not stretch it", Next(coming) == RaidRunPhase::Enter);
    RaidRunFacts headless = AtTheDoor(8, 1, 2, over);
    headless.headAssembled = false;
    Check("nobody goes in without the head", Next(headless) != RaidRunPhase::Enter);
    Check("a full raid has no such floor",
          Next(AtTheDoor(29, 3, 8, over, "moltencore")) == RaidRunPhase::Assemble);
    Check("nor an order with no seats read",
          RaidShortQuorumForOrder(RaidDoorFor("ubrs"), {}).seats == 0);
}

void WhoHasNoSeat()
{
    RaidDoor const* const spire = RaidDoorFor("ubrs");
    Check("a member without a seat is left out", RaidLeavesOut(spire, Order(), "Stray", false));
    Check("a seat is not", !RaidLeavesOut(spire, Order(), "Hea", false));
    Check("the head never is", !RaidLeavesOut(spire, Order(), "Stray", true));
    Check("with no seats read nobody is", !RaidLeavesOut(spire, {}, "Stray", false));
    Check("nor at a full raid's door",
          !RaidLeavesOut(RaidDoorFor("moltencore"), Order(), "Stray", false));
}

void TheRowNamesThem()
{
    RaidTimelineSnapshot before;
    before.phase = "ASSEMBLE";
    before.keyword = "ubrs";
    RaidTimelineSnapshot after = before;
    after.phase = "ENTER";
    after.atDoor = 8;
    after.inRaid = 11;
    after.leftBehind = {"Dpsa", "Dpsb"};
    std::string const detail = RaidTimelineEvents(before, after).front().detail;
    Check("the row that enters names who was left behind",
          detail.find("left behind: Dpsa, Dpsb") != std::string::npos);
}

std::string Body(std::string const& text, char const* name)
{
    std::size_t const from = text.find(name);
    std::size_t const to = text.find("\n    }\n", from);
    return from == std::string::npos ? std::string() : text.substr(from, to - from);
}

void TheAdapter()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    auto const has = [](std::string const& where, char const* what)
    { return where.find(what) != std::string::npos; };
    Check("the poll reads the short floor", has(text, "RaidShortQuorumForOrder(door, seatRoles)"));
    Check("and leaves the unseated out of its count",
          has(text, "RaidLeavesOut(door, seatRoles, member->GetName(),"));
    Check("the stone does not summon them",
          has(Body(text, "    void DriveRaidStoneSummon("), "run.unseated.count("));
    std::string const walks = Body(text, "    void DriveRaidSeatWalks(");
    std::size_t const first = walks.find("run.unseated.count(");
    Check("they are not walked, nor counted beside the walkers",
          first != std::string::npos &&
              walks.find("run.unseated.count(", first + 1) != std::string::npos);
    Check("they are not held at the door",
          has(Body(text, "    void DriveRaidDoorHolds("), "run.unseated.count("));
    Check("nor knocked in", has(text, "!run.unseated.count(member->GetName()) &&"));
}
}  // namespace

int main()
{
    EightOfTen();
    WhoHasNoSeat();
    TheRowNamesThem();
    TheAdapter();
    if (!failures)
        std::printf("raid eight of ten: ok\n");
    return failures ? 1 : 0;
}
