/*
 * A raid's far seats do not set the level a walker's road is judged at
 * (mod-overseer#1573, #1788).
 *
 * MEASURED ON THE DEV REALM, 2026-12-05. The Cave raid head and his four family
 * members are all level 60 and walk together. The raid run had converted the
 * family's party into the guild's raid, whose lineup holds seats at level 36,
 * 36 and 47 (Crag, Dakk, Tugga) that stand nowhere near the head and walk to
 * the door on their own. PartyLevelsFor read every member of the group, so the
 * head's road was judged as if a level 36 character walked it: every zone with
 * three deaths to creatures of level 44 or more was "dangerous to this party".
 * The worldserver logged the door walk refused before it moved, "its only route
 * crosses zone 28 (Western Plaguelands), 25 death(s) in 24 hours to creatures up
 * to level 61, zone 267 (Hillsbrad Foothills), 4 death(s) in 24 hours to
 * creatures up to level 60, where this party has been dying", for a family of
 * level 60 characters.
 *
 * In a five-member party every member follows the walker, so every level counts
 * as before. In a raid, only the members on the walker's map within
 * FOLLOW_CATCH_UP_YARDS walk the leg with it; past that line a member is not
 * following, it walks its own route and is judged on its own.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

using OverseerDecisions::DangerZone;
using OverseerDecisions::DangerZonesOn;
using OverseerDecisions::LowestPartyLevel;
using OverseerDecisions::PartyLevelsWalkingWith;
using OverseerDecisions::PartyMemberReach;
using OverseerDecisions::ZoneDangerLimits;
using OverseerDecisions::ZoneDeath;

namespace
{

int failures = 0;

void Check(char const* what, bool got)
{
    if (got)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

constexpr float TOGETHER_YARDS = 500.f;  // FOLLOW_CATCH_UP_YARDS
constexpr std::uint32_t MAP = 0;
constexpr std::uint32_t BURNING_STEPPES = 46;
constexpr std::time_t NOW = 1000000;

// The head's four family members beside him, and the three low seats of the
// guild's lineup somewhere else: two on the same continent, one on another.
std::vector<PartyMemberReach> MeasuredRaid()
{
    std::vector<PartyMemberReach> members;
    for (int i = 0; i < 4; ++i)
        members.push_back({60, true, 4.f + i});
    members.push_back({36, true, 2260.f});   // Crag
    members.push_back({36, false, 0.f});     // Dakk, on another map
    members.push_back({47, true, 9104.f});   // Tugga
    return members;
}

// Twelve deaths in a day to creatures up to level 60 in Burning Steppes, as
// the route line read.
std::vector<ZoneDeath> MeasuredDeaths()
{
    std::vector<ZoneDeath> deaths;
    for (int i = 0; i < 12; ++i)
        deaths.push_back({MAP, BURNING_STEPPES, 60, NOW - 3600 * i});
    return deaths;
}

void ARaidHeadIsJudgedAtTheLevelOfWhoWalksWithHim()
{
    std::vector<std::uint32_t> const levels =
        PartyLevelsWalkingWith(60, MeasuredRaid(), true, TOGETHER_YARDS);
    Check("the head and his four followers are counted", levels.size() == 5);
    Check("the far seats do not lower the party's level", LowestPartyLevel(levels) == 60);
    Check("a zone of level 60 killers is not dangerous to a level 60 family",
          DangerZonesOn(MeasuredDeaths(), MAP, LowestPartyLevel(levels), NOW,
                        ZoneDangerLimits{})
              .empty());
}

void TheMeasuredDefectFlaggedTheZone()
{
    // What the head's road was judged at before: every member of the group.
    std::vector<std::uint32_t> const levels =
        PartyLevelsWalkingWith(60, MeasuredRaid(), false, TOGETHER_YARDS);
    Check("read as a party, every member counts", levels.size() == 8);
    Check("read as a party, the lowest is the level 36 seat", LowestPartyLevel(levels) == 36);
    std::vector<DangerZone> const zones = DangerZonesOn(
        MeasuredDeaths(), MAP, LowestPartyLevel(levels), NOW, ZoneDangerLimits{});
    Check("and Burning Steppes is dangerous to it",
          zones.size() == 1 && zones[0].zoneId == BURNING_STEPPES);
}

void AFivePartyCountsEveryMemberWhereverItIs()
{
    // A family member walking back from far away walks the same ground.
    std::vector<PartyMemberReach> members = {{60, true, 3.f}, {58, true, 1800.f},
                                             {57, false, 0.f}};
    std::vector<std::uint32_t> const levels =
        PartyLevelsWalkingWith(60, members, false, TOGETHER_YARDS);
    Check("a party counts every member", levels.size() == 4);
    Check("its lowest member sets the level", LowestPartyLevel(levels) == 57);
}

void ARaidSeatBesideTheWalkerCounts()
{
    std::vector<PartyMemberReach> members = {{60, true, 3.f}, {47, true, TOGETHER_YARDS}};
    std::vector<std::uint32_t> const levels =
        PartyLevelsWalkingWith(60, members, true, TOGETHER_YARDS);
    Check("a seat on the line still walks with the walker", LowestPartyLevel(levels) == 47);
}

void ALowSeatWalkingAloneIsJudgedAtItsOwnLevel()
{
    // The seat walking to the door on its own, its raid's head far away.
    std::vector<PartyMemberReach> members = {{60, true, 2260.f}, {60, false, 0.f}};
    std::vector<std::uint32_t> const levels =
        PartyLevelsWalkingWith(36, members, true, TOGETHER_YARDS);
    Check("a lone seat counts only itself", levels.size() == 1 && levels[0] == 36);
}

}  // namespace

int main()
{
    ARaidHeadIsJudgedAtTheLevelOfWhoWalksWithHim();
    TheMeasuredDefectFlaggedTheZone();
    AFivePartyCountsEveryMemberWhereverItIs();
    ARaidSeatBesideTheWalkerCounts();
    ALowSeatWalkingAloneIsJudgedAtItsOwnLevel();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("a raid's road is judged at the level of whoever walks it\n");
    return EXIT_SUCCESS;
}
