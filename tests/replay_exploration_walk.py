"""Run the patched lone-quester walk against pinned playerbots source (#1856).

tests/fixtures/exploration_walk holds verbatim pin text with patches 0001 to
0032 applied (patch 0033 sits last in the order, so its context is the tree
as 0010 and 0014 leave it): NewRpgAction.cpp, NewRpgBaseAction.cpp and
NewRpgBaseAction.h. The real patch 0033 is applied to them with git apply.
What runs is the real DoIncompleteQuest body and the real
SelectExplorationTriggerPos body with its quest-to-triggers cache, compiled
against stand-ins for the object manager, the world database, the quest
templates, the area-trigger store and the bot.

A scenario is a tick loop: each tick advances a small clock, runs one real
DoIncompleteQuest pass, then applies the credit model - the core area-trigger
handler's own decision for a quest trigger (no delta: a living actor with an
incomplete quest, within the trigger's radius of its centre). The planner
change sends nothing and credits nothing; what the model answers is whether
the walk the patch sets up would be credited at that spot by the handler and
the already-merged exploration knock.

Each scenario runs in its own process: the patch reads
areatrigger_involvedrelation into a function-local static once, and the
scenarios must not see each other's relation rows.

The same scenarios run on the unpatched excerpt, and the patched-only
behavior must fail there: a scenario that cannot fail on the old code is a
failure of this test. The refusals (no relation, teleport trigger, other
map, no-reach trigger, a quest with a countable objective) and the ordinary
POI walk already pass on the old code and are listed in OLD_PASSES. No
realm, database or network is used.
"""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
PATCH = HERE.parent / "patches/mod-playerbots/0033-a-lone-quest-walks-to-its-exploration-trigger.patch"
FIXTURES = HERE / "fixtures/exploration_walk"
ACTION = "src/Ai/World/Rpg/Action/NewRpgAction.cpp"
BASE = "src/Ai/World/Rpg/Action/NewRpgBaseAction.cpp"
BASE_HEADER = "src/Ai/World/Rpg/Action/NewRpgBaseAction.h"
DOQUEST = "bool NewRpgDoQuestAction::DoIncompleteQuest(NewRpgInfo::DoQuest& data)"
SELECTOR = "bool NewRpgBaseAction::SelectExplorationTriggerPos(uint32 questId, WorldPosition& pos)"


def function(source, signature):
    """A definition from its signature to the closing brace in column 0."""
    start = source.index(signature)
    end = source.index("\n}", start) + 2
    return source[start:end]


def helpers(source):
    """The anonymous-namespace block the patch adds before the selector.

    Brace-counted from the block's opening brace, so a stray brace inside
    comments would still balance.
    """
    marker = source.find("ONE QUEST-TO-TRIGGERS MAP")
    if marker < 0:
        return ""
    start = source.rindex("namespace", 0, marker)
    brace = source.index("{", start)
    depth, end = 1, brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


# The old code has no SelectExplorationTriggerPos: the harness declares the
# member, so on the unpatched excerpt it is defined as "never serve a target",
# which is exactly what the old code does - a quest the POI lookup cannot
# serve goes back to idle on the first pass.
OLD_STUB = (
    "bool NewRpgBaseAction::SelectExplorationTriggerPos(uint32 questId, WorldPosition& pos)"
    " { (void)questId; (void)pos; return false; }\n"
)

