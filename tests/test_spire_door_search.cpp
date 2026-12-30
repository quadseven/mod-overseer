// A walker near the Upper Spire door without a whole path of the core's (#2058).
//
// The way to the door goes once round inside the mountain, so a place 250 yards
// from it is 600 to 900 yards of walking away. The core's path has too few search
// nodes and points for that. The walkway's wide search serves such a walker, the
// way it finds is kept, and the walk's clocks read its yards. The adapter half is pinned by
// reading the source: no test outside the server can walk its navmesh.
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

// The door's staging point.
constexpr float DOOR_X = -7524.7f, DOOR_Y = -1228.41f, DOOR_Z = 287.204f;

bool ServesDoorFrom(float x, float y)
{
    return OverseerDecisions::SpireDoorSearchServes(0, DOOR_X, DOOR_Y, DOOR_Z, x, y);
}

void WhoIsServed()
{
    Check("the Searing Gorge side of the mountain", ServesDoorFrom(-7253.f, -1240.f));
    Check("the far end of that side", ServesDoorFrom(-7191.f, -1146.f));
    Check("the ring inside, from the Burning Steppes", ServesDoorFrom(-7596.f, -997.f));
    Check("the foot of the ramp", ServesDoorFrom(-7567.f, -1310.f));
    Check("a walk begun a zone away goes by the survey", !ServesDoorFrom(-7923.6f, -1553.2f));
}

void WhichAims()
{
    using OverseerDecisions::SpireDoorSearchServes;
    float const x = -7253.f, y = -1240.f;
    Check("the point on the trigger is the door too",
          SpireDoorSearchServes(0, -7518.19f, -1239.13f, 287.2f, x, y));
    Check("Lothos on his walkway below is not",
          !SpireDoorSearchServes(0, -7508.63f, -1039.84f, 180.995f, x, y));
    Check("a place under the door is not", !SpireDoorSearchServes(0, DOOR_X, DOOR_Y, 246.f, x, y));
    Check("the same numbers on another map are not",
          !SpireDoorSearchServes(1, DOOR_X, DOOR_Y, DOOR_Z, x, y));
    float const nan = std::numeric_limits<float>::quiet_NaN();
    Check("a place that is no number is not served",
          !SpireDoorSearchServes(0, DOOR_X, DOOR_Y, DOOR_Z, nan, y) &&
              !SpireDoorSearchServes(0, DOOR_X, nan, DOOR_Z, x, y));
}

using OverseerDecisions::MailWalkPoint;

// Up a ramp and back over its own foot, 40 yards higher.
std::vector<MailWalkPoint> const RAMP{
    {0.f, 0.f, 0.f}, {100.f, 0.f, 0.f}, {100.f, 50.f, 20.f}, {0.f, 0.f, 40.f}};

void TheRestOfAWay()
{
    using OverseerDecisions::RestOfWay;
    std::vector<MailWalkPoint> const begun = RestOfWay(RAMP, {40.f, 2.f, 0.f});
    Check("a walker on the first leg has every later corner ahead",
          begun.size() == 4 && begun.front().x == 40.f && begun[1].x == 100.f && begun[1].y == 0.f);
    std::vector<MailWalkPoint> const above = RestOfWay(RAMP, {2.f, 1.f, 39.f});
    Check("the end over the foot is told from the foot by height",
          above.size() == 2 && above[1].z == 40.f);
    Check("at a corner the walker goes on, not back",
          RestOfWay(RAMP, {100.f, 0.f, 0.f}).size() == 3);
    Check("a walker off the way has no rest of it", RestOfWay(RAMP, {50.f, -20.f, 0.f}).empty());
    Check("no way has no rest", RestOfWay({}, {0.f, 0.f, 0.f}).empty());
    Check("the length is the walked one",
          std::fabs(OverseerDecisions::WayYards({{0.f, 0.f, 0.f}, {30.f, 40.f, 0.f},
                                                 {30.f, 40.f, 12.f}}) - 62.f) < 0.01f);
}

