// A walk along a surveyed road aims at the furthest point it has a whole path to.
//
// The road here goes past the foot of a ridge, up a dead end and back, and then
// through the pass behind the ridge. The lookahead alone aims across the ridge,
// and the path search, which gives up there, leads onto a ledge.

#include "overseer_decisions.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace OverseerDecisions;

namespace
{
int failures = 0;
void Check(bool ok, char const* what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failures;
}

struct P { float x, y, z; };
// Every surveyed point from the last bend before the ridge to the road beyond it.
P const ROAD[] = {
    {-7152.f, -1360.f, 247.f}, {-7157.f, -1355.f, 246.f}, {-7160.f, -1352.f, 246.f},
    {-7166.f, -1346.f, 245.f}, {-7172.f, -1341.f, 245.f}, {-7177.f, -1336.f, 245.f},
    {-7183.f, -1330.f, 246.f}, {-7186.f, -1327.f, 246.f}, {-7189.f, -1325.f, 247.f},
    {-7189.f, -1321.f, 247.f}, {-7190.f, -1317.f, 246.f}, {-7190.f, -1313.f, 245.f},
    {-7190.f, -1309.f, 244.f}, {-7190.f, -1305.f, 243.f}, {-7190.f, -1301.f, 243.f},
    {-7190.f, -1297.f, 243.f}, {-7190.f, -1289.f, 244.f}, {-7190.f, -1281.f, 245.f},
    {-7190.f, -1277.f, 245.f}, {-7190.f, -1269.f, 245.f}, {-7191.f, -1261.f, 246.f},
    {-7191.f, -1257.f, 246.f}, {-7191.f, -1249.f, 246.f}, {-7191.f, -1241.f, 246.f},
    {-7191.f, -1233.f, 247.f}, {-7191.f, -1229.f, 247.f}, {-7192.f, -1221.f, 247.f},
    {-7189.f, -1213.f, 247.f}, {-7187.f, -1206.f, 248.f}, {-7185.f, -1202.f, 248.f},
    {-7184.f, -1198.f, 247.f}, {-7182.f, -1190.f, 246.f}, {-7179.f, -1183.f, 246.f},
    {-7178.f, -1179.f, 246.f}, {-7177.f, -1175.f, 248.f}, {-7175.f, -1171.f, 252.f},
    {-7173.f, -1168.f, 254.f}, {-7170.f, -1165.f, 254.f}, {-7165.f, -1160.f, 255.f},
    {-7161.f, -1158.f, 256.f}, {-7158.f, -1156.f, 258.f}, {-7154.f, -1154.f, 259.f},
    {-7154.f, -1158.f, 263.f}, {-7155.f, -1162.f, 266.f}, {-7156.f, -1165.f, 268.f},
    {-7157.f, -1169.f, 269.f}, {-7158.f, -1173.f, 270.f}, {-7160.f, -1181.f, 271.f},
    {-7160.f, -1185.f, 272.f}, {-7160.f, -1182.f, 272.f}, {-7159.f, -1179.f, 271.f},
    {-7158.f, -1175.f, 270.f}, {-7157.f, -1171.f, 269.f}, {-7156.f, -1167.f, 268.f},
    {-7155.f, -1163.f, 267.f}, {-7154.f, -1159.f, 264.f}, {-7154.f, -1155.f, 261.f},
    {-7155.f, -1151.f, 258.f}, {-7156.f, -1147.f, 256.f}, {-7156.f, -1143.f, 254.f},
    {-7158.f, -1136.f, 253.f}, {-7158.f, -1132.f, 252.f}, {-7159.f, -1128.f, 249.f},
    {-7160.f, -1124.f, 248.f}, {-7161.f, -1120.f, 246.f}, {-7161.f, -1116.f, 245.f},
    {-7162.f, -1112.f, 244.f}, {-7163.f, -1108.f, 244.f}, {-7164.f, -1104.f, 243.f},
    {-7165.f, -1096.f, 242.f}, {-7166.f, -1088.f, 242.f}, {-7170.f, -1087.f, 242.f},
    {-7178.f, -1085.f, 242.f}, {-7186.f, -1083.f, 242.f}, {-7194.f, -1081.f, 242.f},
    {-7198.f, -1080.f, 243.f}, {-7205.f, -1078.f, 243.f}, {-7213.f, -1076.f, 244.f},
    {-7221.f, -1074.f, 245.f}, {-7225.f, -1073.f, 246.f}, {-7228.f, -1072.f, 247.f},
    {-7232.f, -1071.f, 248.f}, {-7236.f, -1070.f, 250.f}, {-7240.f, -1069.f, 252.f},
    {-7244.f, -1068.f, 254.f}, {-7248.f, -1067.f, 257.f}, {-7252.f, -1066.f, 260.f},
    {-7256.f, -1067.f, 262.f}, {-7259.f, -1069.f, 264.f}, {-7263.f, -1070.f, 266.f},
    {-7267.f, -1071.f, 268.f}, {-7271.f, -1072.f, 269.f}, {-7274.f, -1074.f, 270.f},
    {-7278.f, -1075.f, 271.f}, {-7282.f, -1076.f, 272.f}, {-7286.f, -1077.f, 274.f},
    {-7290.f, -1078.f, 277.f}, {-7294.f, -1080.f, 278.f}, {-7301.f, -1082.f, 279.f},
    {-7309.f, -1085.f, 278.f}, {-7316.f, -1088.f, 278.f}, {-7320.f, -1089.f, 278.f},
    {-7328.f, -1091.f, 278.f}, {-7336.f, -1093.f, 278.f}, {-7343.f, -1095.f, 278.f},
    {-7351.f, -1097.f, 278.f}, {-7359.f, -1099.f, 278.f}, {-7366.f, -1101.f, 278.f},
    {-7370.f, -1102.f, 278.f}, {-7374.f, -1101.f, 278.f}, {-7382.f, -1100.f, 279.f},
    {-7390.f, -1098.f, 279.f}, {-7398.f, -1097.f, 279.f}, {-7406.f, -1095.f, 279.f},
    {-7410.f, -1089.f, 278.f}, {-7415.f, -1083.f, 278.f}, {-7418.f, -1079.f, 278.f},
    {-7422.f, -1073.f, 276.f}, {-7425.f, -1070.f, 276.f}, {-7428.f, -1067.f, 275.f},
    {-7431.f, -1065.f, 274.f}, {-7435.f, -1065.f, 273.f}, {-7439.f, -1065.f, 272.f},
    {-7443.f, -1065.f, 271.f}, {-7447.f, -1066.f, 270.f}, {-7451.f, -1066.f, 269.f},
    {-7455.f, -1066.f, 268.f}, {-7459.f, -1066.f, 268.f}, {-7463.f, -1067.f, 267.f},
    {-7467.f, -1067.f, 266.f}, {-7470.f, -1069.f, 266.f}, {-7477.f, -1073.f, 266.f},
    {-7484.f, -1078.f, 266.f}, {-7485.f, -1086.f, 266.f}, {-7486.f, -1094.f, 267.f},
    {-7487.f, -1101.f, 267.f}, {-7488.f, -1109.f, 267.f}, {-7490.f, -1113.f, 267.f},
    {-7493.f, -1120.f, 267.f}, {-7494.f, -1124.f, 266.f}, {-7496.f, -1128.f, 266.f},
    {-7499.f, -1135.f, 266.f}, {-7502.f, -1142.f, 265.f}, {-7504.f, -1146.f, 265.f},
    {-7505.f, -1150.f, 265.f}, {-7505.f, -1154.f, 264.f}, {-7504.f, -1158.f, 263.f},
    {-7503.f, -1162.f, 263.f}, {-7501.f, -1169.f, 262.f}, {-7500.f, -1173.f, 262.f},
    {-7499.f, -1177.f, 262.f}, {-7498.f, -1181.f, 262.f}, {-7500.f, -1184.f, 262.f},
    {-7503.f, -1188.f, 261.f}, {-7507.f, -1194.f, 260.f}, {-7511.f, -1195.f, 259.f},
    {-7515.f, -1197.f, 258.f}, {-7519.f, -1198.f, 257.f}, {-7522.f, -1200.f, 256.f},
    {-7526.f, -1201.f, 256.f}, {-7530.f, -1202.f, 255.f},
};

std::vector<RoutePoint> Road()
{
    std::vector<RoutePoint> road;
    for (P const& p : ROAD)
    {
        RoutePoint r;
        r.x = p.x;
        r.y = p.y;
        r.z = p.z;
        road.push_back(r);
    }
    return road;
}

float Apart(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }

// Yards along the road from its first point to each.
std::vector<float> Along(std::vector<RoutePoint> const& road)
{
    std::vector<float> along(road.size(), 0.f);
    for (std::size_t i = 1; i < road.size(); ++i)
        along[i] = along[i - 1] + Apart(road[i - 1].x, road[i - 1].y, road[i].x, road[i].y);
    return along;
}

RouteLegLimits Limits()
{
    RouteLegLimits limits;
    limits.lookaheadYards = 250.f;
    limits.arrivedYards = 12.f;
    return limits;
}

// THE SEARCH'S POOL, AS A LENGTH OF ROAD: a path along the road is whole up to
// here. A walk to a point beyond it goes straight at the point instead.
constexpr float POOL_YARDS = 200.f;

struct Walked
{
    float worstOffRoad{0.f};
    unsigned searches{0};
    unsigned mostAtOnce{0};
    unsigned polls{0};
    bool arrived{false};
};

// `yards` a poll, with or without the rule under test.
Walked Walk(bool wholeFirst, float yards)
{
    std::vector<RoutePoint> const road = Road();
    std::vector<float> const along = Along(road);
    RouteLegLimits const limits = Limits();
    RouteCursor cursor;
    WholeRoadMemory memory;
    Walked walked;
    float x = road[0].x, y = road[0].y, z = road[0].z, done = 0.f;
    for (; walked.polls < 4000; ++walked.polls)
    {
        RouteAim const aim = RouteLegStep(cursor, road, x, y, limits, z);
        if (aim.arrived)
        {
            walked.arrived = true;
            break;
        }
        if (!aim.hasAim)
            break;
        std::uint32_t to = aim.index;
        if (wholeFirst)
        {
            WholeRoadAim const whole = FurthestWholeRoadAim(
                memory, 7, cursor, road, x, y, z, limits, [&](RoutePoint const& p) {
                    for (std::size_t i = 0; i < road.size(); ++i)
                        if (road[i].x == p.x && road[i].y == p.y && road[i].z == p.z)
                            return along[i] - done <= POOL_YARDS;
                    return false;
                });
            walked.searches += whole.searches;
            walked.mostAtOnce = std::max(walked.mostAtOnce, whole.searches);
            if (whole.found)
                to = whole.index;
        }
        if (along[to] - done <= POOL_YARDS)
        {
            done = std::min(done + yards, along[to]);
            std::size_t i = 1;
            while (i + 1 < road.size() && along[i] < done)
                ++i;
            float const t = (done - along[i - 1]) / std::max(0.1f, along[i] - along[i - 1]);
            x = road[i - 1].x + (road[i].x - road[i - 1].x) * t;
            y = road[i - 1].y + (road[i].y - road[i - 1].y) * t;
            z = road[i - 1].z + (road[i].z - road[i - 1].z) * t;
        }
        else
        {
            float const d = Apart(x, y, road[to].x, road[to].y);
            float const t = std::min(1.f, yards / std::max(0.1f, d));
            x += (road[to].x - x) * t;
            y += (road[to].y - y) * t;
        }
        float off = 1e9f;
        for (RoutePoint const& p : road)
            off = std::min(off, Apart(p.x, p.y, x, y));
        walked.worstOffRoad = std::max(walked.worstOffRoad, off);
    }
    return walked;
}
}  // namespace

