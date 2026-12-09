#include "overseer_loot_council.h"

#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace
{
using OverseerLootCouncil::LapseCouncil;

struct Pending
{
    std::time_t openedAt;
    bool decided = false;
};

enum class Verdict
{
    Open,
    External,
    Heuristic,
};

struct InMemoryCouncilStore final : OverseerLootCouncil::CouncilStore
{
    std::map<std::string, Verdict> rows;
    std::vector<std::string> attempts;

    void TryDecideWithHeuristic(std::string const& key) override
    {
        attempts.push_back(key);
        auto row = rows.find(key);
        if (row != rows.end() && row->second == Verdict::Open)
            row->second = Verdict::Heuristic;
    }
};

void Expect(bool condition, char const* message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void TestTimeoutPolls()
{
    std::map<std::uint64_t, Pending> rolls{{1, {100}}, {2, {100}}, {3, {100, true}}};
    std::map<std::string, Pending> drops{{"drop", {100}}, {"read-drop", {100, true}}};
    InMemoryCouncilStore store;
    store.rows = {{"roll:1", Verdict::Open}, {"roll:2", Verdict::Open},
                  {"roll:3", Verdict::External}, {"drop", Verdict::Open},
                  {"read-drop", Verdict::External}};

    LapseCouncil(119, rolls, drops, store);
    Expect(store.attempts.empty(), "both kinds of loot wait before their deadlines");

    // Simulate a site verdict landing after the world read saw no decision.
    store.rows.at("roll:2") = Verdict::External;
    LapseCouncil(120, rolls, drops, store);
    Expect(store.attempts == std::vector<std::string>{"roll:1", "roll:2"},
           "at 20 seconds only unread group rolls are attempted");
    Expect(store.rows.at("roll:1") == Verdict::Heuristic, "an open roll gets its heuristic verdict");
    Expect(store.rows.at("roll:2") == Verdict::External, "the racing site verdict wins");

    store.attempts.clear();
    LapseCouncil(129, rolls, drops, store);
    Expect(store.attempts == std::vector<std::string>{"roll:1", "roll:2"},
           "unread rolls remain eligible and a master-loot drop still waits at 29 seconds");

    // The next verdict read is the only step that marks the local rolls decided.
    rolls.at(1).decided = true;
    rolls.at(2).decided = true;
    store.attempts.clear();
    LapseCouncil(130, rolls, drops, store);
    Expect(store.attempts == std::vector<std::string>{"drop"},
           "at 30 seconds only the unread master-loot drop is attempted");
    Expect(store.rows.at("drop") == Verdict::Heuristic, "an open drop gets its heuristic verdict");
}

void TestFallbackHandOver()
{
    using OverseerLootCouncil::GiveResult;
    using OverseerLootCouncil::HandOver;

    std::vector<std::string> tried;
    std::map<std::string, std::pair<GiveResult, std::string>> answers;
    auto const give = [&](std::string const& name, std::string& why)
    {
        tried.push_back(name);
        auto const answer = answers.find(name);
        if (answer == answers.end())
        {
            why = "unexpected target";
            return GiveResult::Refused;
        }
        why = answer->second.second;
        return answer->second.first;
    };
    auto const poll = [&](bool decided)
    {
        if (!decided)
            return HandOver{};
        return OverseerLootCouncil::HandOverDrop("Grug", {"Og", "Grug"}, "Mast", give);
    };

    HandOver hand = poll(false);
    Expect(tried.empty(), "a drop still open is not offered on that poll");
    Expect(hand.given.empty(), "an open drop hands nothing over");

    answers = {{"Grug", {GiveResult::Refused, "the recipient's bags are full"}},
               {"Og", {GiveResult::Refused, "the recipient cannot take it"}},
               {"Mast", {GiveResult::Given, "42"}}};
    hand = poll(true);
    Expect(tried == std::vector<std::string>{"Grug", "Og", "Mast"},
           "the next poll tries the recipient, the ranking, then the master once");
    Expect(hand.given == "Mast", "a refused recipient falls through to the master looter");
    Expect(hand.itemGuid == "42", "the winning give keeps the item guid");
    Expect(hand.refusals == "Grug: the recipient's bags are full; Og: the recipient cannot take it",
           "each refusal is recorded in the order it was tried");

    tried.clear();
    answers = {{"Grug", {GiveResult::Refused, "the recipient's bags are full"}},
               {"Og", {GiveResult::DropGone, "the drop is gone"}},
               {"Mast", {GiveResult::Given, "42"}}};
    hand = poll(true);
    Expect(tried == std::vector<std::string>{"Grug", "Og"},
           "a gone drop stops the hand-over before any later name is tried");
    Expect(hand.given.empty(), "a gone drop is handed to nobody");
    Expect(hand.refusals == "Grug: the recipient's bags are full",
           "the refusals before the gone drop remain the outcome");
}

void TestAdapterWiring()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text{std::istreambuf_iterator<char>(source), std::istreambuf_iterator<char>()};
    auto const store = text.find("struct SqlCouncilStore final : OverseerLootCouncil::CouncilStore");
    auto const lapse = text.find("void LapseCouncil(time_t now)", store);
    Expect(store != std::string::npos && lapse != std::string::npos,
           "the world adapter defines the council store and timeout step");
    auto const adapter = text.substr(store, lapse - store);
    Expect(adapter.find("CharacterDatabase.DirectExecute(") != std::string::npos &&
               adapter.find("UPDATE overseer_loot_council SET status = 'decided', recipient = heuristic") !=
                   std::string::npos &&
               adapter.find("WHERE council_key = '{}' AND status = 'open'") != std::string::npos,
           "the SQL adapter performs the heuristic update only on an open row");
    Expect(text.find("OverseerLootCouncil::LapseCouncil(now, _councilOpenRolls, _councilDrops, store);", lapse) !=
               std::string::npos,
           "the world poll passes both pending maps through the timeout seam");
    auto const drive = text.find("void DriveLootCouncil()");
    auto const read = text.find("ReadCouncilDecisions();", drive);
    auto const timeout = text.find("LapseCouncil(now);", drive);
    auto const give = text.find("GiveCouncilDrops(now);", drive);
    Expect(read < timeout && timeout < give && give != std::string::npos,
           "the world poll reads verdicts, applies timeouts, then hands over decided drops");

    auto const handoverDef = text.find("void GiveCouncilDrops(time_t now)");
    auto const handoverEnd = text.find("void DriveLootCouncil()", handoverDef);
    auto const handover = text.find("OverseerLootCouncil::HandOverDrop(", handoverDef);
    auto const masterGive =
        text.find("MasterLootGive(group, creature, drop.slot, target, why)", handoverDef);
    Expect(handoverDef != std::string::npos && handover != std::string::npos &&
               masterGive != std::string::npos && handover < handoverEnd &&
               masterGive < handoverEnd,
           "the world hand-over walks the ranked fallback through the shared helper");
}
}

int main()
{
    TestTimeoutPolls();
    TestFallbackHandOver();
    TestAdapterWiring();
    std::cout << "test_loot_council_lifecycle: ok\n";
}