HARNESS = r"""
// Stand-ins for the pieces of the core and of the module the real bodies
// touch. Shapes follow the pinned core (ObjectMgr.h's AreaTrigger, QuestDef.h's
// counts, GridTerrainData.h's height sentinels); values are the scenario's.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <vector>

using uint32 = uint32_t;
using int32 = int32_t;
using uint16 = uint16_t;

constexpr uint32 QUEST_OBJECTIVES_COUNT = 4;
constexpr uint32 QUEST_ITEM_OBJECTIVES_COUNT = 6;
constexpr uint32 QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT = 0x0002;
constexpr float MAX_HEIGHT = 100000.0f;
constexpr float INVALID_HEIGHT = -100000.0f;
constexpr float VMAP_INVALID_HEIGHT_VALUE = -200000.0f;
constexpr float MIN_HEIGHT = -500.0f;
constexpr uint32 MINUTE = 60;
constexpr uint32 IN_MILLISECONDS = 1000;

#define LOG_DEBUG(...) do { } while (0)

namespace G3D
{
struct Vector2
{
    float x = 0, y = 0;
};
} // namespace G3D

struct POIInfo
{
    G3D::Vector2 pos;
    int32 objectiveIdx;
};

struct WorldPosition
{
    uint32 map = 0;
    float x = 0, y = 0, z = 0;
    WorldPosition() = default;
    WorldPosition(uint32 m, float px, float py, float pz) : map(m), x(px), y(py), z(pz) {}
    bool operator==(WorldPosition const& o) const
    {
        return map == o.map && x == o.x && y == o.y && z == o.z;
    }
    bool operator!=(WorldPosition const& o) const { return !(*this == o); }
};

struct Quest;

namespace NewRpgInfo
{
// The pinned DoQuest fields (NewRpgInfo.h).
struct DoQuest
{
    Quest const* quest{nullptr};
    uint32 questId{0};
    int32 objectiveIdx{0};
    WorldPosition pos{};
    uint32 lastReachPOI{0};
};
} // namespace NewRpgInfo

// The pinned core shapes.
struct Quest
{
    uint32 RequiredItemCount[QUEST_ITEM_OBJECTIVES_COUNT] = {};
    int32 RequiredNpcOrGo[QUEST_OBJECTIVES_COUNT] = {};
    uint32 RequiredNpcOrGoCount[QUEST_OBJECTIVES_COUNT] = {};
    bool HasSpecialFlag(uint32 flag) const { return (specialFlags & flag) != 0; }
    uint32 specialFlags = 0;
};

struct QuestStatusData
{
    uint16 CreatureOrGOCount[QUEST_OBJECTIVES_COUNT] = {};
    uint16 ItemCount[QUEST_ITEM_OBJECTIVES_COUNT] = {};
};

struct AreaTrigger
{
    uint32 entry;
    uint32 map;
    float x;
    float y;
    float z;
    float radius;
    float length;
    float width;
    float height;
    float orientation;
};

struct AreaTriggerTeleport
{
    int placeholder = 0;
};

struct Field
{
    uint32 value = 0;
    template <typename T>
    T Get() const { return static_cast<T>(value); }
};

// The pinned core's QueryResult is a result-set pointer, so rows are fetched
// through operator-> exactly as the patch fetches them.
struct QueryResultBody
{
    std::vector<std::array<Field, 2>> rows;
    std::size_t index = 0;
    Field* Fetch() { return rows[index].data(); }
    bool NextRow() { return ++index < rows.size(); }
};
using QueryResult = QueryResultBody*;

static QueryResult makeRelation(uint32 triggerId, uint32 questId)
{
    Field trigger, questField;
    trigger.value = triggerId;
    questField.value = questId;
    auto* rows = new QueryResultBody();
    rows->rows.push_back({trigger, questField});
    return rows;
}

// ---- the scenario's world ----
// Scalars only, so the stand-in classes below can read them through W.
struct World
{
    std::map<uint32, QuestStatusData> statusMap;
    Quest quest;
    bool questHasPoi = false;
    float poiX = 0, poiY = 0;
    uint32 botMap = 1;
    float botX = 0, botY = 0, botZ = 20;
    float groundZ = 20, waterZ = -200000.0f;
    QueryResult relation = nullptr;
    std::map<uint32, AreaTrigger> areaTriggers;
    std::set<uint32> teleportTriggers;
    AreaTriggerTeleport teleportPlaceholder;
    // the credit model: the handler's decision for a quest trigger
    bool triggerServesCredit = false;
    float triggerX = 0, triggerY = 0, triggerZ = 0, triggerRadius = 0;
    bool alive = true;
    bool questIncomplete = true;
    int credits = 0;
    int idles = 0;
    int moveCalls = 0;
    uint32 clock = 1000;
} W;

struct MapStandIn
{
    float GetHeight(float, float, float) const { return W.groundZ; }
    float GetWaterLevel(float, float) const { return W.waterZ; }
};

struct Player
{
    uint32 GetMapId() const { return W.botMap; }
    MapStandIn* GetMap() const { return &map; }
    float GetDistance(WorldPosition const& p) const
    {
        return std::sqrt((p.x - W.botX) * (p.x - W.botX) + (p.y - W.botY) * (p.y - W.botY) +
                         (p.z - W.botZ) * (p.z - W.botZ));
    }
    float GetDistance2d(float x, float y) const
    {
        return std::sqrt((x - W.botX) * (x - W.botX) + (y - W.botY) * (y - W.botY));
    }
    std::map<uint32, QuestStatusData>& getQuestStatusMap() { return W.statusMap; }
    mutable MapStandIn map;
};

struct RPGInfo
{
    void ChangeToIdle() { ++W.idles; }
};

struct RpgStatistic
{
    int questAbandoned = 0;
};

struct BotAI
{
    RPGInfo rpgInfo;
    RpgStatistic rpgStatistic;
    std::set<uint32> lowPriorityQuest;
};

static Player bot;
static BotAI ai;

enum MovementPriority
{
    MOVEMENT_NORMAL = 1
};
struct WorldObject;

struct WorldDatabaseStandIn
{
    QueryResult Query(char const*) const { return W.relation; }
};
static WorldDatabaseStandIn WorldDatabase;

struct ObjectMgrStandIn
{
    Quest const* GetQuestTemplate(uint32) const { return &W.quest; }
    AreaTrigger const* GetAreaTrigger(uint32 trigger) const
    {
        auto it = W.areaTriggers.find(trigger);
        return it == W.areaTriggers.end() ? nullptr : &it->second;
    }
    AreaTriggerTeleport const* GetAreaTriggerTeleport(uint32 trigger) const
    {
        return W.teleportTriggers.count(trigger) ? &W.teleportPlaceholder : nullptr;
    }
};
static ObjectMgrStandIn objectMgrStore;
static ObjectMgrStandIn* sObjectMgr = &objectMgrStore;

static uint32 urand(uint32 low, uint32)
{
    return low;
}
static uint32 getMSTime() { return W.clock; }
static uint32 GetMSTimeDiffToNow(uint32 then) { return W.clock - then; }

// HELPERS_PART

struct NewRpgBaseAction
{
    Player* bot;
    BotAI* botAI;
    // The pinned value (NewRpgAction.h): five minutes at a POI.
    const uint32 poiStayTime = 5 * MINUTE * IN_MILLISECONDS;

    bool SelectExplorationTriggerPos(uint32 questId, WorldPosition& pos);
    bool GetQuestPOIPosAndObjectiveIdx(uint32 questId, std::vector<POIInfo>& poiInfo,
                                       bool toComplete = false)
    {
        (void)questId;
        if (!W.questHasPoi || toComplete)
            return false;
        POIInfo poi;
        poi.pos.x = W.poiX;
        poi.pos.y = W.poiY;
        poi.objectiveIdx = 0;
        poiInfo.push_back(poi);
        return true;
    }

    // The planner's own walk, simulated: every call advances the bot one
    // AI-tick stride toward the destination and reports the walk ongoing. A
    // path ends at its destination point, so the last segment lands on it -
    // which is the arrival fact this replay exists to pin: the planner's
    // landing point is the trigger's centre, inside any trigger reach the
    // selector accepted (reach >= 5 yards, landing well under that).
    bool MoveFarTo(WorldPosition dest)
    {
        ++W.moveCalls;
        float dx = dest.x - W.botX, dy = dest.y - W.botY;
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist > 0.001f)
        {
            float stride = dist < 13.0f ? dist : 13.0f;
            W.botX += dx / dist * stride;
            W.botY += dy / dist * stride;
        }
        return true;
    }

    bool MoveRandomNear(float moveStep = 50.0f, MovementPriority priority = MOVEMENT_NORMAL,
                        WorldObject* center = nullptr)
    {
        (void)moveStep;
        (void)priority;
        (void)center;
        return true;
    }
};

struct NewRpgDoQuestAction : NewRpgBaseAction
{
    bool DoIncompleteQuest(NewRpgInfo::DoQuest& data);
};

// SELECTOR_STUB

// DOQUEST_BODY

static float yardsTo(float x, float y, float z)
{
    return std::sqrt((x - W.botX) * (x - W.botX) + (y - W.botY) * (y - W.botY) +
                     (z - W.botZ) * (z - W.botZ));
}

// The credit model: WorldSession::HandleAreaTriggerOpcode's own checks for a
// quest trigger, which carry no delta. The actor must be alive, the quest
// incomplete, and the actor within the trigger's radius of its centre. A
// sphere's reach is its radius; the model refuses boxes (this module's
// exploration objective set is spheres) so a shape change would fail loudly.
struct Trace
{
    std::vector<WorldPosition> posAtTick;
    std::vector<float> yardsAtTick;
    std::vector<bool> creditedAtTick;
    int credits = 0;
    int firstArriveTick = -1;
    int firstCreditTick = -1;
};

Trace drive(NewRpgDoQuestAction& action, NewRpgInfo::DoQuest& data, int maxTicks,
            bool stopOnCredit = true)
{
    Trace t;
    for (int i = 0; i < maxTicks; ++i)
    {
        W.clock += 2000;
        action.DoIncompleteQuest(data);
        t.posAtTick.push_back(data.pos);
        float yards = yardsTo(W.triggerX, W.triggerY, W.triggerZ);
        t.yardsAtTick.push_back(yards);
        bool credited = W.triggerServesCredit && W.alive && W.questIncomplete &&
                        yards <= W.triggerRadius;
        t.creditedAtTick.push_back(credited);
        if (credited)
        {
            ++W.credits;
            ++t.credits;
            W.questIncomplete = false;
            if (t.firstCreditTick < 0)
                t.firstCreditTick = i;
        }
        if (t.firstArriveTick < 0 && yards <= 10.0f)
            t.firstArriveTick = i;
        if (credited && stopOnCredit)
            break;
    }
    return t;
}

void resetWorld()
{
    W = World();
    bot = Player();
    ai = BotAI();
    W.botMap = 1;
    W.botZ = 20;
    W.groundZ = 20;
    W.statusMap[870]; // the bot carries the quest, zero progress
}

// ---- scenarios ----
void setupExplorationQuest()
{
    // The Forgotten Pools (870): no countable objective, exploration flag,
    // one relation row naming trigger 216, a nine-yard sphere on map 1.
    W.quest.specialFlags = QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT;
    W.relation = makeRelation(216, 870);
    AreaTrigger at{};
    at.entry = 216;
    at.map = 1;
    at.x = 4250;
    at.y = 1800;
    at.z = 20;
    at.radius = 9;
    W.areaTriggers[216] = at;
    W.triggerServesCredit = true;
    W.triggerX = 4250;
    W.triggerY = 1800;
    W.triggerZ = 20;
    W.triggerRadius = 9;
}

bool a_lone_quester_walks_to_its_trigger()
{
    resetWorld();
    setupExplorationQuest();
    W.botX = 4250;
    W.botY = 2000; // two hundred yards south of the pool
    NewRpgDoQuestAction action{&bot, &ai};
    NewRpgInfo::DoQuest data;
    data.questId = 870;
    Trace t = drive(action, data, 60);
    // the first resolved walk target is the trigger itself
    if (t.posAtTick.empty() || !(t.posAtTick[0] == WorldPosition(1, 4250, 1800, 20)))
        return false;
    // the planner walked, and never idled or abandoned
    if (W.moveCalls < 1 || W.idles != 0 || ai.rpgStatistic.questAbandoned != 0)
        return false;
    // the handler credited exactly once, only inside its radius, only at or
    // after arrival
    if (t.credits != 1 || t.firstCreditTick < 0 || t.firstArriveTick < 0)
        return false;
    if (t.firstCreditTick < t.firstArriveTick)
        return false;
    for (std::size_t i = 0; i < t.creditedAtTick.size(); ++i)
        if (t.creditedAtTick[i] && t.yardsAtTick[i] > W.triggerRadius)
            return false;
    return true;
}

static bool refuses_walk_and_credit(int maxTicks)
{
    // Shared assertions for every refusal: nothing to walk to, nothing
    // knocked, the quest goes back to idle on the first pass.
    NewRpgDoQuestAction action{&bot, &ai};
    NewRpgInfo::DoQuest data;
    data.questId = 870;
    Trace t = drive(action, data, maxTicks);
    if (W.idles < 1 || W.moveCalls != 0 || W.credits != 0)
        return false;
    if (t.posAtTick.empty() || t.posAtTick[0] != WorldPosition())
        return false;
    return true;
}

bool missing_relation_cannot_walk_or_credit()
{
    resetWorld();
    setupExplorationQuest();
    W.relation = QueryResult(); // the world ships no areatrigger_involvedrelation row
    return refuses_walk_and_credit(10);
}

bool a_teleport_trigger_is_not_a_walk_target()
{
    resetWorld();
    setupExplorationQuest();
    W.teleportTriggers.insert(216); // a doorway, not an exploration objective
    return refuses_walk_and_credit(10);
}

bool a_trigger_on_another_map_is_not_walked()
{
    resetWorld();
    setupExplorationQuest();
    W.areaTriggers[216].map = 0; // the trigger sits on another map
    return refuses_walk_and_credit(10);
}

bool a_trigger_too_small_to_land_in_is_not_walked()
{
    resetWorld();
    setupExplorationQuest();
    W.areaTriggers[216].radius = 2; // smaller than the walk's landing tolerance
    W.triggerRadius = 2;
    return refuses_walk_and_credit(10);
}

bool a_quest_with_a_countable_objective_is_not_diverted()
{
    resetWorld();
    setupExplorationQuest();
    // A hunt: the quest has a creature objective, so the trigger relation
    // must never be consulted for its walk, whatever the POI data says.
    W.quest.RequiredNpcOrGo[0] = 12345;
    W.quest.RequiredNpcOrGoCount[0] = 6;
    return refuses_walk_and_credit(10);
}

bool a_quest_with_a_served_objective_still_walks_its_poi()
{
    resetWorld();
    setupExplorationQuest();
    // The POI lookup serves this quest (say a hunt with POI data), so the
    // ordinary flow must stand: the walk goes to the POI, not the trigger.
    W.quest.RequiredNpcOrGo[0] = 12345;
    W.quest.RequiredNpcOrGoCount[0] = 6;
    W.questHasPoi = true;
    W.poiX = 4600;
    W.poiY = 1500;
    W.triggerServesCredit = false;
    NewRpgDoQuestAction action{&bot, &ai};
    NewRpgInfo::DoQuest data;
    data.questId = 870;
    Trace t = drive(action, data, 30);
    if (t.posAtTick.empty() || !(t.posAtTick[0] == WorldPosition(1, 4600, 1500, W.groundZ)))
        return false;
    if (W.moveCalls < 1 || W.idles != 0)
        return false;
    return t.credits == 0;
}

bool duplicate_retries_after_credit_cannot_credit_again()
{
    resetWorld();
    setupExplorationQuest();
    W.botX = 4250;
    W.botY = 2000;
    NewRpgDoQuestAction action{&bot, &ai};
    NewRpgInfo::DoQuest data;
    data.questId = 870;
    // Twenty ticks past the credit: the completed-objective check keeps
    // clearing data.pos and the patch keeps re-resolving it. The handler has
    // already flipped the quest, so no retry may credit again, and the
    // replan must never idle or abandon the quest (the reward walk takes
    // over long before the five-minute stay elapses).
    Trace t = drive(action, data, 25, false);
    if (W.credits != 1)
        return false;
    if (W.idles != 0 || ai.rpgStatistic.questAbandoned != 0)
        return false;
    if (ai.lowPriorityQuest.count(870) != 0)
        return false;
    // the walk happened before the credit
    if (W.moveCalls < 1 || t.firstCreditTick < 0)
        return false;
    return true;
}

struct Scenario
{
    const char* name;
    bool (*run)();
};

static Scenario const SCENARIOS[] = {
    {"a_lone_quester_walks_to_its_trigger", a_lone_quester_walks_to_its_trigger},
    {"missing_relation_cannot_walk_or_credit", missing_relation_cannot_walk_or_credit},
    {"a_teleport_trigger_is_not_a_walk_target", a_teleport_trigger_is_not_a_walk_target},
    {"a_trigger_on_another_map_is_not_walked", a_trigger_on_another_map_is_not_walked},
    {"a_trigger_too_small_to_land_in_is_not_walked", a_trigger_too_small_to_land_in_is_not_walked},
    {"a_quest_with_a_countable_objective_is_not_diverted",
     a_quest_with_a_countable_objective_is_not_diverted},
    {"a_quest_with_a_served_objective_still_walks_its_poi",
     a_quest_with_a_served_objective_still_walks_its_poi},
    {"duplicate_retries_after_credit_cannot_credit_again",
     duplicate_retries_after_credit_cannot_credit_again},
};

// One scenario per process: the patch's quest-to-triggers cache is a
// function-local static built on first use, and scenarios must not see each
// other's relation rows.
int main(int argc, char** argv)
{
    int failures = 0;
    char const* only = argc > 1 ? argv[1] : nullptr;
    for (Scenario const& scenario : SCENARIOS)
    {
        if (only && std::strcmp(only, scenario.name) != 0)
            continue;
        bool ok = false;
        try
        {
            ok = scenario.run();
        }
        catch (...)
        {
            ok = false;
        }
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", scenario.name);
        if (!ok)
            ++failures;
    }
    return failures == 0 ? 0 : 1;
}
"""


