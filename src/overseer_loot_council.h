#ifndef OVERSEER_LOOT_COUNCIL_H
#define OVERSEER_LOOT_COUNCIL_H

#include "overseer_decisions.h"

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
}

#endif
