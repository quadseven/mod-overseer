"""Replay the two quest log cleaners with and without patch 0034 (#1996).

Relic of the Earthen Ring (14111) is a level 30 class quest. A level 60 shaman
took it 26 times in a week: the log tidy (NewRpgBaseAction::OrganizeQuestLog)
and the grey quest cleaner (CleanQuestLogAction::Execute) both removed it as a
low quest. The harness compiles the real text of each function against
stand-ins, once without the patch and once with it. With it, a class quest
stays, an ordinary low quest still goes, and a failed class quest still goes so
that it can be taken again.

The tidy's harness and its stand-ins are replay_legacy_quest_log.py's. No realm,
database or network is used.
"""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

import replay_legacy_quest_log as legacy

PATCH = legacy.PATCHES / "0034-a-class-quest-keeps-its-log-slot.patch"
CLEANER = Path("src/Ai/Base/Actions/DropQuestAction.cpp")
CLEANER_FIXTURE = legacy.HERE / "fixtures/class_quest_log/DropQuestAction.cpp"

CLASS_QUEST, FAILED_CLASS_QUEST, ORDINARY = 14111, 1719, 8000


def changed(text, old, new):
    """`text` with its one `old` replaced, so a renamed stand-in fails loudly."""
    if text.count(old) != 1:
        raise AssertionError("expected one %r, found %d" % (old, text.count(old)))
    return text.replace(old, new)


def tidy_harness():
    """The legacy harness with class quests and one failed quest, and its main."""
    head = legacy.HARNESS[: legacy.HARNESS.index("// Dungeon-type (81)")]
    head = changed(
        head,
        "    uint32 GetQuestId() const { return id; }\n",
        "    uint32 GetQuestId() const { return id; }\n"
        "    uint32 classes = 0;\n"
        "    uint32 GetRequiredClasses() const { return classes; }\n",
    )
    head = changed(
        head,
        "    QuestStatus GetQuestStatus(uint32) const { return QUEST_STATUS_INCOMPLETE; }",
        "    QuestStatus GetQuestStatus(uint32 id) const"
        " { return id == 1719 ? QUEST_STATUS_FAILED : QUEST_STATUS_INCOMPLETE; }",
    )
    return head + r"""
int main()
{
    // Both class quests are too low for the bot and of a class sort (-82), so
    // each pass would take them. The rest are ordinary quests worth doing.
    for (uint32 id : {14111u, 1719u})
    {
        templates.quests[id] = Quest{-82, 0, false};
        templates.quests[id].classes = 64;
    }
    for (uint32 id = 8000; id < 8023; ++id)
        templates.quests[id] = Quest{17, 0, true};
    Bot bot;
    Session session{&bot};
    bot.session = &session;
    BotAi ai;
    bot.log[0] = 14111;
    bot.log[1] = 1719;
    for (uint16 s = 2; s < MAX_QUEST_LOG_SIZE; ++s)
        bot.log[s] = 8000 + (s - 2);
    Harness h{&bot, &ai};
    h.OrganizeQuestLog();
    for (uint32 id : bot.removed)
        std::printf("%u\n", id);
    return 0;
}
"""


CLEANER_HARNESS = r"""
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using uint8 = uint8_t;
using uint32 = uint32_t;
using int32 = int32_t;

constexpr uint8 MAX_QUEST_LOG_SIZE = 25;
enum QuestStatus { QUEST_STATUS_NONE = 0, QUEST_STATUS_INCOMPLETE = 3, QUEST_STATUS_FAILED = 5 };
enum class BotState { BOT_STATE_COMBAT };
enum { LANG_UNIVERSAL = 0 };
#define LOG_INFO(...) ((void)0)

struct Quest
{
    int32 level;
    uint32 classes;
    int32 GetQuestLevel() const { return level; }
    uint32 GetRequiredClasses() const { return classes; }
    std::string GetTitle() const { return {}; }
};
struct Templates
{
    std::map<uint32, Quest> quests;
    Quest const* GetQuestTemplate(uint32 id) const { return &quests.at(id); }
};
Templates templates;
Templates* sObjectMgr = &templates;

struct Player
{
    uint32 log[MAX_QUEST_LOG_SIZE] = {};
    uint8 GetLevel() const { return 60; }
    char const* GetName() const { return "Brakk"; }
    uint32 GetQuestSlotQuestId(uint8 slot) const { return log[slot]; }
    void SetQuestSlot(uint8 slot, uint32 id) { std::printf("%u\n", log[slot]); log[slot] = id; }
    QuestStatus GetQuestStatus(uint32 id) const { return id == 1719 ? QUEST_STATUS_FAILED : QUEST_STATUS_INCOMPLETE; }
    void TakeQuestSourceItem(uint32, bool) {}
    void SetQuestStatus(uint32, QuestStatus) {}
    void RemoveRewardedQuest(uint32) {}
    void Say(std::string const&, int) {}
};
struct Event { Player* getOwner() const { return nullptr; } };
struct { bool DropObsoleteQuests = true; } sPlayerbotAIConfig;
struct BotAi
{
    struct { int questDropped = 0; } rpgStatistic;
    bool HasStrategy(char const*, BotState) const { return false; }
    void TellMaster(std::string const&) {}
};
struct PlayerbotTextMgr
{
    static PlayerbotTextMgr& instance() { static PlayerbotTextMgr t; return t; }
    std::string GetBotTextOrDefault(char const*, char const*, std::map<std::string, std::string> const&) { return {}; }
};
struct ChatHelper { static std::string FormatQuest(Quest const*) { return {}; } };

struct Harness
{
    Player* bot;
    BotAi* botAI;
    Player* GetMaster() { return bot; }
    bool Execute(Event event);
};

/*FUNCTION*/

int main()
{
    templates.quests = {{14111, {30, 64}}, {1719, {30, 1}}, {8000, {30, 0}}, {8001, {58, 0}}};
    Player bot;
    bot.log[0] = 14111;
    bot.log[1] = 1719;
    bot.log[2] = 8000;
    bot.log[3] = 8001;
    BotAi ai;
    Harness h{&bot, &ai};
    return h.Execute(Event{}) ? 0 : 1;
}
"""