int main()
{
    std::vector<RoutePoint> const road = Road();
    RouteLegLimits const limits = Limits();

    Walked const before = Walk(false, 14.f);
    Walked const after = Walk(true, 14.f);
    std::printf("off the road: %.0f yards by the lookahead, %.0f by the whole path; "
                "%u searches in %u polls, %u at most in one\n",
                before.worstOffRoad, after.worstOffRoad, after.searches, after.polls,
                after.mostAtOnce);
    Check(before.worstOffRoad > 25.f, "the lookahead alone leaves the road at the ridge");
    Check(after.arrived && after.worstOffRoad <= 8.f,
          "with the whole path first the walk keeps to the road and arrives");
    Check(after.searches < after.polls, "a kept answer costs less than one search a poll");

    // South of the ridge, on the ground where three walkers left the road.
    RouteCursor cursor;
    float const x = -7176.f, y = -1287.f, z = 246.f;
    std::uint32_t const furthest = RouteLegStep(cursor, road, x, y, limits, z).index;
    {
        WholeRoadMemory memory;
        WholeRoadAim const aim = FurthestWholeRoadAim(memory, 1, cursor, road, x, y, z, limits,
                                                      [](RoutePoint const&) { return true; });
        Check(aim.found && aim.index == furthest && aim.searches == 1,
              "a whole path to the furthest point is taken at the first search");
    }
    {
        WholeRoadMemory memory;
        std::vector<float> asked;
        WholeRoadAim const aim =
            FurthestWholeRoadAim(memory, 1, cursor, road, x, y, z, limits,
                                 [&](RoutePoint const& p) {
                                     asked.push_back(Apart(p.x, p.y, x, y));
                                     return asked.size() == 3;
                                 });
        Check(aim.found && aim.index < furthest && aim.searches == 3,
              "the nearer points are asked in turn until one has a whole path");
        Check(std::is_sorted(asked.rbegin(), asked.rend()), "the furthest is asked first");

        auto const never = [](RoutePoint const&) { return false; };
        float const tx = road[aim.index].x, ty = road[aim.index].y;
        float const nx = x + (tx - x) * 0.2f, ny = y + (ty - y) * 0.2f;
        WholeRoadAim const kept =
            FurthestWholeRoadAim(memory, 1, cursor, road, nx, ny, z, limits, never);
        Check(kept.found && kept.index == aim.index && kept.searches == 0,
              "a walker that comes nearer keeps its point without a search");
        WholeRoadAim const still =
            FurthestWholeRoadAim(memory, 1, cursor, road, nx, ny, z, limits, never);
        Check(!still.found && still.searches > 0, "one that stands still asks again");
    }
    {
        WholeRoadMemory memory;
        unsigned asked = 0;
        auto const none = [&](RoutePoint const&) {
            ++asked;
            return false;
        };
        WholeRoadAim const first =
            FurthestWholeRoadAim(memory, 1, cursor, road, x, y, z, limits, none);
        Check(!first.found && first.searches == asked && asked >= 3 && asked <= 7,
              "no whole path is an answer too, after at most seven searches");
        unsigned const once = asked;
        FurthestWholeRoadAim(memory, 1, cursor, road, x + 1.f, y, z, limits, none);
        Check(asked == once, "a walker that stands there is not searched for again");
        FurthestWholeRoadAim(memory, 1, cursor, road, x + 20.f, y, z, limits, none);
        Check(asked > once, "one that moved on is");
        unsigned const moved = asked;
        FurthestWholeRoadAim(memory, 2, cursor, road, x + 20.f, y, z, limits, none);
        Check(asked > moved, "and so is a new plan");

        Check(SayNoWholeRoadPath(memory, 1, x, y), "it is said once");
        Check(!SayNoWholeRoadPath(memory, 1, x + 30.f, y), "and not again near there");
        Check(SayNoWholeRoadPath(memory, 1, x + 70.f, y), "but again at another place");
        Check(SayNoWholeRoadPath(memory, 2, x + 70.f, y), "and on another plan");
    }
    {
        WholeRoadMemory memory;
        RouteLegLimits corridor = limits;
        corridor.maxPointsAhead = 1;
        WholeRoadAim const aim =
            FurthestWholeRoadAim(memory, 1, cursor, road, x, y, z, corridor,
                                 [](RoutePoint const&) { return true; });
        Check(!aim.found && aim.searches == 0, "a measured corridor keeps its own rule");
    }

    if (failures)
        std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
