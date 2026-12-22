/* Source contract for the family menu (#1891, spec #1890).
 *
 * The page model and the choice encoding are tested in
 * test_family_menu_page.cpp; this pins what the adapter does with them. The
 * command is a player-level chat command, the player script registers only
 * the gossip select hook, the gate is checked before any page is built, the
 * conf template carries the switch, and the menu's code region only reads.
 *
 * The read-only blocklist is the last check. It runs over the region between
 * the BEGIN and END markers in src/mod_overseer.cpp and over the page model's
 * header, and it first proves on a copy of the region that each forbidden
 * call, once added, is caught.
 */

#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
int failures = 0;

void Check(bool ok, char const* what)
{
    if (ok)
        return;
    std::cerr << "FAIL " << what << "\n";
    ++failures;
}

std::string Read(char const* path)
{
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::size_t Count(std::string const& text, std::string const& needle)
{
    std::size_t n = 0;
    for (std::size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1))
        ++n;
    return n;
}

bool Has(std::string const& text, std::string const& needle)
{
    return text.find(needle) != std::string::npos;
}

bool InOrder(std::string const& text, std::initializer_list<char const*> needles)
{
    std::size_t at = 0;
    for (char const* needle : needles)
    {
        at = text.find(needle, at);
        if (at == std::string::npos)
            return false;
        ++at;
    }
    return true;
}

std::string Between(std::string const& text, std::string const& from, std::string const& to)
{
    std::size_t const start = text.find(from);
    if (start == std::string::npos)
        return "";
    std::size_t const end = text.find(to, start + from.size());
    if (end == std::string::npos)
        return "";
    return text.substr(start, end - start);
}

char const BEGIN[] = "// ==== FAMILY MENU: READ-ONLY REGION BEGIN ====";
char const END[] = "// ==== FAMILY MENU: READ-ONLY REGION END ====";

// Every call the menu must never make. Each is matched with its opening
// parenthesis, or as a whole name for the database and queue, so the region's
// own comments ("stores, moves, swaps") do not trip it.
std::vector<std::string> const FORBIDDEN = {
    // The bot command handler and the bot's own engine.
    "HandleCommand(", "ChangeStrategy(", "DoSpecificAction(", "PlayerbotAI*", "botAI->",
    // The command queue and any database write.
    "overseer_command", "CharacterDatabase", "WorldDatabase", "PlayerbotsDatabase", "INSERT INTO",
    // Items: store, move, swap, split, destroy, equip, unequip.
    "StoreItem(", "StoreNewItem(", "AddItem(", "MoveItemFromInventory(", "MoveItemToInventory(",
    "BankItem(", "SwapItem(", "SplitItem(", "DestroyItem(", "DestroyItemCount(", "DestroyConjuredItems(",
    "RemoveItem(", "EquipItem(", "EquipNewItem(", "AutoEquipItem(", "AutoUnequipOffhandIfNeed(",
    "RemoveItemFromUpdateQueueOf(", "SetCount(", "SetSlot(", "SetContainer(", "SetState(",
    "SendNewItem(", "AutoStoreLoot(", "SendItemRetrievalMail(",
    // Money.
    "ModifyMoney(", "SetMoney(",
    // Spells, talents and skills.
    "learnSpell(", "removeSpell(", "addSpell(", "LearnSpell(", "RemoveSpell(", "LearnTalent(",
    "resetTalents(", "SetFreeTalentPoints(", "SetSkill(", "UpdateSkill(",
    // Quests.
    "AddQuest(", "AddQuestAndCheckCompletion(", "CompleteQuest(", "IncompleteQuest(", "RewardQuest(",
    "FailQuest(", "AbandonQuest(", "RemoveActiveQuest(", "RemoveRewardedQuest(", "SetQuestStatus(",
    "SetQuestSlot(", "KilledMonsterCredit(", "AreaExploredOrEventHappens(", "GroupEventHappens(",
};

std::vector<std::string> Forbidden(std::string const& text)
{
    std::vector<std::string> hits;
    for (std::string const& call : FORBIDDEN)
        if (Has(text, call))
            hits.push_back(call);
    return hits;
}

}  // namespace

