/*
 * The loot council and master-loot lifecycle, driven across polls through the
 * two seams: an in-memory CouncilStore and a fake MasterLootPort. The polls
 * here are the same steps the world adapter runs every two seconds - read the
 * verdicts, lapse what nobody decided in time, hand over what was decided -
 * and every scenario is one the ticket names: open-to-decided delivery, the
 * heuristic lapse compare-and-swap, a corpse that is out of reach until its
 * window expires (mod-overseer issues 1806 and 1808), the ranked
 * recipient-to-master fallback, and the clean abort when the drop is gone.
 */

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
using namespace OverseerLootCouncil;

// The drop book the world adapter keeps, stripped of every core type.
struct TestDrop
{
    std::uint64_t creature{0};
    std::uint64_t anchor{0};
    unsigned slot{0};
    std::uint32_t itemId{0};
    std::string source;
    std::time_t openedAt{0};
    std::vector<std::string> ranked;
    bool decided{false};
    std::string recipient;
    std::string reason;
    std::string decidedBy;
    bool masterAwaySaid{false};
    bool corpseAwaySaid{false};
};

using TestDrops = std::map<std::string, TestDrop>;

// Named builders, not positional aggregates: a TestDrop's first field is the
// corpse guid, and an aggregate {100} would open nothing.
TestDrop OpenAt(std::time_t at, bool decided = false)
{
    TestDrop drop;
    drop.openedAt = at;
    drop.decided = decided;
    return drop;
}

InMemoryCouncilStore::Row RowAt(RowStatus status)
{
    InMemoryCouncilStore::Row row;
    row.status = status;
    return row;
}

std::vector<DropOutcome::Kind> SinkKinds(std::vector<DropOutcome> const& sunk)
{
    std::vector<DropOutcome::Kind> kinds;
    for (DropOutcome const& out : sunk)
        kinds.push_back(out.kind);
    return kinds;
}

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
    std::map<std::uint64_t, TestDrop> rolls{{1, OpenAt(100)}, {2, OpenAt(100)},
                                            {3, OpenAt(100, true)}};
    TestDrops drops{{"drop", OpenAt(100)}, {"read-drop", OpenAt(100, true)}};
    InMemoryCouncilStore store;
    store.rows = {{"roll:1", RowAt(RowStatus::Open)},
                  {"roll:2", RowAt(RowStatus::Open)},
                  {"roll:3", RowAt(RowStatus::Decided)},
                  {"drop", RowAt(RowStatus::Open)},
                  {"read-drop", RowAt(RowStatus::Decided)}};

    LapseCouncil(119, rolls, drops, store);
    Expect(store.attempts.empty(), "both kinds of loot wait before their deadlines");

    // Simulate a site verdict landing after the world read saw no decision.
    store.rows.at("roll:2").status = RowStatus::Decided;
    LapseCouncil(120, rolls, drops, store);
    Expect(store.attempts == std::vector<std::string>{"roll:1", "roll:2"},
           "at 20 seconds only unread group rolls are attempted");
    Expect(store.rows.at("roll:1").status == RowStatus::Decided &&
               store.rows.at("roll:1").byHeuristic,
           "an open roll gets its heuristic verdict");
    Expect(store.rows.at("roll:2").status == RowStatus::Decided &&
               !store.rows.at("roll:2").byHeuristic,
           "the racing site verdict wins");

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
    Expect(store.rows.at("drop").status == RowStatus::Decided &&
               store.rows.at("drop").byHeuristic,
           "an open drop gets its heuristic verdict");
    Expect(store.lapses.empty(), "a plain lapse attempt is not a row write");
}

