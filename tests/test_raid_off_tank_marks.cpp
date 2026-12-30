/*
 * The off tanks of a raid's own lineup carry the raid assistant mark: given in
 * HOLD beside the main tank's, taken back from a seat that lost the duty, and
 * gone with the raid's group on release.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else; run from the
 * repo root.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

using namespace OverseerDecisions;

namespace
{
int failures = 0;
using Names = std::vector<std::string>;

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

// A raid of a head, two off tanks and a healer, nobody marked yet.
std::vector<RaidAssistantSlot> Raid()
{
    return {{"Boulder", false, true},
            {"Flint", false, false},
            {"Gravel", false, false},
            {"Moss", false, false}};
}

void EveryOffTankOfTheLineupIsMarked()
{
    RaidOffTankMarks const marks = PlanRaidOffTankMarks({"Flint", "Gravel"}, {}, Raid());
    Check("both off tanks are given the mark", marks.give == Names({"Flint", "Gravel"}));
    Check("nobody loses one", marks.take.empty());
}

void AMarkedOffTankIsLeftAlone()
{
    std::vector<RaidAssistantSlot> raid = Raid();
    raid[1].assistant = true;
    RaidOffTankMarks const marks = PlanRaidOffTankMarks({"Flint"}, {"Flint"}, raid);
    Check("a second poll changes nothing", marks.give.empty() && marks.take.empty());
}

void TheMainTankIsNoAssistant()
{
    RaidOffTankMarks const marks = PlanRaidOffTankMarks({"Boulder", "Flint"}, {}, Raid());
    Check("the head is not marked, even when a row calls him off tank",
          marks.give == Names({"Flint"}));
}

void ASeatOutsideTheRaidIsNotNamed()
{
    RaidOffTankMarks const marks = PlanRaidOffTankMarks({"Pumice"}, {}, Raid());
    Check("an off tank who is not in the group is not marked", marks.give.empty());
}

void ALostDutyLosesTheMark()
{
    std::vector<RaidAssistantSlot> raid = Raid();
    raid[1].assistant = true;
    raid[2].assistant = true;
    RaidOffTankMarks const marks =
        PlanRaidOffTankMarks({"Gravel"}, {"Flint", "Gravel"}, raid);
    Check("only the seat that lost the duty loses the mark", marks.take == Names({"Flint"}));
    Check("the other keeps it", marks.give.empty());
}

void AMarkTheRunDidNotGiveStays()
{
    std::vector<RaidAssistantSlot> raid = Raid();
    raid[3].assistant = true;
    RaidOffTankMarks const marks = PlanRaidOffTankMarks({}, {}, raid);
    Check("an assistant somebody else named is left alone", marks.take.empty());
}

// Reads the adapter's source for its calls; the core is not here to run them.
void TheAdapterMarksThem()
{
    std::string const text = Read("src/mod_overseer.cpp");
    Check("mod_overseer.cpp is readable", !text.empty());

    std::string const load = Body(text, "    std::set<std::string> LoadRaidOffTanks(");
    Check("the source reads this raid's own rows",
          Has(load, "WHERE family = '{}' AND keyword = '{}' AND duty = '{}'"));
    Check("the source asks whether the duty column is there",
          Has(load, "RaidSeatDutyPresent()"));

    std::string const mark = Body(text, "    static void MarkRaidOffTanks(");
    Check("the source has the call that sets the raid assistant flag",
          Has(mark, "SetGroupMemberFlag(guids[name], true, MEMBER_FLAG_ASSISTANT)"));
    Check("the source has the call that clears the raid assistant flag",
          Has(mark, "SetGroupMemberFlag(guids[name], false, MEMBER_FLAG_ASSISTANT)"));
    Check("the source never names the unique main assist flag", !Has(text, "MEMBER_FLAG_MAINASSIST"));

    std::string const drive = Body(text, "    void DriveRaidRun()");
    std::size_t const prepare = drive.find("if (step.prepare && group");
    std::size_t const mainTank = drive.find("MarkRaidMainTank(group, head)", prepare);
    std::size_t const offTanks = drive.find("MarkRaidOffTanks(roster.family, group, head,", prepare);
    Check("in the source HOLD calls the marking after the main tank's",
          prepare != std::string::npos && mainTank != std::string::npos &&
              offTanks != std::string::npos && mainTank < offTanks);

    // Group::Disband drops the member slots the marks live in.
    Check("the source of the release disbands the raid group",
          Has(Body(text, "    bool ReleaseRaidRun("), "group->Disband();"));
}
} // namespace

int main()
{
    EveryOffTankOfTheLineupIsMarked();
    AMarkedOffTankIsLeftAlone();
    TheMainTankIsNoAssistant();
    ASeatOutsideTheRaidIsNotNamed();
    ALostDutyLosesTheMark();
    AMarkTheRunDidNotGiveStays();
    TheAdapterMarksThem();
    if (failures)
        return 1;
    std::printf("raid off tank marks: all checks passed\n");
    return 0;
}
