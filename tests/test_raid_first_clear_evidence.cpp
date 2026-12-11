#undef NDEBUG
#include "overseer_decisions.h"

#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

using namespace OverseerDecisions;

static std::string Read(char const* path)
{
    std::ifstream file(path);
    assert(file.good());
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

int main(int argc, char** argv)
{
    // The MySQL replay applies the same SQL the kill hook sends.
    if (argc == 4)
    {
        std::cout << RaidFirstClearEvidenceSql(
            std::stoul(argv[1]), std::stoul(argv[2]), std::stoul(argv[3]));
        return 0;
    }
    assert(argc == 1);
    assert(std::string(RaidFinalBossKeyword(409, 11502)) == "moltencore");
    assert(std::string(RaidFinalBossKeyword(469, 11583)) == "blackwinglair");
    assert(std::string(RaidFinalBossKeyword(531, 15727)) == "aq");
    assert(!RaidFinalBossKeyword(409, 12118));
    assert(!RaidFinalBossKeyword(469, 11502));
    assert(!RaidFinalBossKeyword(0, 15727));

    assert(RaidFirstClearEvidenceSql(409, 11502, 0).empty());
    assert(RaidFirstClearEvidenceSql(0, 11502, 17).empty());
    assert(RaidFirstClearEvidenceSql(409, 11502, 17) ==
        "INSERT INTO overseer_raid_first_clear_evidence "
        "(raid_keyword, guild_id, guild_name, boss_entry) "
        "SELECT 'moltencore', guildid, name, 11502 FROM guild WHERE guildid = 17 "
        "ON DUPLICATE KEY UPDATE raid_keyword = overseer_raid_first_clear_evidence.raid_keyword");

    std::string const ddl = Read(
        "data/sql/characters/base/2026_11_29_00_overseer_raid_first_clear_evidence.sql");
    assert(ddl.find("PRIMARY KEY (`raid_keyword`, `guild_id`)") != std::string::npos);

    std::string const module = Read("src/mod_overseer.cpp");
    auto const recorder = module.find("void RecordRaidFirstClear(");
    auto const boss = module.find("void RecordBossKill(", recorder);
    assert(recorder != std::string::npos && boss != std::string::npos);
    std::string const guard = module.substr(recorder, boss - recorder);
    assert(guard.find("map->IsRaid()") != std::string::npos);
    assert(guard.find("group->isRaidGroup()") != std::string::npos);
    assert(guard.find("leader->GetGUID() == group->GetLeaderGUID()") != std::string::npos);
    assert(guard.find("leader->FindMap() == map") != std::string::npos);
    assert(guard.find("leader->GetGuildId()") != std::string::npos);
    assert(guard.find("CharacterDatabase.Execute(sql.c_str())") != std::string::npos);

    auto const evidence = module.find("RecordRaidFirstClear(killer, killed, map)", boss);
    auto const roster = module.find("OnRoster(killer->GetName())", boss);
    assert(evidence != std::string::npos && evidence < roster);
    assert(module.find("RecordBossKill(killer, killed);", boss) != std::string::npos);
    assert(module.find("RecordBossKill(owner, killed);", boss) != std::string::npos);
}