void TestFallbackHandOver()
{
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
        return HandOverDrop("Grug", {"Og", "Grug"}, "Mast", give);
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

void TestDecidedDelivery()
{
    InMemoryCouncilStore store;
    FakeMasterLootPort port;

    // A drop nobody decided yet is not offered to anybody.
    TestDrops drops;
    drops["drop:1"] = TestDrop{};
    drops["drop:1"].creature = 9001;
    drops["drop:1"].anchor = 42;
    drops["drop:1"].slot = 3;
    drops["drop:1"].itemId = 18875;
    drops["drop:1"].source = "Lucifron";
    drops["drop:1"].openedAt = 100;
    drops["drop:1"].recipient = "Grug";
    drops["drop:1"].ranked = {"Og"};
    store.rows["drop:1"] = RowAt(RowStatus::Open);

    port.sight.reachable = true;
    port.sight.corpse = "Lucifron";
    port.sight.masterAtCorpse = true;
    port.sight.master = "Mast";
    port.sight.reacher = "Og";
    port.gives = {{"Grug", {GiveResult::Refused, "the recipient's bags are full"}},
                  {"Og", {GiveResult::Refused, "the recipient cannot take it"}},
                  {"Mast", {GiveResult::Given, "42"}}};

    std::vector<DropOutcome> sunk;
    DeliverDecidedDrops(110, drops, store, port,
                        [&](DropOutcome const& out) { sunk.push_back(out); });
    Expect(port.tried.empty(), "an undecided drop is not offered on its opening poll");
    Expect(store.givens.empty() && store.failures.empty() && store.lapses.empty(),
           "an undecided drop writes nothing through the store");
    Expect(drops.count("drop:1") == 1, "an undecided drop stays in the book");

    // The site decides it (the read step's own dispatch), so the next poll
    // hands the drop over through the ranked order and marks the row given.
    drops["drop:1"].decided = true;
    drops["drop:1"].reason = "the healer's ring is an upgrade";
    drops["drop:1"].decidedBy = "site";
    port.tried.clear();
    DeliverDecidedDrops(120, drops, store, port,
                        [&](DropOutcome const& out) { sunk.push_back(out); });
    Expect(port.tried == std::vector<std::string>{"Grug", "Og", "Mast"},
           "a decided drop is offered to the recipient, the ranking, then the master");
    Expect(drops.empty(), "a handed-over drop leaves the book");
    Expect(SinkKinds(sunk) ==
               std::vector<DropOutcome::Kind>{DropOutcome::Kind::Given},
           "exactly one given outcome reaches the sink");
    Expect(sunk.back().given == "Mast" && sunk.back().itemGuid == 42,
           "the sink hears who took the drop and the item guid");
    Expect(sunk.back().itemId == 18875 && sunk.back().source == "Lucifron" &&
               sunk.back().decidedBy == "site" && sunk.back().reason == "the healer's ring is an upgrade",
           "the sink hears the drop's item, source and verdict");
    Expect(store.givens.size() == 1, "exactly one given write");
    Expect(store.givens.front().key == "drop:1" && store.givens.front().given == "Mast" &&
               store.givens.front().itemGuid == 42 &&
               store.givens.front().outcome ==
                   "handed to Mast instead - Grug: the recipient's bags are full; "
                   "Og: the recipient cannot take it",
           "the given write names the taker, the guid and the fallback outcome");
    Expect(store.rows.at("drop:1").status == RowStatus::Given,
           "the row is given in the store");

    // The recipient who can take it ends the walk on the first name.
    TestDrops direct;
    direct["drop:2"] = TestDrop{};
    direct["drop:2"].openedAt = 100;
    direct["drop:2"].recipient = "Grug";
    direct["drop:2"].decided = true;
    store.rows["drop:2"] = RowAt(RowStatus::Open);
    port.tried.clear();
    port.gives = {{"Grug", {GiveResult::Given, "7"}}};
    sunk.clear();
    DeliverDecidedDrops(120, direct, store, port,
                        [&](DropOutcome const& out) { sunk.push_back(out); });
    Expect(port.tried == std::vector<std::string>{"Grug"},
           "a recipient who can take the drop is the only name tried");
    Expect(store.givens.back().outcome == "handed over by the master looter",
           "a direct hand-over says so in the outcome");
    Expect(SinkKinds(sunk) == std::vector<DropOutcome::Kind>{DropOutcome::Kind::Given},
           "the direct hand-over reaches the sink as given");

    // A drop the heuristic gave nobody goes to the master as a store keep.
    TestDrops hold;
    hold["drop:3"] = TestDrop{};
    hold["drop:3"].openedAt = 100;
    hold["drop:3"].ranked = {"Og"};
    hold["drop:3"].decided = true;
    store.rows["drop:3"] = RowAt(RowStatus::Open);
    port.tried.clear();
    port.gives = {{"Og", {GiveResult::Refused, "the recipient cannot take it"}},
                  {"Mast", {GiveResult::Given, "43"}}};
    DeliverDecidedDrops(120, hold, store, port, [](DropOutcome const&) {});
    Expect(port.tried == std::vector<std::string>{"Og", "Mast"},
           "a drop with no recipient starts at the ranking");
    Expect(store.givens.back().given == "Mast" &&
               store.givens.back().outcome == "nobody it upgrades; the master looter holds it",
           "a nobody-it-upgrades hand-over is held by the master looter");
}

void TestCorpseUnavailableRetry()
{
    InMemoryCouncilStore store;
    FakeMasterLootPort port;

    // A decided drop whose corpse nobody can reach waits, writes nothing, and
    // says so once - the rule issues 1806 and 1808 closed the write-off on.
    TestDrops drops;
    drops["drop:1"] = TestDrop{};
    drops["drop:1"].itemId = 18875;
    drops["drop:1"].openedAt = 100;
    drops["drop:1"].decided = true;
    drops["drop:1"].recipient = "Grug";
    store.rows["drop:1"] = RowAt(RowStatus::Open);

    port.sight.reachable = false;
    std::vector<DropOutcome> sunk;
    for (std::time_t poll : {110, 130, 299})
        DeliverDecidedDrops(poll, drops, store, port,
                            [&](DropOutcome const& out) { sunk.push_back(out); });
    Expect(store.givens.empty() && store.failures.empty() && store.lapses.empty() &&
               store.attempts.empty(),
           "a waiting drop writes nothing through the store across polls");
    Expect(SinkKinds(sunk) == std::vector<DropOutcome::Kind>{DropOutcome::Kind::WaitCorpse},
           "the waiting drop tells the sink once, not once per poll");
    Expect(drops.count("drop:1") == 1, "a waiting drop stays in the book");

    // Past the corpse window the drop is written off exactly once.
    DeliverDecidedDrops(400, drops, store, port,
                        [&](DropOutcome const& out) { sunk.push_back(out); });
    Expect(store.failures.size() == 1, "exactly one failed write ends the wait");
    Expect(store.failures.front().key == "drop:1" &&
               store.failures.front().outcome ==
                   "the corpse was gone before the master looter handed it over",
           "the write-off names the corpse that was gone");
    Expect(drops.empty(), "the written-off drop leaves the book");
    Expect(SinkKinds(sunk) == std::vector<DropOutcome::Kind>{DropOutcome::Kind::WaitCorpse,
                                                             DropOutcome::Kind::CorpseGone},
           "the write-off reaches the sink as a gone corpse");

    // A reachable corpse whose master looter is elsewhere waits for him the
    // same way, and never offers the drop behind his back. Fresh store: this
    // section's writes are the only ones it may hold.
    InMemoryCouncilStore awayStore;
    TestDrops away;
    away["drop:2"] = TestDrop{};
    away["drop:2"].openedAt = 100;
    away["drop:2"].decided = true;
    awayStore.rows["drop:2"] = RowAt(RowStatus::Open);
    port.sight.reachable = true;
    port.sight.corpse = "Magmadar";
    port.sight.masterAtCorpse = false;
    port.sight.master = "";
    port.sight.reacher = "Og";
    port.tried.clear();
    sunk.clear();
    DeliverDecidedDrops(130, away, awayStore, port,
                        [&](DropOutcome const& out) { sunk.push_back(out); });
    DeliverDecidedDrops(140, away, awayStore, port,
                        [&](DropOutcome const& out) { sunk.push_back(out); });
    Expect(port.tried.empty(), "no name is tried while the master looter is away");
    Expect(awayStore.givens.empty() && awayStore.failures.empty(),
           "a master-away drop writes nothing through the store");
    Expect(SinkKinds(sunk) == std::vector<DropOutcome::Kind>{DropOutcome::Kind::WaitMaster},
           "the master-away drop tells the sink once, with the corpse's name");
    Expect(sunk.front().corpse == "Magmadar", "the sink hears which corpse is being waited for");
    Expect(away.count("drop:2") == 1, "a master-away drop stays in the book");

    // A gone drop aborts the hand-over cleanly: one failed write, no give.
    InMemoryCouncilStore goneStore;
    TestDrops gone;
    gone["drop:3"] = TestDrop{};
    gone["drop:3"].openedAt = 100;
    gone["drop:3"].decided = true;
    gone["drop:3"].recipient = "Grug";
    goneStore.rows["drop:3"] = RowAt(RowStatus::Open);
    port.sight.masterAtCorpse = true;
    port.sight.master = "Mast";
    port.gives = {{"Grug", {GiveResult::DropGone, "the drop is gone"}},
                  {"Mast", {GiveResult::Given, "42"}}};
    port.tried.clear();
    sunk.clear();
    DeliverDecidedDrops(140, gone, goneStore, port,
                        [&](DropOutcome const& out) { sunk.push_back(out); });
    Expect(port.tried == std::vector<std::string>{"Grug"},
           "a gone drop is not offered past the first name");
    Expect(goneStore.failures.size() == 1 &&
               goneStore.failures.front().outcome == "the drop was already gone",
           "a gone drop is written off as already gone");
    Expect(gone.empty(), "a gone drop leaves the book");
    Expect(SinkKinds(sunk) == std::vector<DropOutcome::Kind>{DropOutcome::Kind::Failed},
           "the gone drop reaches the sink as failed");
    Expect(goneStore.givens.empty(), "a gone drop is given to nobody");
}

// The winner with full bags hands one piece on and takes the drop itself.
void TestRoomForAWonDrop()
{
    InMemoryCouncilStore store;
    FakeMasterLootPort port;
    port.sight.reachable = true;
    port.sight.masterAtCorpse = true;
    port.sight.master = "Mast";
    port.sight.reacher = "Og";
    port.gives = {{"Grug", {GiveResult::Refused, RECIPIENT_BAGS_FULL}},
                  {"Og", {GiveResult::Given, "41"}},
                  {"Mast", {GiveResult::Given, "42"}}};
    port.rooms = {{"Grug", "made room: a pouch went to Og"}};
    TestDrops drops;
    auto const won = [&](char const* key)
    {
        drops[key] = TestDrop{};
        drops[key].openedAt = 100;
        drops[key].recipient = "Grug";
        drops[key].ranked = {"Og"};
        drops[key].decided = true;
        store.rows[key] = RowAt(RowStatus::Open);
    };
    won("drop:7");
    DeliverDecidedDrops(120, drops, store, port, [](DropOutcome const&) {});
    Expect(port.tried == std::vector<std::string>{"Grug", "Grug"},
           "the winner is asked again once room was made, and nobody else is");
    Expect(store.givens.size() == 1 && store.givens.back().given == "Grug" &&
               store.givens.back().outcome ==
                   "handed over by the master looter (made room: a pouch went to Og)",
           "the winner has the drop and the row says how room was made");

    // Nobody can help: the drop goes down the ranking as it always did.
    port.rooms.clear();
    port.roomAsked.clear();
    port.tried.clear();
    port.gives["Grug"] = {GiveResult::Refused, RECIPIENT_BAGS_FULL};
    won("drop:8");
    DeliverDecidedDrops(120, drops, store, port, [](DropOutcome const&) {});
    Expect(port.roomAsked == std::vector<std::string>{"Grug"}, "room is asked for once");
    Expect(port.tried == std::vector<std::string>{"Grug", "Og"} &&
               store.givens.back().given == "Og",
           "without room the next in the ranking takes the drop");

    // Another refusal is no matter of room.
    port.roomAsked.clear();
    port.gives["Grug"] = {GiveResult::Refused, "the recipient already has one"};
    won("drop:9");
    DeliverDecidedDrops(120, drops, store, port, [](DropOutcome const&) {});
    Expect(port.roomAsked.empty(), "no piece changes hands for another refusal");
}

// A piece that went elsewhere only for want of room is owed to its winner.
void TestAPieceIsOwed()
{
    InMemoryCouncilStore store;
    FakeMasterLootPort port;
    port.sight.reachable = true;
    port.sight.masterAtCorpse = true;
    port.sight.master = "Mast";
    port.sight.reacher = "Og";
    TestDrops drops;
    bool owed = false;
    auto const deliver = [&](char const* key, char const* recipient)
    {
        drops[key] = TestDrop{};
        drops[key].openedAt = 100;
        drops[key].recipient = recipient;
        drops[key].ranked = {"Og"};
        drops[key].decided = true;
        store.rows[key] = RowAt(RowStatus::Open);
        owed = false;
        DeliverDecidedDrops(120, drops, store, port,
                            [&](DropOutcome const& out) { owed = !out.owedTo.empty(); });
    };
    port.gives = {{"Grug", {GiveResult::Refused, RECIPIENT_BAGS_FULL}},
                  {"Og", {GiveResult::Given, "41"}}};
    deliver("drop:1", "Grug");
    Expect(owed, "full bags: Og holds what is Grug's");
    port.gives["Grug"] = {GiveResult::Refused, "the recipient already has one"};
    deliver("drop:2", "Grug");
    Expect(!owed, "another refusal leaves the piece where it went");
    port.gives["Grug"] = {GiveResult::Given, "42"};
    deliver("drop:3", "Grug");
    Expect(!owed, "a winner who has the piece is owed nothing");
}

void TestTheOwedPieceIsTraded()
{
    FakeMasterLootPort port;
    std::vector<OwedPiece> owed{{41, 7, "Og", "Grug", 1000}};
    std::vector<std::string> said;
    auto const poll = [&](std::time_t now)
    {
        DriveOwedPieces(now, owed, port,
                        [&](OwedPiece const& piece, OwedStep step, std::string const& why)
                        {
                            said.push_back(piece.winner + (step == OwedStep::Handed ? " has it" : " lost it") +
                                           ": " + why);
                        });
    };

    port.owed = {OwedStep::Wait, "the two stand apart"};
    poll(1002);
    poll(1004);
    Expect(port.owedAsked == 1, "the next poll does not ask again at once");
    poll(1002 + OWED_ASK_SECONDS);
    Expect(port.owedAsked == 2 && owed.size() == 1 && said.empty(),
           "a piece that has to wait stays owed, and nothing is said");

    port.owed = {OwedStep::Handed, "done"};
    poll(1002 + 2 * OWED_ASK_SECONDS);
    Expect(owed.empty() && said == std::vector<std::string>{"Grug has it: done"},
           "the traded piece is owed no more");

    said.clear();
    owed = {{42, 7, "Og", "Grug", 1000}};
    port.owed = {OwedStep::Over, "the holder has it no more"};
    poll(1010);
    Expect(owed.empty() && said == std::vector<std::string>{"Grug lost it: the holder has it no more"},
           "a piece that can never pass is let go with its reason");

    said.clear();
    owed = {{43, 7, "Og", "Grug", 1000}};
    port.owed = {OwedStep::Wait, "the two stand apart"};
    poll(1000 + OWED_SECONDS - 1);
    Expect(owed.size() == 1, "inside the two hours it stays owed");
    int const before = port.owedAsked;
    poll(1000 + OWED_SECONDS);
    Expect(owed.empty() && port.owedAsked == before && said.size() == 1 &&
               said[0] == "Grug lost it: the two stand apart",
           "after two hours on the wall it is let go with the last reason, and not asked again");
}

void TestWhoMayBeHandedAnOwedPiece()
{
    OwedFacts good;
    good.held = good.bothHere = good.bothAlive = good.peace = good.windowOpen = true;
    good.winnerAllowed = good.room = true;
    good.yards = 3.0f;
    std::string why;
    Expect(OwedNext(good, why) == OwedAct::Trade, "together, at peace and with room: trade");
    auto const with = [&](auto change)
    {
        OwedFacts facts = good;
        change(facts);
        return OwedNext(facts, why);
    };
    Expect(with([](OwedFacts& f) { f.held = false; }) == OwedAct::LetGo, "the piece is gone");
    Expect(with([](OwedFacts& f) { f.windowOpen = false; }) == OwedAct::LetGo, "bound for good");
    Expect(with([](OwedFacts& f) { f.winnerAllowed = false; }) == OwedAct::LetGo,
           "the winner had no right to the drop");
    Expect(with([](OwedFacts& f) { f.bothHere = f.held = false; }) == OwedAct::Wait,
           "nobody is judged while one of them is out of the world");
    Expect(with([](OwedFacts& f) { f.bothAlive = false; }) == OwedAct::Wait, "a dead hand trades nothing");
    Expect(with([](OwedFacts& f) { f.peace = false; }) == OwedAct::Wait, "not in a fight");
    Expect(with([](OwedFacts& f) { f.worn = true; }) == OwedAct::Wait, "not off the holder's back");
    Expect(with([](OwedFacts& f) { f.yards = 10.1f; }) == OwedAct::Wait, "too far apart");
    Expect(with([](OwedFacts& f) { f.room = false; }) == OwedAct::MakeRoom, "room first");
    Expect(with([](OwedFacts& f) { f.room = false; f.yards = 30.0f; }) == OwedAct::Wait,
           "no room is made before they stand together");
}

void TestThePieceAndWhoTakesIt()
{
    auto const piece = [](unsigned cls, unsigned sub, unsigned quality, unsigned price,
                          unsigned count)
    { return CarriedPiece{cls, sub, quality, price, count, 0, true, false}; };
    Expect(PieceToHandOver({}) == -1, "empty bags hold nothing to hand over");
    Expect(PieceToHandOver({piece(4, 2, 2, 100, 1), piece(7, 9, 1, 250, 3), piece(4, 1, 1, 500, 1)}) ==
               2,
           "plain before uncommon, and the stack a vendor pays least for");
    for (unsigned cls : {0u, 5u, 6u, 12u, 13u})
        Expect(!MayChangeHands(piece(cls, 0, 1, 10, 1)),
               "what it drinks, casts with, shoots or needs for a quest or lock stays");
    Expect(!MayChangeHands(piece(15, 1, 1, 10, 5)), "a reagent among the miscellaneous stays");
    Expect(MayChangeHands(piece(15, 0, 0, 10, 5)), "junk may go");
    Expect(!MayChangeHands(piece(9, 0, 2, 0, 1)), "a piece without a price stays");
    Expect(!MayChangeHands(piece(4, 1, 3, 10, 1)), "a rare piece stays");
    // The tools of a trade are plain, unbound and cheap, so they would go first.
    Expect(!MayChangeHands(piece(2, 14, 1, 16, 1)), "a mining pick or a skinning knife stays");
    Expect(!MayChangeHands(piece(2, 20, 1, 4, 1)), "a fishing pole stays");
    Expect(!MayChangeHands(piece(7, 11, 1, 200, 1)), "a jeweler's kit stays");
    CarriedPiece tool = piece(7, 12, 1, 124, 1);
    tool.toolCategory = 6;
    Expect(!MayChangeHands(tool), "whatever the core calls a tool stays");
    Expect(PieceToHandOver({piece(2, 14, 1, 16, 1), tool, piece(4, 1, 2, 900, 1)}) == 2,
           "the plain armour goes before any tool");
    CarriedPiece bound = piece(4, 1, 1, 10, 1);
    bound.tradeable = false;
    CarriedPiece kept = piece(4, 1, 1, 10, 1);
    kept.reserved = true;
    Expect(PieceToHandOver({bound, kept}) == -1, "a bound or a reserved piece stays");

    Expect(WhoTakesThePiece({{"Og", 3, 5.0f, true}, {"Ugga", 9, 9.0f, true}}) == 1,
           "the one with the most room takes it");
    Expect(WhoTakesThePiece({{"Og", 9, 12.0f, true},
                             {"Ugga", 9, 2.0f, false},
                             {"Zug", 1, 2.0f, true}}) == -1,
           "nobody out of reach, dead, or down to the last slot is asked");
}

void TestAdapterWiring()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text{std::istreambuf_iterator<char>(source), std::istreambuf_iterator<char>()};
    auto const storeBegin = text.find("struct SqlCouncilStore final : OverseerLootCouncil::CouncilStore");
    auto const lapse = text.find("void LapseCouncil(time_t now)", storeBegin);
    Expect(storeBegin != std::string::npos && lapse != std::string::npos,
           "the world adapter defines the council store and timeout step");
    auto const storeBody = text.substr(storeBegin, lapse - storeBegin);
    Expect(storeBody.find("UPDATE overseer_loot_council SET status = 'decided', recipient = heuristic") !=
                   std::string::npos &&
               storeBody.find("WHERE council_key = '{}' AND status = 'open'") != std::string::npos,
           "the SQL adapter performs the heuristic update only on an open row");
    Expect(storeBody.find("FROM overseer_loot_council WHERE status = 'decided' AND council_key IN ({})") !=
               std::string::npos,
           "the SQL adapter reads the decided rows through the store");
    Expect(storeBody.find("SET status = 'given'") != std::string::npos &&
               storeBody.find("SET status = 'failed'") != std::string::npos &&
               storeBody.find("SET status = 'lapsed'") != std::string::npos,
           "the SQL adapter writes every ending through its own mark methods");

    // The store is the sole issuer of a council status update: every status
    // UPDATE in the module sits inside the store's body.
    unsigned updates = 0;
    for (auto at = text.find("UPDATE overseer_loot_council SET status"); at != std::string::npos;
         at = text.find("UPDATE overseer_loot_council SET status", at + 1))
        if (at < storeBegin || at >= storeBegin + storeBody.size())
        {
            Expect(false, "a council status update sits outside the SQL store");
            return;
        }
        else
            ++updates;
    Expect(updates == 4, "the store's four statements are the only council status updates");

    // The port is the sole caller of the master-loot give: the one call site
    // sits in the port's body, and the only other mention is the declaration.
    auto const portBegin =
        text.find("struct CoreMasterLootPort final : OverseerLootCouncil::MasterLootPort");
    auto const give = text.find("void GiveCouncilDrops(time_t now)", portBegin);
    Expect(portBegin != std::string::npos && give != std::string::npos,
           "the world adapter defines the master-loot port");
    auto const portBody = text.substr(portBegin, give - portBegin);
    Expect(portBody.find("MasterLootGive(group, creature, drop.slot, target, why)") !=
               std::string::npos,
           "the port gives through the core's own master-loot give");
    Expect(portBody.find("ReachCouncilCorpse(view, group, reacher)") != std::string::npos &&
               portBody.find("IsAtLootRewardDistance(creature)") != std::string::npos,
           "the port sees the corpse through the same reach the adapter always used");
    auto const countIn = [](std::string const& where, char const* needle)
    {
        unsigned seen = 0;
        for (auto at = where.find(needle); at != std::string::npos; at = where.find(needle, at + 1))
            ++seen;
        return seen;
    };
    Expect(text.find("static bool MasterLootGive(Group* group") != std::string::npos,
           "the master-loot give is declared once");
    // Room is made through the core's trade window and by nothing else.
    Expect(portBody.find("DoTrade(") != std::string::npos &&
               portBody.find("ItemKept(winner, item)") != std::string::npos &&
               portBody.find("proto->TotemCategory") != std::string::npos &&
               portBody.find("DestroyItem(") == std::string::npos &&
               portBody.find("DoDestroy(") == std::string::npos &&
               portBody.find("MoveItemFromInventory(") == std::string::npos,
           "a piece changes hands by trade, never a reserved one, and nothing is destroyed");
    // A bound piece passes only as the core lets a won one pass, and only for an owed piece.
    Expect(text.find("bool const mayPass = wonPiece && item->IsBOPTradable() && "
                     "!item->IsBindedNotWith(receiver);") != std::string::npos &&
               text.find("if (item->IsSoulBound() && !mayPass)") != std::string::npos &&
               text.find("item->CanBeTraded(false, mayPass)") != std::string::npos &&
               text.find("bool wonPiece = false)") != std::string::npos,
           "a trade of a bound piece is refused unless it is a won one within its time");
    Expect(portBody.find("facts.windowOpen = !item->IsSoulBound() || item->IsBOPTradable();") !=
                   std::string::npos &&
               portBody.find("facts.winnerAllowed = !item->IsBindedNotWith(winner);") !=
                   std::string::npos &&
               portBody.find("facts.peace = !holder->IsInCombat() && !winner->IsInCombat();") !=
                   std::string::npos,
           "the port reads the time, the right and the peace from the core");
    Expect(text.find("{out.itemGuid, out.itemId, out.given, out.owedTo, now}") != std::string::npos &&
               text.find("now, _councilOwed, port,") != std::string::npos,
           "the poll remembers what is owed and asks for it");
    Expect(countIn(text, "MasterLootGive(") == countIn(portBody, "MasterLootGive(") + 1,
           "the port is the sole caller of the master-loot give");
    Expect(text.find("port.TryGive(ref, anchor->GetName(), master->GetName(), why)") !=
               std::string::npos,
           "the corpse scan hands a non-gear drop over through the port");

    // The world poll reads verdicts, applies timeouts, then hands over decided drops.
    auto const drive = text.find("void DriveLootCouncil()");
    auto const read = text.find("ReadCouncilDecisions();", drive);
    auto const timeout = text.find("LapseCouncil(now);", drive);
    auto const handover = text.find("GiveCouncilDrops(now);", drive);
    Expect(read < timeout && timeout < handover && handover != std::string::npos,
           "the world poll reads verdicts, applies timeouts, then hands over decided drops");
    Expect(text.find("store.ReadDecided(keys)") != std::string::npos &&
               text.find("store.ReadDecided(keys)") < drive,
           "the verdict read goes through the store seam");
    Expect(text.find("OverseerLootCouncil::LapseCouncil(now, _councilOpenRolls, _councilDrops, store);") !=
                   std::string::npos &&
               text.find("void LapseCouncil(time_t now)") < drive,
           "the world poll passes both pending maps through the timeout seam");
    Expect(text.find("OverseerLootCouncil::DeliverDecidedDrops(") != std::string::npos &&
               text.find("now, _councilDrops, store, port,") != std::string::npos &&
               text.find("void GiveCouncilDrops(time_t now)") < drive,
           "the world hand-over is the header's delivery through both seams");

    // The header's delivery step keeps the corpse rule and the ranked order.
    std::ifstream headerSource("src/overseer_loot_council.h");
    std::string const header{std::istreambuf_iterator<char>(headerSource),
                             std::istreambuf_iterator<char>()};
    auto const deliver = header.find("void DeliverDecidedDrops");
    auto const close = header.find("\n}\n", deliver);
    Expect(deliver != std::string::npos && close != std::string::npos,
           "the header defines the delivery step");
    auto const deliverBody = header.substr(deliver, close - deliver);
    Expect(deliverBody.find("OverseerDecisions::LootCouncilCorpseLost(") != std::string::npos &&
               deliverBody.find("corpseAwaySaid") != std::string::npos &&
               deliverBody.find("masterAwaySaid") != std::string::npos,
           "the delivery step keeps the corpse window and both one-shot waits");
    Expect(deliverBody.find("HandOverDrop(") != std::string::npos &&
               deliverBody.find("store.MarkGiven(") != std::string::npos &&
               deliverBody.find("store.MarkFailed(") != std::string::npos,
           "the delivery step hands over through the ranked order and marks the store");
    Expect(header.find("class InMemoryCouncilStore") != std::string::npos &&
               header.find("class FakeMasterLootPort") != std::string::npos &&
               header.find("class MasterLootPort") != std::string::npos,
           "the header owns the port seam and both test adapters");
    Expect(header.find("azerothcore") == std::string::npos &&
               header.find("Player.h") == std::string::npos &&
               header.find("ObjectAccessor") == std::string::npos,
           "the header includes no core header and names no core type");
}
}

int main()
{
    TestTimeoutPolls();
    TestFallbackHandOver();
    TestDecidedDelivery();
    TestCorpseUnavailableRetry();
    TestRoomForAWonDrop();
    TestAPieceIsOwed();
    TestTheOwedPieceIsTraded();
    TestWhoMayBeHandedAnOwedPiece();
    TestThePieceAndWhoTakesIt();
    TestAdapterWiring();
    std::cout << "test_loot_council_lifecycle: ok\n";
}
