// The bank place-bag swap (#1857), pinned in the adapter's text.
//
// SmallerBankBagToSwap is decided in tests/test_bank.cpp; what this pins is
// that the executor asks it only when no bought position is open, asks the
// core both of SwapItem's questions with the swap flag set before moving
// anything, reads both sides back, and names the displaced bag in the result
// only when one was swapped out.

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main()
{
    std::ifstream input("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(input)), {});

    auto const start = source.find("if (request.verb == OverseerDecisions::BankVerb::PlaceBag)");
    auto const end = source.find("// ---- deposit / withdraw", start);
    if (start == std::string::npos || end == std::string::npos)
    {
        std::cerr << "FAIL the place-bag branch is not where it was\n";
        return 1;
    }
    std::string const block = source.substr(start, end - start);

    char const* const wanted[] = {
        "int position = OverseerDecisions::FirstOpenBankBagPosition(bought, occupied);",
        "bool const swapping = position < 0;",
        "position = OverseerDecisions::SmallerBankBagToSwap(bought, held, proto->ContainerSlots);",
        "thereProto->SubClass == ITEM_SUBCLASS_CONTAINER",
        "held[i].empty = thereBag && thereBag->IsEmpty();",
        "who->CanBankItem(INVENTORY_SLOT_BAG_0, slot, dest, item, swapping)",
        "who->CanStoreItem(uint8(src >> 8), uint8(src & 255), back, displaced, true)",
        "who->SwapItem(src, dst);",
        "moved->GetPos() != dst",
        "back->GetPos() != src",
        "ev.haveDisplaced = true;",
    };
    int failures = 0;
    for (char const* text : wanted)
        if (block.find(text) == std::string::npos)
        {
            std::cerr << "FAIL place-bag must keep: " << text << "\n";
            ++failures;
        }

    // The displaced bag is set only after both read-backs, so it is named in
    // the result only when a swap happened.
    auto const readBack = block.find("back->GetPos() != src");
    auto const named = block.find("ev.haveDisplaced = true;");
    if (readBack != std::string::npos && named != std::string::npos && named < readBack)
    {
        std::cerr << "FAIL the displaced bag is named before it is read back\n";
        ++failures;
    }

    if (source.find("if (ev.haveDisplaced)\n                o << \",\\\"displaced\\\":{\\\"guid\\\":\"") ==
        std::string::npos)
    {
        std::cerr << "FAIL the result JSON must carry the displaced bag only when one was swapped out\n";
        ++failures;
    }

    if (failures)
        return 1;
    std::cout << "ok\n";
    return 0;
}
