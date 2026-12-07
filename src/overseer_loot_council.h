#ifndef OVERSEER_LOOT_COUNCIL_H
#define OVERSEER_LOOT_COUNCIL_H

#include "overseer_decisions.h"

#include <algorithm>
#include <ctime>
#include <string>
#include <vector>

namespace OverseerLootCouncil
{
class CouncilStore
{
public:
    virtual ~CouncilStore() = default;
    // Set the heuristic verdict atomically only while the row is still open.
    virtual void TryDecideWithHeuristic(std::string const& key) = 0;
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

enum class GiveResult
{
    Given,
    DropGone,
    Refused,
};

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
}

#endif
