/*
 * A town of the walker's own side is not the other side's ground because a few
 * of the other side's people stand in it (#1962).
 *
 * Every spawn below is the dev realm's world data around the class trainers of
 * Stonard, read on 2026-12-22: the level of each fightable spawn within 60 yards
 * of the trainer. The Alliance has only Nethergarde Miners there, level 48. The
 * Horde has Stonard Grunts (65), a Stonard Orc (50) and Zun'dartha (60); its
 * townspeople are immune to NPCs and defend nobody. What each case must answer
 * is the ticket's: a Horde member is walked there, an Alliance member is not, and
 * a camp with no guards of the walker's own is still refused. The near straight
 * line asks that same rule, so miners standing in the town do not close the way.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else, plus a read of
 * the module source for the wiring.
 */

#include "overseer_decisions.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace OverseerDecisions;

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

// Lorrin Foxfire on the walker's map, 5,000 yards off, the only destination.
MailboxChoice OneDestination(bool otherSides)
{
    return ChooseNearestMailbox({{5000.f, 0.f, 0.f, otherSides}}, 0.f, 0.f, 0.f, 20000.f);
}

void AHordeMemberIsWalkedToStonard()
{
    // Six miners by Lorrin Foxfire, three grunts and the orc.
    bool const lorrin = DestinationIsTheOtherSides(6, 48, {65, 65, 65, 50});
    Check("Lorrin Foxfire is in a Horde town", !lorrin);
    Check("...and is chosen", OneDestination(lorrin).index == 0);
    Check("Malosh", !DestinationIsTheOtherSides(9, 48, {65, 50, 60}));
    Check("Haromm", !DestinationIsTheOtherSides(8, 48, {65, 65, 50}));
    Check("Ogromm", !DestinationIsTheOtherSides(1, 48, {65, 60}));
    Check("Kartosh", !DestinationIsTheOtherSides(4, 48, {65, 65, 65, 50}));
}

void AnAllianceMemberIsNot()
{
    // The other way round: the miners are its own, the grunts are the others.
    bool const lorrin = DestinationIsTheOtherSides(4, 65, {48, 48, 48, 48, 48, 48});
    Check("Stonard is the other side's for the Alliance", lorrin);
    MailboxChoice const choice = OneDestination(lorrin);
    Check("...and is refused by name",
          choice.index < 0 && std::string(choice.error) == MailWalkRefusal::OtherSidesGround);
}

void ACampIsStillTheOtherSides()
{
    Check("a camp with nobody of the walker's own", DestinationIsTheOtherSides(1, 48, {}));
    Check("one strong passer-by is no town", DestinationIsTheOtherSides(6, 48, {65}));
    Check("two fighters nine levels over do not hold it",
          DestinationIsTheOtherSides(6, 48, {57, 57}));
    Check("two of ten levels over do", !DestinationIsTheOtherSides(6, 48, {58, 58}));
    Check("nobody of the other side, nothing to refuse", !DestinationIsTheOtherSides(0, 0, {}));
}

void ACivilianClosesNoGround()
{
    // The other side's flight master in a neutral town, and a guard of theirs.
    DangerSpawn flightMaster;
    flightMaster.canBeFought = true;
    flightMaster.level = 65;
    flightMaster.civilian = true;
    Check("a civilian starts no fight", !SpawnCanAggro(flightMaster));
    DangerSpawn guard = flightMaster;
    guard.civilian = false;
    Check("a guard does", SpawnCanAggro(guard));
}

std::string Between(std::string const& text, char const* start, char const* end)
{
    std::size_t const a = text.find(start);
    if (a == std::string::npos)
        return "";
    std::size_t const b = text.find(end, a);
    return b == std::string::npos ? "" : text.substr(a, b - a);
}

void TheAdapterIsWired()
{
    std::ifstream in("src/mod_overseer.cpp", std::ios::binary);
    std::ostringstream all;
    all << in.rdbuf();
    std::string const src = all.str();
    Check("mod_overseer.cpp was read", !src.empty());

    std::string const sweep = Between(src, "static void HostileSpawnsNearEach(", "\n}\n");
    Check("the sweep reads the civilian mark",
          sweep.find("answers.civilian = (tmpl->flags_extra & CREATURE_FLAG_EXTRA_CIVILIAN)") !=
              std::string::npos);
    std::size_t const asks = sweep.find("if (!OverseerDecisions::SpawnCanAggro(answers))");
    Check("...and leaves such a spawn out before it counts one",
          asks != std::string::npos && asks < sweep.find("++threat.count;"));

    std::string const mark = Between(src, "static void OtherSidesDestinations(", "\n}\n");
    Check("the destination sweep asks the rule with the walker's own fighters",
          mark.find("OwnSidesFightersNearEach(") != std::string::npos &&
              mark.find("OverseerDecisions::DestinationIsTheOtherSides(") != std::string::npos);

    std::string const walk =
        Between(src, "    char const* DoWalk(Player* who", "Spawn const& chosen = spawns[");
    Check("the errand walk marks its destinations by it",
          walk.find("OtherSidesDestinations(who, ev.mapId, spots,") != std::string::npos);
    Check("a walk with nowhere to go names who closed the nearest",
          walk.find("SayWhoHoldsTheNearest(who, id, noun, spots, threats);") !=
              std::string::npos);
    std::string const say = Between(src, "static void SayWhoHoldsTheNearest(", "\n}\n");
    Check("...by the spawn's name and level",
          say.find("threat.name, threat.level);") != std::string::npos);

    // The destination already accepts Stonard for a Horde walker. The near
    // straight line used to refuse it on the first other-side spawn, which is
    // Nethergarde Miners, level 48, standing in that town.
    std::string const line =
        Between(src, "A FAR WALK DOES NOT GO WHERE THE LINE GOES", "ev.timeoutMs");
    Check("the near line was found", !line.empty());
    Check("the near line asks the own-town rule",
          line.find("OtherSidesDestinations(") != std::string::npos);
    Check("the near line does not use the raw other-side sweep",
          line.find("HostileSpawnsNearEach(") == std::string::npos);
}

}  // namespace

int main()
{
    AHordeMemberIsWalkedToStonard();
    AnAllianceMemberIsNot();
    ACampIsStillTheOtherSides();
    ACivilianClosesNoGround();
    TheAdapterIsWired();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("ok\n");
    return EXIT_SUCCESS;
}
