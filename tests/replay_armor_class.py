"""Replay the bot's equip verdict on body armor, pinned and patched (wow-overseer#2623).

The fixture is src/Ai/Base/Value/ItemUsageValue.cpp exactly as the realm pin
ships it. The harness takes the real per-slot loop of
ItemUsageValue::QueryItemUsageForEquip (and, when the patch is applied, the
helpers it adds at the top of the file) and compiles it twice, once as pinned
and once with patches/mod-playerbots/0030 applied, against stand-ins for the
bot, the worn piece, the score calculator and RandomItemMgr.

The scores are the bot's own, as the bridge log printed them (2026-11-25 to
2026-11-29). Pinned, a level 60 paladin refuses a plate piece that scores a
hair under the worn mail or cloth one, and would trade worn plate for a cloth
piece that scores 15 percent more. Patched, the class's own armor wins unless
the lighter piece scores more than 1.25 times it, and nothing else changes.

No realm, database or network is used.
"""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
PATCH = HERE.parent / "patches/mod-playerbots/0030-a-class-wears-its-own-armor-first.patch"
FIXTURE = HERE / "fixtures/armor_class/ItemUsageValue.cpp"
TARGET = Path("src/Ai/Base/Value/ItemUsageValue.cpp")


def block_end(source, start):
    brace = source.index("{", start)
    depth, end = 1, brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return end


def slot_loop(source):
    """The real per-slot loop of QueryItemUsageForEquip."""
    query = source.index("ItemUsage ItemUsageValue::QueryItemUsageForEquip(")
    start = source.index("for (uint8 i = 0; i < possibleSlots; i++)", query)
    return source[start:block_end(source, start)]


def helpers(source):
    """What the file declares between its includes and Calculate(): the
    patch's helpers, or nothing at the pin."""
    start = source.index("#include <unordered_set>") + len("#include <unordered_set>")
    end = source.index("ItemUsage ItemUsageValue::Calculate()")
    return source[start:end]


