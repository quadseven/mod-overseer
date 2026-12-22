"""Replay NewRpgBaseAction::OrganizeQuestLog, pinned and patched (#1444, #1948).

The fixture is src/Ai/World/Rpg/Action/NewRpgBaseAction.cpp exactly as the realm
pin ships it. The harness takes the real text of OrganizeQuestLog (and, once
patched, the helper that precedes it) and compiles it twice, once as pinned and
once with this repository's patch applied, against stand-ins for the bot, its
quest log, the object manager and the removal packet.

Pinned, a bot whose 25-slot log is full removes Dark Iron Legacy (3802: a
dungeon-type quest of the Blackrock Depths zone, 2026-11-08) along with the
other quests it judges not capable. Patched, the two 0023 trim patches go on
first, as they do in the image, then 0024: 3802 and 3801
keep their slots, the not-capable quest is removed, and the trim frees the log
to three free slots and no further.

Attunement to the Core (7848 Alliance, 7487 Horde) is a dungeon-type quest too,
of zone or sort 2717, and raid seats took it again and again because the same
tidy removed it (2026-12-21). It keeps its slot the same way.

No realm, database or network is used.
"""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
PATCHES = HERE.parent / "patches/mod-playerbots"
# Applied in this order, the order apply-patches.sh sorts them into. The trims
# also touch NewRpgInfo.h and RandomPlayerbotMgr.cpp; only TARGET is replayed.
PREREQS = (
    PATCHES / "0023-a-full-quest-log-is-trimmed-not-wiped.patch",
    PATCHES / "0023-an-off-zone-quest-is-trimmed-with-the-rest-of-the-log.patch",
)
PATCH = PATCHES / "0024-the-legacy-quests-keep-their-log-slot.patch"
FIXTURE = HERE / "fixtures/legacy_quest_log/NewRpgBaseAction.cpp"
TARGET = Path("src/Ai/World/Rpg/Action/NewRpgBaseAction.cpp")


def function_text(source):
    """OrganizeQuestLog as written, with whatever static helper sits above it."""
    head = source.index("bool NewRpgBaseAction::OrganizeQuestLog()")
    end = source.index("bool NewRpgBaseAction::SearchQuestGiverAndAcceptOrReward()")
    # Helpers the patch adds sit between IsQuestCapableDoing and the function.
    after_capable = source.index("bool NewRpgBaseAction::IsQuestCapableDoing(Quest const* quest)")
    helper_from = source.index("\n}\n", after_capable) + 3
    helper = source[helper_from:head]
    body = source[head:end].replace("NewRpgBaseAction::OrganizeQuestLog", "Harness::OrganizeQuestLog")
    return helper + body


