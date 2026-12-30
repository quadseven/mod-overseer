/*
 * Source contract for #1958: every place that releases a character for making
 * no progress first reads what it stands on.
 *
 * The travel drive has three such releases, each with a reason of its own. The
 * one after three minutes without getting nearer did not read the footing. On
 * 2026-12-22 a leader who had stood on one spot for hours was let go of by it
 * four times in eleven minutes, no line said what he stood on, and the recovery
 * for feet off the walkable ground was never asked.
 *
 * What the reading decides is driven by test_ground_giveup_recovery.cpp and the
 * test_off_mesh_* tests; this file pins only that the three releases ask it,
 * and that the three minute one also says four values of the character (#1952).
 */

#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int failures = 0;

void Check(bool ok, std::string const& what)
{
    if (ok)
        return;
    std::cerr << "FAIL " << what << "\n";
    ++failures;
}

struct NoProgressRelease
{
    char const* place;
    char const* opens;   // the condition of the branch the release sits in
    char const* reason;  // the constant the release is made with
};

constexpr NoProgressRelease RELEASES[] = {
    {"nowhere over the stuck window", "botAI->rpgInfo.stuckAttempts >= 1)\n                {",
     "TravelNoProgressReleaseReason"},
    {"no nearer for minutes", "if (progress.stalled)\n            {", "TravelBackstopReleaseReason"},
    {"every bearing refused", "if (refusal.giveUp)\n                {",
     "TravelGroundGiveUpReleaseReason"},
};

// The branch from its condition to its release, or empty when either is gone.
std::string BranchOf(std::string const& text, NoProgressRelease const& release)
{
    std::string const call =
        std::string("_travelAims.Release(name, OverseerDecisions::") + release.reason + ");";
    std::size_t const at = text.find(call);
    if (at == std::string::npos)
        return std::string();
    Check(text.find(call, at + 1) == std::string::npos,
          std::string(release.place) + ": the release is made in one place");
    std::size_t const opens = text.rfind(release.opens, at);
    return opens == std::string::npos ? std::string() : text.substr(opens, at - opens);
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    Check(!text.empty(), "src/mod_overseer.cpp is readable");

    for (NoProgressRelease const& release : RELEASES)
    {
        std::string const branch = BranchOf(text, release);
        Check(!branch.empty(), std::string(release.place) + ": the release and its branch exist");
        Check(branch.find("ReadStalledFooting(bot, name, pos") != std::string::npos,
              std::string(release.place) + ": the footing is read before the release");
    }

    // The reading may start a walk or a hearthstone, so this release, which a
    // dead or fighting character can reach, asks first whether it may be read.
    std::string const stalled = BranchOf(text, RELEASES[1]);
    std::size_t const may = stalled.find(
        "OverseerDecisions::StallRecoveryMayRead(bot->IsAlive(), bot->IsInCombat())");
    Check(may != std::string::npos && may < stalled.find("ReadStalledFooting(bot, name, pos"),
          "no nearer for minutes: a dead or fighting character is not read");

    // #1952: the same release says stand state, stuck attempts, movement
    // generator and path type. The first three are read before the footing,
    // which may stand the character up and start a walk; the path type is the
    // one the footing computed. The order of the reads is what this pins.
    std::size_t const footing = stalled.find("ReadStalledFooting(bot, name, pos, false, &pathType)");
    Check(footing != std::string::npos, "no nearer for minutes: the footing hands its path type on");
    for (char const* const read :
         {"StandStateWord(bot)", "botAI->rpgInfo.stuckAttempts",
          "MotionMaster const* const motion = bot->GetMotionMaster()"})
        Check(stalled.find(read) < footing,
              std::string("no nearer for minutes: read before the footing: ") + read);
    std::size_t const said = stalled.find("name, target, standing, attempts, generatorWord, pathType);");
    Check(said != std::string::npos && footing < said,
          "no nearer for minutes: the four values are said after the footing");

    if (failures)
        return EXIT_FAILURE;
    std::cout << "every release for no progress reads the footing\n";
    return EXIT_SUCCESS;
}
