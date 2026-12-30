/*
 * A raid's guild seats walk to the door by the guild far walk (wow-overseer
 * ticket 765). The rules, one poll at a time, and the wiring that carries them.
 *
 * Expected values come from the ticket's task: eight of the realm's twelve far
 * walks for the raid, three walks and two deaths per seat, ninety minutes at
 * most, and the landings at flight points 70 and 71 that nobody survived.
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

// A seat with nothing in its way, on the door's map.
RaidSeatWayFacts Clear()
{
    RaidSeatWayFacts facts;
    facts.onDoorMap = true;
    facts.now = 100000;
    return facts;
}

void TheFollowerWallOpensForOneCaseOnly()
{
    for (RaidRunPhase const phase :
         {RaidRunPhase::Assemble, RaidRunPhase::Hold, RaidRunPhase::Clear, RaidRunPhase::Recover})
        Check("a seat of the assembling or returning raid passes",
              !FollowerWallStands(true, true, phase));
    Check("any other follower does not", FollowerWallStands(true, false, RaidRunPhase::Assemble));
    for (RaidRunPhase const phase :
         {RaidRunPhase::Idle, RaidRunPhase::Form, RaidRunPhase::Restage, RaidRunPhase::Enter})
        Check("a seat outside walking phases does not", FollowerWallStands(true, true, phase));
    Check("a character that follows nobody meets no wall",
          !FollowerWallStands(false, false, RaidRunPhase::Idle));
}

void EveryOtherWallStands()
{
    // The follower wall is open; each other wall of the walk's own gate still
    // answers, and the seat is refused with that answer.
    auto const refusedBy = [](void (*close)(MailWalkGateFacts&)) -> std::string
    {
        MailWalkGateFacts gate;
        gate.hasBotAI = true;
        gate.inWorld = true;
        gate.alive = true;
        gate.groupedFollower = FollowerWallStands(true, true, RaidRunPhase::Assemble);
        close(gate);
        RaidSeatWayFacts facts = Clear();
        facts.wall = MailWalkGate(gate);
        RaidSeatWayStep const step = DecideRaidSeatWay(facts, RaidSeatWalkMemo{});
        return step.way == RaidSeatWay::Walk ? "not refused" : step.why;
    };
    namespace R = MailWalkRefusal;
    Check("no wall, no refusal", refusedBy([](MailWalkGateFacts&) {}) == "not refused");
    Check("dead", refusedBy([](MailWalkGateFacts& g) { g.alive = false; }) == R::Dead);
    Check("in a fight", refusedBy([](MailWalkGateFacts& g) { g.inCombat = true; }) == R::InCombat);
    Check("in flight", refusedBy([](MailWalkGateFacts& g) { g.inFlight = true; }) == R::InFlight);
    Check("in an instance",
          refusedBy([](MailWalkGateFacts& g) { g.inInstance = true; }) == R::InInstance);
    Check("logging out",
          refusedBy([](MailWalkGateFacts& g) { g.loggingOut = true; }) == R::LoggingOut);
    Check("already walking",
          refusedBy([](MailWalkGateFacts& g) { g.alreadyWalking = true; }) == R::AlreadyWalking);
    Check("held by another verb",
          refusedBy([](MailWalkGateFacts& g) { g.heldByAnother = true; }) == R::HeldByAnother);
}

void ARaidWalkEndsLikeAnyOther()
{
    // A walk under way is judged by JudgeMailWalk, which is told nothing about
    // raids: the deadly road, the fights and the ground end it.
    MailWalkFacts walk;
    walk.present = true;
    walk.alive = true;
    walk.sameMap = true;
    walk.timeoutMs = 1800000;
    walk.stallMs = 120000;
    walk.combatAllowanceMs = MAIL_WALK_COMBAT_PAUSE_SECONDS * 1000u;
    Check("it walks", JudgeMailWalk(walk) == MailWalkState::Walking);

    MailWalkFacts road = walk;
    road.roadLethal = true;
    Check("a deadly road ends it", JudgeMailWalk(road) == MailWalkState::LethalRoad);

    MailWalkFacts fight = walk;
    fight.inCombat = true;
    fight.combatMs = MAIL_WALK_COMBAT_PAUSE_SECONDS * 1000u;
    Check("too much fighting ends it", JudgeMailWalk(fight) == MailWalkState::EnteredCombat);

    MailWalkFacts ground = walk;
    ground.groundRefusals = MAIL_WALK_GROUND_REFUSALS_MAX;
    Check("ground that does not hold ends it",
          JudgeMailWalk(ground) == MailWalkState::GroundRefused);
}

void TheRaidWalksInWaves()
{
    RaidSeatWayFacts facts = Clear();
    facts.raidWalksUnderWay = 7;
    Check("the eighth seat sets off",
          DecideRaidSeatWay(facts, RaidSeatWalkMemo{}).way == RaidSeatWay::Walk);
    facts.raidWalksUnderWay = 8;
    RaidSeatWayStep const ninth = DecideRaidSeatWay(facts, RaidSeatWalkMemo{});
    Check("the ninth waits its turn", ninth.way == RaidSeatWay::WaitsItsTurn);

    facts = Clear();
    facts.budget = FarWalkBudgetGate({}, facts.now, 12, 12, 2);
    RaidSeatWayStep const full = DecideRaidSeatWay(facts, RaidSeatWalkMemo{});
    Check("a full realm is a turn to wait for", full.way == RaidSeatWay::WaitsItsTurn);
    Check("and says the same, so the line is not repeated",
          std::string(full.why) == ninth.why && *full.why);

    facts.budget = FarWalkBudgetGate({facts.now - 10, facts.now - 5}, facts.now, 0, 12, 2);
    RaidSeatWayStep const spent = DecideRaidSeatWay(facts, RaidSeatWalkMemo{});
    Check("two starts in the hour refuse the third", spent.way == RaidSeatWay::Refused);
}

void ASeatOnAnotherMapIsNamedAndNotWalked()
{
    RaidSeatWayFacts facts = Clear();
    facts.onDoorMap = false;
    RaidSeatWayStep const step = DecideRaidSeatWay(facts, RaidSeatWalkMemo{});
    Check("it is refused", step.way == RaidSeatWay::Refused);
    Check("with its own reason", std::string(step.why) == RaidSeatRefusal::OtherMap);
    Check("and ASSEMBLE does not wait for it", !RaidSeatIsComing(step.way, RaidSeatWalkMemo{}));
}

void WhoIsAPerson()
{
    // The task's table: a player who sits in the raid must be able to walk, and
    // the streamed family, which has clients too, is the module's to move.
    Check("a character with no bot is a person", PlayedByAPerson(false, true, false));
    Check("on the roster too", PlayedByAPerson(false, true, true));
    Check("a guest at a client is a person, bot or not", PlayedByAPerson(true, true, false));
    Check("the streamed family is not", !PlayedByAPerson(true, true, true));
    Check("a guild bot without a client is not", !PlayedByAPerson(true, false, false));
}

void APersonIsLeftAlone()
{
    RaidSeatWayFacts facts = Clear();
    facts.playedByAPerson = true;
    RaidSeatWayStep const step = DecideRaidSeatWay(facts, RaidSeatWalkMemo{});
    Check("a seat a person plays is not walked", step.way == RaidSeatWay::Refused);
    Check("and says why", std::string(step.why) == RaidSeatRefusal::PlayedByAPerson);
    Check("ASSEMBLE does not wait for it", !RaidSeatIsComing(step.way, RaidSeatWalkMemo{}));
}

void TriesAndDeathsEnd()
{
    RaidSeatWayFacts facts = Clear();
    RaidSeatWalkMemo memo;
    for (int walk = 1; walk <= 3; ++walk)
    {
        Check("a seat with tries left walks",
              DecideRaidSeatWay(facts, memo).way == RaidSeatWay::Walk);
        NoteRaidSeatStart(memo);
        NoteRaidSeatEnd(memo, false, false, facts.now);
        Check("it is not asked again at once",
              DecideRaidSeatWay(facts, memo).way ==
                  (walk < 3 ? RaidSeatWay::WaitsToAskAgain : RaidSeatWay::GivenUp));
        facts.now += 299;
        if (walk < 3)
            Check("nor after 299 seconds",
                  DecideRaidSeatWay(facts, memo).way == RaidSeatWay::WaitsToAskAgain);
        facts.now += 1;
    }
    Check("after three walks it is given up",
          DecideRaidSeatWay(facts, memo).way == RaidSeatWay::GivenUp);

    NoteRaidSeatAssembleEnds(memo);
    Check("a new ASSEMBLE gives the tries back",
          DecideRaidSeatWay(facts, memo).way == RaidSeatWay::Walk);

    RaidSeatWalkMemo dies;
    NoteRaidSeatStart(dies);
    NoteRaidSeatEnd(dies, false, true, facts.now);
    Check("a dead seat does not start again at once",
          DecideRaidSeatWay(facts, dies).way == RaidSeatWay::WaitsToAskAgain);
    facts.now += 300;
    Check("after one death it may go again",
          DecideRaidSeatWay(facts, dies).way == RaidSeatWay::Walk);
    NoteRaidSeatStart(dies);
    NoteRaidSeatEnd(dies, false, true, facts.now);
    facts.now += 300;
    Check("after two it may not", DecideRaidSeatWay(facts, dies).way == RaidSeatWay::GivenUp);
    NoteRaidSeatAssembleEnds(dies);
    Check("nor in the next ASSEMBLE of the order",
          DecideRaidSeatWay(facts, dies).way == RaidSeatWay::GivenUp);
    NoteRaidSeatEnd(dies, true, false, facts.now);
    Check("an arrival does not take the deaths back", dies.deaths == 2);
}

void AWallThatPassesCostsNothing()
{
    // The kinds are the task's: these pass by themselves.
    for (char const* const wall : {MailWalkRefusal::InCombat, MailWalkRefusal::InFlight,
                                   MailWalkRefusal::LoggingOut})
    {
        RaidSeatWayFacts facts = Clear();
        RaidSeatWalkMemo memo;
        facts.wall = wall;
        RaidSeatWayStep const step = DecideRaidSeatWay(facts, memo);
        Check("a passing wall is waited out", step.way == RaidSeatWay::WaitsToPass);
        Check("ASSEMBLE goes on waiting for the seat", RaidSeatIsComing(step.way, memo));
        Check("it is said", RaidSeatAnswerIsNews(step, memo));
        memo.said = step.why;
        Check("once", !RaidSeatAnswerIsNews(step, memo));
        memo.said = "as many are walking as may walk at once";
        Check("and not between two other lines", !RaidSeatAnswerIsNews(step, memo));
        facts.wall = "";
        ++facts.now;
        Check("the next poll sends it", DecideRaidSeatWay(facts, memo).way == RaidSeatWay::Walk);
    }
    // And these do not.
    for (char const* const wall :
         {MailWalkRefusal::NoBotAI, MailWalkRefusal::OnRoster, MailWalkRefusal::InInstance,
          RaidSeatRefusal::OnlyDeadLanding, SpawnWalkRefusal::SpawnGround,
          FarWalkRefusal::BotBudgetSpent})
    {
        RaidSeatWayStep const step = RaidSeatMeetsWall(wall);
        Check("a lasting wall refuses", step.way == RaidSeatWay::Refused);
        Check("and ASSEMBLE does not wait", !RaidSeatIsComing(step.way, RaidSeatWalkMemo{}));
    }
    // A fight on the other continent does not make that seat one to wait for.
    RaidSeatWayFacts abroad = Clear();
    abroad.onDoorMap = false;
    abroad.wall = MailWalkRefusal::InCombat;
    Check("a seat on another map is refused, fighting or not",
          DecideRaidSeatWay(abroad, RaidSeatWalkMemo{}).way == RaidSeatWay::Refused);
}

void ARefusedSeatRests()
{
    RaidSeatWayFacts facts = Clear();
    RaidSeatWalkMemo memo;
    facts.wall = MailWalkRefusal::InInstance;
    Check("a lasting wall refuses", DecideRaidSeatWay(facts, memo).way == RaidSeatWay::Refused);
    NoteRaidSeatRefusal(memo, facts.now);
    facts.wall = "";
    RaidSeatWayStep const rests = DecideRaidSeatWay(facts, memo);
    Check("it is not asked on the next poll", rests.way == RaidSeatWay::WaitsToAskAgain);
    Check("ASSEMBLE does not wait for a refused seat", !RaidSeatIsComing(rests.way, memo));
    facts.now += 300;
    Check("it is asked after five minutes", DecideRaidSeatWay(facts, memo).way == RaidSeatWay::Walk);

    NoteRaidSeatStart(memo);
    NoteRaidSeatEnd(memo, false, false, facts.now);
    Check("ASSEMBLE waits for a seat resting between two walks",
          RaidSeatIsComing(DecideRaidSeatWay(facts, memo).way, memo));
    facts.underWay = true;
    Check("a walk under way is left alone",
          DecideRaidSeatWay(facts, memo).way == RaidSeatWay::OnItsWay);
}

void TheClockRunsOnUpToItsCeiling()
{
    Check("with nobody coming the wait is 15 minutes", RaidAssembleWaitSeconds(0, 0) == 900);
    Check("or 45 with a seat on another map", RaidAssembleWaitSeconds(1, 0) == 2700);
    Check("a seat coming early does not shorten it", RaidAssembleWaitSeconds(0, 10) == 900);
    Check("one last seen coming at 50 minutes carries it a minute past that",
          RaidAssembleWaitSeconds(0, 3000) == 3060);
    Check("ninety minutes is the end", RaidAssembleWaitSeconds(0, 9999) == 5400);

    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.raidFormed = true;
    facts.headAlive = true;
    facts.headAssembled = true;
    facts.inWorld = 40;
    facts.assembled = 5;
    facts.quorumSeats = 30;
    facts.quorumTanks = 3;
    facts.quorumHealers = 8;
    facts.heldSeconds = 3000;
    facts.seatsComingAt = 2995;
    RaidRunStep const waits = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("at 50 minutes with seats coming the raid still waits",
          waits.phase == RaidRunPhase::Assemble && waits.shortfall.empty());
    facts.headAssembled = false;
    Check("and a head who is late does not end their walks",
          StepRaidRun(RaidRunPhase::Assemble, facts).phase == RaidRunPhase::Assemble);
    facts.heldSeconds = 5400;
    facts.seatsComingAt = 5395;
    Check("at the ceiling the late head's raid rests",
          StepRaidRun(RaidRunPhase::Assemble, facts).phase == RaidRunPhase::Restage);

    facts.headAssembled = true;
    facts.heldSeconds = 900;
    facts.seatsComingAt = 895;
    facts.assembled = 30;
    facts.assembledTanks = 3;
    facts.assembledHealers = 8;
    Check("with a quorum at the door the raid goes in after the ordinary wait",
          StepRaidRun(RaidRunPhase::Assemble, facts).phase == RaidRunPhase::Enter);
}

void AFlightMayNotLandInTheSouth()
{
    RaidDoor const* const core = RaidDoorFor("moltencore");
    Check("Molten Core has a door", core != nullptr);
    if (!core)
        return;
    Check("70 is a dead landing", RaidLandingIsDead(*core, 70));
    Check("71 is a dead landing", RaidLandingIsDead(*core, 71));
    Check("Thorium Point is not", !RaidLandingIsDead(*core, 74) && !RaidLandingIsDead(*core, 75));
    Check("node 0 never is", !RaidLandingIsDead(*core, 0));

    std::string const refused = RaidSeatRefusal::OnlyDeadLanding;
    Check("a far seat that knows only the south is refused",
          RaidSeatLandingWall(6000.f, true, -1.f, 500.f) == refused);
    Check("another landing that saves nothing does not help",
          RaidSeatLandingWall(6000.f, true, 5500.f, 500.f) == refused);
    Check("one that brings it nearer does", !*RaidSeatLandingWall(6000.f, true, 950.f, 500.f));
    Check("a seat that does not know the south is not refused for it",
          !*RaidSeatLandingWall(6000.f, false, -1.f, 500.f));
    Check("nor one near enough to walk", !*RaidSeatLandingWall(1499.f, true, -1.f, 500.f));
}

void ARaidSeatIsOfferedAFlight()
{
    FarWalkFlightFacts flight;
    flight.far = true;
    flight.grouped = true;
    flight.yardsToGo = 6000.f;
    Check("a grouped walker is not", !FarWalkMayAskFlight(flight));
    flight.raidSeat = true;
    Check("a raid's seat is", FarWalkMayAskFlight(flight));
    flight.yardsToGo = 100.f;
    Check("the other flight rules stand", !FarWalkMayAskFlight(flight));
}

void TheAdapterCarriesItOut()
{
    std::string const text = Read("src/mod_overseer.cpp");
    Check("the adapter was read", !text.empty());

    // THE RESERVED ROW ID. It is not the crossing's 0, and a walk that carries it
    // leaves before the one write a walk's end makes to its row.
    Check("the raid's row id is not the crossing's", RAID_SEAT_WALK_ROW != 0);
    std::string const resolve = Body(text, "    void ResolveMailWalks(uint32 elapsedMs)");
    std::size_t const own = resolve.find("if (check.id == D::RAID_SEAT_WALK_ROW)");
    std::size_t const told = resolve.find("RaidSeatWalkEnded(", own);
    std::size_t const leaves = resolve.find("return;", told);
    std::size_t const write = resolve.find("WriteCommandRow(");
    Check("a raid walk's end goes to the run and not to a row",
          own != std::string::npos && told != std::string::npos && leaves < write &&
              write != std::string::npos);
    Check("and that is the only write there",
          resolve.find("WriteCommandRow(", write + 1) == std::string::npos);

    std::string const start = Body(text, "    char const* StartRaidSeatWalk(");
    Check("the walk carries the raid's id", Has(start, "check.id = D::RAID_SEAT_WALK_ROW;"));
    Check("the walk names its door for the flight", Has(start, "ev.travel.raidDoor = door;"));
    Check("a hold of another verb is not taken for its own",
          Has(start, "hold->second.verb != MAIL_WALK_HOLD_VERB"));

    std::string const wall = Body(text, "    char const* RaidSeatWall(");
    Check("the walk's own gate is asked", Has(wall, "D::MailWalkGate(gate)"));

    std::string const seat = Body(text, "    bool DriveRaidGuildSeat(");
    std::size_t const stayOff = seat.find("ReleaseStayedSeat(run, name);");
    std::size_t const sets = seat.find("StartRaidSeatWalk(member, name, door)");
    Check("the raid's stay comes off before the walk starts",
          stayOff != std::string::npos && sets != std::string::npos && stayOff < sets);
    Check("the seat's drive asks who is a person", Has(seat, "PlayedByAPerson("));
    Check("a person is given no stay", Has(seat, "return facts.playedByAPerson ||"));
    Check("only a refusal starts the clock",
          Has(seat, "if (step.way == D::RaidSeatWay::Refused)\n"
                    "            D::NoteRaidSeatRefusal(memo, now);"));
    Check("the realm's budget is asked", Has(seat, "D::FarWalkBudgetGate("));

    std::string const walks = Body(text, "    void DriveRaidSeatWalks(");
    std::size_t const guild = walks.find("if (DriveRaidGuildSeat(");
    std::size_t const stay = walks.find("\"+stay\"");
    Check("a walking seat is left before the stay is set",
          guild != std::string::npos && stay != std::string::npos && guild < stay &&
              walks.substr(guild, stay - guild).find("continue;") != std::string::npos);
    std::size_t const names = walks.find(": run.guildSeats)");
    std::size_t const said = walks.find("goes in without");
    Check("the guild seats still away are named when the raid goes in",
          names != std::string::npos && said != std::string::npos && names < said);

    Check("the order's end ends the walks",
          Has(Body(text, "    bool ReleaseRaidRun("), "EndRaidSeatWalks(run"));
    Check("so does the end of ASSEMBLE", Has(walks, "EndRaidSeatWalks(run"));
    std::string const drive = Body(text, "    void DriveRaidRun()");
    std::size_t const sweep = drive.find("EndRaidSeatWalks(run");
    std::size_t const holds = drive.find("\n        DriveRaidDoorHolds();");
    Check("and a poll that never reached the seats", sweep != std::string::npos);

    // THE WALK AND THE HOLD AT THE DOOR, one seat's way through both. Each check is a
    // sentence of the task: over before the door takes the seat, no poll without a
    // hold after the arrival, never under both.
    Check("the walks end before the door holds are driven",
          holds != std::string::npos && sweep < holds);
    std::string const ended = Body(text, "    void RaidSeatWalkEnded(");
    std::size_t const reached = ended.find("if (arrived)");
    std::size_t const held = ended.find("HoldAtRaidDoor(");
    std::size_t const fellShort = ended.find("ended its walk short of");
    Check("a seat that arrives is held at once",
          reached != std::string::npos && reached < held && held < fellShort);
    Check("the door leaves a seat alone whose walk is under way",
          Has(Body(text, "    void DriveRaidDoorHolds()"), "RaidSeatWalkUnderWay(name)"));
    std::size_t const off = walks.find("if (HasRaidDoorHold(name))");
    Check("a seat a fight led off the door loses that hold before it is sent or stayed",
          off != std::string::npos && walks.find("ReleaseHold(name", off) < guild && off < guild);
}
}  // namespace

int main()
{
    TheFollowerWallOpensForOneCaseOnly();
    EveryOtherWallStands();
    ARaidWalkEndsLikeAnyOther();
    TheRaidWalksInWaves();
    ASeatOnAnotherMapIsNamedAndNotWalked();
    WhoIsAPerson();
    APersonIsLeftAlone();
    TriesAndDeathsEnd();
    AWallThatPassesCostsNothing();
    ARefusedSeatRests();
    TheClockRunsOnUpToItsCeiling();
    AFlightMayNotLandInTheSouth();
    ARaidSeatIsOfferedAFlight();
    TheAdapterCarriesItOut();
    if (failures == 0)
        std::printf("ok\n");
    return failures ? 1 : 0;
}
