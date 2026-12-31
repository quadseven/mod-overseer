/*
 * In a raid one missing buff is asked of one caster at a time, and a caster
 * keeps more mana back before it buffs (#2079).
 *
 * Every caster used to remember only its own asks, so two priests of a raid
 * were asked for the same Fortitude on the same member in the same poll, and
 * the healers went into the next pull without mana.
 *
 * The raid below is played poll by poll the way DriveRebuff does it: read the
 * list, decide, write the ask down. The drive itself is read as text at the end.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using OverseerDecisions::DecideRebuff;
using OverseerDecisions::REBUFF_ASK_STANDS_SECONDS;
using OverseerDecisions::REBUFF_CROSS_ASK_COOLDOWN_SECONDS;
using OverseerDecisions::RebuffAskList;
using OverseerDecisions::RebuffDecision;
using OverseerDecisions::RebuffFacts;
using OverseerDecisions::RebuffManaAllows;
using OverseerDecisions::RebuffMember;
using OverseerDecisions::RebuffStep;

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

char const* const AURA = "power word: fortitude";
std::time_t const T = 1000000;

// Two priests of one raid. `subgroup` is where each stands; the member who lacks
// the buff is always in the first one.
struct Raid
{
    RebuffAskList asks;
    unsigned secondSubgroup{1};
    bool missing{true};
    bool secondAble{true};

    RebuffFacts Facts(std::string const& caster, std::time_t now) const
    {
        bool const first = caster == "First";
        RebuffFacts facts;
        facts.inRaid = true;
        facts.casterSubgroup = first ? 1 : secondSubgroup;
        facts.knowsSpell = true;
        facts.mana = facts.maxMana = 2000;
        facts.cost = 300;
        facts.anotherCaster = first ? secondAble : true;
        RebuffMember m;
        m.name = "Member";
        m.subgroup = 1;
        m.hasBuffer = true;
        m.hasBuff = !missing;
        m.yards = 10.0f;
        m.askedOfAnother = asks.AskedOfAnother(AURA, m.name, caster, now);
        m.askRanOut = asks.RanOut(AURA, m.name, now);
        m.myAskRanOut = asks.MineRanOut(AURA, m.name, caster, now);
        facts.members = {m};
        return facts;
    }

    // One poll of one caster; true when it is asked, by either way.
    bool Poll(std::string const& caster, std::time_t now)
    {
        RebuffDecision const d = DecideRebuff(Facts(caster, now));
        bool const asked = d.step == RebuffStep::Cast || d.crossPartyTarget.has_value();
        if (asked)
            asks.Asked(AURA, "Member", caster, now);
        return asked;
    }
};

void OnlyOneOfTwoIsAsked()
{
    Raid raid;
    Check("the first priest is asked", raid.Poll("First", T));
    Check("the second is not, in the same poll", !raid.Poll("Second", T));
    Check("it says why",
          DecideRebuff(raid.Facts("Second", T)).step == RebuffStep::AskedOfAnother);
    Check("nor one poll later", !raid.Poll("Second", T + 30));
}

void AnAnsweredAskIsOver()
{
    Raid raid;
    raid.Poll("First", T);
    raid.missing = false;
    raid.asks.Answered(AURA, "Member", T + 30);
    Check("nobody is asked for a buff that is there",
          !raid.Poll("First", T + 30) && !raid.Poll("Second", T + 30));
    raid.missing = true;
    Check("lost again, the second may be asked at once", raid.Poll("Second", T + 60));
}

void AnUnansweredAskPassesToTheOther()
{
    Raid raid;
    raid.Poll("First", T);
    Check("asked again while its ask stands", raid.Poll("First", T + 30));
    Check("and the ask does not grow younger by it",
          raid.asks.RanOut(AURA, "Member", T + REBUFF_ASK_STANDS_SECONDS));
    std::time_t const over = T + REBUFF_ASK_STANDS_SECONDS;
    Check("run out, the first steps back", !raid.Poll("First", over));
    Check("it says why", DecideRebuff(raid.Facts("First", over)).step == RebuffStep::AskRanOut);
    Check("the second is asked in the same poll", raid.Poll("Second", over));
    Check("and now the first waits for the second", !raid.Poll("First", over + 30));
}

void ACasterOfAnotherSubgroupTakesOverToo()
{
    Raid raid;
    raid.secondSubgroup = 2;
    raid.Poll("First", T);
    Check("the subgroup's own priest comes first", !raid.Poll("Second", T + 30));
    Check("its ask ran out: the other subgroup's is asked",
          raid.Poll("Second", T + REBUFF_ASK_STANDS_SECONDS));
}

void TheOnlyCasterIsAskedAgain()
{
    Raid raid;
    raid.secondAble = false;
    raid.Poll("First", T);
    Check("nobody else can: the first is asked on",
          raid.Poll("First", T + REBUFF_ASK_STANDS_SECONDS));
}

void NobodyStepsBackForEver()
{
    Raid raid;
    raid.Poll("First", T);
    Check("the other never came: the first is asked again after the cooldown",
          raid.Poll("First", T + REBUFF_CROSS_ASK_COOLDOWN_SECONDS));
}

void TheListKeepsBuffsAndMembersApart()
{
    RebuffAskList asks;
    asks.Asked(AURA, "Member", "First", T);
    Check("another buff is free", !asks.AskedOfAnother("arcane intellect", "Member", "Mage", T));
    Check("another member is free", !asks.AskedOfAnother(AURA, "Other", "Second", T));
    Check("a clock that went backwards ends the ask",
          !asks.AskedOfAnother(AURA, "Member", "Second", T - 60));
    asks.DropOld(T + REBUFF_CROSS_ASK_COOLDOWN_SECONDS);
    Check("old asks are dropped", asks.Size() == 0);
}

// A whole subgroup lacks the buff, after a wipe for instance. The party action takes one
// member a poll, so the last is done two minutes after the first ask. A caster who works
// through them is not one who does not answer.
void ACasterAtWorkIsNotTakenForOneWhoDoesNotAnswer()
{
    RebuffAskList asks;
    int left = 5;
    for (int poll = 0; poll < 5; ++poll)
    {
        std::time_t const now = T + poll * 30;
        RebuffFacts facts;
        facts.inRaid = true;
        facts.casterSubgroup = 1;
        facts.knowsSpell = true;
        facts.mana = facts.maxMana = 2000;
        facts.cost = 300;
        facts.anotherCaster = true;
        // The drive reads the members in the group's order, the buffed ones among them.
        for (int i = 0; i < 5; ++i)
        {
            RebuffMember m;
            m.name = "Member" + std::to_string(i);
            m.subgroup = 1;
            m.hasBuffer = true;
            m.hasBuff = i >= left;  // the last of the group first: the others are read before it
            m.yards = 10.0f;
            if (m.hasBuff)
                asks.Answered(AURA, m.name, now);
            m.askedOfAnother = asks.AskedOfAnother(AURA, m.name, "First", now);
            m.askRanOut = asks.RanOut(AURA, m.name, now);
            m.myAskRanOut = asks.MineRanOut(AURA, m.name, "First", now);
            facts.members.push_back(m);
        }
        Check("asked on every poll until all five carry it",
              DecideRebuff(facts).step == RebuffStep::Cast);
        for (RebuffMember const& m : facts.members)
            if (!m.hasBuff)
                asks.Asked(AURA, m.name, "First", now);
        --left;
    }
}

void AnAnswerKeepsOnlyTheSameCastersAsksAlive()
{
    RebuffAskList asks;
    asks.Asked(AURA, "A", "First", T);
    asks.Asked(AURA, "B", "First", T);
    asks.Asked(AURA, "C", "Second", T);
    asks.Asked("arcane intellect", "B", "First", T);
    asks.Answered(AURA, "A", T + 60);
    std::time_t const over = T + REBUFF_ASK_STANDS_SECONDS;
    Check("the same caster's ask for the same buff stands on", !asks.RanOut(AURA, "B", over));
    Check("another caster's does not", asks.RanOut(AURA, "C", over));
    Check("nor one for another buff", asks.RanOut("arcane intellect", "B", over));
    asks.Answered(AURA, "Nobody", over);
    Check("a member nobody was asked for moves nothing", asks.RanOut(AURA, "C", over));
    asks.Answered(AURA, "A", T + 80);
    Check("one answer counts once", asks.RanOut(AURA, "B", T + 60 + REBUFF_ASK_STANDS_SECONDS));
}

// A second priest at the other end of the instance is nobody to step back for.
void OnlyACasterInReachIsAnotherCaster()
{
    RebuffMember far;
    far.yards = 200.0f;
    Check("far off", !OverseerDecisions::RebuffCanTakeOver(far));
    far.yards = 10.0f;
    Check("near", OverseerDecisions::RebuffCanTakeOver(far));
    far.inSight = false;
    Check("behind a wall", !OverseerDecisions::RebuffCanTakeOver(far));
    far.inSight = true;
    far.alive = false;
    Check("dead", !OverseerDecisions::RebuffCanTakeOver(far));
}

void AFamilyIsUnchanged()
{
    Raid raid;
    raid.Poll("First", T);
    RebuffFacts facts = raid.Facts("Second", T);
    facts.inRaid = false;
    Check("outside a raid the list holds nobody back",
          DecideRebuff(facts).step == RebuffStep::Cast);
}

void ARaidCasterKeepsHalfItsMana()
{
    Check("49 percent is not asked in a raid", !RebuffManaAllows(980, 2000, 100, true));
    Check("50 percent is", RebuffManaAllows(1000, 2000, 100, true));
    Check("49 percent is asked in a family", RebuffManaAllows(980, 2000, 100, false));
    Check("a dear cast still leaves the reserve", !RebuffManaAllows(1000, 2000, 500, true));
    Raid raid;
    RebuffFacts facts = raid.Facts("First", T);
    facts.cost = 100;
    facts.mana = 980;
    Check("the step says low mana", DecideRebuff(facts).step == RebuffStep::LowMana);
    facts.mana = 1000;
    Check("at 50 percent it is a cast", DecideRebuff(facts).step == RebuffStep::Cast);
}

void TheDriveIsWired()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::stringstream text;
    text << in.rdbuf();
    std::string const all = text.str();
    std::size_t const at = all.find("    void DriveRebuff()");
    Check("DriveRebuff is there", at != std::string::npos);
    std::string const body = all.substr(at, all.find("\n    }\n", at) - at);
    for (char const* call : {"_rebuffAsks.DropOld(", "_rebuffAsks.AskedOfAnother(",
                             "_rebuffAsks.RanOut(", "_rebuffAsks.MineRanOut(",
                             "_rebuffAsks.Asked(", "_rebuffAsks.Answered(",
                             "facts.anotherCaster = true", "OverseerDecisions::RebuffCanTakeOver(",
                             "OverseerDecisions::RebuffManaAllows("})
        Check(call, body.find(call) != std::string::npos);
}

}  // namespace

int main()
{
    OnlyOneOfTwoIsAsked();
    AnAnsweredAskIsOver();
    AnUnansweredAskPassesToTheOther();
    ACasterOfAnotherSubgroupTakesOverToo();
    TheOnlyCasterIsAskedAgain();
    NobodyStepsBackForEver();
    TheListKeepsBuffsAndMembersApart();
    ACasterAtWorkIsNotTakenForOneWhoDoesNotAnswer();
    AnAnswerKeepsOnlyTheSameCastersAsksAlive();
    OnlyACasterInReachIsAnotherCaster();
    AFamilyIsUnchanged();
    ARaidCasterKeepsHalfItsMana();
    TheDriveIsWired();
    if (failures == 0)
        std::printf("test_raid_rebuff_asks: OK\n");
    return failures == 0 ? 0 : 1;
}