int main()
{
    std::string const module = Read("src/mod_overseer.cpp");
    std::string const header = Read("src/overseer_family_menu.h");
    std::string const conf = Read("conf/mod_overseer.conf.dist");
    if (module.empty() || header.empty() || conf.empty())
    {
        std::cerr << "FAIL cannot read the module, the page model header or the conf template\n";
        return EXIT_FAILURE;
    }

    // THE REGION. One BEGIN and one END, and everything the menu is lives
    // between them.
    Check(Count(module, BEGIN) == 1 && Count(module, END) == 1, "the read-only region is marked once");
    std::string const region = Between(module, BEGIN, END);
    Check(!region.empty(), "the read-only region has a BEGIN before its END");
    for (char const* part : {"namespace OverseerFamilyMenu\n{", "class OverseerFamilyCommandScript",
                             "class OverseerFamilyMenuScript"})
    {
        Check(Count(module, part) == 1, "each part of the menu is defined once");
        Check(Has(region, part), "each part of the menu is inside the read-only region");
    }
    Check(Has(module, "#include \"overseer_family_menu.h\""), "the page model is compiled in");
    Check(InOrder(module, {"void Addmod_overseerScripts()", "new OverseerFamilyCommandScript();",
                           "new OverseerFamilyMenuScript();"}),
          "both menu scripts are constructed");

    // THE COMMAND, at player security level and only from a character.
    std::string const command = Between(region, "class OverseerFamilyCommandScript", "class OverseerFamilyMenuScript");
    Check(Has(command, "{\"family\", HandleFamily, SEC_PLAYER, Acore::ChatCommands::Console::No}"),
          "`.family` is registered at player security level, never from the console");
    Check(Has(command, "static bool HandleFamily(ChatHandler* handler, Optional<std::string> name)"),
          "`.family` takes an optional member name");
    Check(InOrder(command, {"FamilyMenuViewerGate(OverseerFamilyMenu::GateReading(viewer", "SendSysMessage(",
                            "OverseerFamilyMenu::Open(viewer, OverseerFamilyMenu::MEMBER_LIST)",
                            "ObjectAccessor::FindPlayerByName(wanted)",
                            "D::FamilyMenuSection::Sections"}),
          "the command refuses a bot or a switched-off realm in chat, then opens the list or one member");

    // THE PLAYER SCRIPT registers the gossip select hook and nothing else.
    std::string const script = Between(module, "class OverseerFamilyMenuScript", END);
    std::string const hooks = Between(script, "PlayerScript(\"OverseerFamilyMenuScript\", {", "})");
    Check(Count(hooks, "PLAYERHOOK_") == 1 && Has(hooks, "PLAYERHOOK_ON_GOSSIP_SELECT,"),
          "the player script registers only the gossip select hook");
    Check(!Has(hooks, "PLAYERHOOK_ON_GOSSIP_SELECT_CODE"), "the coded gossip hook is not registered");
    Check(InOrder(script, {"void OnPlayerGossipSelect(Player* player, uint32 menuId, uint32 sender, uint32 action) override",
                           "menuId != D::FAMILY_MENU_GOSSIP_ID", "return;", "D::FamilyMenuUnpack(sender, action, choice)",
                           "SendCloseGossip()", "OverseerFamilyMenu::Open(player, choice)"}),
          "the hook answers only the menu's id and opens only a choice that unpacks");

    // THE GATE: config, bot AI, guild, and the roster read from the meter's
    // seat map under its lock.
    std::string const gate = Between(region, "D::FamilyMenuGateReading GateReading(", "std::vector<D::FamilyMenuMember> Members(");
    Check(Has(region, "sConfigMgr->GetOption<bool>(\"Overseer.FamilyMenu.Enable\", true, false)"),
          "the switch is read with default on");
    Check(Has(gate, "reading.enabled = Enabled();"), "the gate reads the switch");
    Check(Has(gate, "reading.viewerHasBotAI = GET_PLAYERBOT_AI(viewer) != nullptr;"), "the gate reads the viewer's bot AI");
    Check(Has(gate, "reading.viewerGuild = viewer->GetGuildId();") &&
              Has(gate, "reading.targetGuild = target ? target->GetGuildId() : 0;"),
          "the gate reads both guilds");
    Check(Has(gate, "reading.targetOnRoster = target && OnRoster(low);"), "the gate reads roster membership");
    std::string const roster = Between(region, "bool OnRoster(ObjectGuid::LowType low)", "Player* InWorld(");
    Check(InOrder(roster, {"std::lock_guard<std::mutex> guard(g_meterMutex);", "g_meterSeats.find(low)"}),
          "roster membership is read from the meter's seat map under its lock");
    std::string const members = Between(region, "std::vector<D::FamilyMenuMember> Members(", "std::string ItemName(");
    Check(InOrder(members, {"std::lock_guard<std::mutex> guard(g_meterMutex);", "g_meterSeats",
                            "member->GetGuildId() != viewer->GetGuildId()"}),
          "the member list is the meter's seats in the viewer's guild");

    // Every page is built in Open, and only after its gate.
    std::string const open = Between(region, "void Open(Player* viewer, D::FamilyMenuChoice const& choice)",
                                     "}  // namespace OverseerFamilyMenu");
    Check(Count(region, "FamilyMenuBuildPage(") == Count(open, "FamilyMenuBuildPage(") && Count(open, "FamilyMenuBuildPage(") == 10,
          "every page is built in Open");
    Check(InOrder(open, {"D::FamilyMenuViewerGate(GateReading(viewer, nullptr, 0))",
                         "if (refusal != D::FamilyMenuRefusal::None)", "ShowRefusal(viewer, refusal, choice);",
                         "return;", "D::FamilyMenuBuildPage(\"Your family\""}),
          "the member list is gated before it is built");
    Check(InOrder(open, {"Player* target = InWorld(choice.member);",
                         "D::FamilyMenuTargetGate(GateReading(viewer, target, choice.member))",
                         "if (refusal != D::FamilyMenuRefusal::None)", "ShowRefusal(viewer, refusal, choice);",
                         "return;", "case D::FamilyMenuSection::Sections:", "D::FamilyMenuBuildPage(",
                         "case D::FamilyMenuSection::Bags:", "BagRows(target", "D::FamilyMenuBuildPage("}),
          "a member's pages are gated before any of them is built");
    // THE GEAR SECTION (#1894): listed in the section list, opened after the
    // gate, and read from a const member so the producer can only read.
    std::string const sectionList = Between(header, "inline std::vector<FamilyMenuRow> FamilyMenuSectionRows()", "\n}\n");
    Check(Has(sectionList, "FamilyMenuRow{\"Gear\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Gear)}"),
          "Gear is in each member's section list");
    Check(InOrder(open, {"D::FamilyMenuTargetGate(GateReading(viewer, target, choice.member))", "ShowRefusal(",
                         "case D::FamilyMenuSection::Gear:", "GearSlots(target, locale)",
                         "D::FamilyMenuBuildPage(", "D::FamilyMenuGearRows(slots)"}),
          "the Gear page is gated, then built from the Gear producer");
    std::string const gear = Between(region, "std::vector<D::FamilyGearSlot> GearSlots(", "// Common items stay plain");
    Check(Has(gear, "GearSlots(Player const* member, LocaleConstant locale)"),
          "the Gear producer takes the member as const");
    Check(Has(gear, "Item const* item = member->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);") &&
              Has(gear, "for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)"),
          "the Gear producer reads every equipment slot through a const item");
    Check(Has(gear, "item->GetUInt32Value(ITEM_FIELD_DURABILITY)") &&
              Has(gear, "item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY)"),
          "the Gear producer reads durability and its maximum from the item's fields");

    // THE OVERVIEW SECTION (#1892): first in the section list, opened after
    // the gate, and read from a const member so the producer can only read.
    Check(Has(sectionList, "return {\n        FamilyMenuRow{\"Overview\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Overview)},"),
          "Overview is first in each member's section list");
    Check(InOrder(open, {"D::FamilyMenuTargetGate(GateReading(viewer, target, choice.member))", "ShowRefusal(",
                         "case D::FamilyMenuSection::Overview:", "D::FamilyMenuBuildPage(",
                         "D::FamilyMenuOverviewRows(OverviewFacts(target, locale))"}),
          "the Overview page is gated, then built from the Overview producer");
    std::string const overview = Between(region, "D::FamilyOverview OverviewFacts(", "struct Line");
    Check(Has(overview, "OverviewFacts(Player const* member, LocaleConstant locale)"),
          "the Overview producer takes the member as const");
    for (char const* read : {"member->GetLevel()", "member->getClass()", "member->getRace()",
                             "OverseerWatch::AreaName(member->GetZoneId())", "member->GetMoney()",
                             "member->GetHealth()", "member->GetMaxHealth()", "member->IsMaxLevel()",
                             "member->GetUInt32Value(PLAYER_XP)", "member->GetUInt32Value(PLAYER_NEXT_LEVEL_XP)",
                             "member->GetFreeInventorySpace()",
                             "D::FamilyMenuBrokenGearCount(GearSlots(member, locale))"})
        if (!Has(overview, read))
        {
            std::cerr << "FAIL the Overview producer does not read " << read << "\n";
            ++failures;
        }

    // THE SKILLS SECTION (#1895): listed after Overview, opened after the
    // gate, and read from a const member through its skill map, the skill
    // line store and the core's own value reads.
    Check(InOrder(sectionList, {"FamilyMenuRow{\"Overview\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Overview)},",
                                "FamilyMenuRow{\"Skills\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Skills)},",
                                "FamilyMenuRow{\"Bags\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Bags)},"}),
          "Skills is in each member's section list, after Overview and before Bags");
    Check(InOrder(open, {"D::FamilyMenuTargetGate(GateReading(viewer, target, choice.member))", "ShowRefusal(",
                         "case D::FamilyMenuSection::Skills:", "D::FamilyMenuSkillRows(Skills(target))",
                         "D::FamilyMenuBuildPage(D::FamilyMenuSkillsTitle(target->GetName(), rows.size())"}),
          "the Skills page is gated, then built from the Skills producer");
    std::string const skills = Between(region, "std::vector<D::FamilySkill> Skills(", "// The Talents facts");
    Check(Has(skills, "Skills(Player const* member)"), "the Skills producer takes the member as const");
    for (char const* read : {"member->GetSkillStatusMap()", "known.second.uState == SKILL_DELETED",
                             "sSkillLineStore.LookupEntry(known.first)", "line->categoryId",
                             "sWorld->GetDefaultDbcLocale()", "line->name[LOCALE_enUS]",
                             "member->GetPureSkillValue(known.first)", "member->GetPureMaxSkillValue(known.first)"})
        if (!Has(skills, read))
        {
            std::cerr << "FAIL the Skills producer does not read " << read << "\n";
            ++failures;
        }

    // THE TALENTS SECTION (#1899): listed last, after Gear, opened after the
    // gate, and read from a const member through the talent stores and the
    // member's spell map, walked the way the talent probe walks them so the
    // menu and the probe count the same points.
    Check(InOrder(sectionList, {"FamilyMenuRow{\"Gear\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Gear)},",
                                "FamilyMenuRow{\"Talents\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Talents)},",
                                "FamilyMenuRow{\"Quests\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Quests)},"}),
          "Talents is in each member's section list, after Gear and before Quests");
    Check(InOrder(open, {"D::FamilyMenuTargetGate(GateReading(viewer, target, choice.member))", "ShowRefusal(",
                         "case D::FamilyMenuSection::Talents:", "Talents(target)",
                         "D::FamilyMenuTalentsTitle(target->GetName(), D::FamilyMenuTalentTotals(talents))",
                         "D::FamilyMenuTalentRows(target->getClass(), talents, target->GetFreeTalentPoints())"}),
          "the Talents page is gated, then built from the Talents producer");
    std::string const talents = Between(region, "std::vector<D::FamilyTalent> Talents(", "// The Bank slots");
    Check(Has(talents, "Talents(Player const* member)"), "the Talents producer takes the member as const");
    std::string const probe = Between(module, "static std::string ProbeTalents(", "static std::string ProbeStrategies(");
    Check(!probe.empty(), "the talent probe is found");
    for (char const* walk : {"for (uint32 i = 0; i < sTalentStore.GetNumRows(); ++i)",
                             "TalentEntry const* talent = sTalentStore.LookupEntry(i);",
                             "TalentTabEntry const* tab = sTalentTabStore.LookupEntry(talent->TalentTab);",
                             "if (!tab || tab->tabpage > 2)", "getClassMask() & tab->ClassMask) == 0)",
                             "for (uint32 rank = 0; rank < MAX_TALENT_RANK; ++rank)",
                             "->HasSpell(talent->RankID[rank])"})
    {
        if (!Has(talents, walk))
        {
            std::cerr << "FAIL the Talents producer does not walk " << walk << "\n";
            ++failures;
        }
        if (!Has(probe, walk))
        {
            std::cerr << "FAIL the talent probe no longer walks " << walk << ", so the menu may not agree with it\n";
            ++failures;
        }
    }
    for (char const* read : {"member->getClassMask()", "member->HasSpell(", "sSpellMgr->GetSpellInfo(talent->RankID[0])",
                             "sWorld->GetDefaultDbcLocale()", "info->SpellName[LOCALE_enUS]"})
        if (!Has(talents, read))
        {
            std::cerr << "FAIL the Talents producer does not read " << read << "\n";
            ++failures;
        }

    // THE BANK SECTION (#1893): listed after Bags, opened after the gate, and
    // read from a const member. It walks the bank's main slots and bank bags
    // and never the backpack or the carried bags, which are the Bags header's.
    Check(InOrder(sectionList, {"FamilyMenuRow{\"Bags\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Bags)},",
                                "FamilyMenuRow{\"Bank\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Bank)},"}),
          "Bank is in each member's section list, after Bags");
    Check(InOrder(open, {"D::FamilyMenuTargetGate(GateReading(viewer, target, choice.member))", "ShowRefusal(",
                         "case D::FamilyMenuSection::Bank:", "BankSlots(target, locale)",
                         "D::FamilyMenuBankCount(slots, target->GetBankBagSlotCount())", "D::FamilyMenuBuildPage(",
                         "D::FamilyMenuBankTitle(target->GetName(), tally)", "D::FamilyMenuBankRows(slots)"}),
          "the Bank page is gated, then built from the Bank producer");
    std::string const bank = Between(region, "std::vector<D::FamilyBankSlot> BankSlots(", "// Common items stay plain");
    Check(Has(bank, "BankSlots(Player const* member, LocaleConstant locale)"),
          "the Bank producer takes the member as const");
    Check(Has(bank, "for (uint8 slot = BANK_SLOT_ITEM_START; slot < BANK_SLOT_ITEM_END; ++slot)") &&
              Has(bank, "read(member->GetItemByPos(INVENTORY_SLOT_BAG_0, slot), false);"),
          "the Bank producer reads every main bank slot");
    Check(Has(bank, "for (uint8 bagSlot = BANK_SLOT_BAG_START; bagSlot < BANK_SLOT_BAG_END; ++bagSlot)") &&
              Has(bank, "Bag const* bag = member->GetBagByPos(bagSlot);") &&
              Has(bank, "read(bag->GetItemByPos(static_cast<uint8>(i)), true);"),
          "the Bank producer reads every slot of each bank bag");
    Check(!Has(bank, "INVENTORY_SLOT_ITEM_") && !Has(bank, "INVENTORY_SLOT_BAG_START") &&
              !Has(bank, "INVENTORY_SLOT_BAG_END") && !Has(bank, "GetFreeInventorySpace"),
          "the Bank producer does not walk the backpack or the carried bags");

    // THE QUESTS SECTION (#1898): listed after Gear, opened after the gate, and
    // read from a const member. It walks the quest log and never changes the
    // character.
    Check(InOrder(sectionList, {"FamilyMenuRow{\"Gear\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Gear)},",
                                "FamilyMenuRow{\"Quests\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Quests)},"}),
          "Quests is in each member's section list, after Gear");
    Check(InOrder(open, {"D::FamilyMenuTargetGate(GateReading(viewer, target, choice.member))", "ShowRefusal(",
                         "case D::FamilyMenuSection::Quests:", "QuestRows(target)",
                         "D::FamilyMenuBuildPage(", "D::FamilyMenuQuestsTitle("}),
          "the Quests page is gated, then built from the Quests producer");
    std::string const quests = Between(region, "std::vector<D::FamilyMenuRow> QuestRows(", "// Common items stay plain");
    Check(Has(quests, "QuestRows(Player const* member)"),
          "the Quests producer takes the member as const");
    Check(Has(quests, "D::FamilyMenuQuest{quest->GetTitle(), quest->GetQuestLevel(),") &&
              Has(quests, "member->GetQuestStatus(id)"),
          "the Quests producer reads each quest's title, level, and status");
    Check(!Has(quests, "DestroyItem") && !Has(quests, "SetQuestStatus") &&
              !Has(quests, "AddQuest") && !Has(quests, "RemoveQuest"),
          "the Quests producer does not change the character");
    Check(InOrder(quests, {"std::vector<D::FamilyMenuQuest> quests;",
                           "quests.push_back(D::FamilyMenuQuest{",
                           "quests = D::FamilyMenuQuestOrder(std::move(quests));"}),
          "the Quests producer collects quests and orders them");

    Check(InOrder(region, {"menu->GetGossipMenu().SetMenuId(D::FAMILY_MENU_GOSSIP_ID);",
                           "menu->SendGossipMenu(DEFAULT_GOSSIP_MESSAGE, viewer->GetGUID());"}),
          "the window is sent on the viewer's own character with the menu's id");

    // THE RECIPES SECTION (#1918): listed after Quests, opened after the
    // gate, and read from a const member. The picker's counts and the recipes
    // pages read one walk of the skill line ability store, so the two can
    // never disagree, and the bands read the two ranks the spell listing
    // reads: the trivial high rank and the low rank.
    Check(InOrder(sectionList, {"FamilyMenuRow{\"Quests\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Quests)},",
                                "FamilyMenuRow{\"Recipes\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Recipes)},"}),
          "Recipes is in each member's section list, after Quests");
    Check(InOrder(open, {"D::FamilyMenuTargetGate(GateReading(viewer, target, choice.member))", "ShowRefusal(",
                         "case D::FamilyMenuSection::Recipes:", "Professions(target)",
                         "D::FamilyMenuRecipesPage(target->GetName(), professions, recipes,",
                         "choice.subKey, choice.page);", "D::FamilyMenuRecipesBack(choice.member, choice.subKey)",
                         "D::FamilyMenuColour::Band"}),
          "the Recipes page is gated, then built from the Recipes producers");
    // THE PROFESSIONS SECTION (spec #1890): listed between Quests and
    // Recipes, opened after the gate, and built from the same const
    // Professions producer the Recipes picker reads, so the two sections can
    // never disagree. Its rows are plain: choosing one stays on the page.
    Check(InOrder(sectionList, {"FamilyMenuRow{\"Quests\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Quests)},",
                                "FamilyMenuRow{\"Professions\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Professions)},",
                                "FamilyMenuRow{\"Recipes\", 0, static_cast<std::uint32_t>(FamilyMenuSection::Recipes)},"}),
          "Professions is in each member's section list, between Quests and Recipes");
    Check(InOrder(open, {"D::FamilyMenuTargetGate(GateReading(viewer, target, choice.member))", "ShowRefusal(",
                         "case D::FamilyMenuSection::Professions:",
                         "std::vector<D::FamilyProfession> const professions = Professions(target);",
                         "D::FamilyMenuProfessionsTitle(target->GetName(), professions)",
                         "D::FamilyMenuProfessionsRows(professions), choice.page, true);",
                         "ShowPage(viewer, page, choice, sections, D::FamilyMenuColour::Plain, [&choice](D::FamilyMenuRow const&) { return choice; });",
                         "case D::FamilyMenuSection::Recipes:"}),
          "the Professions page is gated, then built from the Professions producer with plain rows");
    std::string const professionsProducer =
        Between(region, "std::vector<D::FamilyProfession> Professions(", "// The Bank slots");
    Check(Has(professionsProducer, "Professions(Player const* member)"),
          "the Professions producer, read by Professions and Recipes, takes the member as const");
    for (char const* read : {"member->GetSkillStatusMap()", "known.second.uState == SKILL_DELETED",
                             "sSkillLineStore.LookupEntry(known.first)",
                             "D::FamilyMenuIsProfession(line->categoryId, known.first)", "line->name[LOCALE_enUS]",
                             "member->GetPureSkillValue(known.first)", "member->GetPureMaxSkillValue(known.first)",
                             "RecipeAbilities(member, known.first).size()"})
        if (!Has(professionsProducer, read))
        {
            std::cerr << "FAIL the Recipes producer does not read " << read << "\n";
            ++failures;
        }
    std::string const createsItem = Between(region, "bool CreatesItem(", "std::string RecipeName(");
    std::string const recipeName =
        Between(region, "std::string RecipeName(", "std::vector<SkillLineAbilityEntry const*> RecipeAbilities(");
    Check(Has(createsItem, "SPELL_EFFECT_CREATE_ITEM") && Has(recipeName, "SPELL_EFFECT_CREATE_ITEM"),
          "a recipe is a spell that creates an item");
    Check(Has(recipeName, "info->SpellName[LOCALE_enUS]") && Has(recipeName, "ItemName(proto, locale)"),
          "a recipe is named by the item it makes, the spell's name when it makes none");
    std::string const recipesWalk =
        Between(region, "std::vector<SkillLineAbilityEntry const*> RecipeAbilities(", "// The member's professions");
    Check(Has(recipesWalk, "for (uint32 i = 0; i < sSkillLineAbilityStore.GetNumRows(); ++i)") &&
              Has(recipesWalk, "SkillLineAbilityEntry const* ability = sSkillLineAbilityStore.LookupEntry(i);") &&
              Has(recipesWalk, "ability->SkillLine != skillLine") && Has(recipesWalk, "member->HasSpell(ability->Spell)") &&
              Has(recipesWalk, "CreatesItem(ability->Spell)") && Has(recipesWalk, "seen.insert(ability->Spell)"),
          "the Recipes count and the pages walk one skill line ability store, one row of a spell winning");
    std::string const recipesOf =
        Between(region, "std::vector<D::FamilyRecipe> Recipes(", "// The Bank slots");
    Check(Has(recipesOf, "Recipes(Player const* member, uint32 skillLine)"),
          "the recipes producer takes the member as const");
    for (char const* read : {"recipe.spell = ability->Spell;", "ability->TrivialSkillLineRankHigh",
                             "ability->MinSkillLineRank", "RecipeName(ability->Spell"})
        if (!Has(recipesOf, read))
        {
            std::cerr << "FAIL the recipes producer does not read " << read << "\n";
            ++failures;
        }
    std::string const banded = Between(region, "std::string Banded(", "// The Overview facts");
    Check(Has(banded, "|cffff8040") && Has(banded, "|cffffff00") && Has(banded, "|cff80be80") &&
              Has(banded, "|cff808080"),
          "the band colours are the spell listing's four");

    // THE CONF TEMPLATE carries the switch, default 1.
    Check(Has(conf, "#    Overseer.FamilyMenu.Enable\n"), "the conf template documents the switch");
    Check(Has(conf, "#Overseer.FamilyMenu.Enable = 1\n"), "the conf template ships the switch at 1");

    // THE READ-ONLY BLOCKLIST. First prove the scanner catches each call when
    // it is added to the region, then scan the real region and the header.
    for (std::string const& call : FORBIDDEN)
    {
        std::string const planted = region + "\n        member->" + call + "/* planted */);\n";
        if (Forbidden(planted).empty())
        {
            std::cerr << "FAIL the blocklist does not catch a planted " << call << "\n";
            ++failures;
        }
    }
    Check(!Forbidden(region + "\n    target->DestroyItemCount(6948, 1, true);\n").empty(),
          "a destroyed hearthstone in the region is caught");
    for (std::string const& hit : Forbidden(region))
    {
        std::cerr << "FAIL the family menu region calls " << hit << "\n";
        ++failures;
    }
    for (std::string const& hit : Forbidden(header))
    {
        std::cerr << "FAIL the family menu page model calls " << hit << "\n";
        ++failures;
    }

    if (failures)
    {
        std::cerr << failures << " failure(s)\n";
        return EXIT_FAILURE;
    }
    std::cout << "PASS family menu source contract\n";
    return EXIT_SUCCESS;
}
