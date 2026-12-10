/*
 * A family's tank or healer in a guild run (wow-overseer issue 784).
 *
 * The operator, 2026-10-10: a family's tank and healer may take guild-run
 * seats while their own family has no campaign run going, and are never
 * pulled from a family campaign. Before this every family member a finder-run
 * row named refused the whole run. These pin who of the roster a row may
 * seat, and the word a refusal gives.
 *
 * Compiles against the pure decision file and nothing from AzerothCore.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>

using OverseerDecisions::GuildFinderFamilyFacts;
using OverseerDecisions::GuildFinderFamilySeat;
using OverseerDecisions::GuildFinderFamilySeatOf;
using OverseerDecisions::GuildFinderFamilySeatWord;
using OverseerDecisions::GuildFinderFamilyCarryMember;
using OverseerDecisions::GuildFinderFamilyCarryReady;
using OverseerDecisions::GuildFinderMayLeaveRaid;
using OverseerDecisions::GuildSeat;
using OverseerDecisions::RaidRunPhase;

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

GuildFinderFamilyFacts Family(GuildSeat seat)
{
    GuildFinderFamilyFacts f;
    f.onRoster = true;
    f.seat = seat;
    return f;
}

void AGuildmateIsNotTheRostersToJudge()
{
    GuildFinderFamilyFacts f;
    f.seat = GuildSeat::Damage;
    Check("a guildmate off the roster is seated as before",
          GuildFinderFamilySeatOf(f) == GuildFinderFamilySeat::NotFamily);
    Check("and says nothing", std::string(GuildFinderFamilySeatWord(GuildFinderFamilySeatOf(f))).empty());
}

void AnIdleFamilysHealerOrTankIsLent()
{
    Check("an idle family's healer is lent to the healer seat",
          GuildFinderFamilySeatOf(Family(GuildSeat::Healer)) == GuildFinderFamilySeat::Lent);
    Check("an idle family's tank is lent to the tank seat",
          GuildFinderFamilySeatOf(Family(GuildSeat::Tank)) == GuildFinderFamilySeat::Lent);
    Check("a lent member refuses nothing",
          std::string(GuildFinderFamilySeatWord(GuildFinderFamilySeat::Lent)).empty());
}

void NeverFromACampaign()
{
    GuildFinderFamilyFacts f = Family(GuildSeat::Healer);
    f.familyCampaign = true;
    Check("a family whose campaign is armed or running lends nobody",
          GuildFinderFamilySeatOf(f) == GuildFinderFamilySeat::Campaign);
    Check("and the refusal says so",
          std::string(GuildFinderFamilySeatWord(GuildFinderFamilySeatOf(f))).find("campaign") !=
              std::string::npos);
}

void NeverTheHead()
{
    GuildFinderFamilyFacts f = Family(GuildSeat::Tank);
    f.head = true;
    Check("the family's head stays with the party that follows it",
          GuildFinderFamilySeatOf(f) == GuildFinderFamilySeat::Head);
    Check("with a word", *GuildFinderFamilySeatWord(GuildFinderFamilySeat::Head) != '\0');
}

void NeverADamageSeat()
{
    Check("a family member is not lent to a damage seat",
          GuildFinderFamilySeatOf(Family(GuildSeat::Damage)) == GuildFinderFamilySeat::DamageSeat);
    Check("with a word", *GuildFinderFamilySeatWord(GuildFinderFamilySeat::DamageSeat) != '\0');
}

void AnExplicitFamilyCarrySeatsItsHeadAndDamage()
{
    GuildFinderFamilyFacts head = Family(GuildSeat::Tank);
    head.head = true;
    head.familyCarry = true;
    Check("the explicit carry may seat its head",
          GuildFinderFamilySeatOf(head) == GuildFinderFamilySeat::Lent);
    GuildFinderFamilyFacts damage = Family(GuildSeat::Damage);
    damage.familyCarry = true;
    Check("the explicit carry may seat family damage",
          GuildFinderFamilySeatOf(damage) == GuildFinderFamilySeat::Lent);
    damage.familyCampaign = true;
    Check("an active campaign still refuses the carry",
          GuildFinderFamilySeatOf(damage) == GuildFinderFamilySeat::Campaign);
}

void OnlyTheWholeValidatedCarryGetsTheException()
{
    std::vector<GuildFinderFamilyCarryMember> members = {
        {"Head", "Head", "guild carry", 1, 60, true, GuildSeat::Tank},
        {"Heal", "Head", "guild carry", 1, 60, false, GuildSeat::Healer},
        {"One", "Head", "guild carry", 1, 60, false, GuildSeat::Damage},
        {"Two", "Head", "guild carry", 1, 60, false, GuildSeat::Damage},
        {"Guest", "", "quest", 1, 47, false, GuildSeat::Damage},
    };
    Check("one actual under-level guildmate with four capped family members",
          GuildFinderFamilyCarryReady(true, members, "Two"));
    Check("ordinary source cannot claim a family carry",
          !GuildFinderFamilyCarryReady(false, members, "Two"));
    members[4].level = 50;
    Check("a guest at 50 gets no carry", !GuildFinderFamilyCarryReady(true, members, "Two"));
    members[4].level = 47;
    members[0].head = false;
    Check("the head must be seated", !GuildFinderFamilyCarryReady(true, members, "Two"));
    members[0].head = true;
    members[3].job = "quest";
    Check("all family seats must hold the real carry job",
          !GuildFinderFamilyCarryReady(true, members, "Two"));
}

void ARaidSeatMayLeaveWhenTheRunRests()
{
    Check("a member in its family raid may leave it in IDLE",
          GuildFinderMayLeaveRaid(true, RaidRunPhase::Idle));
    Check("a member in its family raid may leave it in FORM",
          GuildFinderMayLeaveRaid(true, RaidRunPhase::Form));
    Check("a member in its family raid may leave it in RESTAGE",
          GuildFinderMayLeaveRaid(true, RaidRunPhase::Restage));
    Check("a member in its family raid may not leave it in ASSEMBLE",
          !GuildFinderMayLeaveRaid(true, RaidRunPhase::Assemble));
    Check("a member in its family raid may not leave it in ENTER",
          !GuildFinderMayLeaveRaid(true, RaidRunPhase::Enter));
    Check("a member in its family raid may not leave it in HOLD",
          !GuildFinderMayLeaveRaid(true, RaidRunPhase::Hold));
    Check("a member in its family raid may not leave it in CLEAR",
          !GuildFinderMayLeaveRaid(true, RaidRunPhase::Clear));
    Check("a member in its family raid may not leave it in RECOVER",
          !GuildFinderMayLeaveRaid(true, RaidRunPhase::Recover));
    Check("a member not in its family raid may not leave it in IDLE",
          !GuildFinderMayLeaveRaid(false, RaidRunPhase::Idle));
    Check("a member not in its family raid may not leave it in FORM",
          !GuildFinderMayLeaveRaid(false, RaidRunPhase::Form));
    Check("a member not in its family raid may not leave it in ASSEMBLE",
          !GuildFinderMayLeaveRaid(false, RaidRunPhase::Assemble));
}

} // namespace

int main()
{
    AGuildmateIsNotTheRostersToJudge();
    AnIdleFamilysHealerOrTankIsLent();
    NeverFromACampaign();
    NeverTheHead();
    NeverADamageSeat();
    AnExplicitFamilyCarrySeatsItsHeadAndDamage();
    OnlyTheWholeValidatedCarryGetsTheException();
    ARaidSeatMayLeaveWhenTheRunRests();
    if (failures)
    {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("guild finder family seat: all checks passed\n");
    return 0;
}