def cleaner_text(source):
    start = source.index("bool CleanQuestLogAction::Execute(Event event)")
    end = source.index("void CleanQuestLogAction::DropQuestType(")
    return source[start:end].replace("CleanQuestLogAction::Execute", "Harness::Execute")


class ClassQuestLogReplayTest(unittest.TestCase):
    def removed(self, program):
        """The quest ids the compiled function removed, in order."""
        compiler = shutil.which(os.environ.get("CXX", "c++"))
        self.assertIsNotNone(compiler, "C++17 compiler required")
        with tempfile.TemporaryDirectory() as temp:
            cpp, binary = Path(temp) / "replay.cpp", Path(temp) / "replay"
            cpp.write_text(program)
            built = subprocess.run(  # noqa: S603 - fixed repository fixture
                [compiler, "-std=c++17", str(cpp), "-o", str(binary)],
                capture_output=True, text=True, timeout=60,
            )
            self.assertEqual(0, built.returncode, built.stdout + built.stderr)
            run = subprocess.run(  # noqa: S603 - compiled fixture
                [str(binary)], capture_output=True, text=True, timeout=10
            )
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        return [int(line) for line in run.stdout.split()]

    def sources(self, patches):
        """(the tidy's file, the cleaner's file) with `patches` applied in order."""
        with tempfile.TemporaryDirectory() as temp:
            tree = Path(temp)
            for target, fixture in ((legacy.TARGET, legacy.FIXTURE), (CLEANER, CLEANER_FIXTURE)):
                (tree / target).parent.mkdir(parents=True)
                shutil.copy(fixture, tree / target)
            subprocess.run(["git", "init", "-q", str(tree)], check=True)  # noqa: S603,S607
            for patch in patches:
                applied = subprocess.run(  # noqa: S603,S607
                    ["git", "-C", str(tree), "apply", "--include=" + str(legacy.TARGET),
                     "--include=" + str(CLEANER), str(patch)],
                    capture_output=True, text=True,
                )
                self.assertEqual(0, applied.returncode, patch.name + ": " + applied.stderr)
            return (tree / legacy.TARGET).read_text(), (tree / CLEANER).read_text()

    def replay(self, patches):
        tidy, cleaner = self.sources(patches)
        return (
            self.removed(tidy_harness().replace("/*FUNCTION*/", legacy.function_text(tidy))),
            self.removed(CLEANER_HARNESS.replace("/*FUNCTION*/", cleaner_text(cleaner))),
        )

    def test_without_the_patch_both_cleaners_remove_a_class_quest(self):
        tidy, cleaner = self.replay((*legacy.PREREQS, legacy.PATCH))
        self.assertIn(CLASS_QUEST, tidy)
        self.assertEqual([CLASS_QUEST, FAILED_CLASS_QUEST, ORDINARY], cleaner)

    def test_with_the_patch_a_class_quest_stays_unless_it_failed(self):
        tidy, cleaner = self.replay((*legacy.PREREQS, legacy.PATCH, PATCH))
        # The failed one, then the trim to three free slots takes two ordinary
        # quests, never the class quest in the first slot. All of them tie,
        # so which two go depends on the library's std::sort.
        self.assertEqual(FAILED_CLASS_QUEST, tidy[0])
        self.assertEqual(3, len(set(tidy)))
        self.assertLessEqual(set(tidy[1:]), set(range(ORDINARY, ORDINARY + 23)))
        self.assertEqual([FAILED_CLASS_QUEST, ORDINARY], cleaner)


if __name__ == "__main__":
    unittest.main()
