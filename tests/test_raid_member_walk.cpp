/*
 * A family member keeps `new rpg` on its raid's walk to the door (wow-overseer
 * ticket 765). The rule, and the five places that ask it.
 *
 * The expected answers are the task's: only while the raid assembles, only for an aim
 * the raid run itself holds, never for a character a person plays.
 *
 * Compiled against src/overseer_decisions.cpp.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

using namespace OverseerDecisions;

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

std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

unsigned Count(std::string const& text, std::string const& needle)
{
    unsigned n = 0;
    for (std::size_t at = text.find(needle); at != std::string::npos;
         at = text.find(needle, at + needle.size()))
        ++n;
    return n;
}

void OnlyOnTheRaidsOwnWalk()
{
    Check("a member on the run's walk steers itself",
          RaidWalkSteers(RaidRunPhase::Assemble, true, true, false));
    Check("an aim the run does not hold gives it nothing",
          !RaidWalkSteers(RaidRunPhase::Assemble, false, true, false));
    for (RaidRunPhase const phase :
         {RaidRunPhase::Idle, RaidRunPhase::Form, RaidRunPhase::Restage, RaidRunPhase::Enter,
          RaidRunPhase::Hold, RaidRunPhase::Clear, RaidRunPhase::Recover})
        Check("nor does any other phase", !RaidWalkSteers(phase, true, true, false));
    Check("a person's character is lent nothing",
          !RaidWalkSteers(RaidRunPhase::Assemble, true, true, true));
}

void WhoLeftTheRaidDoesNotWalkToIt()
{
    Check("a member that was put out of the raid gets nothing for its walk",
          !RaidWalkSteers(RaidRunPhase::Assemble, true, false, false));
}

void OnlyTheLoanIsTakenBack()
{
    // The review's cases: a true walker after its hold, one lent the strategy for a
    // flight, and one that steers by another right.
    RaidWalkLoanFacts facts;
    facts.online = true;
    facts.assembles = true;
    Check("while its raid assembles it keeps the loan",
          ReadRaidWalkLoan(facts) == RaidWalkLoan::Keep);
    facts.assembles = false;
    Check("however that ended, it is taken back",
          ReadRaidWalkLoan(facts) == RaidWalkLoan::TakeBack);
    RaidWalkLoanFacts other = facts;
    other.flies = true;
    Check("not before a flight is over", ReadRaidWalkLoan(other) == RaidWalkLoan::Keep);
    other.steersAnyway = true;
    Check("whatever else it does", ReadRaidWalkLoan(other) == RaidWalkLoan::Keep);
    other = facts;
    other.held = true;
    Check("nor from under a hold that owes it", ReadRaidWalkLoan(other) == RaidWalkLoan::Keep);
    other = facts;
    other.steersAnyway = true;
    Check("an errand or the lead of its group keeps the strategy",
          ReadRaidWalkLoan(other) == RaidWalkLoan::Forget);
    other = facts;
    other.online = false;
    Check("who is gone owes nothing", ReadRaidWalkLoan(other) == RaidWalkLoan::Forget);
}

void TheHeadDoesNotStopForIt()
{
    // What the two family rules do with a member that walks on purpose.
    RegroupMember far;
    far.name = "a member on the raid's walk";
    far.seen = true;
    far.sameMap = true;
    far.alive = true;
    far.yards = 3000.f;
    far.onItsOwnErrand = true;
    RegroupLimits limits;
    limits.splitYards = 60.f;
    limits.rejoinYards = 40.f;
    Check("he does not wait for a member that walks there itself",
          ReadRegroupClaim(far, limits, false) == RegroupClaim::OwnErrand);
}

void ThePlacesThatAsk()
{
    // The adapter cannot be compiled without the whole core, so its wiring is read as
    // text. The five places are the task's list.
    std::ifstream in("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Check("the adapter was read", !text.empty());

    std::string const walks = Body(text, "    bool WalksToItsRaid(std::string const& name) const");
    Check("the claim must be the raid run's", walks.find("TravelOwner::Run") != std::string::npos);
    Check("and a person is asked for", walks.find("PlayedByAPerson(") != std::string::npos);

    Check("and its raid's own group",
          walks.find("InAnAssemblingRaid(member)") != std::string::npos);
    // Only a grant this module has just made for that walk is written down as lent.
    std::size_t const lends = text.find("_raidWalkLoans.insert(name);");
    std::size_t const grants = text.rfind("botAI->ChangeStrategy(\"+new rpg\"", lends);
    Check("the loan is noted where the travel drive lends it",
          lends != std::string::npos && grants != std::string::npos && lends - grants < 1500);
    Check("and nowhere else", Count(text, "_raidWalkLoans.insert(") == 1);
    std::string const drive = Body(text, "    void DriveRaidSeatWalks(");
    Check("a member that left the raid loses its aim",
          drive.find("_travelAims.ReleaseRunAim(*it, aim") != std::string::npos);

    // The party poll, the quest drive and the travel drive ask MaySteerItself.
    std::string const steers = Body(text, "    bool MaySteerItself(std::string const& name) const");
    Check("whoever may steer itself may walk to its raid",
          steers.find("WalksToItsRaid(name)") != std::string::npos);
    Check("the wait for the family and the walk back leave it out",
          Count(text, "if (WalksToItsRaid(member.name))\n"
                      "                member.onItsOwnErrand = true;") == 2);
    Check("a walk back under way ends for it",
          text.find("!WalksToItsRaid(fetch.target)") != std::string::npos);
}
}  // namespace

int main()
{
    OnlyOnTheRaidsOwnWalk();
    WhoLeftTheRaidDoesNotWalkToIt();
    OnlyTheLoanIsTakenBack();
    TheHeadDoesNotStopForIt();
    ThePlacesThatAsk();
    if (failures == 0)
        std::printf("ok\n");
    return failures ? 1 : 0;
}
