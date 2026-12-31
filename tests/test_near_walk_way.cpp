// A near walk whose way goes round something (#2063).
//
// A near walk goes in straight legs, and where the way on foot goes round a
// mountain they lead up the rock. The wide search of #2058 finds the way. One that
// goes round is walked from the start, a nearly straight one only when the walk
// gains nothing. The adapter half is pinned by reading the source: no test outside
// the server can walk its navmesh.
#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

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
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::string Between(std::string const& source, std::string const& start, std::string const& end)
{
    std::string::size_type const first = source.find(start);
    if (first == std::string::npos)
        return {};
    std::string::size_type const last = source.find(end, first + start.size());
    return last == std::string::npos ? std::string() : source.substr(first, last - first);
}

bool Has(std::string const& text, std::string const& needle)
{
    return text.find(needle) != std::string::npos;
}

using OverseerDecisions::MailWalkPoint;
using Way = std::vector<MailWalkPoint>;

// The goal is 600 yards east. One way there is a gentle bend, the other goes 200
// yards back and round.
MailWalkPoint const GOAL{600.f, 0.f, 0.f};
Way const BEND{{0.f, 0.f, 0.f}, {300.f, 60.f, 0.f}, {600.f, 0.f, 0.f}};
Way const ROUND{{0.f, 0.f, 0.f}, {-200.f, 0.f, 0.f}, {-200.f, 300.f, 0.f}, {600.f, 300.f, 0.f},
                {600.f, 0.f, 0.f}};

void WhichWaysAreTaken()
{
    using OverseerDecisions::NearWalkWayTaken;
    using OverseerDecisions::YardsWithoutGain;
    Check("a gentle bend gains all along", YardsWithoutGain(BEND, GOAL) < 5.f);
    // 200 back, 300 across, and the 281 east that make both good.
    Check("the way round gains nothing for its first 781 yards",
          std::fabs(YardsWithoutGain(ROUND, GOAL) - 781.f) < 10.f);
    Check("no way has no yards", YardsWithoutGain({}, GOAL) == 0.f);

    Check("a way round is walked from the start", NearWalkWayTaken(false, ROUND, GOAL, 0));
    Check("a nearly straight one is not", !NearWalkWayTaken(false, BEND, GOAL, 0));
    Check("nor after nine seconds without gain", !NearWalkWayTaken(false, BEND, GOAL, 9000));
    Check("but after ten", NearWalkWayTaken(false, BEND, GOAL, 10000));
    Check("a walker on it stays on it", NearWalkWayTaken(true, BEND, GOAL, 0));
    Check("no way is never taken", !NearWalkWayTaken(true, {}, GOAL, 60000));
}

// The sweep for the other side's people reads the way, not the line to the goal.
void TheWayIsSampledAlongItself()
{
    Way const samples = OverseerDecisions::WaySamples(ROUND, 30.f);
    bool close = !samples.empty(), corners = true;
    for (std::size_t i = 1; i < samples.size(); ++i)
        close = close && std::hypot(samples[i].x - samples[i - 1].x,
                                    samples[i].y - samples[i - 1].y) <= 30.f;
    for (MailWalkPoint const& corner : ROUND)
    {
        bool there = false;
        for (MailWalkPoint const& p : samples)
            there = there || std::hypot(p.x - corner.x, p.y - corner.y) < 0.01f;
        corners = corners && there;
    }
    Check("no gap wider than the spacing", close);
    Check("every corner is read", corners);
    Check("no way has no points", OverseerDecisions::WaySamples({}, 30.f).empty());
}

void WhichWalksAreServed()
{
    using OverseerDecisions::NearWalkSearchServes;
    Check("a goal within the near cap", NearWalkSearchServes(600.f, 0.f, 0.f, 0.f, 0.f));
    Check("a goal past it goes by the survey", !NearWalkSearchServes(1100.f, 0.f, 0.f, 0.f, 0.f));
    float const nan = std::numeric_limits<float>::quiet_NaN();
    Check("a place that is no number is not served",
          !NearWalkSearchServes(nan, 0.f, 0.f, 0.f, 0.f) &&
              !NearWalkSearchServes(600.f, 0.f, nan, 0.f, 0.f) &&
              !NearWalkSearchServes(600.f, 0.f, 0.f, 0.f, nan));
}

struct Asker
{
    OverseerDecisions::SpireDoorWayBook book;
    int searches{0};
    bool operator()(char const* name, MailWalkPoint aim, long now, bool raidSeat, Way const& found)
    {
        return !book.Search(name, aim, now,
                            [&]
                            {
                                ++searches;
                                return found;
                            },
                            raidSeat)
                    .empty();
    }
};

