#include "overseer_decisions.h"

#include <cassert>
#include <string>
#include <vector>

using namespace OverseerDecisions;

int main()
{
    // Bear Spirit gossip_menu_option links, starting at the template's menu.
    // The two linked quest events listen on the last menu, option zero.
    std::string const row = "talk creature:11956 menu:3884 option:0 quest:";
    assert(IsQuestTalkRow("  talk\tcreature:11956"));
    assert(!IsQuestTalkRow("talking"));
    assert(!IsQuestTalkRow("take quest:5929"));
    for (auto quest : {5929u, 5930u})
    {
        auto request = ParseQuestTalk(row + std::to_string(quest));
        assert(request && request->quest == quest && request->creature == 11956);
        assert(request->menu == 3884 && request->option == 0);
        assert(!QuestTalkRefusal(*request, true));
        assert((QuestTalkMenus(*request) == std::vector<std::uint32_t>{3882, 3881, 3883, 3884}));
        assert(QuestTalkRefusal(*request, false));
    }

    // Lunaclaw's spirit: one menu, and each side has its own option and quest.
    std::string const spirit = "talk creature:12144 menu:3862 ";
    for (auto good : {"option:0 quest:6001", "option:1 quest:6002"})
    {
        auto request = ParseQuestTalk(spirit + good);
        assert(request && !QuestTalkRefusal(*request, true));
        assert(QuestTalkRefusal(*request, false));
        assert(QuestTalkMenus(*request) == std::vector<std::uint32_t>{3862});
    }
    for (auto bad : {"option:1 quest:6001", "option:0 quest:6002", "option:0 quest:5929",
                     "option:2 quest:6002"})
    {
        auto request = ParseQuestTalk(spirit + bad);
        assert(request && QuestTalkRefusal(*request, true) && QuestTalkMenus(*request).empty());
    }

    for (auto bad : {"talk", "talk creature:11956 menu:3884 quest:5929",
                     "talk creature:11956 menu:3884 option:0", "talk creature:0 menu:3884 option:0 quest:5929",
                     "talk creature:11956 menu:3884 option:-1 quest:5929",
                     "talk creature:11956 menu:3884 option:0x0 quest:5929",
                     "talk creature:11956 menu:3884 option:4294967296 quest:5929",
                     "talk creature:11956 menu:3884 option:0 quest:5929 extra",
                     "talk creature:11956 menu:3884 menu:3884 quest:5929"})
        assert(!ParseQuestTalk(bad));

    // A real but unrelated held quest cannot authorize another interaction.
    for (auto bad : {"talk creature:11956 menu:3884 option:0 quest:29",
                     "talk creature:11802 menu:3884 option:0 quest:5929",
                     "talk creature:11956 menu:3883 option:0 quest:5929",
                     "talk creature:11956 menu:3862 option:0 quest:6001",
                     "talk creature:12144 menu:3884 option:0 quest:6001",
                     "talk creature:11956 menu:3884 option:1 quest:5930"})
    {
        auto request = ParseQuestTalk(bad);
        assert(request && QuestTalkRefusal(*request, true));
    }

    assert((BearTalkMenus == std::array<std::uint32_t, 4>{3882, 3881, 3883, 3884}));
    for (auto menu : BearTalkMenus)
    {
        assert(!QuestMenuRefusal(menu, menu, true, true, false, 0));
        assert(QuestMenuRefusal(menu, menu, false, true, false, 0)); // wrong sender
        assert(QuestMenuRefusal(menu, menu + 1, true, true, false, 0));
        assert(QuestMenuRefusal(menu, menu, true, false, false, 0)); // absent
        assert(QuestMenuRefusal(menu, menu, true, true, true, 0));   // code
        assert(QuestMenuRefusal(menu, menu, true, true, false, 1));  // one copper
    }
}
