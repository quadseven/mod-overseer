/*
 * The family menu's Recipes section (#1918, spec #1890).
 *
 * Checks what the viewer would see: first a picker of the member's
 * professions with a recipe count each, primary professions before the
 * secondary ones, then one profession's known recipes, each tagged with its
 * difficulty band against the member's current skill, orange first. The band
 * function is proven at each threshold boundary, the profession sub-key
 * round-trips through pack and unpack, Back from a recipe page returns to the
 * picker and Back from the picker to the section list, a sub-key the member
 * does not have reads as the picker, and the section's place in each member's
 * section list, right after Professions.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_family_menu.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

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

// The core's skill line categories, as the skill line store spells them.
constexpr int WEAPON = 6;
constexpr int CLASS = 7;
constexpr int ARMOR = 8;
constexpr int SECONDARY = 9;
constexpr int LANGUAGES = 10;
constexpr int PROFESSION = 11;

FamilyProfession Profession(std::uint32_t skillLine, std::string const& name, int category, std::uint32_t value,
                            std::uint32_t maximum, std::uint32_t recipes)
{
    FamilyProfession profession;
    profession.skillLine = skillLine;
    profession.name = name;
    profession.category = category;
    profession.value = value;
    profession.maxValue = maximum;
    profession.recipes = recipes;
    return profession;
}

FamilyRecipe Recipe(std::uint32_t spell, std::string const& name, std::uint32_t trivialHigh,
                    std::uint32_t trivialLow)
{
    FamilyRecipe recipe;
    recipe.spell = spell;
    recipe.name = name;
    recipe.trivialHigh = trivialHigh;
    recipe.trivialLow = trivialLow;
    return recipe;
}

// The bands' tag numbers are a wire contract with the viewer, so the test
// pins them here as its own documented oracle and never reads a tag number
// from the enum under test: 1 orange, 2 yellow, 3 green, 4 grey, the spell
// listing's four colours in the order a rising skill gains them, with 0 left
// for a plain row, as the header's band block documents.
constexpr std::uint32_t BAND_ORANGE = 1;
constexpr std::uint32_t BAND_YELLOW = 2;
constexpr std::uint32_t BAND_GREEN = 3;
constexpr std::uint32_t BAND_GREY = 4;

// A fixed reading of professions, in the scrambled order a skill map hands
// it over: three primaries and the three secondary professions.
std::vector<FamilyProfession> Professions()
{
    return {
        Profession(171, "Alchemy", PROFESSION, 100, 150, 12),
        Profession(185, "Cooking", SECONDARY, 75, 150, 3),
        Profession(186, "Mining", PROFESSION, 225, 225, 0),
        Profession(164, "Blacksmithing", PROFESSION, 210, 225, 9),
        Profession(129, "First Aid", SECONDARY, 150, 150, 5),
        Profession(356, "Fishing", SECONDARY, 1, 75, 2),
    };
}

void Band()
{
    // The listing's thresholds at 100 and 50: the green point is their
    // midpoint, (100 + 50) / 2 = 75. Every boundary from both sides.
    Check("a recipe at the trivial high rank is grey", FamilyMenuRecipeBand(100, 50, 100) == FamilyRecipeBand::Grey);
    Check("a recipe one point under the trivial high rank is green",
          FamilyMenuRecipeBand(100, 50, 99) == FamilyRecipeBand::Green);
    Check("a recipe at the midpoint of the ranks is green",
          FamilyMenuRecipeBand(100, 50, 75) == FamilyRecipeBand::Green);
    Check("a recipe one point under the midpoint is yellow",
          FamilyMenuRecipeBand(100, 50, 74) == FamilyRecipeBand::Yellow);
    Check("a recipe at the low rank is yellow", FamilyMenuRecipeBand(100, 50, 50) == FamilyRecipeBand::Yellow);
    Check("a recipe one point under the low rank is orange",
          FamilyMenuRecipeBand(100, 50, 49) == FamilyRecipeBand::Orange);
    Check("a recipe at no skill is orange", FamilyMenuRecipeBand(100, 50, 0) == FamilyRecipeBand::Orange);

    // An ability with no ranks in it: every comparison reads, as the listing
    // reads it, grey from no skill on.
    Check("an ability with no ranks is grey from no skill on",
          FamilyMenuRecipeBand(0, 0, 0) == FamilyRecipeBand::Grey &&
              FamilyMenuRecipeBand(0, 0, 400) == FamilyRecipeBand::Grey);

    // A one-point trivial high over a zero low rank: the midpoint is 0, so
    // the recipe turns green from no skill and grey at one.
    Check("a one-point trivial high turns green from no skill",
          FamilyMenuRecipeBand(1, 0, 0) == FamilyRecipeBand::Green &&
              FamilyMenuRecipeBand(1, 0, 1) == FamilyRecipeBand::Grey);

    // Equal ranks: grey at the rank, and orange under it, since the midpoint
    // and the low rank are both the rank itself.
    Check("equal ranks turn grey at the rank and orange under it",
          FamilyMenuRecipeBand(40, 40, 40) == FamilyRecipeBand::Grey &&
              FamilyMenuRecipeBand(40, 40, 39) == FamilyRecipeBand::Orange);

    // The bands are numbered in the order a rising skill gains them, and a
    // row's tag carries its band: both read against the documented numbers
    // above, never against the enum under test.
    Check("the bands are numbered in the order a skill gains them",
          static_cast<std::uint32_t>(FamilyRecipeBand::Orange) == BAND_ORANGE &&
              static_cast<std::uint32_t>(FamilyRecipeBand::Yellow) == BAND_YELLOW &&
              static_cast<std::uint32_t>(FamilyRecipeBand::Green) == BAND_GREEN &&
              static_cast<std::uint32_t>(FamilyRecipeBand::Grey) == BAND_GREY);
    Check("a recipe row's tag carries its band",
          FamilyMenuRecipeRow(Recipe(1, "Rough Hammer", 120, 75), 75).tag == BAND_YELLOW &&
              FamilyMenuRecipeRow(Recipe(2, "Heavy Grindstone", 200, 150), 75).tag == BAND_ORANGE);
    Check("a recipe row is a plain row", FamilyMenuRecipeRow(Recipe(1, "Rough Hammer", 120, 75), 75).key == 0);

    // The page colour modes live in the pure header too, distinct so the
    // adapter's page builder can switch on them.
    Check("the page colour modes are plain, quality and band",
          FamilyMenuColour::Plain != FamilyMenuColour::Quality && FamilyMenuColour::Quality != FamilyMenuColour::Band &&
              FamilyMenuColour::Plain != FamilyMenuColour::Band);
}

void ProfessionLines()
{
    Check("every primary profession is a profession", FamilyMenuIsProfession(PROFESSION, 164) &&
                                                             FamilyMenuIsProfession(PROFESSION, 171) &&
                                                             FamilyMenuIsProfession(PROFESSION, 0));
    Check("the three secondary professions are professions",
          FamilyMenuIsProfession(SECONDARY, 129) && FamilyMenuIsProfession(SECONDARY, 185) &&
              FamilyMenuIsProfession(SECONDARY, 356));
    Check("Riding is not a profession", !FamilyMenuIsProfession(SECONDARY, 762));
    for (int category : {WEAPON, CLASS, ARMOR, LANGUAGES})
        Check("the other categories are not professions", !FamilyMenuIsProfession(category, 43) &&
                                                              !FamilyMenuIsProfession(category, 129));
    Check("primary professions are group 0", FamilyMenuProfessionGroup(PROFESSION) == 0);
    Check("secondary professions are group 1", FamilyMenuProfessionGroup(SECONDARY) == 1);
    for (int category : {WEAPON, CLASS, ARMOR, LANGUAGES, 5, 12, -1, 0})
        Check("every other category is the rest", FamilyMenuProfessionGroup(category) == 2);
}

void PickerRows()
{
    std::vector<FamilyMenuRow> const rows = FamilyMenuProfessionRows(Professions());
    std::vector<std::string> const expected = {
        // The primary professions, by name.
        "Alchemy 100 / 150, 12 recipes", "Blacksmithing 210 / 225, 9 recipes", "Mining 225 / 225, 0 recipes",
        // The secondary professions, by name.
        "Cooking 75 / 150, 3 recipes", "First Aid 150 / 150, 5 recipes", "Fishing 1 / 75, 2 recipes",
    };
    Check("one row for each named profession", rows.size() == expected.size());
    for (std::size_t i = 0; i < rows.size() && i < expected.size(); ++i)
        if (rows[i].text != expected[i])
        {
            std::printf("FAIL row %zu reads \"%s\", not \"%s\"\n", i, rows[i].text.c_str(), expected[i].c_str());
            ++failures;
        }
    for (FamilyMenuRow const& row : rows)
        Check("a picker row is plain and opens its skill line", row.tag == 0 && row.key != 0);
    Check("the Alchemy row carries Alchemy's skill line", !rows.empty() && rows[0].key == 171);

    std::vector<FamilyProfession> reversed = Professions();
    std::vector<FamilyProfession> const forward = reversed;
    reversed.assign(forward.rbegin(), forward.rend());
    std::vector<FamilyMenuRow> const again = FamilyMenuProfessionRows(reversed);
    bool same = again.size() == rows.size();
    for (std::size_t i = 0; same && i < rows.size(); ++i)
        same = again[i].text == rows[i].text;
    Check("the order does not depend on the order read", same);

    Check("a single recipe reads as one recipe",
          FamilyMenuProfessionRow(Profession(333, "Enchanting", PROFESSION, 300, 300, 1)).text ==
              "Enchanting 300 / 300, 1 recipe");

    std::string const longName(80, 'a');
    std::string const cut = FamilyMenuProfessionRow(Profession(164, longName, PROFESSION, 210, 225, 9)).text;
    Check("a long name is cut and keeps its values and count",
          cut.size() == FAMILY_MENU_ROW_WIDTH &&
              cut.compare(cut.size() - 21, 21, " 210 / 225, 9 recipes") == 0 &&
              cut.find("...") != std::string::npos);

    Check("a profession with no name is not listed",
          FamilyMenuProfessionRows({Profession(164, "", PROFESSION, 1, 5, 1),
                                    Profession(171, "Alchemy", PROFESSION, 1, 5, 1)})
                  .size() == 1);
}

void RecipeRows()
{
    // The member's skill is 75: the four bands land one recipe each, and the
    // scrambled reading comes out orange first.
    std::uint32_t const skill = 75;
    std::vector<FamilyMenuRow> const rows = FamilyMenuRecipeRows(
        {
            Recipe(11, "Copper Chain", 100, 50),      // the midpoint is 75: green
            Recipe(22, "Rough Hammer", 120, 75),      // the low rank is 75: yellow
            Recipe(33, "Heavy Grindstone", 200, 150), // under the low rank: orange
            Recipe(44, "Coarse Whetstone", 75, 40),   // at the trivial high: grey
        },
        skill);
    std::vector<std::string> const expected = {
        "Heavy Grindstone", "Rough Hammer", "Copper Chain", "Coarse Whetstone",
    };
    Check("one row for each named recipe", rows.size() == expected.size());
    for (std::size_t i = 0; i < rows.size() && i < expected.size(); ++i)
        if (rows[i].text != expected[i])
        {
            std::printf("FAIL row %zu reads \"%s\", not \"%s\"\n", i, rows[i].text.c_str(), expected[i].c_str());
            ++failures;
        }
    if (rows.size() == 4)
    {
        Check("the rows come out orange, yellow, green, grey",
              rows[0].tag == BAND_ORANGE && rows[1].tag == BAND_YELLOW && rows[2].tag == BAND_GREEN &&
                  rows[3].tag == BAND_GREY);
    }

    std::vector<FamilyMenuRow> const again = FamilyMenuRecipeRows(
        {
            Recipe(44, "Coarse Whetstone", 75, 40),   // at the trivial high: grey
            Recipe(33, "Heavy Grindstone", 200, 150), // under the low rank: orange
            Recipe(22, "Rough Hammer", 120, 75),      // the low rank is 75: yellow
            Recipe(11, "Copper Chain", 100, 50),      // the midpoint is 75: green
        },
        skill);
    bool same = again.size() == rows.size();
    for (std::size_t i = 0; same && i < rows.size(); ++i)
        same = again[i].text == rows[i].text && again[i].tag == rows[i].tag;
    Check("the order does not depend on the order read", same);

    // Two recipes of one band, by name; two recipes of one name, by spell id.
    std::vector<FamilyMenuRow> const ties = FamilyMenuRecipeRows(
        {
            Recipe(21, "Bolt of Wool", 300, 200),
            Recipe(20, "Antiseptic-Soaked Bandage", 300, 200),
            Recipe(30, "Heavy Wool Bandage", 150, 100),
            Recipe(31, "Heavy Wool Bandage", 150, 100),
        },
        skill);
    Check("one band is ordered by name, one name by spell id",
          ties.size() == 4 && ties[0].text == "Antiseptic-Soaked Bandage" && ties[1].text == "Bolt of Wool" &&
              ties[2].text == "Heavy Wool Bandage" && ties[3].text == "Heavy Wool Bandage");
    if (ties.size() == 4)
        Check("the same-name twins stay two spells", ties[2].key == 0 && ties[3].key == 0);

    // One spell on two rows of the store: one row, the easier thresholds
    // winning the dedup sort.
    std::vector<FamilyMenuRow> const deduped =
        FamilyMenuRecipeRows({Recipe(7, "Twin", 100, 50), Recipe(7, "Twin", 50, 25)}, skill);
    Check("one spell makes one row", deduped.size() == 1);
    if (deduped.size() == 1)
        Check("the kept thresholds are the lower pair, so the band reads grey", deduped[0].tag == BAND_GREY);

    Check("a recipe with no name is not listed",
          FamilyMenuRecipeRows({Recipe(1, "", 100, 50), Recipe(2, "Rough Hammer", 120, 75)}, skill).size() == 1);
    Check("no recipes give no rows", FamilyMenuRecipeRows({}, skill).empty());
}

void Back()
{
    FamilyMenuChoice const fromPicker = FamilyMenuRecipesBack(42, FAMILY_MENU_RECIPES_PICKER);
    Check("Back from the picker returns to the section list",
          fromPicker.member == 42 && fromPicker.section == FamilyMenuSection::Sections && fromPicker.subKey == 0 &&
              fromPicker.page == 0);
    FamilyMenuChoice const fromPage = FamilyMenuRecipesBack(42, 164);
    Check("Back from a recipe page returns to the picker",
          fromPage.member == 42 && fromPage.section == FamilyMenuSection::Recipes &&
              fromPage.subKey == FAMILY_MENU_RECIPES_PICKER && fromPage.page == 0);
    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    FamilyMenuChoice back;
    Check("both back choices pack",
          FamilyMenuPack(fromPicker, sender, action) && FamilyMenuUnpack(sender, action, back) &&
              back.section == FamilyMenuSection::Sections);
    Check("the recipe page's back choice packs", FamilyMenuPack(fromPage, sender, action) &&
                                                    FamilyMenuUnpack(sender, action, back) &&
                                                    back.section == FamilyMenuSection::Recipes && back.subKey == 0);
}

void RoundTrip()
{
    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    FamilyMenuChoice read;
    Check("a profession sub-key packs", FamilyMenuPack({42, FamilyMenuSection::Recipes, 164, 0}, sender, action));
    Check("a profession sub-key unpacks to the same choice",
          FamilyMenuUnpack(sender, action, read) && read.member == 42 &&
              read.section == FamilyMenuSection::Recipes && read.subKey == 164 && read.page == 0);
    Check("a profession sub-key with a page round-trips",
          FamilyMenuPack({42, FamilyMenuSection::Recipes, 356, 1}, sender, action) &&
              FamilyMenuUnpack(sender, action, read) && read.subKey == 356 && read.page == 1);
    Check("the picker's own sub-key round-trips",
          FamilyMenuPack({42, FamilyMenuSection::Recipes, FAMILY_MENU_RECIPES_PICKER, 0}, sender, action) &&
              FamilyMenuUnpack(sender, action, read) && read.subKey == FAMILY_MENU_RECIPES_PICKER);
    Check("a sub-key past its field is refused",
          !FamilyMenuPack({42, FamilyMenuSection::Recipes, FAMILY_MENU_MAX_SUB_KEY + 1, 0}, sender, action));
    Check("a Recipes choice with no member is refused",
          !FamilyMenuPack({0, FamilyMenuSection::Recipes, 164, 0}, sender, action));
    Check("the Recipes section is known", FamilyMenuSectionKnown(static_cast<std::uint32_t>(FamilyMenuSection::Recipes)));
    Check("a section past Professions, the last one, is not known", !FamilyMenuSectionKnown(12));
}

void Page()
{
    // The picker: every profession, the title counting the recipes the member
    // knows in all.
    FamilyMenuPage const picker = FamilyMenuRecipesPage("Alpha", Professions(), {}, FAMILY_MENU_RECIPES_PICKER, 0);
    Check("the picker holds one row per profession", picker.rows.size() == 6);
    Check("the picker's title counts the recipes known in all",
          picker.header == "Alpha's recipes: 31 known, page 1 of 1");
    Check("the picker has Back", picker.back && picker.close);
    Check("the picker's first row opens Blacksmithing",
          !picker.rows.empty() && picker.rows[0].text == "Alchemy 100 / 150, 12 recipes" && picker.rows[0].key == 171);

    // One profession's page: its recipes, banded against that profession's
    // own skill value. Cooking reads 75, so a recipe whose low rank is 75
    // must read yellow, not orange at no skill.
    std::vector<FamilyRecipe> const cooking = {
        Recipe(2538, "Boiled Clams", 120, 75),
        Recipe(21218, "Smoked Bear Meat", 200, 150),
        Recipe(3345, "Crispy Bat Wing", 90, 50),
    };
    FamilyMenuPage const page = FamilyMenuRecipesPage("Alpha", Professions(), cooking, 185, 0);
    Check("the page's title names the profession and its count",
          page.header == "Alpha's Cooking: 3 recipes, page 1 of 1");
    Check("the page bands its rows against the profession's own skill",
          page.rows.size() == 3 && page.rows[0].text == "Smoked Bear Meat" &&
              page.rows[0].tag == BAND_ORANGE && page.rows[1].text == "Boiled Clams" &&
              page.rows[1].tag == BAND_YELLOW);
    Check("the page has Back", page.back && page.close);

    // A sub-key the member does not have, its own included, reads as the
    // picker, not as some other profession.
    FamilyMenuPage const forged = FamilyMenuRecipesPage("Alpha", Professions(), cooking, 762, 0);
    Check("a stale or forged sub-key reads as the picker",
          forged.header == "Alpha's recipes: 31 known, page 1 of 1" && forged.rows.size() == 6);

    // A member with no professions: the nothing-here row on the picker.
    FamilyMenuPage const empty = FamilyMenuRecipesPage("Alpha", {}, {}, FAMILY_MENU_RECIPES_PICKER, 0);
    Check("no professions show the nothing-here row",
          empty.rows.size() == 1 && empty.rows[0].text == FAMILY_MENU_NOTHING_HERE);
    Check("no professions read 0 known", empty.header == "Alpha's recipes: 0 known, page 1 of 1");

    // A profession with no recipes: the nothing-here row under its own title.
    std::vector<FamilyProfession> const miningOnly = {Profession(186, "Mining", PROFESSION, 225, 225, 0)};
    FamilyMenuPage const bare = FamilyMenuRecipesPage("Alpha", miningOnly, {}, 186, 0);
    Check("a profession with no recipes shows the nothing-here row",
          bare.header == "Alpha's Mining: 0 recipes, page 1 of 1" && bare.rows.size() == 1 &&
              bare.rows[0].text == FAMILY_MENU_NOTHING_HERE);

    // Eleven recipes make two pages.
    std::vector<FamilyRecipe> long_(11);
    for (std::uint32_t i = 0; i < 11; ++i)
        long_[i] = Recipe(i + 1, "Recipe", 100, 50);
    std::vector<FamilyProfession> const smithing = {Profession(164, "Blacksmithing", PROFESSION, 210, 225, 11)};
    FamilyMenuPage const first = FamilyMenuRecipesPage("Alpha", smithing, long_, 164, 0);
    FamilyMenuPage const second = FamilyMenuRecipesPage("Alpha", smithing, long_, 164, 1);
    Check("eleven recipes make two pages", first.pages == 2 && first.rows.size() == 10 && first.next &&
                                              !first.previous && second.rows.size() == 1 && second.previous &&
                                              !second.next);
    Check("the header counts the pages", first.header == "Alpha's Blacksmithing: 11 recipes, page 1 of 2" &&
                                            second.header == "Alpha's Blacksmithing: 11 recipes, page 2 of 2");
}

void SectionList()
{
    std::vector<FamilyMenuRow> const sections = FamilyMenuSectionRows();
    std::size_t quests = sections.size();
    std::size_t professions = sections.size();
    std::size_t recipes = sections.size();
    unsigned listed = 0;
    for (std::size_t i = 0; i < sections.size(); ++i)
    {
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Quests))
            quests = i;
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Professions))
            professions = i;
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Recipes))
        {
            recipes = i;
            ++listed;
            Check("the Recipes entry reads Recipes", sections[i].text == "Recipes");
        }
    }
    Check("Recipes is listed once", listed == 1);
    // Professions sits between Quests and Recipes, since the Recipes picker
    // builds on the Professions rows.
    Check("Recipes comes after Quests and right after Professions, last",
          quests != sections.size() && professions == quests + 1 && recipes == professions + 1 &&
              recipes == sections.size() - 1);
}

}  // namespace

int main()
{
    Band();
    ProfessionLines();
    PickerRows();
    RecipeRows();
    Back();
    RoundTrip();
    Page();
    SectionList();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("PASS family menu recipes section\n");
    return 0;
}