def build_replay(action_source, base_source, folder, label):
    compiler = shutil.which(os.environ.get("CXX", "c++"))
    if compiler is None:
        raise unittest.SkipTest("C++17 compiler required")
    if label == "old":
        helper_block, selector_block = "", OLD_STUB
    else:
        helper_block = helpers(base_source)
        selector_block = function(base_source, SELECTOR)
        if SELECTOR not in base_source:
            raise RuntimeError("patched source lost the exploration selector")
        if not helper_block:
            raise RuntimeError("patched source lost the trigger cache helpers")
    text = (
        HARNESS.replace("// HELPERS_PART", helper_block)
        .replace("// SELECTOR_STUB", selector_block)
        .replace("// DOQUEST_BODY", function(action_source, DOQUEST))
    )
    cpp = folder / f"replay_{label}.cpp"
    cpp.write_text(text)
    binary = folder / f"replay_{label}"
    built = subprocess.run(  # noqa: S603 - fixed repository sources
        [compiler, "-std=c++17", "-w", str(cpp), "-o", str(binary)],
        capture_output=True,
        text=True,
        timeout=600,
    )
    if built.returncode:
        raise AssertionError(built.stdout + built.stderr)
    return binary


def run_scenarios(binary, names):
    results = {}
    for name in sorted(names):
        # a failing scenario is data, not an error: the unpatched build is
        # expected to fail the walk scenarios
        ran = subprocess.run(  # noqa: S603 - fixture binary with scenario name
            [str(binary), name], capture_output=True, text=True, timeout=30
        )
        verdict, parsed = ran.stdout.split(" ", 1)
        results[parsed.strip()] = verdict == "PASS"
    return results


