#include "overseer_loot_council.h"

#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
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
}
}

int main()
{
    TestTimeoutPolls();
    TestAdapterWiring();
    std::cout << "test_loot_council_lifecycle: ok\n";
}