HARNESS = r"""
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <utility>
#include <string>
#include <vector>

using uint8 = uint8_t;
using uint16 = uint16_t;
using uint32 = uint32_t;
using int32 = int32_t;
using int64 = int64_t;

constexpr uint16 MAX_QUEST_LOG_SIZE = 25;
enum QuestStatus { QUEST_STATUS_NONE = 0, QUEST_STATUS_COMPLETE = 1, QUEST_STATUS_INCOMPLETE = 3, QUEST_STATUS_FAILED = 5 };
enum { CMSG_QUESTLOG_REMOVE_QUEST = 1 };

#define LOG_DEBUG(...) ((void)0)

constexpr int QUEST_OBJECTIVES_COUNT = 4;
constexpr int QUEST_ITEM_OBJECTIVES_COUNT = 6;

struct Quest
{
    int zoneOrSort;
    int type;
    bool worth;
    uint32 id = 0;
    uint32 RequiredNpcOrGo[QUEST_OBJECTIVES_COUNT] = {};
    uint32 RequiredNpcOrGoCount[QUEST_OBJECTIVES_COUNT] = {};
    uint32 RequiredItemId[QUEST_ITEM_OBJECTIVES_COUNT] = {};
    uint32 RequiredItemCount[QUEST_ITEM_OBJECTIVES_COUNT] = {};
    int32 GetZoneOrSort() const { return zoneOrSort; }
    uint32 GetQuestId() const { return id; }
};

// The trims' helpers read objective progress and quest POIs. No quest here has
// progress or a POI, so the trim orders the candidates by log slot alone.
struct QuestStatusData
{
    uint32 CreatureOrGOCount[QUEST_OBJECTIVES_COUNT] = {};
    uint32 ItemCount[QUEST_ITEM_OBJECTIVES_COUNT] = {};
};
struct QuestPOIPoint { float x; float y; };
struct QuestPOI { uint32 MapId; std::vector<QuestPOIPoint> points; };
using QuestPOIVector = std::vector<QuestPOI>;

struct Templates
{
    std::map<uint32, Quest> quests;
    Quest const* GetQuestTemplate(uint32 id) const { return &quests.at(id); }
    QuestPOIVector const* GetQuestPOIVector(uint32) const { return nullptr; }
};
Templates templates;
Templates* sObjectMgr = &templates;

struct WorldPacket
{
    uint8 slot = 0;
    explicit WorldPacket(int) {}
};
WorldPacket& operator<<(WorldPacket& p, uint8 slot) { p.slot = slot; return p; }
namespace WorldPackets { namespace Quest {
struct QuestLogRemoveQuest
{
    WorldPacket packet;
    explicit QuestLogRemoveQuest(WorldPacket&& p) : packet(p) {}
    void Read() {}
};
} }

struct Session;
struct Bot
{
    uint32 log[MAX_QUEST_LOG_SIZE] = {};
    std::vector<uint32> removed;
    Session* session = nullptr;
    uint32 GetQuestSlotQuestId(uint16 slot) const { return log[slot]; }
    QuestStatus GetQuestStatus(uint32) const { return QUEST_STATUS_INCOMPLETE; }
    int GetZoneId() const { return 25; }  // Blackrock Mountain, not zone 1584
    char const* GetName() const { return "Zug"; }
    Session* GetSession() const { return session; }
    std::map<uint32, QuestStatusData> statuses;
    std::map<uint32, QuestStatusData> const& getQuestStatusMap() const { return statuses; }
    uint32 GetMapId() const { return 0; }
    float GetExactDist2d(float, float) const { return 0.0f; }
};
using Player = Bot;
struct Session
{
    Bot* bot;
    void HandleQuestLogRemoveQuest(WorldPackets::Quest::QuestLogRemoveQuest& r)
    {
        uint8 const slot = r.packet.slot;
        bot->removed.push_back(bot->log[slot]);
        bot->log[slot] = 0;
    }
};

struct Master {};
struct BotAi
{
    struct
    {
        int questDropped = 0;
        uint32 dropUnworthy = 0;
        uint32 dropOffZone = 0;
        uint32 dropWipe = 0;
    } rpgStatistic;
    Master* GetMaster() { return nullptr; }
    void TellMasterNoFacing(std::string const&) {}
};
struct TextMgr
{
    static TextMgr& instance() { static TextMgr t; return t; }
    std::string GetBotTextOrDefault(char const*, char const*, std::map<std::string, std::string> const&) { return {}; }
};
using PlayerbotTextMgr = TextMgr;
struct ChatHelper { static std::string FormatQuest(Quest const*) { return {}; } };

struct Harness
{
    Bot* bot;
    BotAi* botAI;
    bool IsQuestWorthDoing(Quest const* q) { return q->worth; }
    bool IsQuestCapableDoing(Quest const* q) { return q->type == 0; }
    bool OrganizeQuestLog();
};

/*FUNCTION*/

// Dungeon-type (81) quest of zone 1584, as Dark Iron Legacy is.
static Quest dungeon() { return Quest{1584, 81, true}; }
// Attunement to the Core: dungeon-type (81), sort 2717, as quest_template has it.
static Quest attunement() { return Quest{2717, 81, true}; }
// An ordinary quest of another zone the bot would also tidy away.
static Quest elsewhere() { return Quest{17, 0, true}; }

int main()
{
    int wrong = 0;
    // A log of 25: slot 0 holds 3802, slot 1 holds 3801 (not yet handed in),
    // slot 2 an ordinary dungeon-type quest (7001), slots 3 and 4 both sides'
    // Attunement to the Core, the rest quests of other zones. The trim takes the
    // lowest slot first here, so a quest only the first pass spared would go next.
    templates.quests[3802] = dungeon();
    templates.quests[3801] = dungeon();
    templates.quests[7001] = dungeon();
    templates.quests[7848] = attunement();
    templates.quests[7487] = attunement();
    for (uint32 id = 8000; id < 8020; ++id)
        templates.quests[id] = elsewhere();

    Bot bot;
    Session session{&bot};
    bot.session = &session;
    BotAi ai;
    bot.log[0] = 3802;
    bot.log[1] = 3801;
    bot.log[2] = 7001;
    bot.log[3] = 7848;
    bot.log[4] = 7487;
    for (uint16 s = 5; s < MAX_QUEST_LOG_SIZE; ++s)
        bot.log[s] = 8000 + (s - 5);

    Harness h{&bot, &ai};
    h.OrganizeQuestLog();

    int freeAfter = 0;
    for (uint16 s = 0; s < MAX_QUEST_LOG_SIZE; ++s)
        freeAfter += bot.log[s] == 0;

    bool legacyKept = bot.log[0] == 3802 && bot.log[1] == 3801;
    bool allianceKept = bot.log[3] == 7848;
    bool hordeKept = bot.log[4] == 7487;
    bool ordinaryRemoved = bot.log[2] == 0;
    std::printf("3802 and 3801 %s\n", legacyKept ? "kept" : "removed");
    std::printf("7848 %s\n", allianceKept ? "kept" : "removed");
    std::printf("7487 %s\n", hordeKept ? "kept" : "removed");
    std::printf("an ordinary dungeon-type quest %s\n", ordinaryRemoved ? "removed" : "kept");
    std::printf("quests removed in all: %zu\n", bot.removed.size());
    std::printf("free slots after: %d\n", freeAfter);
    if (legacyKept != EXPECT_KEPT)
        ++wrong;
    if (allianceKept != EXPECT_KEPT)
        ++wrong;
    if (hordeKept != EXPECT_KEPT)
        ++wrong;
    if (!ordinaryRemoved)
        ++wrong;
    return wrong;
}
"""