void ARefusedStepEndsTheWay()
{
    Asker ask;
    MailWalkPoint const start{0.f, 0.f, 0.f};
    Check("the way is found", ask("Zug", GOAL, 1000, false, ROUND));
    Check("and kept", !ask.book.Ahead("Zug", start, GOAL).empty());
    ask.book.Drop("Zug", 1020);
    Check("a refused step ends it", ask.book.Ahead("Zug", start, GOAL).empty());
    Check("and it is not asked again at once", !ask("Zug", GOAL, 1079, false, ROUND));
    Check("only after the long pause", ask("Zug", GOAL, 1080, false, ROUND) && ask.searches == 2);
    ask.book.Drop("Grug", 1090);
    Check("a walker without a way has nothing to end",
          ask.book.Ahead("Grug", start, GOAL).empty());

    Check("a goal without a way", !ask("Bork", GOAL, 2000, false, {}));
    Check("does not hold up the walk to another goal",
          ask("Bork", {0.f, 500.f, 0.f}, 2005, false, ROUND));
}

void RaidSeatsGoFirst()
{
    Asker ask;
    Check("a near walk has the turn when no seat waits", ask("Zug", GOAL, 1000, false, ROUND));
    Check("a seat in the same second waits", !ask("Grug", GOAL, 1000, true, ROUND));
    Check("the next turn is not a near walk's", !ask("Bork", GOAL, 1002, false, ROUND));
    Check("it is the seat's", ask("Grug", GOAL, 1002, true, ROUND));
    Check("when no seat waited for ten seconds, near walks have it again",
          !ask("Bork", GOAL, 1009, false, ROUND) && ask("Bork", GOAL, 1010, false, ROUND));
    // A seat inside its own pause asks for nothing, so it holds up nobody.
    Check("a seat without a way", !ask("Oogway", GOAL, 1100, true, {}));
    Check("does not wait while it pauses", !ask("Oogway", GOAL, 1101, true, {}));
    Check("so a near walk goes on", ask("Ugluk", GOAL, 1102, false, ROUND));
}

void TheAdapterAsksIt()
{
    std::string const source = Read("src/mod_overseer.cpp");
    std::string const leg =
        Between(source, "static bool MailWalkLegStep(", "// A FAR WALK FOLLOWS THE TRAVEL SURVEY");
    Check("a near walk asks before its straight leg, not on the way to a pad",
          Has(leg, "if (!viaPad && NearWalkWayStep(who, ev, step))\n            return true;"));

    std::string const way =
        Between(source, "static bool NearWalkWayStep(", "static bool MailWalkLegStep(");
    Check("a far walk and one that follows a giver are not served",
          Has(way, "ev.far || ev.followsGiver"));
    std::string::size_type const kept = way.find("way = KeptNearWalkWay(who, ev);");
    std::string::size_type const turn = way.find(".Search(");
    std::string::size_type const taken = way.find("NearWalkWayTaken(");
    std::string::size_type const held = way.find("WalkwayHeldStep(");
    std::string::size_type const drop = way.find(".Drop(");
    Check("the kept way, then a search, then whether it is taken, then its step",
          kept < turn && turn < taken && taken < held && held < drop && drop != std::string::npos);
    Check("the core's whole path is left to the core", Has(way, "StockPathWalks("));
    std::string::size_type const swept = way.find("OtherSideAlongWay(who, found);");
    Check("a way through the other side's ground is not kept",
          swept != std::string::npos && way.find("MoltenCoreWalkwayLeg(") < swept &&
              swept < taken && Has(way, "if (!held.count)\n                        return found;"));
    Check("the sweep is the straight line's",
          Has(Between(source, "static NearbyThreat OtherSideAlongWay(", "return {};"),
              "OtherSidesDestinations(who, who->GetMapId(), points, TRAVEL_THREAT_RADIUS"));
    Check("it asks behind the raid seats", Has(way, "/*raidSeat=*/false"));
    Check("nobody is moved but on foot",
          !Has(way, "NearTeleportTo") && !Has(way, "TeleportTo") && !Has(way, "Relocate"));

    std::string const poll = Between(source, "void ResolveMailWalks(", "bool walkedOnRoute = false;");
    Check("its progress and clock are read along the way",
          Has(poll, "ReadFoundWay(ev, ev.byFoundWay ?"));
    std::string const read =
        Between(source, "static void ReadFoundWay(", "static void GiveRaidWalkMoreTime(");
    Check("by the yards that are left of it",
          Has(read, "ev.nowYards = way;") && Has(read, "if (!ev.doorWayClockSet)"));
}

void ASettingTakesItBack()
{
    std::string const source = Read("src/mod_overseer.cpp");
    Check("on by default, and quiet when the realm does not set it",
          Has(source, "GetOption<bool>(\"Overseer.NearWalk.WideSearch\", true, false)"));
    Check("asked before anything else",
          Has(Between(source, "static bool NearWalkWayStep(", "KeptNearWalkWay("),
              "if (!NearWalkWideSearchEnabled() ||"));
    Check("and documented", Has(Read("conf/mod_overseer.conf.dist"),
                                "#Overseer.NearWalk.WideSearch = 1"));
}
}  // namespace

int main()
{
    WhichWaysAreTaken();
    TheWayIsSampledAlongItself();
    WhichWalksAreServed();
    ARefusedStepEndsTheWay();
    RaidSeatsGoFirst();
    TheAdapterAsksIt();
    ASettingTakesItBack();
    if (!failures)
        std::printf("a near walk whose way goes round something is led along it\n");
    return failures ? 1 : 0;
}
