/*
 * A far walk that begins with `new rpg` off is offered a flight like any other:
 * the strategy is lent for the flight and taken back however the flight ends.
 *
 * Measured on the dev realm over 24 hours to 2026-12-22 (#1960): of the walks to
 * a spawn of 1,500 yards or more, 227 that began with the strategy on took about
 * 0.9 flights each and 55 percent arrived; 85 that began with it off took none
 * and 9 percent arrived.
 *
 * Every expected value below is the ticket's: "after the landing, and after every
 * way the flight can end early, the strategy is as it was before the walk; the
 * death loop hold takes nothing during the flight".
 *
 * Compiled against src/overseer_decisions.cpp and nothing else, plus a read of
 * the module source for the wiring.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace D = OverseerDecisions;
using Step = D::FarFlightLoanStep;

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

// A walker lent the strategy, on its way to the flight master.
D::FarFlightLoanFacts OnTheLeg()
{
    D::FarFlightLoanFacts f;
    f.lent = true;
    f.online = true;
    f.inWorld = true;
    f.legOpen = true;
    return f;
}

void TheLoanStandsForTheFlight()
{
    D::FarFlightLoanFacts f = OnTheLeg();
    Check("walking to the flight master", D::ReadFarFlightLoan(f) == Step::Keep);
    f.inFlight = true;
    Check("in the air", D::ReadFarFlightLoan(f) == Step::Keep);
}

void EveryWayOutGivesItBack()
{
    D::FarFlightLoanFacts f = OnTheLeg();
    f.legOpen = false;
    Check("landed, or the flight never started and its leg was given up",
          D::ReadFarFlightLoan(f) == Step::GiveBack);

    // The walk ran out of time, or its crossing was over, with the rider in the
    // air: kept until it is down, then given back.
    f.inFlight = true;
    Check("the walk ended in the air", D::ReadFarFlightLoan(f) == Step::Keep);
    f.inFlight = false;
    Check("...and the rider is down", D::ReadFarFlightLoan(f) == Step::GiveBack);

    // A death ends the walk, which closes the leg; the corpse is in the world.
    Check("died on the way to the flight master", D::ReadFarFlightLoan(f) == Step::GiveBack);

    f = OnTheLeg();
    f.legOpen = false;
    f.inWorld = false;
    Check("teleported, between maps: asked again", D::ReadFarFlightLoan(f) == Step::Keep);
    f.inWorld = true;
    Check("...and given back on the other side", D::ReadFarFlightLoan(f) == Step::GiveBack);

    f = OnTheLeg();
    f.online = false;
    f.inWorld = false;
    Check("logged out: the next login builds the strategies anew",
          D::ReadFarFlightLoan(f) == Step::Forget);

    // A restart keeps no loan, so a character is only ever read as not lent.
    f = OnTheLeg();
    f.lent = false;
    f.legOpen = false;
    Check("not lent: its own strategy is left alone", D::ReadFarFlightLoan(f) == Step::Keep);
}

void AnotherHoldDoesNotKeepIt()
{
    // A hold placed during the loan found `stay` off, `follow` on and the lent
    // strategy on, and took all three.
    D::HoldDebt took;
    took.addedStay = true;
    took.removedFollow = true;
    took.removedNewRpg = true;
    D::HoldDebt const owes = D::SettleLoanInHold(took);
    Check("the hold does not hand the loan out again", !owes.removedNewRpg);
    Check("it still owes what was the walker's own", owes.addedStay && owes.removedFollow);
}

void TheDeathLoopHoldWaits()
{
    using W = D::DeathLoopHoldWhy;
    using S = D::DeathLoopHoldStep;
    // It stands in the flagged zone and carries the lent strategy. The adapter
    // passes the loan as another hold in force (wired below).
    Check("nothing is taken during the flight",
          D::DeathLoopHoldStepFor(W::Holds, true, true, true) == S::Nothing);
    Check("nor handed back over the zone line",
          D::DeathLoopHoldStepFor(W::LeftZone, true, true, true) == S::Nothing);
    Check("after the flight the rule hands back what it took itself",
          D::DeathLoopHoldStepFor(W::LeftZone, true, false, false) == S::HandBack);
}

std::string Read(char const* path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

// From `start` to the first `end` after it, or empty.
std::string Between(std::string const& text, char const* start, char const* end)
{
    std::size_t const a = text.find(start);
    if (a == std::string::npos)
        return "";
    std::size_t const b = text.find(end, a);
    return b == std::string::npos ? "" : text.substr(a, b - a);
}

bool InOrder(std::string const& text, char const* first, char const* second)
{
    std::size_t const a = text.find(first);
    return a != std::string::npos && text.find(second, a) != std::string::npos;
}

void TheAdapterIsWired()
{
    std::string const src = Read("src/mod_overseer.cpp");
    Check("mod_overseer.cpp was read", !src.empty());

    std::string const offer =
        Between(src, "    FlightTurn OfferFarWalkFlight(", "\n    }\n");
    Check("the strategy is lent before the flight logic is asked",
          InOrder(offer, "LendFarFlight(", "ConsiderFlight("));
    Check("no flight: the loan goes back before the walk takes its hold",
          InOrder(offer, "TakeFarFlightLoanBack(", "RetakeWalkHold("));

    std::string const landing = Between(src, "if (state == D::MailWalkState::Flying)",
                                        "if (state == D::MailWalkState::Walking)");
    Check("a leg that is over: the loan goes back before the walk takes its hold",
          InOrder(landing, "TakeFarFlightLoanBack(", "RetakeWalkHold("));

    Check("every walk poll settles what ended without a landing",
          src.find("ResolveMailWalks(sincePollMs);\n        SettleFarFlightLoans();") !=
              std::string::npos);
    std::string const cancel =
        Between(src, "    void CancelCrossBerthWalk(", "\n    }\n");
    Check("a crossing that cancels its walk settles it too",
          InOrder(cancel, "SettleFarFlightLoans();", "ReleaseHold("));

    std::string const loop = Between(src, "bool const otherHold = HeldStill(name)", ";");
    Check("the death loop hold counts the loan as another hold",
          loop.find("_farFlightLoans.count(name) != 0") != std::string::npos);
}

}  // namespace

int main()
{
    TheLoanStandsForTheFlight();
    EveryWayOutGivesItBack();
    AnotherHoldDoesNotKeepIt();
    TheDeathLoopHoldWaits();
    TheAdapterIsWired();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("ok\n");
    return EXIT_SUCCESS;
}
