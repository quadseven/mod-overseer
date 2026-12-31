/*
 * The wiring of the outfit hold (#2003) in src/mod_overseer.cpp, which no test
 * can link: the hook asks the hold, the order is reached, the row is written
 * before a piece moves, and a restart reads it back. The rules themselves are
 * tests/test_outfit_hold.cpp's. Run from the repo root.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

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

std::string Body(std::string const& text, std::string const& signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

bool Before(std::string const& text, std::string const& first, std::string const& second)
{
    std::size_t const a = text.find(first);
    std::size_t const b = text.find(second);
    return a != std::string::npos && b != std::string::npos && a < b;
}

bool Has(std::string const& text, std::string const& needle)
{
    return text.find(needle) != std::string::npos;
}
} // namespace

int main()
{
    using OverseerDecisions::IsOutfitRow;
    Check("a wear row is an outfit row", IsOutfitRow("wear-outfit 0:1 for x"));
    Check("a malformed row still reaches its own parser", IsOutfitRow("outfit-back now"));
    Check("the playerbots word stays theirs", !IsOutfitRow("outfit tank +1"));

    std::ifstream in("src/mod_overseer.cpp");
    std::string const src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Check("src/mod_overseer.cpp is read (run from the repo root)", !src.empty());

    std::string const list = src.substr(src.find("PlayerScript(\"OverseerEventScript\""), 4000);
    Check("the hook is in the script's list, or the core never calls it",
          Has(list.substr(0, list.find("}) {}")), "PLAYERHOOK_CAN_UNEQUIP_ITEM"));
    Check("the hook asks the hold",
          Has(Body(src, "bool OnPlayerCanUnequipItem("), "OutfitHolds().MayMove("));
    Check("the order is reached before the playerbots verbs",
          Before(src, "OverseerDecisions::IsOutfitRow(command)",
                 "OverseerDecisions::GrantingBotCommandRefusal(command)"));

    std::string const wear = Body(src, "std::string DoOutfit(");
    Check("the row is written before a piece moves",
          Before(wear.substr(wear.find("hold.until =")), "StoreOutfitHold(hold)",
                 "OverseerOutfit::WearPieces("));
    Check("the way back is the tested loop",
          Has(Body(src, "static void GiveOutfitBack("), "OverseerOutfit::GiveBack("));
    Check("a restart reads the holds back",
          Has(Body(src, "void OnStartup() override"), "RestoreOutfitHolds();"));
    Check("the holds are driven before the gear sweep",
          Before(src, "            DriveOutfitHolds();", "            DriveGear();"));
    Check("the gear sweep leaves a held slot alone",
          Before(Body(src, "void SweepGear("), "if (OutfitHoldsSlot(bot, target)",
                 "bot->SwapItem(src, dst)"));

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok test_outfit_hold_source\n");
    return 0;
}
