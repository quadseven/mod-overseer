/*
 * A family member keeps `new rpg` on its raid's walk to the door (wow-overseer
 * ticket 765). The rule, and the five places that ask it.
 *
 * The expected answers are the task's: only while the raid assembles or walks its
 * raiders back to the door (#2079), only for an aim the raid run itself holds, never for a character a person plays.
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
         {RaidRunPhase::Idle, RaidRunPhase::Form, RaidRunPhase::Restage, RaidRunPhase::Enter})
        Check("nor does any other phase", !RaidWalkSteers(phase, true, true, false));
    Check("a person's character is lent nothing",
          !RaidWalkSteers(RaidRunPhase::Assemble, true, true, true));
}

// After a wipe (#2079): the run wrote the walk to the door for its living raiders
// outside and nothing walked them, because only ASSEMBLE lent them the strategy.
void TheWayBackIsWalkedToo()
{
    for (RaidRunPhase const phase :
         {RaidRunPhase::Hold, RaidRunPhase::Clear, RaidRunPhase::Recover})
    {
        Check("a raider the run walks back to its door steers itself",
              RaidWalkSteers(phase, true, true, false));
        Check("not on an aim the run does not hold", !RaidWalkSteers(phase, false, true, false));
        Check("nor when the run is not walking it", !RaidWalkSteers(phase, true, false, false));
        Check("nor a person's character", !RaidWalkSteers(phase, true, true, true));
    }
}

void TheRaidKeepsItsHead()
{
    for (RaidRunPhase const phase :
         {RaidRunPhase::Form, RaidRunPhase::Assemble, RaidRunPhase::Restage, RaidRunPhase::Enter,
          RaidRunPhase::Hold, RaidRunPhase::Clear, RaidRunPhase::Recover})
        Check("the head is the raid's in every phase of its run", RaidRunKeepsItsPeople(phase));
    Check("and free without one", !RaidRunKeepsItsPeople(RaidRunPhase::Idle));
    Check("a head the raid keeps goes back for nobody",
          RunLetsTheLeaderFetch(FetchRunPhase::Committed) == FetchRunAnswer::Refuse);
}

void AFullBagDoesNotShutTheRaidsOwnDoor()
{
    for (RaidRunPhase const phase : {RaidRunPhase::Enter, RaidRunPhase::Hold,
                                     RaidRunPhase::Clear, RaidRunPhase::Recover})
        Check("the run knocks its raiders through", RaidSendsThroughItsDoor(phase));
    for (RaidRunPhase const phase : {RaidRunPhase::Idle, RaidRunPhase::Form,
                                     RaidRunPhase::Assemble, RaidRunPhase::Restage})
        Check("and sends nobody through before", !RaidSendsThroughItsDoor(phase));
}

// Which raid's door the bag hold could shut at all: one whose map has a row in the
// dungeon table. The Upper Spire shares the Lower Spire's map, Molten Core has none.
bool HasADungeonRow(std::string const& table, unsigned insideMapId)
{
    // A row begins {"name", outside map, entry trigger, inside map, ...
    std::string const wanted = std::to_string(insideMapId);
    for (std::size_t at = table.find("\n            {\""); at != std::string::npos;
         at = table.find("\n            {\"", at + 1))
    {
        std::size_t field = at;
        for (int comma = 0; comma < 3; ++comma)
            field = table.find(',', field + 1);
        std::size_t const end = table.find(',', field + 1);
        if (table.substr(field + 2, end - field - 2) == wanted)
            return true;
    }
    return false;
}

void TheHookLetsTheRaidIn(std::string const& text)
{
    std::string const table =
        Body(text, "    static std::vector<DungeonPortal> const& DungeonPortals()");
    Check("the Upper Spire's map is in the dungeon table",
          HasADungeonRow(table, RaidDoorFor("ubrs")->insideMapId));
    Check("Molten Core's is not, so its door was never shut",
          !HasADungeonRow(table, RaidDoorFor("moltencore")->insideMapId));
    std::string const hook = Body(text, "    static bool DoorShutFor(");
    std::size_t const open = hook.find("RaidDoorOpenOnto(player->GetName()) == targetMapId");
    Check("the hook asks for the raid's own door first",
          open != std::string::npos && open < hook.find("DungeonDoorShut("));
    Check("and only a member of a raid group is let through",
          hook.find("group->isRaidGroup()") < open);
    std::string const drive = Body(text, "    void DriveRaidRun()");
    std::size_t const fresh = drive.find("std::map<std::string, uint32> doorsOpen;");
    std::size_t const loop = drive.find(": LoadFamilyRosters())");
    std::size_t const set = drive.find("SetRaidDoorsOpen(std::move(doorsOpen));");
    Check("every poll replaces the whole book, so a family that is gone holds no door open",
          fresh < loop && loop < set && set != std::string::npos);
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
    facts.walked = true;
    Check("while its raid walks it there it keeps the loan",
          ReadRaidWalkLoan(facts) == RaidWalkLoan::Keep);
    facts.walked = false;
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
          walks.find("WalkedByItsRaid(member)") != std::string::npos);
    // The head's family book does not name a raider of another family.
    Check("the phase is the raid's, whatever family the raider is of",
          walks.find("RaidPhaseOf(member, name)") != std::string::npos &&
              walks.find("_raidRunPhaseByMember") == std::string::npos);
    std::string const walked = Body(text, "    bool WalkedByItsRaid(Player* member) const");
    Check("inside, only who is still on the way back is walked, so the loan ends at the door",
          walked.find("run.seatsToDoor && run.seatsWalking.count(member->GetName())") !=
              std::string::npos);
    // Only a grant this module has just made for that walk is written down as lent.
    std::size_t const lends = text.find("_raidWalkLoans.insert(name);");
    std::size_t const grants = text.rfind("botAI->ChangeStrategy(\"+new rpg\"", lends);
    Check("the loan is noted where the travel drive lends it",
          lends != std::string::npos && grants != std::string::npos && lends - grants < 1500);
    Check("and nowhere else", Count(text, "_raidWalkLoans.insert(") == 1);

    // `follow` pulls a walker to its leader, and the far walk lets any walk under way
    // end first: one step of it was a minute the wrong way.
    std::size_t const takes = text.find("    void TakeFollowForTheRaidWalk(");
    std::string const taken = takes == std::string::npos ? "" : text.substr(takes, 700);
    std::size_t const asksWalk = taken.find("!WalksToItsRaid(name)");
    std::size_t const off = taken.find("ChangeStrategy(\"-follow\", BOT_STATE_NON_COMBAT)");
    Check("a raid's walk takes `follow` off, and no other errand does",
          asksWalk != std::string::npos && off != std::string::npos && asksWalk < off &&
              taken.find("_raidWalkFollow.insert(name);") != std::string::npos);
    std::size_t const sends = text.find("botAI->rpgInfo.ChangeToWanderNpc(moverEntry, aimAt);");
    std::size_t const before = text.rfind("TakeFollowForTheRaidWalk(name, botAI);", sends);
    Check("before each step it is sent", sends != std::string::npos &&
                                             before != std::string::npos && sends - before < 200);
    std::size_t const returns = text.find("    void ReturnRaidWalkFollow()");
    std::string const back = returns == std::string::npos ? "" : text.substr(returns, 1700);
    Check("it is given back by the loan's own rule, not to who leads",
          back.find("D::ReadRaidWalkLoan(facts)") != std::string::npos &&
              back.find("facts.steersAnyway = member && LeadsItsParty(member);") !=
                  std::string::npos &&
              back.find("ChangeStrategy(\"+follow\", BOT_STATE_NON_COMBAT)") !=
                  std::string::npos);
    Check("on every raid poll, after the loan",
          text.find("        SettleRaidWalkLoans();\n        ReturnRaidWalkFollow();\n") !=
              std::string::npos);
    std::size_t const regrants = text.find("had a master but no follow strategy");
    std::size_t const regrantAsks = text.rfind("if (!botAI->HasStrategy(\"follow\"", regrants);
    Check("the party poll does not put it on under the walk",
          regrants != std::string::npos && regrantAsks != std::string::npos &&
              text.substr(regrantAsks, regrants - regrantAsks).find("!_raidWalkFollow.count(p->GetName())") !=
                  std::string::npos);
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
    TheHookLetsTheRaidIn(text);
    std::string const on = Body(text, "    bool OnARaidRunNow(std::string const& name) const");
    Check("a head that is not in the world is on no raid run",
          on.find("return player && InARaidRun(player, name);") != std::string::npos);
    std::string const facts =
        Body(text, "    OverseerDecisions::HeadTravelFacts HeadTravelFactsFor(");
    Check("the regroup wait is told that the head is on a raid run",
          facts.find("facts.raidRun = OnARaidRunNow(name);") != std::string::npos);
    std::string const fetch =
        Body(text, "    OverseerDecisions::FetchRunPhase FetchRunPhaseFor(");
    std::size_t const asksRaid = fetch.find("if (OnARaidRunNow(leaderName))");
    Check("and the walk back reads the raid before the dungeon run",
          asksRaid != std::string::npos &&
              asksRaid < fetch.find("_dungeonRunCoordinators.find("));
}
}  // namespace

int main()
{
    OnlyOnTheRaidsOwnWalk();
    TheWayBackIsWalkedToo();
    TheRaidKeepsItsHead();
    AFullBagDoesNotShutTheRaidsOwnDoor();
    WhoLeftTheRaidDoesNotWalkToIt();
    OnlyTheLoanIsTakenBack();
    TheHeadDoesNotStopForIt();
    ThePlacesThatAsk();
    if (failures == 0)
        std::printf("ok\n");
    return failures ? 1 : 0;
}
