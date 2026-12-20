#ifndef OVERSEER_LOOT_COUNCIL_H
#define OVERSEER_LOOT_COUNCIL_H

#include "overseer_decisions.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <map>
#include <set>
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
    // Take custody of an actual slot while the corpse is still present.
    virtual bool Reserve(DropRef const& drop, CorpseSight const& sight) = 0;
    virtual bool Reserved(DropRef const& drop) const = 0;
    // The master-loot give for one named member, reached through the raid
    // member the sight named. `why` carries the item guid on Given and the
    // refusal's reason otherwise.
    virtual GiveResult TryGive(DropRef const& drop, std::string const& reacher,
                               std::string const& name, std::string& why) = 0;
};

// A MasterLootPort for tests: one scripted sight for every corpse and one
// scripted give per name, recording every name it was asked to try.
class FakeMasterLootPort final : public MasterLootPort
{
public:
    CorpseSight sight;
    std::map<std::string, std::pair<GiveResult, std::string>> gives;
    std::vector<std::string> tried;

    std::set<std::string> reservedKeys;
    bool Reserve(DropRef const& drop, CorpseSight const&) override
    {
        return reservedKeys.insert(drop.key).second;
    }
    bool Reserved(DropRef const& drop) const override { return reservedKeys.count(drop.key) != 0; }

    CorpseSight SeeCorpse(DropRef const&) override { return sight; }

    GiveResult TryGive(DropRef const& drop, std::string const&, std::string const& name,
                       std::string& why) override
    {
        tried.push_back(name);
        auto const answer = gives.find(name);
        if (answer == gives.end())
        {
            why = "unexpected target";
            return GiveResult::Refused;
        }
        if (answer->second.first == GiveResult::Given)
            reservedKeys.erase(drop.key);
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
};

// Reserve a real slot while the master is away. A held item can be
// delivered when the master returns or the reach window ends, even if
// the corpse has decayed. Without a reservation expiry is still final.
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
        bool const held = port.Reserved(ref) ||
                          (sight.reachable && !sight.masterAtCorpse && port.Reserve(ref, sight));
        bool const expired = OverseerDecisions::LootCouncilCorpseLost(
            static_cast<long>(now - drop.openedAt));
        if (!sight.reachable && !expired)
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
        if (!sight.reachable && !held)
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
        if (sight.reachable && !sight.masterAtCorpse && !(held && expired))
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

        HandOver const hand = HandOverDrop(
            drop.recipient, drop.ranked, sight.master,
            [&](std::string const& name, std::string& why)
            { return port.TryGive(ref, sight.reacher, name, why); });
        std::uint64_t const itemGuid =
            std::strtoull(hand.itemGuid.c_str(), nullptr, 10);

        if (hand.given.empty())
        {
            if (held)
            {
                // Full bags or absent raiders do not destroy a reserved item.
                ++it;
                continue;
            }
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
            if (held)
                outcome = "reserved before corpse decay, delivered to " + hand.given;
            OverseerDecisions::FitItemStoryColumn(outcome);
            store.MarkGiven(it->first, hand.given, itemGuid, outcome);
            DropOutcome out{DropOutcome::Kind::Given, it->first, hand.given, itemGuid,
                            outcome, sight.corpse, drop.itemId, drop.source,
                            drop.decidedBy, drop.reason};
            sink(out);
        }
        it = drops.erase(it);
    }
}
}

#endif