HARNESS = r"""
#include <cstdint>
#include <cstdio>
#include <cstring>

using uint8 = uint8_t;
using uint16 = uint16_t;
using uint32 = uint32_t;
using int32 = int32_t;

enum ItemUsage
{
    ITEM_USAGE_NONE = 0, ITEM_USAGE_EQUIP = 1, ITEM_USAGE_REPLACE = 2,
    ITEM_USAGE_BAD_EQUIP = 3, ITEM_USAGE_BROKEN_EQUIP = 4
};
enum { ITEM_CLASS_WEAPON = 2, ITEM_CLASS_ARMOR = 4, ITEM_CLASS_QUIVER = 11 };
enum
{
    ITEM_SUBCLASS_ARMOR_CLOTH = 1, ITEM_SUBCLASS_ARMOR_LEATHER = 2,
    ITEM_SUBCLASS_ARMOR_MAIL = 3, ITEM_SUBCLASS_ARMOR_PLATE = 4
};
enum { INVTYPE_WRISTS = 9, INVTYPE_CLOAK = 16 };
enum
{
    CLASS_WARRIOR = 1, CLASS_PALADIN = 2, CLASS_HUNTER = 3, CLASS_ROGUE = 4,
    CLASS_PRIEST = 5, CLASS_DEATH_KNIGHT = 6, CLASS_SHAMAN = 7, CLASS_DRUID = 11
};
enum { ITEM_FIELD_DURABILITY = 1, ITEM_FIELD_MAXDURABILITY = 2, ITEM_FIELD_RANDOM_PROPERTIES_ID = 3 };

struct ItemTemplate
{
    uint32 ItemId;
    uint32 Class;
    uint32 SubClass;
    uint32 InventoryType;
    float score;
    uint32 ContainerSlots;
};
struct Item
{
    ItemTemplate const* proto;
    ItemTemplate const* GetTemplate() const { return proto; }
    int32 GetInt32Value(int) const { return 0; }
    uint32 GetUInt32Value(int) const { return 50; }
};
struct Player
{
    uint8 cls;
    uint8 level;
    Item* worn;
    uint8 getClass() const { return cls; }
    uint8 GetLevel() const { return level; }
    Item* GetItemByPos(uint16) const { return worn; }
};
struct Calculator
{
    ItemTemplate const* item;
    ItemTemplate const* old;
    float CalculateItem(uint32 id, int32) const { return id == item->ItemId ? item->score : old->score; }
};
// RandomItemMgr::CanEquipArmor's subclass table (the stat checks below it are
// not what these cases are about).
struct RandomItems
{
    bool CanEquipWeapon(ItemTemplate const*, uint8) const { return true; }
    bool CanEquipArmor(ItemTemplate const* proto, uint8 cls, uint8 level) const
    {
        uint32 own = ITEM_SUBCLASS_ARMOR_CLOTH;
        if (cls == CLASS_WARRIOR || cls == CLASS_PALADIN)
            own = level >= 40 ? ITEM_SUBCLASS_ARMOR_PLATE : ITEM_SUBCLASS_ARMOR_MAIL;
        else if (cls == CLASS_HUNTER || cls == CLASS_SHAMAN)
            own = level >= 40 ? ITEM_SUBCLASS_ARMOR_MAIL : ITEM_SUBCLASS_ARMOR_LEATHER;
        else if (cls == CLASS_ROGUE || cls == CLASS_DRUID)
            own = ITEM_SUBCLASS_ARMOR_LEATHER;
        return proto->InventoryType == INVTYPE_CLOAK || proto->SubClass == own;
    }
} sRandomItemMgr;
struct Config { float EquipUpgradeThreshold = 1.1f; } sPlayerbotAIConfig;

/*HELPERS*/

static Item* current = nullptr;
static Item* CurrentItem(ItemTemplate const*) { return current; }

static ItemUsage Verdict(uint8 cls, uint8 level, ItemTemplate const& offered, ItemTemplate const& wornProto)
{
    Item wornItem{&wornProto};
    Item offeredItem{&offered};
    Player player{cls, level, &wornItem};
    Player* bot = &player;
    ItemTemplate const* itemProto = &offered;
    Calculator calculator{&offered, &wornProto};
    current = &offeredItem;
    float const itemScore = offered.score;
    bool const shouldEquip = itemScore != 0.0f && sRandomItemMgr.CanEquipArmor(itemProto, cls, level);
    uint8 const possibleSlots = 1;
    uint16 const dest = 0;
/*LOOP*/
    return ITEM_USAGE_NONE;
}

static char const* Name(ItemUsage usage)
{
    switch (usage)
    {
        case ITEM_USAGE_EQUIP: return "EQUIP";
        case ITEM_USAGE_REPLACE: return "REPLACE";
        case ITEM_USAGE_BAD_EQUIP: return "BAD_EQUIP";
        case ITEM_USAGE_BROKEN_EQUIP: return "BROKEN_EQUIP";
        default: return "NONE";
    }
}

struct Case
{
    char const* name;
    uint8 cls;
    uint8 level;
    ItemTemplate offered;
    ItemTemplate worn;
};

int main()
{
    Case const cases[] = {
        // The bridge asked; the bot refused (bridge log, both level 60 paladins).
        {"plate 9.92 over worn mail 10.48, paladin 60", CLASS_PALADIN, 60,
         {8311, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_PLATE, INVTYPE_WRISTS, 9.92f, 0},
         {9000, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_MAIL, INVTYPE_WRISTS, 10.48f, 0}},
        {"plate 7.41 over worn cloth 7.62, paladin 60", CLASS_PALADIN, 60,
         {10239, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_PLATE, INVTYPE_WRISTS, 7.41f, 0},
         {9001, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_CLOTH, INVTYPE_WRISTS, 7.62f, 0}},
        // The undo: a cloth piece 15 percent better than the worn plate.
        {"cloth 11.50 over worn plate 10.00, paladin 60", CLASS_PALADIN, 60,
         {9002, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_CLOTH, INVTYPE_WRISTS, 11.50f, 0},
         {9003, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_PLATE, INVTYPE_WRISTS, 10.00f, 0}},
        // A heavier piece far below the worn one still loses (a level 45 shaman).
        {"leather 15.48 over worn cloth 31.54, shaman 45", CLASS_SHAMAN, 45,
         {9004, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_LEATHER, INVTYPE_WRISTS, 15.48f, 0},
         {9005, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_CLOTH, INVTYPE_WRISTS, 31.54f, 0}},
        // A lighter piece far above the worn one still wins.
        {"cloth 30.00 over worn plate 10.00, paladin 60", CLASS_PALADIN, 60,
         {9006, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_CLOTH, INVTYPE_WRISTS, 30.00f, 0},
         {9007, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_PLATE, INVTYPE_WRISTS, 10.00f, 0}},
        // Same subclass: the score alone, as before.
        {"plate 9.00 over worn plate 10.00, warrior 60", CLASS_WARRIOR, 60,
         {9008, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_PLATE, INVTYPE_WRISTS, 9.00f, 0},
         {9009, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_PLATE, INVTYPE_WRISTS, 10.00f, 0}},
        // Below 40 a warrior's own armor is mail: mail over leather is
        // preferred, plate over mail is left to the score.
        {"mail 9.00 over worn leather 10.00, warrior 30", CLASS_WARRIOR, 30,
         {9010, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_MAIL, INVTYPE_WRISTS, 9.00f, 0},
         {9011, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_LEATHER, INVTYPE_WRISTS, 10.00f, 0}},
        {"plate 9.00 over worn mail 10.00, warrior 30", CLASS_WARRIOR, 30,
         {9014, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_PLATE, INVTYPE_WRISTS, 9.00f, 0},
         {9015, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_MAIL, INVTYPE_WRISTS, 10.00f, 0}},
        // A cloak is not body armor.
        {"cloak 9.00 over worn cloak 10.00, paladin 60", CLASS_PALADIN, 60,
         {9012, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_CLOTH, INVTYPE_CLOAK, 9.00f, 0},
         {9013, ITEM_CLASS_ARMOR, ITEM_SUBCLASS_ARMOR_CLOTH, INVTYPE_CLOAK, 10.00f, 0}},
    };
    for (Case const& c : cases)
        std::printf("%s: %s\n", c.name, Name(Verdict(c.cls, c.level, c.offered, c.worn)));
    return 0;
}
"""


