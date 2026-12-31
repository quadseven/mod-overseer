/*
 * A guild finder run makes its tank its own master, so that the others follow
 * it and the dungeon module takes its command. When the run's group is gone the
 * run takes that back.
 *
 * Nobody else would: PlayerbotAI::UpdateAIGroupMaster frees only a random bot,
 * and a bot that is its own master does not count as one
 * (RandomPlayerbotMgr::IsRandomBot asks IsSelfBot first). Left so, it keeps the
 * thinking pace of a character a person plays and gets no roaming back.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::GuildRunTankFacts;
using OverseerDecisions::GuildRunTankGoesFree;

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

std::string Read(char const* path)
{
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::string Between(std::string const& source, std::string const& start, std::string const& end)
{
    std::string::size_type const first = source.find(start);
    if (first == std::string::npos)
        return {};
    std::string::size_type const last = source.find(end, first + start.size());
    return last == std::string::npos ? std::string() : source.substr(first, last - first);
}

void WhoGoesFree()
{
    GuildRunTankFacts tank;
    tank.ownMaster = true;
    Check("a guild tank that is still its own master goes free", GuildRunTankGoesFree(tank));

    GuildRunTankFacts other = tank;
    other.ownMaster = false;
    Check("one with another master, or none, is left alone", !GuildRunTankGoesFree(other));

    other = tank;
    other.familyCharacter = true;
    Check("a family's own character is its family's matter", !GuildRunTankGoesFree(other));

    other = tank;
    other.playedByAPerson = true;
    Check("one a person plays stays its own master", !GuildRunTankGoesFree(other));

    other = tank;
    other.inGroup = true;
    Check("one that is in a group again is that group's matter", !GuildRunTankGoesFree(other));
}

void TheRunsEndAsksIt()
{
    std::string const source = Read("src/mod_overseer.cpp");
    std::string const end =
        Between(source, "group->Disband();\n        }\n        FreeGuildRunTank(run.tank, run.id);",
                "return false;");
    Check("the tank is freed after the group is gone and before the row ends",
          end.find("WriteGuildRunRow(run.id") != std::string::npos);

    std::string const freed =
        Between(source, "static void FreeGuildRunTank(", "// ONE POLL OF EVERY GUILD RUN");
    std::string::size_type const asked = freed.find("GuildRunTankGoesFree(facts)");
    std::string::size_type const master = freed.find("ai->SetMaster(nullptr);");
    std::string::size_type const values = freed.find("ai->Reset(true);");
    std::string::size_type const strategies = freed.find("ai->ResetStrategies();");
    Check("the facts are asked first", asked != std::string::npos && asked < master);
    Check("the master goes before the rebuild, which gives roaming to a random bot only",
          master != std::string::npos && master < values && values < strategies &&
              strategies != std::string::npos);
    Check("its master is read, not assumed",
          freed.find("facts.ownMaster = ai->GetMaster() == tank;") != std::string::npos);
}

// A finish, a wipe, a timeout and a group that broke up all leave by one door.
void EveryEndAsksIt()
{
    std::string const source = Read("src/mod_overseer.cpp");
    std::string const drive =
        Between(source, "    bool DriveGuildRun(GuildRun& run, std::time_t now)", "\n    }\n");
    std::string::size_type const over = drive.find("return false;");
    std::string::size_type const freed =
        drive.find("\n        FreeGuildRunTank(run.tank, run.id);");
    Check("a run ends at one place only, whatever ended it",
          over != std::string::npos && drive.find("return false;", over + 1) == std::string::npos);
    Check("and there the tank is freed, also when the group was gone before",
          freed != std::string::npos && freed < over);

    std::string const start =
        Between(source, "// THE TANK LEADS AND IS ITS OWN MASTER (see", "GuildRun run;");
    Check("a group the finder does not take frees it too",
          start.find("group->Disband();\n            FreeGuildRunTank(tankName, id);") !=
              std::string::npos);
    std::string::size_type const made = start.find("tankAI->SetMaster(tank);");
    Check("the next run makes it its own master again, before it queues",
          made != std::string::npos && made < start.find("sLFGMgr->JoinLfg("));
}
}  // namespace

int main()
{
    WhoGoesFree();
    TheRunsEndAsksIt();
    EveryEndAsksIt();
    if (!failures)
        std::printf("a guild run's tank goes back to its own life\n");
    return failures ? 1 : 0;
}
