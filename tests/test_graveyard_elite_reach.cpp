/*
 * An elite camp beyond the graveyard's 60-yard threat radius still refuses the
 * graveyard (wow-overseer#3501).
 *
 * On wow-dev over the 14 days to 2026-12-20, level 60 guild members died 267
 * times in The Hinterlands to the Verdantine elites of Seradane: Boughguard
 * (entry 12477, level 62, rank 1), Oracle (12478, level 61, rank 1) and Tree
 * Warder (12479, level 60, rank 1). 206 of those deaths lay 60 to 160 yards
 * from graveyard 1453 ("The Hinterlands, Seradane", 582, -3828), and 202 took
 * the spirit healer. The ghost recovery chose the healer there because the
 * graveyard read safe: GraveyardRefusal listed hostiles within 60 yards and
 * the nearest Verdantine spawn stands 97 yards away (world database, read
 * 2026-12-20). Revived there, the member was held through its sickness and
 * then walked by new rpg straight back into the camp, every 12 to 17 minutes.
 *
 * So an ELITE (rank 1 or 2) counts out to the whole list the caller reads,
 * while an ordinary hostile still counts only within `nearYards`. A caller
 * that leaves `nearYards` at 0 keeps the old answer: every hostile it lists
 * counts by level alone.
 *
 * Compiled against src/overseer_decisions.cpp; the last block reads
 * src/mod_overseer.cpp to hold the graveyard caller to the wider list.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::JudgePlaceDanger;
using OverseerDecisions::PlaceDanger;
using OverseerDecisions::PlaceDangerFacts;
using OverseerDecisions::PlaceDangerReason;
using OverseerDecisions::PlaceHostile;

namespace
{

int failures = 0;

char const* Word(PlaceDangerReason r)
{
    switch (r)
    {
        case PlaceDangerReason::Safe: return "safe";
        case PlaceDangerReason::Hostiles: return "hostiles";
        case PlaceDangerReason::RepeatDeaths: return "repeat deaths";
    }
    return "?";
}

void ExpectReason(char const* what, PlaceDanger const& got, PlaceDangerReason want)
{
    if (got.reason == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, Word(got.reason), Word(want));
    ++failures;
}

void ExpectNumber(char const* what, unsigned long got, unsigned long want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %lu, wanted %lu\n", what, got, want);
    ++failures;
}

PlaceHostile Hostile(uint32_t level, uint32_t entry, uint32_t rank, float yards)
{
    PlaceHostile h;
    h.level = level;
    h.entry = entry;
    h.rank = rank;
    h.yards = yards;
    return h;
}

// The graveyard caller as GraveyardRefusal fills it: a level 60 member, the
// five-level gap below it, no killer known, ordinary hostiles within 60 yards.
PlaceDangerFacts GraveyardFacts()
{
    PlaceDangerFacts facts;
    facts.memberLevel = 60;
    facts.threatLevelGap = 5;
    facts.nearYards = 60.0f;
    return facts;
}

std::string ReadFile(char const* path)
{
    std::ifstream in(path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool Has(std::string const& text, char const* needle)
{
    return text.find(needle) != std::string::npos;
}

}  // namespace

int main()
{
    // 1. SERADANE: three Verdantine elites 97 to 118 yards out, and a Jade
    //    Ooze (entry 2656, level 48, rank 0) at 105 yards, the spawns nearest
    //    graveyard 1453. The elites refuse it; the ooze does not count.
    {
        PlaceDangerFacts facts = GraveyardFacts();
        facts.hostiles.push_back(Hostile(62, 12477, 1, 97.0f));
        facts.hostiles.push_back(Hostile(61, 12478, 1, 99.0f));
        facts.hostiles.push_back(Hostile(48, 2656, 0, 105.0f));
        facts.hostiles.push_back(Hostile(60, 12479, 1, 118.0f));
        PlaceDanger const got = JudgePlaceDanger(facts);
        ExpectReason("Seradane: elites 97 to 118 yards out refuse the graveyard", got,
                     PlaceDangerReason::Hostiles);
        ExpectNumber("Seradane: the three elites count", got.threats, 3);
        ExpectNumber("Seradane: the strongest is the level 62 Boughguard", got.strongest, 62);
        ExpectNumber("Seradane: the Boughguard is listed first", got.strongestAt, 0);
    }

    // 2. A RARE ELITE (rank 2) at 100 yards counts like an elite.
    {
        PlaceDangerFacts facts = GraveyardFacts();
        facts.hostiles.push_back(Hostile(61, 1, 2, 100.0f));
        ExpectReason("a rare elite 100 yards out refuses the graveyard", JudgePlaceDanger(facts),
                     PlaceDangerReason::Hostiles);
    }

    // 3. AN ORDINARY HOSTILE beyond 60 yards does not count, however strong,
    //    so the wider list refuses no graveyard the 60-yard test passed for
    //    ordinary spawns. A rare (rank 4) is an ordinary creature.
    {
        PlaceDangerFacts facts = GraveyardFacts();
        facts.hostiles.push_back(Hostile(62, 1, 0, 97.0f));
        facts.hostiles.push_back(Hostile(63, 2, 4, 80.0f));
        ExpectReason("ordinary hostiles beyond 60 yards leave the graveyard safe",
                     JudgePlaceDanger(facts), PlaceDangerReason::Safe);
    }

    // 4. AN ORDINARY HOSTILE within 60 yards still counts, as before.
    {
        PlaceDangerFacts facts = GraveyardFacts();
        facts.hostiles.push_back(Hostile(60, 1, 0, 59.0f));
        ExpectReason("an ordinary level 60 hostile at 59 yards refuses the graveyard",
                     JudgePlaceDanger(facts), PlaceDangerReason::Hostiles);
    }

    // 5. AN ELITE WELL BELOW THE MEMBER is no threat at any distance: a level
    //    54 elite is six levels under a level 60 member, outside the gap of 5.
    {
        PlaceDangerFacts facts = GraveyardFacts();
        facts.hostiles.push_back(Hostile(54, 1, 1, 90.0f));
        ExpectReason("a level 54 elite leaves a level 60 member's graveyard safe",
                     JudgePlaceDanger(facts), PlaceDangerReason::Safe);
    }

    // 6. A CALLER THAT SETS NO nearYards keeps the old answer: the corpse test
    //    hands live creatures with no distance, and each counts by level.
    {
        PlaceDangerFacts facts;
        facts.memberLevel = 60;
        PlaceHostile h;
        h.level = 61;
        h.entry = 1;
        facts.hostiles.push_back(h);
        ExpectReason("no nearYards: an ordinary hostile counts as before",
                     JudgePlaceDanger(facts), PlaceDangerReason::Hostiles);
    }

    // 7. THE GRAVEYARD CALLER reads elites out to 120 yards and ordinary
    //    hostiles to 60, and the spawn list carries rank and distance.
    {
        std::string const src = ReadFile("src/mod_overseer.cpp");
        ExpectNumber("adapter source was read", src.empty() ? 0 : 1, 1);
        ExpectNumber("GRAVEYARD_ELITE_RADIUS is 120 yards",
                     Has(src, "constexpr float GRAVEYARD_ELITE_RADIUS = 120.0f;") ? 1 : 0, 1);
        ExpectNumber("GraveyardRefusal lists hostiles out to the elite radius",
                     Has(src, "HostileSpawnListNear(bot, g.Map, g.x, g.y, GRAVEYARD_ELITE_RADIUS,") ? 1 : 0, 1);
        ExpectNumber("GraveyardRefusal counts ordinary hostiles within the threat radius",
                     Has(src, "facts.nearYards = GRAVEYARD_THREAT_RADIUS;") ? 1 : 0, 1);
        ExpectNumber("HostileSpawnListNear records each spawn's rank and distance",
                     Has(src, "hostile.rank = tmpl->rank;") && Has(src, "hostile.yards = std::sqrt(d2);") ? 1 : 0, 1);
    }

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("graveyard elite reach: all passed\n");
    return 0;
}
