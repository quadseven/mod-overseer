/*
 * The second clicker stands where the portal will open (#2062).
 *
 * The portal of a meeting stone opens beside the summoner, and the second click
 * is measured from the portal. A large stone is in reach of two members on two
 * sides of it, too far from each other. Such a summon opened the portal, was
 * refused, and left the summoner channelling, so the next asks were refused too.
 *
 * Pinned here: whom the approach walks where, its two clocks, and which channel
 * a refused row ends. The adapter's calls are read out of its source, because
 * they need the core. Compiled against src/overseer_decisions.cpp only.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using OverseerDecisions::MayEndSummonChannel;
using OverseerDecisions::ReadSecondClicker;
using OverseerDecisions::SecondClicker;
using OverseerDecisions::SummonRefusalRetry;
using OverseerDecisions::TownRetry;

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

constexpr uint32_t CEILING_MS = 10000;

void TwoSidesOfALargeStoneIsAWalkAndNotAClick()
{
    Check("in reach of the stone and not of the portal walks to the portal",
          ReadSecondClicker(true, true, false, 0, CEILING_MS) == SecondClicker::ToThePortal);
    Check("in reach of the portal is ready",
          ReadSecondClicker(true, true, true, 0, CEILING_MS) == SecondClicker::Ready);
    Check("the portal's reach decides, not the stone's",
          ReadSecondClicker(true, false, true, 0, CEILING_MS) == SecondClicker::Ready);
}

// The portal's place moves with the summoner, so it means nothing before the
// summoner has come to the stone.
void WhileTheSummonerStillWalksTheStoneIsTheAim()
{
    Check("both walk to the stone",
          ReadSecondClicker(false, false, false, 0, CEILING_MS) == SecondClicker::ToTheStone);
    Check("beside a summoner who is still walking is no arrival",
          ReadSecondClicker(false, false, true, 0, CEILING_MS) == SecondClicker::ToTheStone);
    Check("at the stone it waits for the summoner",
          ReadSecondClicker(false, true, false, 0, CEILING_MS) == SecondClicker::Waits);
}

void TheWalkToThePortalHasItsOwnClock()
{
    Check("a moment before the end it still walks",
          ReadSecondClicker(true, true, false, CEILING_MS - 1, CEILING_MS)
              == SecondClicker::ToThePortal);
    Check("then it is over",
          ReadSecondClicker(true, true, false, CEILING_MS, CEILING_MS)
              == SecondClicker::OutOfTime);
    Check("an arrival on the last poll is an arrival",
          ReadSecondClicker(true, true, true, CEILING_MS, CEILING_MS) == SecondClicker::Ready);
    Check("another pair may try at once",
          SummonRefusalRetry("the second clicker did not reach the summoner in time")
              == TownRetry::Elsewhere);
}

void OnlyTheChannelOfThisRowIsEnded()
{
    Check("the channel this row's click started", MayEndSummonChannel(23598, 23598));
    Check("no click, no channel to end", !MayEndSummonChannel(0, 23598));
    Check("another spell is left alone", !MayEndSummonChannel(23598, 1949));
    Check("a channel that is over", !MayEndSummonChannel(23598, 0));
    Check("nothing at all", !MayEndSummonChannel(0, 0));
}

std::string Body(std::string const& text, std::string const& head)
{
    std::size_t const from = text.find(head);
    if (from == std::string::npos)
        return "";
    // A function of the class body ends at the first brace on its own margin.
    std::size_t const to = text.find("\n    }\n", from);
    return text.substr(from, to - from);
}

bool Has(std::string const& body, char const* what)
{
    return body.find(what) != std::string::npos;
}

void TheAdapterAsksAndEnds()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::ostringstream all;
    all << in.rdbuf();
    std::string const text = all.str();
    Check("the adapter is readable", !text.empty());

    std::string const approach = Body(text, "bool ResolveSummonApproach(");
    Check("the walk's poll reads the second clicker", Has(approach, "ReadSecondClicker("));
    Check("its own reason is written",
          Has(approach, "the second clicker did not reach the summoner in time"));
    Check("a row that would click at once asks the same question",
          Has(Body(text, "static char const* DoSummon("), "ReachesThePortalPlace("));
    Check("the walk there is over proven ground",
          Has(Body(text, "static bool WalkClickerTo("), "GroundedStep("));
    Check("nobody is walked to a place on another map",
          Has(Body(text, "static bool WalkClickerTo("), "want.GetMapId() != who->GetMapId()"));
    Check("a refusal after the click ends the channel",
          Has(Body(text, "bool ResolveSummonPortal("), "EndSummonChannel("));
    Check("a summon that moved nobody ends it too",
          Has(Body(text, "void ResolveSummonChecks("), "EndSummonChannel("));
    Check("the channel is compared with the row's own",
          Has(Body(text, "static void EndSummonChannel("), "MayEndSummonChannel("));
    Check("the row says so", Has(text, "\\\"channel_ended\\\":"));
}

}  // namespace

int main()
{
    TwoSidesOfALargeStoneIsAWalkAndNotAClick();
    WhileTheSummonerStillWalksTheStoneIsTheAim();
    TheWalkToThePortalHasItsOwnClock();
    OnlyTheChannelOfThisRowIsEnded();
    TheAdapterAsksAndEnds();
    if (failures)
        return 1;
    std::printf("summon second clicker: ok\n");
    return 0;
}
