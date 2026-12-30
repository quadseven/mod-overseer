/*
 * The stale combat drive (#1390) is wired where the rule needs it: on the
 * engagement clock, for every online character with a bot AI, asking
 * DecideStaleCombat and stopping combat through the core's own CombatStop
 * with a log line. The rule itself is pinned in tests/test_stale_combat.cpp;
 * this file reads src/mod_overseer.cpp as text so a refactor that drops the
 * call, or stops combat some other way, fails here.
 */

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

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

std::string Body(std::string const& src, char const* signature)
{
    std::size_t const at = src.find(signature);
    if (at == std::string::npos)
        return std::string();
    std::size_t const end = src.find("\n    }\n", at);
    return src.substr(at, end == std::string::npos ? std::string::npos : end - at);
}

bool Has(std::string const& hay, char const* needle)
{
    return hay.find(needle) != std::string::npos;
}

}  // namespace

int main()
{
    std::ifstream in("src/mod_overseer.cpp");
    if (!in)
    {
        std::printf("FAIL could not read src/mod_overseer.cpp (run from the repo root)\n");
        return EXIT_FAILURE;
    }
    std::stringstream buf;
    buf << in.rdbuf();
    std::string const src = buf.str();

    Check("the module includes the rule", Has(src, "#include \"overseer_stale_combat.h\""));

    std::size_t const clock = src.find("            DriveStuckRevival();\n");
    std::size_t const call = src.find("            DriveStaleCombat();\n");
    Check("the drive runs on the engagement clock, after the revival drive",
          clock != std::string::npos && call != std::string::npos && clock < call &&
              call - clock < 400);

    std::string const drive = Body(src, "    void DriveStaleCombat()\n");
    Check("the drive reads every online player", Has(drive, "ObjectAccessor::GetPlayers()"));
    Check("only characters with a bot AI", Has(drive, "GET_PLAYERBOT_AI(bot)"));
    Check("an instanced map is reported to the rule",
          Has(drive, "facts.onInstanceMap = !map || map->Instanceable();"));
    Check("attackers and both kinds of combat reference count as hostiles",
          Has(drive, "bot->getAttackers()") && Has(drive, "GetPvECombatRefs()") &&
              Has(drive, "GetPvPCombatRefs()"));
    Check("a hostile counts only within the rule's reach",
          Has(drive, "OverseerDecisions::STALE_COMBAT_REACH_YARDS"));
    Check("an evading creature, or one fighting nobody, is not a hostile (#1399)",
          Has(drive, "creature->IsInEvadeMode() || creature->CanNotReachTarget()") &&
              Has(drive, "!creature->GetVictim()"));
    Check("the drive asks the rule", Has(drive, "DecideStaleCombat("));
    Check("a release stops combat through the core", Has(drive, "bot->CombatStop(true);"));
    std::size_t const stop = drive.find("bot->CombatStop(true);");
    std::size_t const line = drive.find("combat stopped so its errands can run");
    Check("the release line follows the stop and says whether combat stayed",
          stop != std::string::npos && line != std::string::npos && stop < line &&
              Has(drive, "bot->IsInCombat() ? \"yes\" : \"no\""));
    Check("a character held by a hostile is said, bounded by the rule",
          Has(drive, "SayStaleCombatHeld(now, combatSince, lastSaid)") &&
              Has(drive, "not released (#1390)"));
    Check("the books are pruned to who is in combat now", Has(drive, "seen.count(it->first)"));

    // #1411: a standoff (nobody has lost health in the stretch, the character
    // unmoved) is released, and each creature in it is sent home before the
    // stop. Not "at full health": Zork came into combat at 2238 of 2318 and a
    // player does not regenerate in combat, so it was never released.
    Check("the drive compares the character's health with its highest in the stretch",
          Has(drive, "OverseerDecisions::NoHealthLost(bot->GetHealth(), selfHighest)") &&
              Has(drive, "selfHighest = std::max(selfHighest, bot->GetHealth());"));
    Check("and each creature's with its own highest",
          Has(drive, "OverseerDecisions::NoHealthLost(held->GetHealth(), highest)") &&
              Has(drive, "highest = std::max(highest, held->GetHealth());"));
    Check("full health is no longer the test",
          !Has(drive, "bot->GetHealth() >= bot->GetMaxHealth()") &&
              !Has(drive, "other->GetHealth() < other->GetMaxHealth()"));
    Check("the health books reset with the stretch and are pruned",
          Has(drive, "_staleCombatSelfHealth.erase(key);") &&
              Has(drive, "_staleCombatFoeHealth.erase(key);") &&
              Has(drive, "_staleCombatSelfHealth.erase(it)") &&
              Has(drive, "_staleCombatFoeHealth.erase(it)"));
    Check("the drive measures the move from where the stretch began",
          Has(drive, "_staleCombatAnchor[key] = bot->GetPosition();"));
    Check("the rule is told whether it is a standoff",
          Has(drive, "OverseerDecisions::IsStandoff(facts.hostilesInReach, everyoneUnhurt, fromAnchor)") &&
              Has(drive, "bot->GetExactDist(&anchor->second)"));
    std::size_t const standoff = drive.find("StaleCombatVerdict::ReleaseStandoff");
    std::size_t const evade = drive.find("creature->AI()->EnterEvadeMode();");
    std::size_t const stopAfter =
        evade == std::string::npos ? std::string::npos : drive.find("bot->CombatStop(true);", evade);
    std::size_t const standoffLine = drive.find("stood {} seconds in a standoff");
    Check("a standoff sends its creatures home, then stops combat, then says so",
          standoff != std::string::npos && evade != std::string::npos &&
              stopAfter != std::string::npos && standoffLine != std::string::npos &&
              standoff < evade && evade < stopAfter && stopAfter < standoffLine);
    Check("only a creature fighting this character is sent home",
          Has(drive, "creature->GetVictim() == bot"));
    Check("the anchor book is pruned too", Has(drive, "_staleCombatAnchor.erase(it)"));
    Check("a player's pet or guardian is never a standoff creature",
          Has(drive, "held->IsControlledByPlayer()"));
    Check("the standoff start is carried poll to poll and pruned",
          Has(drive, "standoffSince == _staleCombatStandoffSince.end() ? 0 : standoffSince->second") &&
              Has(drive, "_staleCombatStandoffSince[key] = step.standoffSince;") &&
              Has(drive, "&_staleCombatStandoffSince})"));

    // #1944: the plain release sends home each creature still aimed at the
    // member before it stops combat, the way the standoff release does, and
    // names them; otherwise the out-of-reach attackers put the member straight
    // back in combat (21 releases in three hours for one member, each followed
    // by combat again by the next snapshot).
    std::size_t const release = drive.find("if (step.verdict == StaleCombatVerdict::Release)\n");
    std::size_t const releaseEvade =
        release == std::string::npos ? std::string::npos
                                     : drive.find("creature->AI()->EnterEvadeMode();", release);
    std::size_t const releaseStop =
        releaseEvade == std::string::npos ? std::string::npos
                                          : drive.find("bot->CombatStop(true);", releaseEvade);
    std::size_t const releaseLine =
        releaseStop == std::string::npos
            ? std::string::npos
            : drive.find("combat stopped so its errands can run", releaseStop);
    Check("the plain release sends its creatures home, then stops combat, then says so",
          release != std::string::npos && releaseEvade != std::string::npos &&
              releaseStop != std::string::npos && releaseLine != std::string::npos);
    std::string const releaseBranch =
        release == std::string::npos || releaseLine == std::string::npos
            ? std::string()
            : drive.substr(release, releaseLine - release + 200);
    Check("the plain release reads attackers and both kinds of combat reference",
          Has(releaseBranch, "bot->getAttackers()") && Has(releaseBranch, "GetPvECombatRefs()") &&
              Has(releaseBranch, "GetPvPCombatRefs()"));
    Check("only a live creature in the world, not a player's, aimed at this member",
          Has(releaseBranch, "creature->IsControlledByPlayer()") &&
              Has(releaseBranch, "victim == bot, victim == pet, endPetFight)") &&
              Has(releaseBranch, "!creature->IsAlive()") &&
              Has(releaseBranch, "!creature->IsInWorld()"));
    Check("the release line names the creatures sent home",
          Has(releaseBranch, "sent home: {}"));

    // #1944: the member's own combat stop leaves its pet fighting, and the next
    // blow of that fight puts the owner back in combat. The release reads the
    // pet's foes, asks the rule, sends them home, stops the pet and calls it
    // back, all before the member's own stop.
    Check("the plain release reads the pet's victim, attackers and references",
          Has(releaseBranch, "petFoe(pet->GetVictim());") &&
              Has(releaseBranch, "pet->getAttackers()") &&
              Has(releaseBranch, "pet->GetCombatManager().GetPvECombatRefs()") &&
              Has(releaseBranch, "pet->GetCombatManager().GetPvPCombatRefs()"));
    Check("a player's foe and a foe in reach are both told to the rule",
          Has(releaseBranch, "foe->IsPlayer() || foe->IsControlledByPlayer()") &&
              Has(releaseBranch, "if (fightsInReach(foe))") &&
              Has(releaseBranch, "ReleaseEndsPetFight(petFight)"));
    std::size_t const petEvade = releaseBranch.find("creature->AI()->EnterEvadeMode();");
    std::size_t const petGuard = releaseBranch.find("if (endPetFight)\n");
    std::size_t const petStop = releaseBranch.find("pet->CombatStop(true);");
    std::size_t const petBack = releaseBranch.find("botAI->PetFollow();");
    std::size_t const ownStop = releaseBranch.find("bot->CombatStop(true);");
    Check("foes home, then the pet stopped and called back, then the member's stop",
          petEvade != std::string::npos && petGuard != std::string::npos &&
              petStop != std::string::npos && petBack != std::string::npos &&
              ownStop != std::string::npos && petEvade < petGuard && petGuard < petStop &&
              petStop < petBack && petBack < ownStop);
    Check("the release line says what became of the pet's fight",
          Has(releaseBranch, "pet: {}"));

    // #1944: the member's stop leaves the bot AI's own target, and a bot that
    // keeps one can mark or shoot it again. The release asks the rule and has
    // the bot let go by its own action, after the stop.
    std::size_t const letGo = releaseBranch.find("DoSpecificAction(\"drop target\", Event(), true)");
    Check("the release asks the rule about the bot's own target",
          Has(releaseBranch, "GetValue<Unit*>(\"current target\")") &&
              Has(releaseBranch, "ReleaseLetsGoOfTarget("));
    Check("the bot lets go of it after the member's stop",
          letGo != std::string::npos && ownStop != std::string::npos && ownStop < letGo);
    Check("the release line says whether a target was let go",
          Has(releaseBranch, "target: {}"));

    // #1944: a member read out of combat for less than the blink grace keeps
    // its books, so a five second blink does not restart the stretch.
    Check("a member out of combat is kept through the blink grace",
          Has(drive, "OverseerDecisions::ForgetStaleCombat(out->second, now)") &&
              Has(drive, "_staleCombatOutSince.erase(key);") &&
              Has(drive, "_staleCombatOutSince.erase(it)"));

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("the stale combat drive is wired on the engagement clock\n");
    return EXIT_SUCCESS;
}
