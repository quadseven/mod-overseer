/*
 * The guild: what it covers, what it is short of, and who is worth asking.
 *
 * WHAT THIS FILE IS ACTUALLY PROTECTING, because it is not "the functions
 * return the right values". It is the claim in the header that this module does
 * not score players. Every assertion below is about a HOLE - a profession
 * nobody holds, a service no class brings, a role nobody can fill - and none of
 * them is about one candidate being better than another. If somebody later adds
 * a number that sorts characters by gear, or by money, or by played time, the
 * shape of these tests is what should make that look out of place.
 *
 * THE FAMILY BELOW IS THE REAL ONE, and its shape is why several of these cases
 * are interesting rather than arbitrary. Five characters, levels 34 to 38,
 * professions spread deliberately across ten of the eleven primaries. That
 * spread is what makes the profession gap exactly one row long, and a test
 * asserting "there are gaps" rather than "there is precisely this one" would
 * pass just as happily against a family rearranged into nonsense.
 *
 * It compiles src/overseer_decisions.cpp and this file and NOTHING ELSE, with
 * no include path into a core. If a core type ever gets into one of these
 * decisions, this stops compiling.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using OverseerDecisions::ClassService;
using OverseerDecisions::GUILD_PROFESSION_COUNT;
using OverseerDecisions::GUILD_RANK_FOUNDER;
using OverseerDecisions::GUILD_RANK_MASTER;
using OverseerDecisions::GuildFormationAction;
using OverseerDecisions::GuildFormationFacts;
using OverseerDecisions::GuildFormationState;
using OverseerDecisions::GuildFormationStep;
using OverseerDecisions::GuildMemberFacts;
using OverseerDecisions::GuildNeeds;
using OverseerDecisions::GuildNeedsFrom;
using OverseerDecisions::GuildProfessionGaps;
using OverseerDecisions::GuildProfessionView;
using OverseerDecisions::GUILD_MOTD_MAX;
using OverseerDecisions::GuildMotdClean;
using OverseerDecisions::GuildMotdFacts;
using OverseerDecisions::GuildMotdVerdictFor;
using OverseerDecisions::GuildPromoteFacts;
using OverseerDecisions::GuildPromoteVerdictFor;
using OverseerDecisions::GuildRemoveFacts;
using OverseerDecisions::GuildRemoveRefusal;
using OverseerDecisions::GuildRemoveRefusalSaid;
using OverseerDecisions::GuildRemoveVerdictFor;
using OverseerDecisions::GuildRequest;
using OverseerDecisions::GuildRole;
using OverseerDecisions::GuildRoleGaps;
using OverseerDecisions::GuildService;
using OverseerDecisions::GuildServiceGaps;
using OverseerDecisions::GuildVerb;
using OverseerDecisions::NextGuildFormationStep;
using OverseerDecisions::ParseGuildRequest;
using OverseerDecisions::ProfessionCover;
using OverseerDecisions::ProfessionHolding;
using OverseerDecisions::ProfessionName;
using OverseerDecisions::RecruitBand;
using OverseerDecisions::RecruitBandFrom;
using OverseerDecisions::RecruitCandidate;
using OverseerDecisions::RecruitDiscovery;
using OverseerDecisions::RecruitDiscoveryFrom;
using OverseerDecisions::RecruitNeed;
using OverseerDecisions::RecruitPick;
using OverseerDecisions::RecruitShortlistReport;
using OverseerDecisions::RecruitShortlistReportFor;
using OverseerDecisions::RecruitPolicy;
using OverseerDecisions::RecruitRefusal;
using OverseerDecisions::RecruitShortlist;
using OverseerDecisions::RecruitVerdict;
using OverseerDecisions::RecruitVerdictFor;

namespace
{

// The skill ids this module already prints beside every profession it logs,
// spelled here so a failure reads as a profession rather than as a number. The
// same habit as tests/test_professions.cpp, extended by the three the guild
// question needs and that one did not.
unsigned const BLACKSMITHING = 164;
unsigned const LEATHERWORKING = 165;
unsigned const ALCHEMY = 171;
unsigned const HERBALISM = 182;
unsigned const MINING = 186;
unsigned const TAILORING = 197;
unsigned const ENGINEERING = 202;
unsigned const ENCHANTING = 333;
unsigned const SKINNING = 393;
unsigned const JEWELCRAFTING = 755;
unsigned const INSCRIPTION = 773;

unsigned const WARRIOR = 1;
unsigned const PALADIN = 2;
unsigned const HUNTER = 3;
unsigned const ROGUE = 4;
unsigned const PRIEST = 5;
unsigned const SHAMAN = 7;
unsigned const MAGE = 8;
unsigned const WARLOCK = 9;
unsigned const DRUID = 11;

unsigned const HORDE = 1;
unsigned const ALLIANCE = 0;

int failures = 0;

void Check(char const* what, bool held)
{
    if (held)
        return;
    ++failures;
    std::printf("FAIL %s\n", what);
}

void CheckUnsigned(char const* what, unsigned got, unsigned want)
{
    if (got == want)
        return;
    ++failures;
    std::printf("FAIL %s: expected %u, got %u\n", what, want, got);
}

void CheckString(char const* what, std::string const& got, std::string const& want)
{
    if (got == want)
        return;
    ++failures;
    std::printf("FAIL %s: expected [%s], got [%s]\n", what, want.c_str(), got.c_str());
}

GuildMemberFacts Member(char const* name, unsigned classId, unsigned level,
                        unsigned firstSkill, unsigned firstValue,
                        unsigned secondSkill, unsigned secondValue)
{
    GuildMemberFacts member;
    member.name = name;
    member.classId = classId;
    member.level = level;
    if (firstSkill != 0)
    {
        ProfessionHolding first;
        first.skill = firstSkill;
        first.value = firstValue;
        member.professions.push_back(first);
    }
    if (secondSkill != 0)
    {
        ProfessionHolding second;
        second.skill = secondSkill;
        second.value = secondValue;
        member.professions.push_back(second);
    }
    return member;
}

// The five, as they actually stand: levels 34 to 38, professions spread across
// ten of the eleven primaries, nobody holding Engineering.
std::vector<GuildMemberFacts> TheFamily()
{
    std::vector<GuildMemberFacts> family;
    family.push_back(Member("Grug", WARRIOR, 36, BLACKSMITHING, 180, MINING, 195));
    family.push_back(Member("Grog", PALADIN, 38, JEWELCRAFTING, 150, INSCRIPTION, 140));
    family.push_back(Member("Bork", ROGUE, 35, LEATHERWORKING, 170, SKINNING, 200));
    family.push_back(Member("Og", MAGE, 34, TAILORING, 165, ENCHANTING, 120));
    family.push_back(Member("Ugga", PRIEST, 37, ALCHEMY, 175, HERBALISM, 190));
    return family;
}

RecruitCandidate Candidate(char const* name, unsigned classId, unsigned level,
                           unsigned firstSkill, unsigned secondSkill)
{
    RecruitCandidate candidate;
    candidate.name = name;
    candidate.classId = classId;
    candidate.level = level;
    candidate.teamId = HORDE;
    if (firstSkill != 0)
    {
        ProfessionHolding first;
        first.skill = firstSkill;
        first.value = 100;
        candidate.professions.push_back(first);
    }
    if (secondSkill != 0)
    {
        ProfessionHolding second;
        second.skill = secondSkill;
        second.value = 100;
        candidate.professions.push_back(second);
    }
    return candidate;
}

// The policy the family recruits by in these tests. Deliberately NOT derived
// from the roster above: that derivation is the defect a private tracker item removed, and
// a fixture that reintroduced it would make every case below agree with a rule
// that no longer exists. The family sits at 34-38, and the band is written here
// as two numbers a person could have typed.
RecruitPolicy FamilyPolicy(unsigned targetSize = 15)
{
    RecruitPolicy policy;
    policy.levelMin = 29;
    policy.levelMax = 43;
    policy.targetSize = targetSize;
    return policy;
}

// The needs the family actually has, at a roster target of fifteen.
GuildNeeds FamilyNeeds()
{
    return GuildNeedsFrom(TheFamily(), HORDE, FamilyPolicy());
}

// A guild six short of its target with every hole already closed, which is the
// shape #508 was measured in on 2026-09-19: 65 members against a target of 71,
// no profession, service or role gap left open, and 376 eligible candidates
// outside it.
//
// WRITTEN OUT RATHER THAN DERIVED FROM A ROSTER, because the interesting facts
// are the two numbers and the three EMPTY gap lists, and sixty-five members
// invented to produce them would say less than this does. A guild that covers
// everything has one reason left to invite anybody, Depth, and Depth is the
// only reason the roster count ever gated.
GuildNeeds AGuildSixShortOfItsTarget()
{
    GuildNeeds needs;
    needs.band.lowest = 29;
    needs.band.highest = 43;
    needs.teamId = HORDE;
    needs.memberCount = 65;
    needs.targetSize = 71;
    return needs;
}

// A pool of candidates nobody can tell apart: guildless, in band, right
// faction, and holding a class and a profession pair the guild above already
// covers, so every one of them is Depth and every one of them ties with every
// other.
//
// THE NAMES ARE ZERO PADDED so that "ascending by name" and "the order they
// were built" are the same order. That is what makes a capped list visibly the
// FIRST n rather than an arbitrary n, which is the half of #508 that made the
// stall permanent rather than merely short.
std::vector<RecruitCandidate> CandidatesNobodyCanTellApart(unsigned howMany)
{
    std::vector<RecruitCandidate> pool;
    for (unsigned i = 0; i < howMany; ++i)
    {
        char name[24];
        std::snprintf(name, sizeof(name), "Recruit%02u", i);
        pool.push_back(Candidate(name, ROGUE, 36, MINING, SKINNING));
    }
    return pool;
}

// What the recruit loop does with a shortlist: walk it in the order the module
// ranked it and take the first name it has not already asked inside its
// thirty-day memory. Empty when every name on the list has been asked, which is
// the pass that does nothing at all.
//
// THAT MEMORY LIVES ENTIRELY IN THE CALLER and no part of it ever reaches this
// module, so this helper is not a rule being tested. It is the other half of
// the system, modelled here only so the length of the list can be shown to
// matter.
std::string FirstNameTheLoopCouldStillAsk(std::vector<RecruitCandidate> const& pool,
                                          std::vector<RecruitPick> const& picks,
                                          std::vector<std::string> const& asked)
{
    for (std::size_t i = 0; i < picks.size(); ++i)
    {
        std::string const& name = pool[picks[i].index].name;
        bool alreadyAsked = false;
        for (std::size_t j = 0; j < asked.size(); ++j)
            alreadyAsked = alreadyAsked || asked[j] == name;
        if (!alreadyAsked)
            return name;
    }
    return "";
}

// -- the view ---------------------------------------------------------------

void TheViewHasARowPerProfessionWhetherOrNotAnybodyHoldsIt()
{
    std::vector<ProfessionCover> const view = GuildProfessionView(TheFamily());

    CheckUnsigned("one row per primary profession",
                  static_cast<unsigned>(view.size()), GUILD_PROFESSION_COUNT);
    CheckUnsigned("eleven primaries, not fourteen", GUILD_PROFESSION_COUNT, 11);

    // Every row carries its own name, so a caller never has to look one up.
    bool named = true;
    for (std::size_t i = 0; i < view.size(); ++i)
        named = named && view[i].name[0] != '\0';
    Check("every row names its profession", named);

    // An empty guild still produces the full view. This is the property that
    // makes the view usable before anybody has been recruited at all.
    std::vector<ProfessionCover> const empty = GuildProfessionView({});
    CheckUnsigned("an empty guild still has eleven rows",
                  static_cast<unsigned>(empty.size()), GUILD_PROFESSION_COUNT);
    CheckUnsigned("and eleven gaps",
                  static_cast<unsigned>(GuildProfessionGaps(empty).size()),
                  GUILD_PROFESSION_COUNT);
}

void TheViewNamesWhoCanMakeThingsAndHowGoodTheyAre()
{
    std::vector<ProfessionCover> const view = GuildProfessionView(TheFamily());

    bool foundSmith = false;
    bool foundEngineering = false;
    for (std::size_t i = 0; i < view.size(); ++i)
    {
        if (view[i].skill == BLACKSMITHING)
        {
            foundSmith = true;
            CheckUnsigned("one blacksmith",
                          static_cast<unsigned>(view[i].holders.size()), 1);
            CheckString("and it is the tank",
                        view[i].holders.empty() ? "" : view[i].holders[0], "Grug");
            CheckUnsigned("at the value he actually has", view[i].best, 180);
        }
        if (view[i].skill == ENGINEERING)
        {
            foundEngineering = true;
            Check("nobody is an engineer", view[i].holders.empty());
            CheckUnsigned("so the best value in it is nothing", view[i].best, 0);
        }
    }
    Check("the view has a blacksmithing row", foundSmith);
    Check("the view has an engineering row even though it is empty", foundEngineering);

    CheckString("a skill that is not a profession is named as such",
                ProfessionName(43), "");
    CheckString("cooking is secondary and therefore not in this list",
                ProfessionName(185), "");
}

// -- what the family is short of --------------------------------------------

void TheFamilysOnlyProfessionHoleIsEngineering()
{
    std::vector<unsigned> const gaps =
        GuildProfessionGaps(GuildProfessionView(TheFamily()));

    // THIS IS THE MEASUREMENT THE WHOLE FEATURE TURNS ON. Ten of eleven
    // covered, by five characters holding two each, which is a deliberate
    // spread rather than an accident - and exactly one hole left in it.
    CheckUnsigned("exactly one profession hole",
                  static_cast<unsigned>(gaps.size()), 1);
    CheckUnsigned("and it is Engineering", gaps.empty() ? 0 : gaps[0], ENGINEERING);
}

void TheFamilyAlreadyCoversEveryRole()
{
    std::vector<GuildRole> const gaps = GuildRoleGaps(TheFamily());

    // Warrior and paladin tank, paladin and priest heal, mage and priest are
    // ranged, warrior and rogue are melee. A five-character family covering all
    // four is worth pinning, because it is the reason the recruiting rule does
    // NOT lead with roles: there is nothing there to lead with.
    CheckUnsigned("no role gaps", static_cast<unsigned>(gaps.size()), 0);

    // And the four are still reachable, so the absence above is a fact about
    // this family rather than a function that never returns anything.
    std::vector<GuildMemberFacts> justARogue;
    justARogue.push_back(Member("Bork", ROGUE, 35, LEATHERWORKING, 170, SKINNING, 200));
    CheckUnsigned("a lone rogue is short of three roles",
                  static_cast<unsigned>(GuildRoleGaps(justARogue).size()), 3);
}

void TheFamilyBringsNoneOfTheThreeServices()
{
    std::vector<GuildService> const gaps = GuildServiceGaps(TheFamily());

    CheckUnsigned("all three services are missing",
                  static_cast<unsigned>(gaps.size()), 3);
    Check("no warlock, so no summoning",
          ClassService(WARLOCK) == GuildService::Summoning);
    Check("no druid, so no battle res",
          ClassService(DRUID) == GuildService::BattleRes);
    Check("no shaman, so no bloodlust",
          ClassService(SHAMAN) == GuildService::Bloodlust);
    Check("and a class with no unique service says so",
          ClassService(ROGUE) == GuildService::None);

    // The family HAS a mage, and a mage is deliberately not on the service
    // list. If somebody adds Portals to that enum, this fails and they have to
    // read the comment saying why it is not there.
    std::vector<GuildMemberFacts> withAWarlock = TheFamily();
    withAWarlock.push_back(Member("Zug", WARLOCK, 36, 0, 0, 0, 0));
    CheckUnsigned("one warlock closes exactly one of the three",
                  static_cast<unsigned>(GuildServiceGaps(withAWarlock).size()), 2);
}

void TheBandIsThePolicyAndNotTheRoster()
{
    // THE WHOLE POINT OF a private tracker item, asserted directly: the band is what the
    // policy says, and the guild's own levels do not enter into it. The family
    // used in these tests is levels 34-38; the policy below says 10-60 and the
    // band that comes out says 10-60.
    RecruitPolicy wide;
    wide.levelMin = 10;
    wide.levelMax = 60;
    RecruitBand const band = RecruitBandFrom(wide);
    CheckUnsigned("the floor is the configured floor", band.lowest, 10);
    CheckUnsigned("the ceiling is the configured ceiling", band.highest, 60);

    GuildNeeds const needs = GuildNeedsFrom(TheFamily(), HORDE, wide);
    CheckUnsigned("and the needs carry that band, not one built from members",
                  needs.band.lowest, 10);
    CheckUnsigned("at the top end too", needs.band.highest, 60);
    CheckUnsigned("the target size comes from the policy as well",
                  needs.targetSize, wide.targetSize);

    RecruitBand const none = RecruitBandFrom(RecruitPolicy{});
    CheckUnsigned("an unset policy has no floor", none.lowest, 0);
    CheckUnsigned("and no ceiling", none.highest, 0);
}

void AnUpsideDownBandAdmitsEverybodyRatherThanNobody()
{
    // A floor above the ceiling is a typo, and the two gates would refuse every
    // character alive. The only symptom would be an empty shortlist, which is
    // precisely the failure that took a day to find. So the ceiling is dropped:
    // recruiting too widely is a mistake somebody notices.
    RecruitPolicy inverted;
    inverted.levelMin = 55;
    inverted.levelMax = 20;
    RecruitBand const band = RecruitBandFrom(inverted);
    CheckUnsigned("the floor the operator typed is kept", band.lowest, 55);
    CheckUnsigned("the impossible ceiling is dropped rather than honoured",
                  band.highest, 0);
}

void EachEndOfTheBandGatesOnItsOwn()
{
    std::vector<GuildMemberFacts> const family = TheFamily();

    // A FLOOR WITH NO CEILING STILL REFUSES BELOW THE FLOOR. This used to be
    // wrong in the direction that matters: both gates hung off the CEILING
    // being set, so a floor-only policy admitted every level 1 character on the
    // realm - including, on the live realm, an unguilded level 1 DRUID
    // belonging to the auction-house bot.
    RecruitPolicy floorOnly;
    floorOnly.levelMin = 10;
    floorOnly.targetSize = 15;
    GuildNeeds const open = GuildNeedsFrom(family, HORDE, floorOnly);

    RecruitCandidate const tooLow = Candidate("Pip", DRUID, 1, 0, 0);
    Check("a level 1 is refused by a floor-only policy",
          RecruitVerdictFor(tooLow, open).refusal == RecruitRefusal::BelowBand);

    RecruitCandidate const veryHigh = Candidate("Zug", DRUID, 200, 0, 0);
    Check("and nothing is too high when no ceiling was set",
          RecruitVerdictFor(veryHigh, open).invite);

    // The mirror: a ceiling with no floor gates only at the top.
    RecruitPolicy ceilingOnly;
    ceilingOnly.levelMax = 60;
    ceilingOnly.targetSize = 15;
    GuildNeeds const capped = GuildNeedsFrom(family, HORDE, ceilingOnly);
    Check("a level 1 is admitted when no floor was set",
          RecruitVerdictFor(tooLow, capped).invite);
    Check("and the ceiling still refuses above it",
          RecruitVerdictFor(veryHigh, capped).refusal == RecruitRefusal::AboveBand);
}

void APolicyWideEnoughReachesThePopulationTheRosterRelativeBandMissed()
{
    // THE LIVE FAILURE, AS A TEST. Measured on wow-dev 2026-09-13: the family
    // stood at 43/45/47/47/48, the old rule built [38, 53] from that, and the
    // unguilded realm held 353 characters between 10 and 37 and NOT ONE between
    // 38 and 54. Every one of those 353 was refused BelowBand, and the only
    // thing anybody saw was an empty shortlist.
    std::vector<GuildMemberFacts> cave;
    cave.push_back(Member("Bork", ROGUE, 43, SKINNING, 12, 0, 0));
    cave.push_back(Member("Grog", PALADIN, 45, MINING, 1, 0, 0));
    cave.push_back(Member("Grug", WARRIOR, 47, MINING, 8, 0, 0));
    cave.push_back(Member("Og", MAGE, 47, TAILORING, 100, ENCHANTING, 90));
    cave.push_back(Member("Ugga", PRIEST, 48, HERBALISM, 132, 0, 0));

    // A level 22 druid: the shape of most of that 353, and a class that closes
    // one of the three service holes this family actually has.
    RecruitCandidate const lowDruid = Candidate("Sprout", DRUID, 22, 0, 0);

    RecruitPolicy asItWas;          // what [38, 53] amounted to
    asItWas.levelMin = 38;
    asItWas.levelMax = 53;
    asItWas.targetSize = 15;
    Check("the band that sat in the population hole refused them",
          RecruitVerdictFor(lowDruid, GuildNeedsFrom(cave, HORDE, asItWas))
              .refusal == RecruitRefusal::BelowBand);

    RecruitPolicy asShipped;        // the defaults this change ships
    asShipped.levelMin = 10;
    asShipped.levelMax = 60;
    asShipped.targetSize = 40;
    RecruitVerdict const now =
        RecruitVerdictFor(lowDruid, GuildNeedsFrom(cave, HORDE, asShipped));
    Check("the shipped defaults invite them", now.invite);
    Check("and for the battle resurrection nobody in the family brings",
          now.need == RecruitNeed::Service);

    // AND THE SIZE GATE MOVED WITH IT. Five members against a target of 15 left
    // ten reachable seats; against 40 it leaves thirty-five. This gates the
    // INVITE path, so it is the difference between a guild that can reach a
    // raid roster and one that refuses at fifteen however often it is asked.
    GuildNeeds const full = GuildNeedsFrom(cave, HORDE, asShipped);
    CheckUnsigned("the roster is five", full.memberCount, 5);
    CheckUnsigned("against a target of forty", full.targetSize, 40);
}

// -- the gates ---------------------------------------------------------------

void SomebodyElsesGuildMemberIsNeverTaken()
{
    GuildNeeds const needs = FamilyNeeds();

    // The strongest candidate this rule could ever see: an engineer, in band,
    // right faction, closing the one profession hole the family has. Refused
    // anyway, because they already have a guild. THAT IS THE POACHING RULE, and
    // it is asserted against the best case rather than a weak one on purpose.
    RecruitCandidate engineer = Candidate("Sprok", HUNTER, 36, ENGINEERING, MINING);
    engineer.guildId = 41;

    RecruitVerdict const verdict = RecruitVerdictFor(engineer, needs);
    Check("not invited", !verdict.invite);
    Check("and the reason is the guild they already have",
          verdict.refusal == RecruitRefusal::AlreadyGuilded);
    Check("with a sentence a person can read", !verdict.said.empty());

    // The same character with no guild is the one this rule wants most.
    engineer.guildId = 0;
    RecruitVerdict const free = RecruitVerdictFor(engineer, needs);
    Check("unguilded, the same character is invited", free.invite);
    Check("for the profession", free.need == RecruitNeed::Profession);
    CheckUnsigned("and it names Engineering", free.closes, ENGINEERING);
}

void TheGatesAreAskedInOrderAndEveryRefusalNamesItself()
{
    GuildNeeds const needs = FamilyNeeds();

    RecruitCandidate gone = Candidate("Husk", HUNTER, 36, ENGINEERING, 0);
    gone.gone = true;
    Check("a deleted character is refused",
          RecruitVerdictFor(gone, needs).refusal == RecruitRefusal::Gone);

    RecruitCandidate stranger = Candidate("Elar", HUNTER, 36, ENGINEERING, 0);
    stranger.teamId = ALLIANCE;
    Check("the other faction is refused, because the core would refuse it too",
          RecruitVerdictFor(stranger, needs).refusal == RecruitRefusal::OtherFaction);

    RecruitCandidate low = Candidate("Tiny", HUNTER, 8, ENGINEERING, 0);
    Check("too low to go where the guild goes",
          RecruitVerdictFor(low, needs).refusal == RecruitRefusal::BelowBand);

    RecruitCandidate high = Candidate("Tall", HUNTER, 70, ENGINEERING, 0);
    Check("too high to be doing what it does",
          RecruitVerdictFor(high, needs).refusal == RecruitRefusal::AboveBand);

    // Joinable, in band, right faction, and brings nothing: a rogue, when the
    // guild already has one and has no role or service hole a rogue could fill.
    // NOT A JUDGEMENT ABOUT THE CHARACTER, and the refusals are worded that way.
    RecruitCandidate const spare = Candidate("Snik", ROGUE, 36, MINING, SKINNING);

    GuildNeeds full = FamilyNeeds();
    full.targetSize = 5;  // no room for depth
    Check("a full roster refuses on the roster, not on the character",
          RecruitVerdictFor(spare, full).refusal == RecruitRefusal::RosterFull);

    GuildNeeds noTarget = FamilyNeeds();
    noTarget.targetSize = 0;  // no bench wanted at all
    Check("and with no bench wanted, the reason is that nothing is missing",
          RecruitVerdictFor(spare, noTarget).refusal == RecruitRefusal::NothingMissing);

    GuildNeeds roomy = FamilyNeeds();
    roomy.targetSize = 6;
    RecruitVerdict const bench = RecruitVerdictFor(spare, roomy);
    Check("with room, the same character is bench depth", bench.invite);
    Check("and the need says so", bench.need == RecruitNeed::Depth);

    // Every answer this function can give carries a sentence, on an invitation
    // and on a refusal alike. A name that appears on a list without a reason,
    // or vanishes from one without a reason, is the next bug.
    RecruitCandidate const cases[] = {gone, stranger, low, high, spare};
    bool allSaid = true;
    for (std::size_t i = 0; i < 5; ++i)
        allSaid = allSaid && !RecruitVerdictFor(cases[i], needs).said.empty();
    Check("every verdict says why", allSaid);
}

void TheNeedTiersAreInTheOrderTheHeaderClaims()
{
    GuildNeeds const needs = FamilyNeeds();

    // A warlock with no professions: closes a service and nothing else.
    RecruitCandidate const summoner = Candidate("Zug", WARLOCK, 36, 0, 0);
    RecruitVerdict const service = RecruitVerdictFor(summoner, needs);
    Check("a warlock is invited", service.invite);
    Check("for the service it alone brings", service.need == RecruitNeed::Service);

    // The same warlock holding Engineering is invited for the PROFESSION, the
    // higher tier. This is the one contestable judgement in the section and it
    // is pinned here so reordering it is a visible change rather than a quiet
    // one.
    RecruitCandidate const both = Candidate("Zug", WARLOCK, 36, ENGINEERING, 0);
    Check("profession beats service",
          RecruitVerdictFor(both, needs).need == RecruitNeed::Profession);
    Check("and the enum agrees with the prose",
          RecruitNeed::Profession > RecruitNeed::Service
              && RecruitNeed::Service > RecruitNeed::Role
              && RecruitNeed::Role > RecruitNeed::Depth);

    // A role gap only outranks depth. Built against a one-member guild so there
    // is a role hole to close at all.
    std::vector<GuildMemberFacts> justAMage;
    justAMage.push_back(Member("Og", MAGE, 34, TAILORING, 165, ENCHANTING, 120));
    GuildNeeds const thin = GuildNeedsFrom(justAMage, HORDE, FamilyPolicy(10));
    RecruitCandidate const tank = Candidate("Grug", WARRIOR, 34, 0, 0);
    Check("a tank for a guild with none is invited for the role",
          RecruitVerdictFor(tank, thin).need == RecruitNeed::Role);
}

// -- the shortlist -----------------------------------------------------------

void OneHoleTakesOneCandidateAndNotThree()
{
    GuildNeeds const needs = FamilyNeeds();

    // Three engineers against one engineering hole. The first is taken FOR the
    // hole; the other two have to earn their place some other way, because
    // after the first pick the hole is closed. Running the verdict over each
    // candidate independently and sorting would invite all three for the same
    // reason.
    std::vector<RecruitCandidate> candidates;
    candidates.push_back(Candidate("Cogwin", HUNTER, 36, ENGINEERING, MINING));
    candidates.push_back(Candidate("Boltz", HUNTER, 35, ENGINEERING, MINING));
    candidates.push_back(Candidate("Sprok", HUNTER, 37, ENGINEERING, MINING));

    std::vector<RecruitPick> const picks = RecruitShortlist(candidates, needs, 3);
    CheckUnsigned("all three are still worth having",
                  static_cast<unsigned>(picks.size()), 3);

    unsigned professionPicks = 0;
    for (std::size_t i = 0; i < picks.size(); ++i)
        if (picks[i].verdict.need == RecruitNeed::Profession)
            ++professionPicks;
    CheckUnsigned("but only one of them is the engineer this guild needed",
                  professionPicks, 1);

    // And it is the first by name, because nothing here can tell three level-36
    // hunter engineers apart and the rule refuses to pretend otherwise.
    CheckString("ties break by name, so the answer is the same every run",
                candidates[picks[0].index].name, "Boltz");
}

void APickClosesEveryHoleItFillsAndNotOnlyTheNamedOne()
{
    GuildNeeds const needs = FamilyNeeds();

    // An engineer who is also a warlock is picked for the profession, the
    // higher tier. The summoning hole has to close with them anyway, or the
    // next warlock is invited for a service this guild now has.
    std::vector<RecruitCandidate> candidates;
    candidates.push_back(Candidate("Zug", WARLOCK, 36, ENGINEERING, 0));
    candidates.push_back(Candidate("Morg", WARLOCK, 35, 0, 0));

    std::vector<RecruitPick> const picks = RecruitShortlist(candidates, needs, 2);
    CheckUnsigned("both are invited", static_cast<unsigned>(picks.size()), 2);
    Check("the first for the profession",
          picks[0].verdict.need == RecruitNeed::Profession);
    CheckString("and it is the one holding it",
                candidates[picks[0].index].name, "Zug");
    Check("the second is not invited for a service the first already brought",
          picks[1].verdict.need != RecruitNeed::Service);
}

void TheShortlistStopsAtTheCapAndAtAFullRoster()
{
    GuildNeeds const needs = FamilyNeeds();

    std::vector<RecruitCandidate> candidates;
    candidates.push_back(Candidate("Cogwin", HUNTER, 36, ENGINEERING, MINING));
    candidates.push_back(Candidate("Zug", WARLOCK, 36, 0, 0));
    candidates.push_back(Candidate("Faun", DRUID, 35, 0, 0));
    candidates.push_back(Candidate("Thrak", SHAMAN, 37, 0, 0));

    CheckUnsigned("the cap binds",
                  static_cast<unsigned>(RecruitShortlist(candidates, needs, 2).size()), 2);
    CheckUnsigned("a cap of nothing invites nobody",
                  static_cast<unsigned>(RecruitShortlist(candidates, needs, 0).size()), 0);

    // THE OPEN SEAT COUNT NO LONGER SHORTENS THE LIST (#508). The family is
    // five against a target of seven, so two seats are open, and a shortlist of
    // ten still names all four candidates worth asking. A shortlist is a list
    // of names worth asking and not a batch of invitations about to be sent:
    // the invite verb re-reads the live roster and refuses RosterFull at the
    // target on its own, and the caller sends one invitation a pass whatever
    // the list's length.
    GuildNeeds small = FamilyNeeds();
    small.targetSize = 7;
    CheckUnsigned("but a roster short of its target does not shorten the list",
                  static_cast<unsigned>(RecruitShortlist(candidates, small, 10).size()), 4);

    // A roster AT its target is still an empty shortlist, because
    // RecruitVerdictFor refuses every candidate RosterFull before any reason to
    // invite them is reached. That gate is untouched and is the one that keeps
    // a guild from over-recruiting.
    GuildNeeds full = FamilyNeeds();
    full.targetSize = 5;
    CheckUnsigned("a roster at its target shortlists nobody",
                  static_cast<unsigned>(RecruitShortlist(candidates, full, 10).size()), 0);

    // Everybody already guilded is nobody to invite, however many of them there
    // are. This is the realm's already-guilded population in miniature.
    std::vector<RecruitCandidate> guilded = candidates;
    for (std::size_t i = 0; i < guilded.size(); ++i)
        guilded[i].guildId = 41 + static_cast<unsigned>(i);
    CheckUnsigned("a pool of other guilds members yields an empty shortlist",
                  static_cast<unsigned>(RecruitShortlist(guilded, needs, 10).size()), 0);
}

void TheShortlistFillsToWhatWasAskedForAndNotToTheOpenSeatCount()
{
    GuildNeeds const needs = AGuildSixShortOfItsTarget();
    CheckUnsigned("the fixture leaves six seats open",
                  needs.targetSize - needs.memberCount, 6);

    std::vector<RecruitCandidate> const pool = CandidatesNobodyCanTellApart(40);

    // THE DEFECT, AS A NUMBER. Asked for twenty, this used to return exactly
    // six, one per open seat, because the roster was simulated as filling while
    // the list was built and Depth is only ever a reason to invite while the
    // roster is under its target. What the caller asked for never got a look
    // in.
    std::vector<RecruitPick> const picks = RecruitShortlist(pool, needs, 20);
    CheckUnsigned("twenty asked for is twenty returned, not one per open seat",
                  static_cast<unsigned>(picks.size()), 20);

    bool allDepth = true;
    for (std::size_t i = 0; i < picks.size(); ++i)
        allDepth = allDepth && picks[i].verdict.need == RecruitNeed::Depth;
    Check("and every one of them is bench depth, the tier the count gated",
          allDepth);

    // Nobody is named twice, and the list still terminates when the pool runs
    // out before the cap does. With the roster count no longer rising as the
    // list is built, those two are the only things left stopping the sweep.
    bool distinct = true;
    for (std::size_t i = 0; i < picks.size(); ++i)
        for (std::size_t j = i + 1; j < picks.size(); ++j)
            distinct = distinct && picks[i].index != picks[j].index;
    Check("no candidate is shortlisted twice", distinct);
    CheckUnsigned("asked for more names than exist, it returns the ones that do",
                  static_cast<unsigned>(RecruitShortlist(pool, needs, 100).size()), 40);
}

void AWiderShortlistIsWhatRoutesRoundNamesThisModuleCannotSee()
{
    GuildNeeds const needs = AGuildSixShortOfItsTarget();
    std::vector<RecruitCandidate> const pool = CandidatesNobodyCanTellApart(40);

    // The six alphabetically-first names, already asked inside the caller's
    // thirty-day memory. That is the live fixture: eight invitations went out
    // in strict name order over half an hour, every one of them accepted, and
    // then the next list came back holding only names that had already been
    // spent.
    std::vector<std::string> asked;
    for (unsigned i = 0; i < 6; ++i)
        asked.push_back(pool[i].name);

    // THE STALL, REPRODUCED. A list exactly as long as the open seat count is
    // the same six names every run, ties being broken by name, so a caller that
    // has already asked those six has nothing left to do - this pass, the next
    // one, and every one after it until the memory expires. Nothing reports a
    // fault: the guild simply stops growing.
    CheckString("a list the width of the open seats leaves the caller nothing to do",
                FirstNameTheLoopCouldStillAsk(pool, RecruitShortlist(pool, needs, 6), asked),
                "");

    // THE FIX, STATED AS THE THING IT BUYS. The module still cannot see that
    // memory and still excludes nobody for it. What it can do is hand back more
    // names than there are seats, so that a run of already-asked names at the
    // top of the list does not exhaust it.
    CheckString("the same pool asked for twenty gives it the seventh name instead",
                FirstNameTheLoopCouldStillAsk(pool, RecruitShortlist(pool, needs, 20), asked),
                "Recruit06");
}

// THE POOL IS THE RANDOM-BOT POPULATION, AND THE FAMILY IS NOT IN IT (#525).
// Every candidate below passes every recruit gate - unguilded, alive, horde,
// in the band - and the first two would be the very first picks, because each
// fills the one profession hole the family has. Discovery has to drop them
// anyway: one is on an account that is not a random bot, the other is a name
// on overseer_roster, and the roster check holds even on an account that
// passes the prefix test.
void DiscoveryKeepsOnlyRandomBotsAndNeverTheRoster()
{
    GuildNeeds const needs = FamilyNeeds();

    RecruitCandidate person = Candidate("Aelith", HUNTER, 36, ENGINEERING, 0);
    person.randomBotAccount = false;
    RecruitCandidate family = Candidate("Brakk", HUNTER, 36, ENGINEERING, 0);
    family.randomBotAccount = true;
    family.onRoster = true;
    RecruitCandidate bot = Candidate("Sprok", HUNTER, 36, ENGINEERING, 0);
    bot.randomBotAccount = true;
    // The default is the fail-closed one: a candidate nobody read the account
    // of is not a random bot.
    RecruitCandidate unread = Candidate("Zaxx", HUNTER, 36, ENGINEERING, 0);

    std::vector<RecruitCandidate> const found = {person, family, bot, unread};

    // Without discovery, the shortlist would name the person first: that is
    // the hole this closes, and the reason the test is not vacuous.
    std::vector<RecruitPick> const raw = RecruitShortlist(found, needs, 1);
    Check("without discovery the person tops the shortlist",
          raw.size() == 1 && found[raw[0].index].name == "Aelith");

    RecruitDiscovery const discovery = RecruitDiscoveryFrom(found);
    Check("only the random bot is kept",
          discovery.kept.size() == 1 && discovery.kept[0].name == "Sprok");
    Check("the person and the unread account count as not random bots",
          discovery.notRandomBot == 2);
    Check("the roster name counts as on the roster", discovery.onRoster == 1);

    std::vector<RecruitPick> const picks = RecruitShortlist(discovery.kept, needs, 10);
    bool clean = true;
    for (RecruitPick const& pick : picks)
    {
        std::string const& name = discovery.kept[pick.index].name;
        clean = clean && name != "Aelith" && name != "Brakk" && name != "Zaxx";
    }
    Check("no dropped candidate reaches the shortlist", clean);
    Check("the random bot is still the pick",
          picks.size() == 1 && discovery.kept[picks[0].index].name == "Sprok");

    // A roster name on an account that is not a random bot is counted once,
    // under the roster, the more specific of its two reasons.
    RecruitCandidate both = Candidate("Gorm", HUNTER, 36, 0, 0);
    both.onRoster = true;
    RecruitDiscovery const once = RecruitDiscoveryFrom({both});
    Check("a candidate failing both gates is counted once",
          once.kept.empty() && once.onRoster == 1 && once.notRandomBot == 0);
}

void TheShortlistTakesTheHolesInTheOrderTheyMatter()
{
    GuildNeeds const needs = FamilyNeeds();

    // Deliberately listed worst-first, so an implementation that simply walked
    // the input would get this wrong.
    std::vector<RecruitCandidate> candidates;
    candidates.push_back(Candidate("Snik", ROGUE, 36, MINING, SKINNING));       // depth
    candidates.push_back(Candidate("Thrak", SHAMAN, 37, 0, 0));                 // service
    candidates.push_back(Candidate("Cogwin", HUNTER, 36, ENGINEERING, MINING)); // profession

    std::vector<RecruitPick> const picks = RecruitShortlist(candidates, needs, 3);
    CheckUnsigned("three picks", static_cast<unsigned>(picks.size()), 3);
    Check("the engineer first", picks[0].verdict.need == RecruitNeed::Profession);
    Check("then the shaman", picks[1].verdict.need == RecruitNeed::Service);
    Check("and the rogue last, as depth", picks[2].verdict.need == RecruitNeed::Depth);
    CheckString("the engineer is named", candidates[picks[0].index].name, "Cogwin");
    CheckString("the shaman is named", candidates[picks[1].index].name, "Thrak");
}

void TheShortlistReportsWhyCandidatesWereRefused()
{
    GuildNeeds const needs = FamilyNeeds();
    std::vector<RecruitCandidate> candidates;
    candidates.push_back(Candidate("Guilded", HUNTER, 36, 0, 0));
    candidates.back().guildId = 77;
    candidates.push_back(Candidate("Low", HUNTER, 1, 0, 0));

    RecruitShortlistReport const report =
        RecruitShortlistReportFor(candidates, needs, 3);
    CheckUnsigned("no refused candidate is silently discarded",
                  static_cast<unsigned>(report.refused.size()), 2);
    Check("already guilded has a refusal count",
          report.refused[0].first == RecruitRefusal::AlreadyGuilded
              && report.refused[0].second == 1);
    Check("below-band has a refusal count",
          report.refused[1].first == RecruitRefusal::BelowBand
              && report.refused[1].second == 1);
}

// -- forming it --------------------------------------------------------------

void FormationWaitsForTheFounderBeforeItTriesToCreate()
{
    GuildFormationState state;
    state.wantedName = "Stonefist Kin";
    state.founderName = "Grog";
    state.founders = {"Grog", "Grug", "Bork", "Og", "Ugga"};

    GuildFormationFacts facts;  // nothing exists, nobody is online

    GuildFormationAction const waiting = NextGuildFormationStep(state, facts);
    Check("an offline founder means waiting, not failing",
          waiting.step == GuildFormationStep::WaitForFounder);
    CheckString("and it says why", waiting.said, OverseerDecisions::GuildSaid::FounderOffline);

    facts.founderOnline = true;
    GuildFormationAction const create = NextGuildFormationStep(state, facts);
    Check("once online, create", create.step == GuildFormationStep::Create);
    CheckString("under the founder", create.who, "Grog");
    CheckUnsigned("who is guild master", create.rank, GUILD_RANK_MASTER);
}

void FormationAddsOneFounderAtATimeAndThenStops()
{
    GuildFormationState state;
    state.wantedName = "Stonefist Kin";
    state.founderName = "Grog";
    state.founders = {"Grog", "Grug", "Bork", "Og", "Ugga"};

    GuildFormationFacts facts;
    facts.founderOnline = true;
    facts.ours = true;             // created; Guild::Create added the master
    facts.alreadyIn = {"Grog"};

    // Walk it to stillness the way the profession test walks its assignment:
    // apply what each step says, ask again, and prove it terminates.
    unsigned steps = 0;
    for (; steps < 20; ++steps)
    {
        GuildFormationAction const action = NextGuildFormationStep(state, facts);
        if (action.step == GuildFormationStep::Nothing)
            break;
        Check("every step on the way is an add",
              action.step == GuildFormationStep::Add);
        CheckUnsigned("added as a founder, which is officer", action.rank,
                      GUILD_RANK_FOUNDER);
        facts.alreadyIn.push_back(action.who);
    }
    CheckUnsigned("four founders besides the guild master", steps, 4);
    CheckUnsigned("and all five are in",
                  static_cast<unsigned>(facts.alreadyIn.size()), 5);

    // Asked again, forever, it does nothing. The same idempotence the profession
    // step has, for the same reason: re-running formation must not re-add
    // anybody.
    GuildFormationAction const settled = NextGuildFormationStep(state, facts);
    Check("and it stays done", settled.step == GuildFormationStep::Nothing);
    CheckString("saying so", settled.said, OverseerDecisions::GuildSaid::Formed);

    // A founder who joined by some other route is skipped rather than added
    // twice: only the MISSING half of the comparison can cause anything.
    GuildFormationFacts partial;
    partial.founderOnline = true;
    partial.ours = true;
    partial.alreadyIn = {"Grog", "Grug", "Og"};
    GuildFormationAction const next = NextGuildFormationStep(state, partial);
    Check("the next add is somebody who is not in yet",
          next.step == GuildFormationStep::Add);
    CheckString("and it is the first such, in the order given", next.who, "Bork");
}

void FormationRefusesLoudlyRatherThanWorkingRound()
{
    GuildFormationState state;
    state.wantedName = "Stonefist Kin";
    state.founderName = "Grog";
    state.founders = {"Grog"};

    GuildFormationFacts taken;
    taken.founderOnline = true;
    taken.nameTakenByAnother = true;
    Check("a name somebody else holds is blocked, not worked round",
          NextGuildFormationStep(state, taken).step == GuildFormationStep::Blocked);

    GuildFormationFacts elsewhere;
    elsewhere.founderOnline = true;
    elsewhere.founderInAnotherGuild = true;
    Check("a founder who has joined another guild is blocked",
          NextGuildFormationStep(state, elsewhere).step == GuildFormationStep::Blocked);

    GuildFormationFacts online;
    online.founderOnline = true;

    GuildFormationState nameless = state;
    nameless.wantedName = "";
    Check("a guild with no name is blocked",
          NextGuildFormationStep(nameless, online).step == GuildFormationStep::Blocked);

    GuildFormationState leaderless = state;
    leaderless.founderName = "";
    Check("a guild with no founder is blocked",
          NextGuildFormationStep(leaderless, online).step == GuildFormationStep::Blocked);

    // And every block says which one it was.
    CheckString("a block always says which block it was",
                NextGuildFormationStep(state, taken).said,
                OverseerDecisions::GuildSaid::NameTaken);
    CheckString("and the other one names itself too",
                NextGuildFormationStep(state, elsewhere).said,
                OverseerDecisions::GuildSaid::FounderElsewhere);
}

// -- the row -----------------------------------------------------------------

void TheFiveVerbsParse()
{
    Check("view parses", ParseGuildRequest("view").verb == GuildVerb::View);
    Check("invite parses", ParseGuildRequest("invite").verb == GuildVerb::Invite);
    // The character is in target_arg, so a row that also names one here is
    // saying it twice rather than saying it wrong.
    Check("and a second mention of the name is not a refusal",
          ParseGuildRequest("invite Cogwin").verb == GuildVerb::Invite);
    Check("remove parses", ParseGuildRequest("remove").verb == GuildVerb::Remove);
    Check("and so does remove with the name said twice",
          ParseGuildRequest("remove Cogwin").verb == GuildVerb::Remove);
    Check("remove is case insensitive too",
          ParseGuildRequest("  REMOVE ").verb == GuildVerb::Remove);

    GuildRequest const form = ParseGuildRequest("form Stonefist Kin");
    Check("form parses", form.verb == GuildVerb::Form);
    CheckString("and keeps the whole name, spaces and all", form.name, "Stonefist Kin");

    GuildRequest const shortlist = ParseGuildRequest("shortlist");
    Check("shortlist parses", shortlist.verb == GuildVerb::Shortlist);
    CheckUnsigned("with a default a person can read", shortlist.atMost,
                  OverseerDecisions::GUILD_SHORTLIST_DEFAULT);
    CheckUnsigned("and a count when one is given",
                  ParseGuildRequest("shortlist 3").atMost, 3);

    // Case and surrounding blanks do not matter, the same as every other row
    // this module parses.
    Check("the verb is case insensitive",
          ParseGuildRequest("VIEW").verb == GuildVerb::View);
    Check("and blanks do not matter",
          ParseGuildRequest("   view   ").verb == GuildVerb::View);
    CheckString("a name is trimmed but not otherwise touched",
                ParseGuildRequest("form   Stonefist Kin  ").name, "Stonefist Kin");

    GuildRequest const tabard = ParseGuildRequest("tabard 40 8 1 11 39");
    Check("tabard parses", tabard.verb == GuildVerb::Tabard);
    // In `guild` table order, which is the order EmblemInfo::LoadFromDB reads
    // them. Asserted one at a time rather than as a loop: a transposition
    // between border colour and emblem colour is exactly the bug that would
    // survive a loop comparing the array against itself.
    CheckUnsigned("emblem style first", tabard.emblem[0], 40);
    CheckUnsigned("then emblem colour", tabard.emblem[1], 8);
    CheckUnsigned("then border style", tabard.emblem[2], 1);
    CheckUnsigned("then border colour", tabard.emblem[3], 11);
    CheckUnsigned("and background last", tabard.emblem[4], 39);
}

// -- remove ------------------------------------------------------------------

// A removable member: named, real, in this guild, not family, and on a rung
// below an officer who holds the remove right. Each case below breaks exactly
// one of these, so a failure names the gate that moved.
GuildRemoveFacts Removable()
{
    GuildRemoveFacts facts;
    facts.named = true;
    facts.exists = true;
    facts.inThisGuild = true;
    facts.onRoster = false;
    facts.actorMayRemove = true;
    facts.actorRank = OverseerDecisions::GUILD_RANK_OFFICER;
    facts.targetRank = OverseerDecisions::GUILD_RANK_INITIATE;
    return facts;
}

void ARemoveGoesToTheCoreOnlyWhenEveryGatePasses()
{
    Check("a removable member is sent to the core",
          GuildRemoveVerdictFor(Removable()) == GuildRemoveRefusal::None);

    GuildRemoveFacts master = Removable();
    master.actorRank = GUILD_RANK_MASTER;
    master.targetRank = OverseerDecisions::GUILD_RANK_OFFICER;
    Check("the guild master may remove an officer",
          GuildRemoveVerdictFor(master) == GuildRemoveRefusal::None);

    GuildRemoveFacts unnamed = Removable();
    unnamed.named = false;
    Check("no name is refused", GuildRemoveVerdictFor(unnamed) == GuildRemoveRefusal::NoTarget);

    GuildRemoveFacts ghost = Removable();
    ghost.exists = false;
    Check("an unknown name is refused",
          GuildRemoveVerdictFor(ghost) == GuildRemoveRefusal::NoSuchCharacter);

    GuildRemoveFacts elsewhere = Removable();
    elsewhere.inThisGuild = false;
    Check("a character outside this guild is refused",
          GuildRemoveVerdictFor(elsewhere) == GuildRemoveRefusal::NotInThisGuild);

    GuildRemoveFacts family = Removable();
    family.onRoster = true;
    Check("a roster character is never removed by a row",
          GuildRemoveVerdictFor(family) == GuildRemoveRefusal::OnRoster);

    GuildRemoveFacts noRight = Removable();
    noRight.actorMayRemove = false;
    Check("an actor without the remove right is refused",
          GuildRemoveVerdictFor(noRight) == GuildRemoveRefusal::NoRight);

    GuildRemoveFacts leader = Removable();
    leader.targetRank = GUILD_RANK_MASTER;
    Check("the guild master is never removed",
          GuildRemoveVerdictFor(leader) == GuildRemoveRefusal::TargetIsMaster);

    // Member::IsRankNotLower is `<=`, so the SAME rung is refused as well as a
    // higher one. An off-by-one here would let one officer remove another.
    GuildRemoveFacts peer = Removable();
    peer.targetRank = peer.actorRank;
    Check("a member on the same rung is refused",
          GuildRemoveVerdictFor(peer) == GuildRemoveRefusal::RankNotBelow);
    GuildRemoveFacts above = Removable();
    above.actorRank = OverseerDecisions::GUILD_RANK_MEMBER;
    above.targetRank = OverseerDecisions::GUILD_RANK_VETERAN;
    Check("and a member above the actor is refused",
          GuildRemoveVerdictFor(above) == GuildRemoveRefusal::RankNotBelow);
}

void TheRemoveGatesAreAskedInOrder()
{
    // Everything wrong at once: the FIRST gate is the one reported. The module's
    // own gates come before the core's, so a row naming a family member is
    // refused as family whatever the actor's rank.
    GuildRemoveFacts all;
    Check("no name is asked first",
          GuildRemoveVerdictFor(all) == GuildRemoveRefusal::NoTarget);
    GuildRemoveFacts family = Removable();
    family.onRoster = true;
    family.actorMayRemove = false;
    family.targetRank = GUILD_RANK_MASTER;
    Check("family is asked before any of the core's rules",
          GuildRemoveVerdictFor(family) == GuildRemoveRefusal::OnRoster);
    // And among the core's three, the core's own order: rights, then the
    // guild master, then rank.
    GuildRemoveFacts core = Removable();
    core.actorMayRemove = false;
    core.targetRank = GUILD_RANK_MASTER;
    Check("the right is asked before the guild master",
          GuildRemoveVerdictFor(core) == GuildRemoveRefusal::NoRight);

    // Every refusal names itself, and none carries a quote.
    GuildRemoveRefusal const refusals[] = {
        GuildRemoveRefusal::NoTarget, GuildRemoveRefusal::NoSuchCharacter,
        GuildRemoveRefusal::NotInThisGuild, GuildRemoveRefusal::OnRoster,
        GuildRemoveRefusal::NoRight, GuildRemoveRefusal::TargetIsMaster,
        GuildRemoveRefusal::RankNotBelow};
    bool named = true;
    bool clean = true;
    for (GuildRemoveRefusal refusal : refusals)
    {
        char const* said = GuildRemoveRefusalSaid(refusal);
        named = named && *said;
        for (char const* c = said; *c; ++c)
            clean = clean && *c != 0x27 && *c != 0x22 && *c != 0x5c;
    }
    Check("every remove refusal says something", named);
    Check("and no remove refusal carries a quote", clean);
    CheckString("and None says nothing",
                GuildRemoveRefusalSaid(GuildRemoveRefusal::None), "");
}

void ATabardIsFiveBytesOrItIsRefused()
{
    using namespace OverseerDecisions::GuildRefusal;

    // ALL ZEROS IS A LEGAL TABARD and must not read as "no tabard given".
    // It is also the shape a guild has before anybody designs one, so a
    // parser that treated it as absent would make "reset it" unsayable.
    GuildRequest const plain = ParseGuildRequest("tabard 0 0 0 0 0");
    Check("all zeros is a tabard, not an empty row", plain.verb == GuildVerb::Tabard);
    CheckString("and is refused by nothing", plain.error, "");

    CheckString("four numbers is not a tabard",
                ParseGuildRequest("tabard 1 2 3 4").error, TabardNeedsFive);
    CheckString("nor is six", ParseGuildRequest("tabard 1 2 3 4 5 6").error,
                TabardNeedsFive);
    CheckString("nor is none at all", ParseGuildRequest("tabard").error,
                TabardNeedsFive);
    CheckString("a word among the numbers is refused",
                ParseGuildRequest("tabard 1 2 red 4 5").error, TabardNotANumber);
    CheckString("and so is a negative, which is the same refusal",
                ParseGuildRequest("tabard -1 2 3 4 5").error, TabardNotANumber);

    // THE ONE THAT MATTERS. The core stores each of these as a uint8, so 300
    // is not rejected anywhere downstream - it is written, read back as 44,
    // and the guild wears a tabard nobody chose.
    CheckString("a value wider than the byte it is stored in is refused",
                ParseGuildRequest("tabard 300 0 0 0 0").error, TabardValueTooBig);
    CheckString("and the ceiling itself is allowed",
                ParseGuildRequest("tabard 255 255 255 255 255").error, "");
    // Refused on the digit that overflows, so a very long run does not wrap
    // its way back into range before anybody looks at it.
    CheckString("a long run of digits is refused, not wrapped",
                ParseGuildRequest("tabard 4294967297 0 0 0 0").error,
                TabardValueTooBig);

    Check("extra blanks between the numbers do not matter",
          ParseGuildRequest("tabard  1   2  3 4   5 ").verb == GuildVerb::Tabard);
    Check("and the verb is case insensitive like the others",
          ParseGuildRequest("TABARD 1 2 3 4 5").verb == GuildVerb::Tabard);
}

void BankDepositParses()
{
    using namespace OverseerDecisions::GuildRefusal;

    GuildRequest const deposit = ParseGuildRequest("bank deposit 5000");
    Check("bank deposit parses", deposit.verb == GuildVerb::Bank);
    CheckUnsigned("and carries the copper amount", deposit.depositCopper, 5000);
    CheckString("refused by nothing", deposit.error, "");

    Check("the verb is case insensitive like the others",
          ParseGuildRequest("BANK deposit 1").verb == GuildVerb::Bank);
    Check("blanks around the numbers do not matter",
          ParseGuildRequest("bank   deposit   1  ").verb == GuildVerb::Bank);

    CheckString("bank alone is refused", ParseGuildRequest("bank").error,
                BankNeedsDeposit);
    Check("bank buy-tab parses", ParseGuildRequest("bank buy-tab").verb
              == GuildVerb::BankBuyTab);
    CheckString("bank buy-tab takes no bare trailing argument",
                ParseGuildRequest("bank buy-tab 1").error,
                BankBuyTabTrailing);
    Check("bank buy-tab with no tab names none",
          !ParseGuildRequest("bank buy-tab").bankTabNamed);
    GuildRequest const grant = ParseGuildRequest("bank grant-deposit rank:1");
    Check("grant-deposit parses", grant.verb == GuildVerb::BankGrantDeposit);
    CheckUnsigned("and carries the rank id", grant.bankRankId, 1);
    CheckString("grant-deposit is accepted", grant.error, "");
    CheckString("grant-deposit requires rank syntax",
                ParseGuildRequest("bank grant-deposit 1").error,
                BankGrantDepositInvalid);
    CheckString("grant-deposit refuses trailing words",
                ParseGuildRequest("bank grant-deposit rank:1 extra").error,
                BankGrantDepositInvalid);
    CheckString("grant-deposit refuses a non-numeric rank",
                ParseGuildRequest("bank grant-deposit rank:officer").error,
                BankGrantDepositInvalid);
    GuildRequest const withdraw = ParseGuildRequest("bank withdraw 5000");
    Check("bank withdraw parses", withdraw.verb == GuildVerb::BankWithdraw);
    Check("bank withdraw keeps amount", withdraw.depositCopper == 5000);
    CheckString("deposit with nothing after it is refused",
                ParseGuildRequest("bank deposit").error, BankAmountNotANumber);
    CheckString("a word instead of a number is refused",
                ParseGuildRequest("bank deposit lots").error, BankAmountNotANumber);
    CheckString("a negative amount is the same refusal",
                ParseGuildRequest("bank deposit -5").error, BankAmountNotANumber);
    CheckString("trailing words after the amount are refused",
                ParseGuildRequest("bank deposit 500 gold").error,
                BankAmountNotANumber);
    CheckString("a deposit of zero is refused", ParseGuildRequest("bank deposit 0").error,
                BankAmountIsZero);
    CheckString("an amount past what a character can hold is refused",
                ParseGuildRequest("bank deposit 99999999999").error,
                BankAmountTooBig);
    // Refused on the digit that would overflow, not after wrapping to
    // something small that would read like a deliberate deposit.
    CheckString("a very long run of digits is refused, not wrapped",
                ParseGuildRequest("bank deposit 999999999999999999999999").error,
                BankAmountTooBig);
    CheckString("exactly the ceiling is allowed",
                ParseGuildRequest("bank deposit 2147483646").error, "");
}

void BankDepositItemParses()
{
    using namespace OverseerDecisions::GuildRefusal;

    GuildRequest const byGuid = ParseGuildRequest("bank deposit-item guid:494263");
    Check("deposit-item by guid parses", byGuid.verb == GuildVerb::BankDepositItem);
    Check("and is marked as a guid", byGuid.itemByGuid);
    CheckUnsigned("carrying the guid", byGuid.itemKey, 494263);
    CheckString("refused by nothing", byGuid.error, "");

    GuildRequest const byEntry = ParseGuildRequest("bank deposit-item entry:4562");
    Check("deposit-item by entry parses", byEntry.verb == GuildVerb::BankDepositItem);
    Check("and is NOT marked as a guid", !byEntry.itemByGuid);
    CheckUnsigned("carrying the entry", byEntry.itemKey, 4562);

    Check("the verb is case insensitive like the others",
          ParseGuildRequest("BANK deposit-item guid:1").verb == GuildVerb::BankDepositItem);
    Check("blanks around the spec do not matter",
          ParseGuildRequest("bank   deposit-item   guid:1  ").verb
              == GuildVerb::BankDepositItem);

    CheckString("no colon at all is refused",
                ParseGuildRequest("bank deposit-item 494263").error, BankItemSpecInvalid);
    CheckString("neither guid nor entry is refused",
                ParseGuildRequest("bank deposit-item stack:494263").error,
                BankItemSpecInvalid);
    CheckString("a non-numeric value is refused",
                ParseGuildRequest("bank deposit-item guid:abc").error, BankItemSpecInvalid);
    CheckString("a key of zero is refused",
                ParseGuildRequest("bank deposit-item guid:0").error, BankItemSpecInvalid);
    CheckString("no spec at all is refused",
                ParseGuildRequest("bank deposit-item").error, BankItemSpecInvalid);
    CheckString("trailing words after the spec are refused",
                ParseGuildRequest("bank deposit-item guid:5 extra").error,
                BankItemSpecInvalid);
    CheckString("an amount past uint32 is refused, not wrapped",
                ParseGuildRequest("bank deposit-item guid:99999999999").error,
                BankItemSpecInvalid);
}

void BankWithdrawItemParses()
{
    using namespace OverseerDecisions::GuildRefusal;

    // A STACK IN A TAB IS NAMED BY ITS GUID, THE STACK THE BRIDGE CHOSE TO
    // LIST. Nothing else in the tab is an acceptable substitute, so `entry:`
    // is refused the way the personal bank's withdraw refuses it.
    GuildRequest const take = ParseGuildRequest("bank withdraw-item guid:494263 tab:0");
    Check("withdraw-item by guid parses", take.verb == GuildVerb::BankWithdrawItem);
    Check("and is marked as a guid", take.itemByGuid);
    CheckUnsigned("carrying the guid", take.itemKey, 494263);
    CheckUnsigned("from the tab it named", take.bankTab, 0);
    Check("which it said it named", take.bankTabNamed);
    CheckString("refused by nothing", take.error, "");

    GuildRequest const later = ParseGuildRequest("bank withdraw-item guid:77 tab:3");
    CheckUnsigned("a later tab is that tab", later.bankTab, 3);
    Check("no tab is tab 0, as for a deposit",
          ParseGuildRequest("bank withdraw-item guid:77").bankTab == 0
              && !ParseGuildRequest("bank withdraw-item guid:77").bankTabNamed);
    Check("the verb is case insensitive like the others",
          ParseGuildRequest("BANK withdraw-item guid:1").verb == GuildVerb::BankWithdrawItem);

    CheckString("an entry is refused: a withdraw takes one named stack",
                ParseGuildRequest("bank withdraw-item entry:2589").error,
                BankWithdrawItemSpecInvalid);
    CheckString("no spec at all is refused",
                ParseGuildRequest("bank withdraw-item").error, BankWithdrawItemSpecInvalid);
    CheckString("a guid of 0 is refused",
                ParseGuildRequest("bank withdraw-item guid:0").error,
                BankWithdrawItemSpecInvalid);
    CheckString("a guid past uint32 is refused, not wrapped",
                ParseGuildRequest("bank withdraw-item guid:99999999999").error,
                BankWithdrawItemSpecInvalid);
    CheckString("a tab past the core's six is refused",
                ParseGuildRequest("bank withdraw-item guid:5 tab:6").error, BankTabInvalid);
    CheckString("a word after the tab is refused",
                ParseGuildRequest("bank withdraw-item guid:5 tab:0 now").error,
                BankWithdrawItemSpecInvalid);
    Check("and the gold withdraw is still the gold withdraw",
          ParseGuildRequest("bank withdraw 500").verb == GuildVerb::BankWithdraw);
    Check("and a deposit-item is still a deposit",
          ParseGuildRequest("bank deposit-item guid:5").verb == GuildVerb::BankDepositItem);
}

void ATabCanBeNamedOnEveryBankVerbThatTouchesOne()
{
    using namespace OverseerDecisions::GuildRefusal;

    GuildRequest const buy = ParseGuildRequest("bank buy-tab tab:1");
    Check("buy-tab tab:1 parses", buy.verb == GuildVerb::BankBuyTab);
    Check("and says it named a tab", buy.bankTabNamed);
    CheckUnsigned("the tab it named", buy.bankTab, 1);
    CheckString("a tab past the core's six is refused",
                ParseGuildRequest("bank buy-tab tab:6").error, BankTabInvalid);
    CheckString("so is a tab that is not a number",
                ParseGuildRequest("bank buy-tab tab:x").error, BankTabInvalid);
    CheckString("and anything after the tab",
                ParseGuildRequest("bank buy-tab tab:1 now").error, BankBuyTabTrailing);

    GuildRequest const put = ParseGuildRequest("bank deposit-item guid:77 tab:2");
    Check("deposit-item takes a tab", put.verb == GuildVerb::BankDepositItem);
    CheckUnsigned("into that tab", put.bankTab, 2);
    CheckUnsigned("and still the item", put.itemKey, 77);
    Check("no tab is tab 0, the old behaviour",
          ParseGuildRequest("bank deposit-item guid:77").bankTab == 0
              && !ParseGuildRequest("bank deposit-item guid:77").bankTabNamed);
    CheckString("a deposit into tab 9 is refused",
                ParseGuildRequest("bank deposit-item guid:77 tab:9").error, BankTabInvalid);
    CheckString("a word after the tab is refused",
                ParseGuildRequest("bank deposit-item guid:77 tab:1 now").error,
                BankItemSpecInvalid);

    GuildRequest const named = ParseGuildRequest("bank name-tab tab:1 icon:INV_Chest_Plate04 Raid Gear");
    Check("name-tab parses", named.verb == GuildVerb::BankNameTab);
    CheckUnsigned("for that tab", named.bankTab, 1);
    CheckString("with that icon", named.bankTabIcon.c_str(), "INV_Chest_Plate04");
    CheckString("and a name with a space in it", named.bankTabName.c_str(), "Raid Gear");
    CheckString("a name past the column's sixteen is refused",
                ParseGuildRequest("bank name-tab tab:1 icon:X Seventeen letters").error,
                BankNameTabInvalid);
    Check("exactly sixteen is a legal name",
          ParseGuildRequest("bank name-tab tab:1 icon:X Sixteen letters").verb
              == GuildVerb::BankNameTab);
    CheckString("no icon is refused",
                ParseGuildRequest("bank name-tab tab:1 Raid Gear").error, BankNameTabInvalid);
    CheckString("no name is refused",
                ParseGuildRequest("bank name-tab tab:1 icon:X").error, BankNameTabInvalid);
    CheckString("a quote in the name is refused",
                ParseGuildRequest("bank name-tab tab:1 icon:X Grug's").error, BankNameTabInvalid);
}

// #496. The purchase is judged from the Guild object's tab count and the
// buyer's purse, both written before HandleBuyBankTab returns. The row the
// old witness counted was committed on another thread and was still missing
// when it looked, so a paid purchase read as a failure.
void ATabPurchaseIsJudgedFromTheGuildAndThePurseNotFromTheRow()
{
    using OverseerDecisions::GuildTabPurchase;
    using OverseerDecisions::GuildTabPurchaseFacts;
    using OverseerDecisions::GuildTabPurchasePrecheck;
    using OverseerDecisions::GuildTabPurchaseVerdict;

    GuildTabPurchaseFacts bought;
    bought.tabsBefore = 0;
    bought.tabsAfter = 1;
    bought.purseBefore = 1981599;
    bought.purseAfter = 981599;
    bought.price = 1000000;
    Check("one tab more and the price gone is a purchase",
          GuildTabPurchaseVerdict(bought) == GuildTabPurchase::Bought);

    GuildTabPurchaseFacts refused = bought;
    refused.tabsAfter = 0;
    refused.purseAfter = refused.purseBefore;
    Check("nothing moved is a refusal",
          GuildTabPurchaseVerdict(refused) == GuildTabPurchase::Refused);

    GuildTabPurchaseFacts odd = bought;
    odd.purseAfter = bought.purseBefore;
    Check("a tab with no money gone is never called bought",
          GuildTabPurchaseVerdict(odd) == GuildTabPurchase::Unexplained);
    GuildTabPurchaseFacts odder = bought;
    odder.tabsAfter = 0;
    Check("money gone with no tab is never called a clean refusal",
          GuildTabPurchaseVerdict(odder) == GuildTabPurchase::Unexplained);

    CheckString("the next tab, affordable, is asked",
                GuildTabPurchasePrecheck(1, 1, 3000000, 2500000), "");
    CheckString("no tab named is the next tab", GuildTabPurchasePrecheck(1, -1, 3000000, 2500000), "");
    CheckString("a stale count asking for tab 0 again is not sold tab 1",
                GuildTabPurchasePrecheck(1, 0, 3000000, 2500000),
                "that bank tab is already bought");
    CheckString("a tab past the next is refused",
                GuildTabPurchasePrecheck(1, 2, 9000000, 2500000),
                "that is not the next bank tab - the core sells them in order");
    CheckString("a short purse is refused by name",
                GuildTabPurchasePrecheck(0, 0, 501, 1000000),
                "the guild master cannot pay for the next bank tab");
    CheckString("six tabs is every tab",
                GuildTabPurchasePrecheck(6, -1, 900000000, 0),
                "the guild already has every bank tab");
    CheckString("a tab the realm prices at nothing is not for sale",
                GuildTabPurchasePrecheck(0, 0, 100, 0),
                "the realm sells no bank tab at that position");
}

void ABadRowIsRefusedByNameAndNeverSilently()
{
    using namespace OverseerDecisions::GuildRefusal;

    GuildRequest const nothing = ParseGuildRequest("");
    Check("an empty row is no verb", nothing.verb == GuildVerb::None);
    CheckString("and says which words it wanted", nothing.error, NoVerb);

    CheckString("an unknown verb is refused", ParseGuildRequest("disband").error, NoVerb);
    CheckString("form with no name is refused", ParseGuildRequest("form").error, NoName);
    CheckString("and a name longer than the core allows",
                ParseGuildRequest("form aaaaaaaaaaaaaaaaaaaaaaaaa").error, NameTooLong);
    // Exactly at the cap is fine. An off-by-one here would refuse a legal name
    // for ever, and the reason would read like a core rule.
    Check("exactly twenty four characters is a legal name",
          ParseGuildRequest("form aaaaaaaaaaaaaaaaaaaaaaaa").verb == GuildVerb::Form);

    CheckString("a shortlist of a name is refused",
                ParseGuildRequest("shortlist Cogwin").error, NotACount);
    CheckString("a shortlist of nothing is refused",
                ParseGuildRequest("shortlist 0").error, CountIsZero);
    CheckString("and one too large to answer",
                ParseGuildRequest("shortlist 5000").error, CountTooBig);
    // The overflow case, refused on the digit rather than after wrapping to
    // something small that would read like a deliberate answer.
    CheckString("a count that would wrap is refused before it does",
                ParseGuildRequest("shortlist 99999999999999999999").error, CountTooBig);

    CheckString("raid with a word it does not know is refused",
                ParseGuildRequest("raid disband").error, RaidTakesFormOrNothing);

    // Every refusal literal goes into a column through an UPDATE, so none of
    // them may carry a quote.
    //
    // THE COUNT IS TAKEN FROM THE ARRAY AND NOT WRITTEN OUT. It used to be a
    // literal 10 beside an array of 10, which meant the four tabard literals
    // and the deposit-item one were never swept and nothing said so - a loop
    // bound that has to be kept in step with a list beside it is a loop bound
    // that will not be.
    char const* const literals[] = {NoVerb,
                                    NoName,
                                    NameTooLong,
                                    NotACount,
                                    CountTooBig,
                                    CountIsZero,
                                    BankNeedsDeposit,
                                    BankAmountNotANumber,
                                    BankAmountIsZero,
                                    BankAmountTooBig,
                                    BankItemSpecInvalid,
                                    BankWithdrawItemSpecInvalid,
                                    BankBuyTabTrailing,
                                    BankTabInvalid,
                                    BankNameTabInvalid,
                                    TabardNeedsFive,
                                    TabardNotANumber,
                                    TabardValueTooBig,
                                    RaidTakesFormOrNothing,
                                    PromoteInvalid,
                                    MotdInvalid};
    bool clean = true;
    for (std::size_t i = 0; i < sizeof(literals) / sizeof(literals[0]); ++i)
        for (char const* c = literals[i]; *c; ++c)
            clean = clean && *c != 0x27 && *c != 0x22 && *c != 0x5c;
    Check("no refusal literal carries a quote", clean);
}

GuildPromoteFacts Promotable()
{
    GuildPromoteFacts facts;
    facts.managedGuild = true;
    facts.named = true;
    facts.exists = true;
    facts.inThisGuild = true;
    facts.actorMayPromote = true;
    facts.actorRank = GUILD_RANK_MASTER;
    facts.targetRank = OverseerDecisions::GUILD_RANK_INITIATE;
    facts.requestedRank = OverseerDecisions::GUILD_RANK_MEMBER;
    facts.rankCount = 5;
    return facts;
}

void PromoteAndMotdParse()
{
    using namespace OverseerDecisions::GuildRefusal;

    GuildRequest const promote = ParseGuildRequest("promote rank:3");
    Check("promote parses", promote.verb == GuildVerb::Promote);
    CheckUnsigned("promote carries the rank", promote.promoteRank, 3);
    CheckString("promote is accepted", promote.error, "");
    Check("promote is case-blind on the verb", ParseGuildRequest("PROMOTE rank:2").verb == GuildVerb::Promote);
    Check("rank 0 still parses (the verdict refuses it)", ParseGuildRequest("promote rank:0").verb == GuildVerb::Promote);
    CheckString("promote needs the rank word", ParseGuildRequest("promote").error, PromoteInvalid);
    CheckString("promote needs rank: syntax", ParseGuildRequest("promote 3").error, PromoteInvalid);
    CheckString("promote refuses a name for a rank", ParseGuildRequest("promote rank:officer").error, PromoteInvalid);
    CheckString("promote refuses a second word", ParseGuildRequest("promote rank:3 rank:2").error, PromoteInvalid);
    CheckString("promote refuses an empty number", ParseGuildRequest("promote rank:").error, PromoteInvalid);
    CheckString("promote refuses a number that would wrap",
                ParseGuildRequest("promote rank:99999999999999999999").error, PromoteInvalid);

    GuildRequest const motd = ParseGuildRequest("motd Cave goal: clear Deadmines (3x)");
    Check("motd parses", motd.verb == GuildVerb::Motd);
    CheckString("motd carries the text", motd.motd, "Cave goal: clear Deadmines (3x)");
    CheckString("motd with nothing is refused", ParseGuildRequest("motd").error, MotdInvalid);
    CheckString("motd of only control characters is refused",
                ParseGuildRequest(std::string("motd \x01\x02\x1b")).error, MotdInvalid);
}

void AMotdIsCleanedAndCapped()
{
    CheckString("control characters are stripped",
                GuildMotdClean(std::string("a\tb\nc\x01") + "d\x7f" + "e"), "abcde");
    CheckString("the ends are trimmed", GuildMotdClean("  hello  "), "hello");
    CheckString("a short text is untouched", GuildMotdClean("Raid Friday"), "Raid Friday");

    std::string const exact(GUILD_MOTD_MAX, 'x');
    CheckString("exactly the client limit is kept whole", GuildMotdClean(exact), exact);
    CheckUnsigned("one over is cut to the limit", unsigned(GuildMotdClean(exact + "y").size()),
                  unsigned(GUILD_MOTD_MAX));

    // A two byte character straddling the cut is dropped whole.
    std::string const straddle = std::string(GUILD_MOTD_MAX - 1, 'x') + "\xC3\xA9" + "tail";
    std::string const cut = GuildMotdClean(straddle);
    CheckString("a multi-byte character is not split", cut, std::string(GUILD_MOTD_MAX - 1, 'x'));

    CheckString("cleaning is idempotent", GuildMotdClean(GuildMotdClean(exact + "y")),
                GuildMotdClean(exact + "y"));
    CheckUnsigned("a long parsed row is capped too",
                  unsigned(ParseGuildRequest("motd " + exact + exact).motd.size()),
                  unsigned(GUILD_MOTD_MAX));
}

void APromoteGoesToTheCoreOnlyWhenEveryGatePasses()
{
    using V = OverseerDecisions::GuildPromoteVerdict;
    Check("a member is promoted", GuildPromoteVerdictFor(Promotable()) == V::Apply);

    GuildPromoteFacts unmanaged = Promotable();
    unmanaged.managedGuild = false;
    Check("a guild the module does not manage is refused",
          GuildPromoteVerdictFor(unmanaged) == V::NotManaged);

    GuildPromoteFacts unnamed = Promotable();
    unnamed.named = false;
    Check("no name is refused", GuildPromoteVerdictFor(unnamed) == V::NoTarget);

    GuildPromoteFacts ghost = Promotable();
    ghost.exists = false;
    Check("an unknown name is refused", GuildPromoteVerdictFor(ghost) == V::NoSuchCharacter);

    GuildPromoteFacts elsewhere = Promotable();
    elsewhere.inThisGuild = false;
    Check("a member of another guild is refused", GuildPromoteVerdictFor(elsewhere) == V::NotInThisGuild);

    GuildPromoteFacts toMaster = Promotable();
    toMaster.requestedRank = GUILD_RANK_MASTER;
    Check("rank 0 is never given", GuildPromoteVerdictFor(toMaster) == V::RankIsMaster);

    GuildPromoteFacts missing = Promotable();
    missing.requestedRank = 5;
    Check("a rank the guild does not have is refused", GuildPromoteVerdictFor(missing) == V::NoSuchRank);
    missing.requestedRank = 200;
    Check("and one far beyond it", GuildPromoteVerdictFor(missing) == V::NoSuchRank);

    GuildPromoteFacts master = Promotable();
    master.targetRank = GUILD_RANK_MASTER;
    master.requestedRank = OverseerDecisions::GUILD_RANK_OFFICER;
    Check("the guild master is never moved", GuildPromoteVerdictFor(master) == V::TargetIsMaster);

    GuildPromoteFacts demote = Promotable();
    demote.targetRank = OverseerDecisions::GUILD_RANK_VETERAN;
    demote.requestedRank = OverseerDecisions::GUILD_RANK_MEMBER;
    Check("a demotion is refused", GuildPromoteVerdictFor(demote) == V::WouldDemote);

    GuildPromoteFacts same = Promotable();
    same.targetRank = OverseerDecisions::GUILD_RANK_MEMBER;
    same.requestedRank = OverseerDecisions::GUILD_RANK_MEMBER;
    Check("already on that rank is the idempotent answer", GuildPromoteVerdictFor(same) == V::AlreadyThere);
    same.actorMayPromote = false;
    Check("and is said even to an actor without the right", GuildPromoteVerdictFor(same) == V::AlreadyThere);

    GuildPromoteFacts noRight = Promotable();
    noRight.actorMayPromote = false;
    Check("an actor without the promote right is refused", GuildPromoteVerdictFor(noRight) == V::NoRight);

    GuildPromoteFacts officer = Promotable();
    officer.actorRank = OverseerDecisions::GUILD_RANK_OFFICER;
    officer.requestedRank = OverseerDecisions::GUILD_RANK_OFFICER;
    officer.targetRank = OverseerDecisions::GUILD_RANK_MEMBER;
    Check("an officer cannot promote to their own rung", GuildPromoteVerdictFor(officer) == V::NotBelowActor);
    officer.requestedRank = OverseerDecisions::GUILD_RANK_VETERAN;
    Check("but can promote below it", GuildPromoteVerdictFor(officer) == V::Apply);

    bool clean = true;
    for (unsigned i = 0; i <= unsigned(V::NotBelowActor); ++i)
        for (char const* c = OverseerDecisions::GuildPromoteVerdictSaid(V(i)); *c; ++c)
            clean = clean && *c != 0x27 && *c != 0x22 && *c != 0x5c;
    Check("no promote refusal carries a quote", clean);
    Check("every refusal says something",
          std::string(OverseerDecisions::GuildPromoteVerdictSaid(V::WouldDemote)) != "");
}

void AMotdGoesToTheCoreOnlyWhenEveryGatePasses()
{
    using V = OverseerDecisions::GuildMotdVerdict;
    GuildMotdFacts facts;
    facts.managedGuild = true;
    facts.actorMayEdit = true;
    Check("a changed MOTD is applied", GuildMotdVerdictFor(facts) == V::Apply);
    facts.unchanged = true;
    Check("the same MOTD is already set", GuildMotdVerdictFor(facts) == V::AlreadySet);
    facts.actorMayEdit = false;
    Check("and is said without needing the right", GuildMotdVerdictFor(facts) == V::AlreadySet);
    facts.unchanged = false;
    Check("an actor without the right is refused", GuildMotdVerdictFor(facts) == V::NoRight);
    facts.managedGuild = false;
    Check("an unmanaged guild is refused first", GuildMotdVerdictFor(facts) == V::NotManaged);
    Check("a refusal has words",
          std::string(OverseerDecisions::GuildMotdVerdictSaid(V::NoRight)) != "");
}

}  // namespace

int main()
{
    TheViewHasARowPerProfessionWhetherOrNotAnybodyHoldsIt();
    TheViewNamesWhoCanMakeThingsAndHowGoodTheyAre();
    TheFamilysOnlyProfessionHoleIsEngineering();
    TheFamilyAlreadyCoversEveryRole();
    TheFamilyBringsNoneOfTheThreeServices();
    TheBandIsThePolicyAndNotTheRoster();
    AnUpsideDownBandAdmitsEverybodyRatherThanNobody();
    EachEndOfTheBandGatesOnItsOwn();
    APolicyWideEnoughReachesThePopulationTheRosterRelativeBandMissed();
    SomebodyElsesGuildMemberIsNeverTaken();
    TheGatesAreAskedInOrderAndEveryRefusalNamesItself();
    TheNeedTiersAreInTheOrderTheHeaderClaims();
    OneHoleTakesOneCandidateAndNotThree();
    APickClosesEveryHoleItFillsAndNotOnlyTheNamedOne();
    TheShortlistStopsAtTheCapAndAtAFullRoster();
    TheShortlistFillsToWhatWasAskedForAndNotToTheOpenSeatCount();
    AWiderShortlistIsWhatRoutesRoundNamesThisModuleCannotSee();
    DiscoveryKeepsOnlyRandomBotsAndNeverTheRoster();
    TheShortlistTakesTheHolesInTheOrderTheyMatter();
    TheShortlistReportsWhyCandidatesWereRefused();
    FormationWaitsForTheFounderBeforeItTriesToCreate();
    FormationAddsOneFounderAtATimeAndThenStops();
    FormationRefusesLoudlyRatherThanWorkingRound();
    TheFiveVerbsParse();
    ATabardIsFiveBytesOrItIsRefused();
    BankDepositParses();
    BankDepositItemParses();
    BankWithdrawItemParses();
    ATabCanBeNamedOnEveryBankVerbThatTouchesOne();
    ATabPurchaseIsJudgedFromTheGuildAndThePurseNotFromTheRow();
    ABadRowIsRefusedByNameAndNeverSilently();
    ARemoveGoesToTheCoreOnlyWhenEveryGatePasses();
    TheRemoveGatesAreAskedInOrder();
    PromoteAndMotdParse();
    AMotdIsCleanedAndCapped();
    APromoteGoesToTheCoreOnlyWhenEveryGatePasses();
    AMotdGoesToTheCoreOnlyWhenEveryGatePasses();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("the guild decisions hold\n");
    return EXIT_SUCCESS;
}
