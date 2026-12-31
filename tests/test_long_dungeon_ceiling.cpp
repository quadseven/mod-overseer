/*
 * A long dungeon gets a ceiling that scales with its bosses, and a boss still
 * being fought when the ceiling hits gets a bounded extension (wow-overseer#835).
 *
 * The defect: GUILD_RUN_CEILING_SECONDS (7200 s) was flat for a row that ends
 * its dungeon. Blackfathom Deeps (map 48, seven bosses at about 30 minutes a
 * boss) ended `timed out` six times with no clear, the last at 7230 s with four
 * of seven down. Other dungeons keep 7200 s.
 *
 * Compiles against the pure decision file.
 */

#include "overseer_decisions.h"

#include <cstdio>

using namespace OverseerDecisions;

namespace
{
int failures = 0;

void Check(char const* what, bool ok)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failures;
}

GuildRunPoll Inside()
{
    GuildRunPoll poll;
    poll.groupSize = 5;
    poll.inside = 5;
    poll.aliveInside = 5;
    return poll;
}

void ABlackfathomRunGetsTimeForSevenBosses()
{
    Check("Blackfathom, seven bosses, gets at least 14400 s",
          GuildRunCeilingForMap(48, true, 7) >= 14400);
    Check("exactly seven half hours and a margin",
          GuildRunCeilingForMap(48, true, 7) ==
              7 * 30 * 60 + GUILD_RUN_CEILING_MARGIN_SECONDS);

    GuildRunPoll p = Inside();
    p.bossesTotal = 7;
    p.bossesDone = 4;
    p.ceilingSeconds = GuildRunCeilingForMap(48, true, 7);
    p.secondsInside = 7230;
    Check("run 560 at 7230 s with four bosses is still running",
          GuildRunNext(p) == GuildRunVerdict::Running);
    p.secondsInside = p.ceilingSeconds;
    Check("and is timed out at the scaled ceiling",
          GuildRunNext(p) == GuildRunVerdict::TimedOut);
}

// Scholomance, thirteen bosses (wow-overseer#3972). Over thirty days a clear
// took 151 minutes on average, 51 of 59 took more than the 120 of the base
// ceiling, and 102 of 279 runs were ended by the clock. After the second boss
// comes the chamber of Marduk and Vectus, whose students alone took 20 to 40
// minutes to clear: longer than the 30 minutes since a kill that the progress
// window forgives.
void AScholomanceRunGetsTimeForTheStudentsChamber()
{
    Check("Scholomance, thirteen bosses, gets 11160 s",
          GuildRunCeilingForMap(289, true, 13) == 11160);

    GuildRunPoll p = Inside();
    p.bossesTotal = 13;
    p.bossesDone = 2;
    p.bossKilled = true;
    p.secondsSinceKill = 32 * 60;
    p.ceilingSeconds = GuildRunCeilingForMap(289, true, 13);
    p.secondsInside = 7200;
    Check("two bosses down at 7200 s, the last 32 minutes ago, is still running",
          GuildRunNext(p) == GuildRunVerdict::Running);
    p.secondsInside = 11159;
    Check("and still at 11159 s", GuildRunNext(p) == GuildRunVerdict::Running);
    p.secondsInside = 11160;
    Check("and is timed out at 11160 s", GuildRunNext(p) == GuildRunVerdict::TimedOut);

    p.wipeLimit = 5;
    p.wipesSinceKill = 5;
    p.secondsInside = 7200;
    Check("the wipe limit still ends it before the ceiling",
          GuildRunNext(p) == GuildRunVerdict::Wiped);
}

void EveryOtherDungeonKeepsItsCeiling()
{
    Check("Deadmines keeps 7200 s", GuildRunCeilingForMap(36, true, 6) == GUILD_RUN_CEILING_SECONDS);
    Check("Wailing Caverns keeps 7200 s",
          GuildRunCeilingForMap(43, true, 7) == GUILD_RUN_CEILING_SECONDS);
    Check("a map with no bosses read keeps 7200 s",
          GuildRunCeilingForMap(48, true, 0) == GUILD_RUN_CEILING_SECONDS);
    Check("Scholomance with no bosses read keeps 7200 s",
          GuildRunCeilingForMap(289, true, 0) == GUILD_RUN_CEILING_SECONDS);
    Check("Stratholme, thirteen bosses, keeps 7200 s",
          GuildRunCeilingForMap(329, true, 13) == GUILD_RUN_CEILING_SECONDS);
    Check("a wing row keeps the per-boss rule",
          GuildRunCeilingForMap(230, false, 15) == GuildRunCeilingSeconds(false, 15));
}

void ABossInCombatBuysOneBoundedExtension()
{
    GuildRunPoll p = Inside();
    p.ceilingSeconds = GUILD_RUN_CEILING_SECONDS;
    p.secondsInside = GUILD_RUN_CEILING_SECONDS + 1;
    Check("past the ceiling with no boss in combat is timed out",
          GuildRunNext(p) == GuildRunVerdict::TimedOut);
    p.bossInCombat = true;
    Check("past the ceiling with a boss in combat is still running",
          GuildRunNext(p) == GuildRunVerdict::Running);
    p.secondsInside = GUILD_RUN_CEILING_SECONDS + GUILD_RUN_BOSS_EXTENSION_SECONDS - 1;
    Check("up to the end of the extension", GuildRunNext(p) == GuildRunVerdict::Running);
    p.secondsInside = GUILD_RUN_CEILING_SECONDS + GUILD_RUN_BOSS_EXTENSION_SECONDS;
    Check("the extension is bounded to 600 s", GUILD_RUN_BOSS_EXTENSION_SECONDS == 600);
    Check("and ends the run whatever is in combat", GuildRunNext(p) == GuildRunVerdict::TimedOut);
}
}  // namespace

int main()
{
    ABlackfathomRunGetsTimeForSevenBosses();
    AScholomanceRunGetsTimeForTheStudentsChamber();
    EveryOtherDungeonKeepsItsCeiling();
    ABossInCombatBuysOneBoundedExtension();
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