class LegacyQuestLogReplayTest(unittest.TestCase):
    def build_and_run(self, source, kept):
        compiler = shutil.which(os.environ.get("CXX", "c++"))
        self.assertIsNotNone(compiler, "C++17 compiler required")
        program = HARNESS.replace("/*FUNCTION*/", function_text(source)).replace(
            "EXPECT_KEPT", "true" if kept else "false"
        )
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            cpp, binary = folder / "replay.cpp", folder / "replay"
            cpp.write_text(program)
            built = subprocess.run(  # noqa: S603 - fixed repository fixture
                [compiler, "-std=c++17", str(cpp), "-o", str(binary)],
                capture_output=True, text=True, timeout=60,
            )
            self.assertEqual(0, built.returncode, built.stdout + built.stderr)
            return subprocess.run(  # noqa: S603 - compiled fixture
                [str(binary)], capture_output=True, text=True, timeout=10
            )

    def patched_source(self):
        with tempfile.TemporaryDirectory() as temp:
            tree = Path(temp)
            (tree / TARGET).parent.mkdir(parents=True)
            shutil.copy(FIXTURE, tree / TARGET)
            subprocess.run(["git", "init", "-q", str(tree)], check=True)  # noqa: S603,S607
            for patch in (*PREREQS, PATCH):
                applied = subprocess.run(  # noqa: S603,S607
                    ["git", "-C", str(tree), "apply", "--include=" + str(TARGET), str(patch)],
                    capture_output=True, text=True,
                )
                self.assertEqual(0, applied.returncode, patch.name + ": " + applied.stderr)
            return (tree / TARGET).read_text()

    def test_pinned_removes_the_legacy_and_attunement_quests_from_a_full_log(self):
        run = self.build_and_run(FIXTURE.read_text(), kept=False)
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        self.assertIn("3802 and 3801 removed", run.stdout)
        self.assertIn("7848 removed", run.stdout)
        self.assertIn("7487 removed", run.stdout)

    def test_patched_keeps_the_legacy_and_attunement_quests_and_tidies_the_rest(self):
        run = self.build_and_run(self.patched_source(), kept=True)
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        self.assertIn("3802 and 3801 kept", run.stdout)
        self.assertIn("7848 kept", run.stdout)
        self.assertIn("7487 kept", run.stdout)
        self.assertIn("an ordinary dungeon-type quest removed", run.stdout)
        # The not-capable 7001, then the trim to three free slots: two more.
        self.assertIn("quests removed in all: 3", run.stdout)
        self.assertIn("free slots after: 3", run.stdout)


if __name__ == "__main__":
    unittest.main()
