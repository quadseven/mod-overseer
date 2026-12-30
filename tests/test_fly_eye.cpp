/*
 * kind='quest' `fly-eye`: the grammar, the errand, and the flight one poll at a
 * time (wow-overseer#3666). Compiled against src/overseer_decisions.cpp and
 * nothing else.
 *
 * The ids are the core's own rows for quest 12641 at the pinned commit:
 * gameobject_template 191609 (Data10 = 51888, which starts 51852), creature
 * 28511 with creature_template_spell 51859 and 52694, and its smart script,
 * which casts 51890 when its flight down has ended.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <limits>
#include <string>

using namespace OverseerDecisions;
namespace R = OverseerDecisions::EyeRefusal;

namespace
{

int failures = 0;

void Expect(bool condition, char const* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

void ExpectStep(char const* what, EyeVerdict const& got, EyeStep step, char const* ending = "")
{
    if (got.step != step || std::string(got.ending) != ending)
    {
        std::fprintf(stderr, "FAIL %s: got step %d '%s', wanted %d '%s'\n", what,
                     static_cast<int>(got.step), got.ending, static_cast<int>(step), ending);
        ++failures;
    }
}

// The Eye is held, free and still, thirty yards from its next place.
EyeFlightFacts Flying()
{
    EyeFlightFacts f;
    f.eyeHeld = true;
    f.eyeSeen = true;
    f.eyeFree = true;
    f.buildingsLeft = 4;
    f.yardsToHover = 170.0f;
    f.waitedMs = 40000;
    return f;
}

void TheRowParses()
{
    Expect(ParseFlyEye("fly-eye quest:12641") == 12641, "fly-eye quest:N parses");
    Expect(ParseFlyEye("fly-eye") == 0, "a missing quest does not parse");
    Expect(ParseFlyEye("fly-eye 12641") == 0, "a bare number does not parse");
    Expect(ParseFlyEye("fly-eye quest:0") == 0, "quest 0 does not parse");
    Expect(ParseFlyEye("fly-eye quest:12641 now") == 0, "a third word does not parse");
    Expect(IsFlyEyeRow("fly-eye quest:oops"), "a malformed row still reaches its own parser");
    Expect(!IsFlyEyeRow("use-gameobject 191609"), "a click is not a flight");
    Expect(!IsQuestUseRow("fly-eye quest:12641"), "a flight is not a click");
}

void TheErrandIsTheQuests()
{
    EyeErrand const* errand = EyeErrandFor(12641);
    Expect(errand && errand->mechanism == 191609 && errand->eye == 28511 &&
               errand->controlSpell == 51852 && errand->flightAura == 51890 &&
               errand->siphonSpell == 51859 && errand->recallSpell == 52694,
           "quest 12641 has the mechanism, the eye and the four spells");
    Expect(!EyeErrandFor(12636), "the quest before it has no eye");
}

void AWholeFlight()
{
    EyeFlightFacts f;
    f.buildingsLeft = 4;
    ExpectStep("before the eye comes", NextEyeStep(f, nullptr), EyeStep::Wait);
    f = Flying();
    f.eyeFree = false;
    ExpectStep("while it flies down by itself", NextEyeStep(f, nullptr), EyeStep::Wait);
    f.eyeFree = true;
    ExpectStep("once it is free", NextEyeStep(f, nullptr), EyeStep::Fly);
    f.eyeMoving = true;
    ExpectStep("on its way", NextEyeStep(f, nullptr), EyeStep::Wait);
    f.yardsToHover = 1.0f;
    ExpectStep("a siphon in motion would break", NextEyeStep(f, nullptr), EyeStep::Wait);
    f.eyeMoving = false;
    ExpectStep("over the building", NextEyeStep(f, nullptr), EyeStep::Siphon);
    f.eyeChanneling = true;
    f.siphonsHere = 1;
    ExpectStep("while it siphons", NextEyeStep(f, nullptr), EyeStep::Wait);
    f.eyeChanneling = false;
    f.siphonsHere = 0;
    f.buildingsLeft = 3;
    f.yardsToHover = 260.0f;
    ExpectStep("on to the next", NextEyeStep(f, nullptr), EyeStep::Fly);
    f.buildingsLeft = 0;
    f.yardsToHover = -1.0f;
    ExpectStep("after the last", NextEyeStep(f, nullptr), EyeStep::Recall);
    f.recalls = 1;
    ExpectStep("a recall that did not take it", NextEyeStep(f, ""), EyeStep::Cut);
    f.eyeHeld = false;
    ExpectStep("the eye is back", NextEyeStep(f, ""), EyeStep::End);
    // Nothing takes it: the row ends all the same, and the hold with it.
    f.eyeHeld = true;
    f.cuts = 2;
    ExpectStep("a cut that did not take it", NextEyeStep(f, ""), EyeStep::Cut);
    f.cuts = 3;
    ExpectStep("no more cuts", NextEyeStep(f, ""), EyeStep::End);
}

void TheReachHolds()
{
    // 51859: SpellRange 36, 45 yards; the hover and the arrival together stay
    // inside it.
    Expect(EYE_HOVER_YARDS + EYE_ARRIVE_YARDS < 45.0f, "the siphon reaches from the hover");
    EyeFlightFacts f = Flying();
    f.yardsToHover = 5.0f;
    ExpectStep("at the edge of there", NextEyeStep(f, nullptr), EyeStep::Siphon);
    f.yardsToHover = 5.1f;
    ExpectStep("just past it", NextEyeStep(f, nullptr), EyeStep::Fly);
    f.yardsToHover = -1.0f;
    ExpectStep("unread", NextEyeStep(f, nullptr), EyeStep::Wait);
    f.yardsToHover = std::numeric_limits<float>::quiet_NaN();
    ExpectStep("nonsense", NextEyeStep(f, nullptr), EyeStep::Wait);
}

void EveryBadEndTakesTheEyeBack()
{
    EyeFlightFacts f;
    f.buildingsLeft = 4;
    f.waitedMs = 14999;
    ExpectStep("the eye may still come", NextEyeStep(f, nullptr), EyeStep::Wait);
    f.waitedMs = 15000;
    ExpectStep("no eye came", NextEyeStep(f, nullptr), EyeStep::End, R::NoEye);

    f = Flying();
    f.eyeHeld = false;
    ExpectStep("the eye was shot down", NextEyeStep(f, nullptr), EyeStep::End, R::EyeLost);

    f = Flying();
    f.alive = false;
    ExpectStep("the character died", NextEyeStep(f, nullptr), EyeStep::Recall, R::Died);

    f = Flying();
    f.yardsToHover = 1.0f;
    f.siphonsHere = 2;
    ExpectStep("two siphons without credit", NextEyeStep(f, nullptr), EyeStep::Siphon);
    f.siphonsHere = 3;
    f.eyeChanneling = true;
    ExpectStep("the third still runs", NextEyeStep(f, nullptr), EyeStep::Wait);
    f.eyeChanneling = false;
    ExpectStep("three without credit", NextEyeStep(f, nullptr), EyeStep::Recall, R::NoCredit);

    f = Flying();
    f.eyeMoving = true;
    f.waitedMs = 239999;
    ExpectStep("just in time", NextEyeStep(f, nullptr), EyeStep::Wait);
    f.waitedMs = 240000;
    ExpectStep("too long", NextEyeStep(f, nullptr), EyeStep::Recall, R::TimedOut);
    f.eyeChanneling = true;
    ExpectStep("too long, under a siphon", NextEyeStep(f, nullptr), EyeStep::Cut, R::TimedOut);

    // The ending stays the one first decided, whatever the next poll reads.
    f.eyeHeld = false;
    f.eyeChanneling = false;
    ExpectStep("the ending is kept", NextEyeStep(f, R::TimedOut), EyeStep::End, R::TimedOut);
    // The last credit counts even when the eye is lost in the same poll.
    f.buildingsLeft = 0;
    ExpectStep("done and gone", NextEyeStep(f, nullptr), EyeStep::End);
}

void TheRetries()
{
    Expect(EyeRetry(R::Malformed) == TownRetry::Never && EyeRetry(R::NoErrand) == TownRetry::Never &&
               EyeRetry(R::NotInLog) == TownRetry::Never && EyeRetry(R::NoMarker) == TownRetry::Never,
           "what no second flight can change is never retried");
    Expect(EyeRetry(R::EyeLost) == TownRetry::Later && EyeRetry(R::NoEye) == TownRetry::Later &&
               EyeRetry(R::NoCredit) == TownRetry::Later && EyeRetry(R::TimedOut) == TownRetry::Later &&
               EyeRetry(R::Died) == TownRetry::Later && EyeRetry(R::LeftWorld) == TownRetry::Later,
           "a flight that failed may fly again");
    Expect(EyeRetry(QuestUseRefusal::NoBotAI) == TownRetry::Never &&
               EyeRetry(QuestUseRefusal::TooFar) == TownRetry::Later,
           "a wall of the click keeps the click's own answer");
}

}  // namespace

void TheBuildSaysSo()
{
    bool said = false;
    for (BuildFact const& fact : BuildReport("core", {}))
        said = said || (fact.name == "fly_eye" && fact.value == "quest" &&
                        fact.source == SOURCE_COMPILED);
    Expect(said, "the build report carries the order's own fact");
}

int main()
{
    TheRowParses();
    TheErrandIsTheQuests();
    AWholeFlight();
    TheReachHolds();
    EveryBadEndTakesTheEyeBack();
    TheRetries();
    TheBuildSaysSo();
    if (failures)
        return 1;
    std::puts("fly-eye: ok");
    return 0;
}
