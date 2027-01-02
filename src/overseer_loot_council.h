#ifndef OVERSEER_LOOT_COUNCIL_H
#define OVERSEER_LOOT_COUNCIL_H

#include "overseer_decisions.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace OverseerLootCouncil
{
// The port's answer for one named member.
enum class GiveResult
{
    Given,
    DropGone,
    Refused,
};

// The refusal that room in the recipient's bags would undo.
inline constexpr char const* RECIPIENT_BAGS_FULL = "the recipient's bags are full";

// ------------------------------------------------ room for a won drop --
//
// A winner with full bags hands one plain piece to a raider beside it and then
// takes the drop, as a player does at a corpse. Nothing is destroyed: the piece
// changes hands through the core's own trade window. Most raid drops bind to
// whoever takes them, so a drop that goes to the next in line is lost to the one
// it was decided for.

// One carried stack of the winner, as the adapter read it.
struct CarriedPiece
{
    std::uint32_t itemClass{0};
    std::uint32_t subClass{0};
    std::uint32_t quality{0};
    std::uint32_t sellPrice{0};
    std::uint32_t count{0};
    std::uint32_t toolCategory{0};  // the core's TotemCategory: a tool of a trade
    bool tradeable{false};  // not bound, and the core lets it be traded
    bool reserved{false};   // kept for its holder, or tied to a quest
};

// One raider who could take the piece.
struct RoomHolder
{
    std::string name;
    unsigned freeSlots{0};
    float yards{0.0f};
    bool alive{false};
};

// The core trades within 11.11 yards; a step is kept in hand.
inline constexpr float ROOM_TRADE_YARDS = 10.0f;
// The helper keeps a slot of its own.
inline constexpr unsigned ROOM_HELPER_FREE_SLOTS = 2;

// A piece the winner can do without until the raid is over: plain or uncommon,
// with a price a vendor pays, and nothing it drinks, casts with, shoots or needs
// for a quest, a lock or a trade. A piece without a price is often worth more than it says.
inline bool MayChangeHands(CarriedPiece const& piece)
{
    if (!piece.tradeable || piece.reserved || piece.count == 0 || piece.sellPrice == 0 ||
        piece.quality > 2 || piece.toolCategory != 0)
        return false;
    switch (piece.itemClass)
    {
        case 0:   // consumable
        case 5:   // reagent
        case 6:   // projectile
        case 12:  // quest
        case 13:  // key
            return false;
        case 2:   // weapon: the trade tools (14) and the fishing poles (20) stay
            return piece.subClass != 14 && piece.subClass != 20;
        case 7:   // trade goods: all but the jeweler's kit (11) may go
            return piece.subClass != 11;
        case 15:  // miscellaneous: its first subclass is the reagents
            return piece.subClass != 1;
        default:
            return true;
    }
}

// The index of the piece to hand over, or -1: lowest quality first, then the
// stack a vendor pays least for, then the first one carried.
inline int PieceToHandOver(std::vector<CarriedPiece> const& pieces)
{
    int best = -1;
    auto const worth = [](CarriedPiece const& piece)
    { return std::make_pair(piece.quality, std::uint64_t(piece.sellPrice) * piece.count); };
    for (std::size_t i = 0; i < pieces.size(); ++i)
        if (MayChangeHands(pieces[i]) &&
            (best < 0 || worth(pieces[i]) < worth(pieces[static_cast<std::size_t>(best)])))
            best = static_cast<int>(i);
    return best;
}

// The index of the raider who takes it, or -1: the one with the most room.
inline int WhoTakesThePiece(std::vector<RoomHolder> const& raiders)
{
    int best = -1;
    for (std::size_t i = 0; i < raiders.size(); ++i)
    {
        RoomHolder const& one = raiders[i];
        if (!one.alive || one.yards > ROOM_TRADE_YARDS || one.freeSlots < ROOM_HELPER_FREE_SLOTS)
            continue;
        if (best < 0 || one.freeSlots > raiders[static_cast<std::size_t>(best)].freeSlots)
            best = static_cast<int>(i);
    }
    return best;
}

// Where a council row can end up. The lifecycle only ever moves a row
// forward, and the store's SQL keeps the guards: a heuristic verdict only on
// an open row, a lapse only on an open or decided one.
enum class RowStatus
{
    Open,
    Decided,
    Given,
    Failed,
    Lapsed,
};

// One decided row as the site wrote it.
struct DecidedVerdict
{
    std::string recipient;
    std::string reason;
    std::string decidedBy;
    std::string itemName;
};

// The SQL seam. Production is `SqlCouncilStore` in src/mod_overseer.cpp;
// tests use the in-memory adapter below.
class CouncilStore
{
public:
    virtual ~CouncilStore() = default;
    // The verdicts already written for these keys, by key.
    virtual std::map<std::string, DecidedVerdict> ReadDecided(
        std::vector<std::string> const& keys) = 0;
    // Set the heuristic verdict atomically only while the row is still open.
    virtual void TryDecideWithHeuristic(std::string const& key) = 0;
    virtual void MarkGiven(std::string const& key, std::string const& given,
                           std::uint64_t itemGuid, std::string const& outcome) = 0;
    virtual void MarkFailed(std::string const& key, std::string const& outcome) = 0;
    virtual void MarkLapsed(std::string const& key, std::string const& outcome) = 0;
};

// An in-memory CouncilStore for tests. It keeps the adapter's own rules, so
// a verdict that arrived from the site between two polls is never clobbered
// by the heuristic and a lapse never touches a finished row.
class InMemoryCouncilStore final : public CouncilStore
{
public:
    struct Row
    {
        RowStatus status = RowStatus::Open;
        bool byHeuristic = false;
        DecidedVerdict verdict;
    };

    // One write the lifecycle made, so a test can pin the write itself.
    struct Mark
    {
        std::string key;
        std::string given;
        std::uint64_t itemGuid{0};
        std::string outcome;
    };

    std::map<std::string, Row> rows;
    std::vector<std::string> attempts;
    std::vector<Mark> givens;
    std::vector<Mark> failures;
    std::vector<Mark> lapses;

    std::map<std::string, DecidedVerdict> ReadDecided(
        std::vector<std::string> const& keys) override
    {
        std::map<std::string, DecidedVerdict> out;
        for (std::string const& key : keys)
        {
            auto const row = rows.find(key);
            if (row != rows.end() && row->second.status == RowStatus::Decided)
                out[key] = row->second.verdict;
        }
        return out;
    }

    void TryDecideWithHeuristic(std::string const& key) override
    {
        attempts.push_back(key);
        auto row = rows.find(key);
        if (row != rows.end() && row->second.status == RowStatus::Open)
        {
            row->second.status = RowStatus::Decided;
            row->second.byHeuristic = true;
            row->second.verdict.decidedBy = "heuristic";
        }
    }

    void MarkGiven(std::string const& key, std::string const& given,
                   std::uint64_t itemGuid, std::string const& outcome) override
    {
        rows[key].status = RowStatus::Given;
        rows[key].verdict.recipient = given;
        rows[key].verdict.reason = outcome;
        givens.push_back(Mark{key, given, itemGuid, outcome});
    }

    void MarkFailed(std::string const& key, std::string const& outcome) override
    {
        rows[key].status = RowStatus::Failed;
        rows[key].verdict.reason = outcome;
        failures.push_back(Mark{key, std::string(), 0, outcome});
    }

    void MarkLapsed(std::string const& key, std::string const& outcome) override
    {
        // The SQL only lapses a row still open or decided.
        auto row = rows.find(key);
        if (row != rows.end() &&
            (row->second.status == RowStatus::Open || row->second.status == RowStatus::Decided))
        {
            row->second.status = RowStatus::Lapsed;
            row->second.verdict.reason = outcome;
            lapses.push_back(Mark{key, std::string(), 0, outcome});
        }
    }
};

// ------------------------------------------------ a piece that is owed --
//
// When the winner had no room and could make none, the drop goes to somebody
// else. The core lets a won bound piece pass, within two hours, to a player who
// was allowed the drop. So the piece is remembered, and its holder trades it to
// the winner once the two stand together.

// The core counts two hours of the holder's play. This is two hours on the wall,
// so a piece is let go at the same time, or earlier when its holder was offline
// for a while; it is never asked for after the core's own time.
inline constexpr long OWED_SECONDS = 2 * 60 * 60;
// How often one owed piece is looked at.
inline constexpr long OWED_ASK_SECONDS = 30;

struct OwedPiece
{
    std::uint64_t itemGuid{0};
    std::uint32_t itemId{0};
    std::string holder;
    std::string winner;
    std::time_t since{0};
    std::time_t nextAsk{0};
    std::string lastWhy{};
};

enum class OwedStep
{
    Handed,
    Wait,
    Over,  // it can never pass any more
};

// What the adapter read about the two and the piece.
struct OwedFacts
{
    bool bothHere{false};  // both in the world
    bool held{false};      // the holder still carries the piece
    bool windowOpen{false};     // not bound, or still within the core's two hours
    bool winnerAllowed{false};  // not bound, or the winner was allowed the drop
    bool worn{false};
    bool bothAlive{false};
    bool peace{false};  // neither is in a fight
    bool room{false};   // the winner can store the piece
    float yards{0.0f};
};

enum class OwedAct
{
    Wait,
    LetGo,
    MakeRoom,
    Trade,
};

inline OwedAct OwedNext(OwedFacts const& facts, std::string& why)
{
    auto const say = [&](OwedAct act, char const* reason)
    {
        why = reason;
        return act;
    };
    if (!facts.bothHere)
        return say(OwedAct::Wait, "one of the two is not in the world");
    if (!facts.held)
        return say(OwedAct::LetGo, "the holder has it no more");
    if (!facts.windowOpen)
        return say(OwedAct::LetGo, "the time to trade it is over");
    if (!facts.winnerAllowed)
        return say(OwedAct::LetGo, "the winner was not allowed this drop");
    if (facts.worn)
        return say(OwedAct::Wait, "the holder wears it");
    if (!facts.bothAlive)
        return say(OwedAct::Wait, "one of the two is dead");
    if (!facts.peace)
        return say(OwedAct::Wait, "one of the two is in a fight");
    if (facts.yards > ROOM_TRADE_YARDS)
        return say(OwedAct::Wait, "the two stand apart");
    if (!facts.room)
        return say(OwedAct::MakeRoom, "the winner's bags are still full");
    return say(OwedAct::Trade, "");
}

// A decided drop as the seams see it: the pure identifiers only, no core
// type. The production port resolves them against the world every poll.
struct DropRef
{
    std::string key;                 // the row's council_key
    std::uint64_t creature{0};       // the corpse's spawn guid
    std::uint64_t anchor{0};         // the raid member the corpse was seen from
    unsigned slot{0};                // the drop's slot on the corpse's loot
    std::uint32_t itemId{0};
    std::string recipient;
    std::vector<std::string> ranked;
    std::time_t openedAt{0};
};

// One look at a decided drop's corpse.
struct CorpseSight
{
    bool reachable{false};       // a raid member sees the corpse and its group
    std::string corpse;          // the corpse creature's name, when seen
    bool masterAtCorpse{false};  // the master looter stands at the corpse
    std::string master;          // the master looter's name, when at it
    std::string reacher;         // the raid member whose group the corpse is reached through
};

// The core seam behind the hand-over: is the corpse reachable, is the master
// looter at it, and can a named member take the drop. Production is
// `CoreMasterLootPort` in src/mod_overseer.cpp; tests use the fake below.
class MasterLootPort
{
public:
    virtual ~MasterLootPort() = default;
    virtual CorpseSight SeeCorpse(DropRef const& drop) = 0;
    // The master-loot give for one named member, reached through the raid
    // member the sight named. `why` carries the item guid on Given and the
    // refusal's reason otherwise.
    virtual GiveResult TryGive(DropRef const& drop, std::string const& reacher,
                               std::string const& name, std::string& why) = 0;
    // Free one slot in the named member's bags, and say how; "" when it could not.
    virtual std::string MakeRoom(DropRef const& drop, std::string const& reacher,
                                 std::string const& name) = 0;
    // One try to trade an owed piece to its winner; `why` says what came of it.
    virtual OwedStep HandOwed(OwedPiece const& piece, std::string& why) = 0;
};

// The second ask after a first give, when only room was missing and room was made.
inline GiveResult GiveAgainWithRoom(GiveResult first, MasterLootPort& port, DropRef const& drop,
                                    std::string const& reacher, std::string const& name,
                                    std::string& why, std::string& room)
{
    if (first != GiveResult::Refused || why != RECIPIENT_BAGS_FULL)
        return first;
    std::string const made = port.MakeRoom(drop, reacher, name);
    if (made.empty())
        return first;
    GiveResult const second = port.TryGive(drop, reacher, name, why);
    if (second == GiveResult::Given)
        room = made;
    return second;
}

// A MasterLootPort for tests: one scripted sight for every corpse and one
// scripted give per name, recording every name it was asked to try.
class FakeMasterLootPort final : public MasterLootPort
{
public:
    CorpseSight sight;
    std::map<std::string, std::pair<GiveResult, std::string>> gives;
    std::vector<std::string> tried;
    std::map<std::string, std::string> rooms;  // who can be helped, and how
    std::vector<std::string> roomAsked;
    std::pair<OwedStep, std::string> owed{OwedStep::Wait, ""};
    int owedAsked{0};

    OwedStep HandOwed(OwedPiece const&, std::string& why) override
    {
        ++owedAsked;
        why = owed.second;
        return owed.first;
    }

    std::string MakeRoom(DropRef const&, std::string const&, std::string const& name) override
    {
        roomAsked.push_back(name);
        auto const made = rooms.find(name);
        if (made == rooms.end())
            return std::string();
        gives[name] = {GiveResult::Given, "4242"};
        return made->second;
    }

    CorpseSight SeeCorpse(DropRef const&) override { return sight; }

    GiveResult TryGive(DropRef const&, std::string const&, std::string const& name,
                       std::string& why) override
    {
        tried.push_back(name);
        auto const answer = gives.find(name);
        if (answer == gives.end())
        {
            why = "unexpected target";
            return GiveResult::Refused;
        }
        why = answer->second.second;
        return answer->second.first;
    }
};

// Both maps expose openedAt and decided. The caller reads decisions before
// this pass and consumes any new heuristic verdict on the next read.
template <class Rolls, class Drops>
void LapseCouncil(std::time_t now, Rolls const& rolls, Drops const& drops, CouncilStore& store)
{
    std::vector<std::string> lapsed;
    for (auto const& [rollKey, open] : rolls)
        if (!open.decided &&
            now - open.openedAt >= OverseerDecisions::LOOT_COUNCIL_ROLL_WAIT_SECONDS)
            lapsed.push_back(OverseerDecisions::LootCouncilRollKey(rollKey));
    for (auto const& [key, drop] : drops)
        if (!drop.decided &&
            now - drop.openedAt >= OverseerDecisions::LOOT_COUNCIL_MASTER_WAIT_SECONDS)
            lapsed.push_back(key);
    for (std::string const& key : lapsed)
        store.TryDecideWithHeuristic(key);
}

struct HandOver
{
    std::string given;
    std::string itemGuid;
    std::string refusals;
};

inline std::vector<std::string> HandOverOrder(std::string const& recipient,
                                              std::vector<std::string> const& ranked,
                                              std::string const& master)
{
    std::vector<std::string> order;
    if (!recipient.empty())
        order.push_back(recipient);
    for (std::string const& name : ranked)
        if (name != recipient)
            order.push_back(name);
    if (!master.empty() && std::find(order.begin(), order.end(), master) == order.end())
        order.push_back(master);
    return order;
}

template <class Give>
HandOver TryHandOver(std::vector<std::string> const& order, Give&& give)
{
    HandOver result;
    for (std::string const& name : order)
    {
        std::string why;
        GiveResult const outcome = give(name, why);
        if (outcome == GiveResult::Given)
        {
            result.given = name;
            result.itemGuid = why;
            break;
        }
        if (outcome == GiveResult::DropGone)
            break;
        result.refusals += (result.refusals.empty() ? "" : "; ") + name + ": " + why;
    }
    return result;
}

template <class Give>
HandOver HandOverDrop(std::string const& recipient, std::vector<std::string> const& ranked,
                      std::string const& master, Give&& give)
{
    return TryHandOver(HandOverOrder(recipient, ranked, master), give);
}

// What one poll decided about one drop, for the caller's log and follow-ups.
struct DropOutcome
{
    enum class Kind
    {
        WaitCorpse,  // nobody could reach the corpse this poll
        WaitMaster,  // the master looter was not at the corpse this poll
        Given,
        CorpseGone,  // the corpse window expired with the corpse still out of reach
        Failed,      // nobody could take the drop
    };
    Kind kind;
    std::string key;
    std::string given;
    std::uint64_t itemGuid{0};
    std::string outcome;
    std::string corpse;  // the corpse creature's name, when the port saw it
    std::uint32_t itemId{0};
    std::string source;
    std::string decidedBy;
    std::string reason;
    std::string owedTo{};  // the winner, when only its full bags sent the drop elsewhere
};

// The master looter hands each decided drop over: the recipient, then the
// rest of the ranking, then the master looter himself. A drop whose corpse
// nobody can reach waits for it until the corpse is surely gone, a drop
// whose master looter is not at the corpse yet waits for him, and a drop
// nobody can take is written off. Every finished drop is marked through the
// store and erased from the map, and the sink hears once per event, in the
// same words the world adapter has always logged.
template <class Drops, class Sink>
void DeliverDecidedDrops(std::time_t now, Drops& drops, CouncilStore& store,
                         MasterLootPort& port, Sink&& sink)
{
    for (auto it = drops.begin(); it != drops.end();)
    {
        auto& drop = it->second;
        if (!drop.decided)
        {
            ++it;
            continue;
        }
        DropRef ref;
        ref.key = it->first;
        ref.creature = drop.creature;
        ref.anchor = drop.anchor;
        ref.slot = drop.slot;
        ref.itemId = drop.itemId;
        ref.recipient = drop.recipient;
        ref.ranked = drop.ranked;
        ref.openedAt = drop.openedAt;

        CorpseSight const sight = port.SeeCorpse(ref);
        if ((!sight.reachable) &&
            !OverseerDecisions::LootCouncilCorpseLost(
                static_cast<long>(now - drop.openedAt)))
        {
            if (!drop.corpseAwaySaid)
            {
                drop.corpseAwaySaid = true;
                DropOutcome out{DropOutcome::Kind::WaitCorpse, it->first};
                out.corpse = sight.corpse;
                sink(out);
            }
            ++it;
            continue;
        }
        if (!sight.reachable)
        {
            std::string const outcome =
                "the corpse was gone before the master looter handed it over";
            store.MarkFailed(it->first, outcome);
            DropOutcome out{DropOutcome::Kind::CorpseGone, it->first};
            out.outcome = outcome;
            sink(out);
            it = drops.erase(it);
            continue;
        }
        if (!sight.masterAtCorpse)
        {
            if (!drop.masterAwaySaid)
            {
                drop.masterAwaySaid = true;
                DropOutcome out{DropOutcome::Kind::WaitMaster, it->first};
                out.corpse = sight.corpse;
                sink(out);
            }
            ++it;
            continue;
        }

        std::string room;
        bool winnerFull = false;
        HandOver const hand = HandOverDrop(
            drop.recipient, drop.ranked, sight.master,
            [&](std::string const& name, std::string& why)
            {
                GiveResult const first = port.TryGive(ref, sight.reacher, name, why);
                GiveResult const last =
                    GiveAgainWithRoom(first, port, ref, sight.reacher, name, why, room);
                if (name == drop.recipient)
                    winnerFull = last == GiveResult::Refused && why == RECIPIENT_BAGS_FULL;
                return last;
            });
        std::uint64_t const itemGuid =
            std::strtoull(hand.itemGuid.c_str(), nullptr, 10);

        if (hand.given.empty())
        {
            std::string outcome = hand.refusals.empty() ? "the drop was already gone"
                                                        : hand.refusals;
            OverseerDecisions::FitItemStoryColumn(outcome);
            store.MarkFailed(it->first, outcome);
            DropOutcome out{DropOutcome::Kind::Failed, it->first};
            out.outcome = outcome;
            out.itemId = drop.itemId;
            sink(out);
        }
        else
        {
            std::string outcome = hand.given == drop.recipient
                                      ? std::string("handed over by the master looter")
                                      : (drop.recipient.empty()
                                             ? "nobody it upgrades; the master looter holds it"
                                             : "handed to " + hand.given + " instead - " +
                                                   hand.refusals);
            if (!room.empty())
                outcome += " (" + room + ")";
            OverseerDecisions::FitItemStoryColumn(outcome);
            store.MarkGiven(it->first, hand.given, itemGuid, outcome);
            DropOutcome out{DropOutcome::Kind::Given, it->first, hand.given, itemGuid,
                            outcome, sight.corpse, drop.itemId, drop.source,
                            drop.decidedBy, drop.reason};
            if (winnerFull)
                out.owedTo = drop.recipient;
            sink(out);
        }
        it = drops.erase(it);
    }
}

// Ask for each owed piece now and then, until it is traded, can never pass any
// more, or the two hours are over. The sink hears once per piece, at its end.
template <class Sink>
void DriveOwedPieces(std::time_t now, std::vector<OwedPiece>& owed, MasterLootPort& port,
                     Sink&& sink)
{
    for (auto it = owed.begin(); it != owed.end();)
    {
        OwedStep step = OwedStep::Wait;
        if (now - it->since >= OWED_SECONDS)
            step = OwedStep::Over;
        else if (now >= it->nextAsk)
        {
            it->nextAsk = now + OWED_ASK_SECONDS;
            step = port.HandOwed(*it, it->lastWhy);
        }
        if (step == OwedStep::Wait)
        {
            ++it;
            continue;
        }
        sink(*it, step, it->lastWhy);
        it = owed.erase(it);
    }
}
}

#endif