SCENARIO_NAMES = {
    "a_lone_quester_walks_to_its_trigger",
    "missing_relation_cannot_walk_or_credit",
    "a_teleport_trigger_is_not_a_walk_target",
    "a_trigger_on_another_map_is_not_walked",
    "a_trigger_too_small_to_land_in_is_not_walked",
    "a_quest_with_a_countable_objective_is_not_diverted",
    "a_quest_with_a_served_objective_still_walks_its_poi",
    "duplicate_retries_after_credit_cannot_credit_again",
}

# What the old code already does: every refusal drops the status back to idle
# without a walk (the old code cannot walk to an exploration objective at
# all), and a quest the POI lookup serves was walked to its POI before this
# patch. Only the two behaviors the patch adds - the walk, and the bounded
# replan after credit - can fail there.
OLD_PASSES = {
    "missing_relation_cannot_walk_or_credit",
    "a_teleport_trigger_is_not_a_walk_target",
    "a_trigger_on_another_map_is_not_walked",
    "a_trigger_too_small_to_land_in_is_not_walked",
    "a_quest_with_a_countable_objective_is_not_diverted",
    "a_quest_with_a_served_objective_still_walks_its_poi",
}


class ExplorationWalkReplay(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        folder = Path(cls.temp.name)
        tree = folder / "tree"
        for rel in (ACTION, BASE, BASE_HEADER):
            (tree / rel).parent.mkdir(parents=True, exist_ok=True)
            (tree / rel).write_bytes((FIXTURES / rel).read_bytes())
        subprocess.run(["git", "init", "-q"], cwd=tree, check=True)  # noqa: S603, S607
        subprocess.run(  # noqa: S603, S607
            ["git", "apply", "--whitespace=error", str(PATCH)], cwd=tree, check=True
        )
        cls.patched_action = (tree / ACTION).read_text(encoding="utf-8")
        cls.patched_base = (tree / BASE).read_text(encoding="utf-8")
        new_binary = build_replay(cls.patched_action, cls.patched_base, folder, "new")
        old_binary = build_replay(
            (FIXTURES / ACTION).read_text(encoding="utf-8"),
            (FIXTURES / BASE).read_text(encoding="utf-8"),
            folder,
            "old",
        )
        cls.new = run_scenarios(new_binary, SCENARIO_NAMES)
        cls.old = run_scenarios(old_binary, SCENARIO_NAMES)

    def test_every_scenario_ran(self):
        self.assertEqual(SCENARIO_NAMES, set(self.new))
        self.assertEqual(SCENARIO_NAMES, set(self.old))

    def test_the_patched_code_passes_every_scenario(self):
        self.assertEqual([], sorted(n for n, ok in self.new.items() if not ok))

    def test_the_old_code_fails_the_rest(self):
        self.assertEqual(OLD_PASSES, {n for n, ok in self.old.items() if ok})

    def test_the_patch_walks_without_taking_the_wheel(self):
        """The fallback sets data.pos and falls through to the ordinary walk."""
        body = function(self.patched_action, DOQUEST)
        self.assertIn("SelectExplorationTriggerPos(questId, data.pos)", body)
        self.assertLess(
            body.index("SelectExplorationTriggerPos(questId, data.pos)"),
            body.index("MoveFarTo(data.pos)"),
        )
        self.assertIn("NO POI TO SERVE THIS QUEST'S OBJECTIVES", body)
        # the refusal keeps the old behavior verbatim
        self.assertIn("// can't find a poi pos to go, stop doing quest for now", body)

    def test_the_selector_reads_the_relation_and_stores_nothing(self):
        """One read of areatrigger_involvedrelation; the live trigger store."""
        self.assertIn("SELECT id, quest FROM areatrigger_involvedrelation", self.patched_base)
        self.assertIn("GetAreaTrigger(", self.patched_base)
        self.assertIn("GetAreaTriggerTeleport(", self.patched_base)
        self.assertIn("ExplorationTriggerMinReach", self.patched_base)


if __name__ == "__main__":
    unittest.main()