class ArmorClassReplayTest(unittest.TestCase):
    def build_and_run(self, source):
        compiler = shutil.which(os.environ.get("CXX", "c++"))
        self.assertIsNotNone(compiler, "C++17 compiler required")
        program = HARNESS.replace("/*HELPERS*/", helpers(source)).replace(
            "/*LOOP*/", slot_loop(source)
        )
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            cpp, binary = folder / "replay.cpp", folder / "replay"
            cpp.write_text(program)
            built = subprocess.run(  # noqa: S603 - fixed repository fixture
                [compiler, "-std=c++17", "-Wno-unused-variable", str(cpp), "-o", str(binary)],
                capture_output=True, text=True, timeout=60,
            )
            self.assertEqual(0, built.returncode, built.stdout + built.stderr)
            run = subprocess.run(  # noqa: S603 - compiled fixture
                [str(binary)], capture_output=True, text=True, timeout=10
            )
            self.assertEqual(0, run.returncode, run.stdout + run.stderr)
            return run.stdout

    def patched_source(self):
        with tempfile.TemporaryDirectory() as temp:
            tree = Path(temp)
            (tree / TARGET).parent.mkdir(parents=True)
            shutil.copy(FIXTURE, tree / TARGET)
            subprocess.run(["git", "init", "-q", str(tree)], check=True)  # noqa: S603,S607
            applied = subprocess.run(  # noqa: S603,S607
                ["git", "-C", str(tree), "apply", "--whitespace=error", str(PATCH)],
                capture_output=True, text=True,
            )
            self.assertEqual(0, applied.returncode, applied.stderr)
            return (tree / TARGET).read_text(encoding="utf-8")

    def test_pinned_refuses_the_plate_and_takes_the_cloth(self):
        out = self.build_and_run(FIXTURE.read_text(encoding="utf-8"))
        self.assertIn("plate 9.92 over worn mail 10.48, paladin 60: NONE", out)
        self.assertIn("plate 7.41 over worn cloth 7.62, paladin 60: NONE", out)
        self.assertIn("cloth 11.50 over worn plate 10.00, paladin 60: EQUIP", out)

    def test_patched_the_class_wears_its_own_armor_first(self):
        out = self.build_and_run(self.patched_source())
        self.assertIn("plate 9.92 over worn mail 10.48, paladin 60: REPLACE", out)
        self.assertIn("plate 7.41 over worn cloth 7.62, paladin 60: REPLACE", out)
        self.assertIn("cloth 11.50 over worn plate 10.00, paladin 60: NONE", out)
        self.assertIn("mail 9.00 over worn leather 10.00, warrior 30: REPLACE", out)

    def test_patched_a_large_score_gap_still_decides(self):
        out = self.build_and_run(self.patched_source())
        self.assertIn("leather 15.48 over worn cloth 31.54, shaman 45: NONE", out)
        self.assertIn("cloth 30.00 over worn plate 10.00, paladin 60: EQUIP", out)

    def test_patched_leaves_the_rest_to_the_score(self):
        pinned = self.build_and_run(FIXTURE.read_text(encoding="utf-8"))
        patched = self.build_and_run(self.patched_source())
        for case in (
            "plate 9.00 over worn plate 10.00, warrior 60",
            "plate 9.00 over worn mail 10.00, warrior 30",
            "cloak 9.00 over worn cloak 10.00, paladin 60",
        ):
            line = next(x for x in pinned.splitlines() if x.startswith(case))
            self.assertIn(line, patched.splitlines())
            self.assertTrue(line.endswith(": NONE"), line)


if __name__ == "__main__":
    unittest.main()