void AFoundWayIsKept()
{
    OverseerDecisions::SpireDoorWayBook book;
    MailWalkPoint const aim = RAMP.back();
    int searches = 0;
    auto const found = [&searches] { ++searches; return RAMP; };
    auto const none = [&searches] { ++searches; return std::vector<MailWalkPoint>{}; };

    Check("the first look searches", book.Ahead("Zug", {0.f, 0.f, 0.f}, aim, 1000, found).size() == 4);
    for (int i = 1; i <= 90; ++i)
        Check("a walker that stays on its way is answered from it",
              !book.Ahead("Zug", {float(i), 0.f, 0.f}, aim, 1000 + i * 3, found).empty());
    Check("and nothing was searched for that", searches == 1);

    Check("a walker off its way is searched for again",
          !book.Ahead("Zug", {50.f, -40.f, 0.f}, aim, 2000, found).empty() && searches == 2);
    Check("another aim is another way",
          !book.Ahead("Zug", {50.f, 0.f, 0.f}, {0.f, 90.f, 0.f}, 3000, found).empty() &&
              searches == 3);

    searches = 0;
    Check("no way is no answer", book.Ahead("Grug", {0.f, 0.f, 0.f}, aim, 4000, none).empty());
    book.Ahead("Grug", {0.f, 0.f, 0.f}, aim, 4009, none);
    Check("a search that found none is not repeated at once", searches == 1);
    book.Ahead("Grug", {0.f, 0.f, 0.f}, aim, 4010, none);
    Check("but after its pause", searches == 2);

    searches = 0;
    for (char const* name : {"Oogway", "Ugluk", "Zugzug"})
        book.Ahead(name, {0.f, 0.f, 0.f}, aim, 5000, found);
    Check("one poll pays for one search, whoever asks", searches == 1);
    Check("the next has its turn a second later",
          !book.Ahead("Ugluk", {0.f, 0.f, 0.f}, aim, 5001, found).empty() && searches == 2);
}

// The half path of the core's from the far side ends here: 15 yards from the door,
// three over it, and 505 yards of walking away from it.
void TheLedgeBesideTheDoorIsNoRoad()
{
    constexpr float LEDGE_X = -7522.f, LEDGE_Y = -1214.f, LEDGE_Z = 290.f;
    Check("by its height alone the ledge passes for the door",
          OverseerDecisions::RoutedPathGoesWhereAsked(false, false, false, LEDGE_Z, DOOR_Z, 5.f));
    Check("the question asked at this door refuses it, finished or not",
          !OverseerDecisions::WalkwayStockPathWalks(false, LEDGE_X, LEDGE_Y, LEDGE_Z, DOOR_X, DOOR_Y,
                                                    DOOR_Z) &&
              !OverseerDecisions::WalkwayStockPathWalks(true, LEDGE_X, LEDGE_Y, LEDGE_Z, DOOR_X,
                                                        DOOR_Y, DOOR_Z));
    Check("a walker on the ledge is still led round", ServesDoorFrom(LEDGE_X, LEDGE_Y));
}

void TheAdapterAsksIt()
{
    std::ifstream file("src/mod_overseer.cpp");
    std::string const source{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    std::string const step =
        Between(source, "static bool GroundedStep(Player* bot", "// 2. AND OTHERWISE A SHORT STEP");
    std::string::size_type const wide = step.find("SpireDoorWay(bot, wx, wy, wz);");
    std::string::size_type const guard = step.find("if (!halfPathOnly)\n        {");
    std::string::size_type const stock = step.find("if (NavmeshRoutes(bot, wx, wy, wz))");
    std::string::size_type const leg = step.find("if (NavmeshWalkingLeg(bot,");
    std::string::size_type const after = step.find("// Standing on it already.");
    Check("the way found is asked first", wide != std::string::npos && wide < guard);
    Check("both rules that take a half path have no turn where there is only that",
          guard < stock && stock < leg && leg < after && after != std::string::npos &&
              Has(step, "halfPathOnly = !way.empty() || !StockPathWalks(bot, wx, wy, wz);"));

    std::string const way = Between(source, "SpireDoorWay(Player* bot, float x,",
                                    "THE WAY ROUND AN OBSTACLE (#316)");
    Check("every search goes through the book", Has(way, "return book.Ahead("));
    Check("no wide search where the core has a whole path",
          way.find("if (StockPathWalks(bot, x, y, z))") < way.find("MoltenCoreWalkwayLeg("));

    std::string const search = Between(
        source, "static MoltenCoreWalkwayLegResult MoltenCoreWalkwayLeg(", "static bool WalkwayHeldStep(");
    Check("the search to the door goes over ground and water only",
          Has(search, "spireDoor ? static_cast<uint16>(W::NAV_GROUND | W::NAV_WATER)"));

    std::string const left =
        Between(source, "static float RaidWalkWayLeft(", "static void ReadDoorWay(");
    Check("the walk's clock takes the found way where the core has none",
          left.find("NavmeshWayYards(") < left.find("SpireDoorWay(member,") &&
              Has(left, "SpireDoorWay(member,"));
    std::string const read =
        Between(source, "static void ReadDoorWay(", "static void GiveRaidWalkMoreTime(");
    Check("a seat on it is read along it, and its clock is cut from it once",
          Has(read, "ev.nowYards = way;") && Has(read, "if (!ev.doorWayClockSet)"));
    Check("the raid seat's poll reads it", Has(source, "ReadDoorWay(bot, ev);"));
}
}  // namespace

int main()
{
    WhoIsServed();
    WhichAims();
    TheRestOfAWay();
    AFoundWayIsKept();
    TheLedgeBesideTheDoorIsNoRoad();
    TheAdapterAsksIt();
    if (!failures)
        std::printf("a walker near the Spire door is led there by the wide search\n");
    return failures ? 1 : 0;
}
