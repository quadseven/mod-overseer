/*
 * Source contract for the water read the weapon drive's picks now pay for.
 *
 * The rule is proved in test_vendor_route.cpp. What only the adapter can get
 * wrong is whether it asks the decisions at all, whether the read it pays for
 * is the two grid terrain readings that need no height to start from (not the
 * navmesh, which answers whether SOME route exists, not what the line
 * crosses), whether it samples nothing for a walk under the ask line, and
 * whether the read happens BEFORE the walk starts.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int Fail(char const* what)
{
    std::cerr << what << "\n";
    return EXIT_FAILURE;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    // 1. THE HELPER IS THE ONE PLACE THE WALK IS READ.
    std::size_t const helper =
        text.find("// THE WALK TO A VENDOR IS ASKED ABOUT BEFORE IT IS STARTED (#1992).");
    if (helper == std::string::npos)
        return Fail("cannot find the water-read helper's comment");
    std::size_t const drive = text.find("void DriveGuildWeaponFor(");
    if (drive == std::string::npos || drive < helper)
        return Fail("the water-read helper must sit before the drive that uses it");
    std::string const head = text.substr(helper, drive - helper);

    if (head.find("OverseerDecisions::VendorRouteProbes(") == std::string::npos)
        return Fail("the helper must ask the decisions which candidates one poll pays for");
    if (head.find("OverseerDecisions::VendorWalkCrossesOpenWater(straight, samples)") ==
        std::string::npos)
        return Fail("the helper must ask the decisions' open-water rule over the samples");
    // The two readings that need no height to start from, at the pin.
    if (head.find("map->GetGridHeight(x, y)") == std::string::npos ||
        head.find("map->GetWaterLevel(x, y)") == std::string::npos)
        return Fail("the samples must come from the map's own grid terrain readings");
    if (head.find("straight >= OverseerDecisions::VENDOR_ROUTE_ASK_YARDS") == std::string::npos)
        return Fail("a walk under the ask line must not be sampled at all");
    // The navmesh must not be asked. The helper's comment NAMES PathGenerator
    // to say why not, so this reads lines, not the block: a comment line may
    // name it, code may not.
    for (std::size_t at = head.find("PathGenerator"); at != std::string::npos;
         at = head.find("PathGenerator", at + 1))
    {
        std::size_t const lineStart = head.find_last_of('\n', at) + 1;
        std::size_t const code = head.find_first_not_of(" \t", lineStart);
        if (code != std::string::npos && head.compare(code, 2, "//") != 0)
            return Fail("the navmesh must not be asked: it answers some route, not what the line crosses");
    }
    if (head.find("OverseerDecisions::VENDOR_ROUTE_REFUSAL_SECONDS") == std::string::npos)
        return Fail("a refusal must be remembered for the decisions' own while");
    if (head.find("refused[spot.spawnId] =") == std::string::npos)
        return Fail("a refusal must be keyed by the spawn it was read against");
    if (head.find("OverseerDecisions::ChooseReachedCandidate(verdict)") == std::string::npos)
        return Fail("the pick must be the decisions' first reached candidate");

    // 2. A REFUSAL NAMES ONE SPAWN, NOT EVERY SPAWN OF THE ENTRY.
    if (text.find("uint32 spawnId{0};") == std::string::npos)
        return Fail("NpcSpot must keep the spawn's own id, so a refusal can name one spawn");
    std::size_t const fill = text.find("NpcSpot const spot{data.id, data.mapid, data.posX, data.posY, data.posZ,");
    if (fill == std::string::npos ||
        text.substr(fill, 140).find("spawn.first};") == std::string::npos)
        return Fail("the weapon spots must be loaded with their spawn id");

    // 3. THE SPOTS KEEP THEIR OWN BOOK OF REFUSALS, PER MEMBER.
    if (text.find("_guildWeaponRouteRefused;") == std::string::npos)
        return Fail("the drive must keep its refusal book where its other books are");

    // 4. BOTH PICKS OF THE DRIVE GO THROUGH THE HELPER.
    if (text.find("ReachableVendorSpot(bot, name, masters", drive) == std::string::npos)
        return Fail("the weapon-master pick must read the water before it starts");
    std::size_t const marker = text.find("// 2. THE BEST WEAPON A VENDOR ON ITS MAP SELLS IT.", drive);
    if (marker == std::string::npos)
        return Fail("cannot find the drive's vendor step");

    // 5. THE VENDOR STEP RANKS FIRST, READS SECOND, WALKS LAST - and with no
    //    walkable vendor it starts nothing at all.
    std::size_t const ranked = text.find("OverseerDecisions::RankedWeaponOffers(", marker);
    if (ranked == std::string::npos || ranked - marker > 3000)
        return Fail("the vendor step must ask the decisions for the ranked offers");
    std::size_t const pick = text.find("ReachableVendorSpot(bot, name, vendors", ranked);
    if (pick == std::string::npos || pick - ranked > 800)
        return Fail("the ranked offers must be the candidates the water read runs on");
    std::size_t const nowalk = text.find("if (vendorPick < 0)", pick);
    if (nowalk == std::string::npos || nowalk - pick > 400)
        return Fail("the vendor step must say what happens when nothing is walkable");
    std::string const noWalk = text.substr(nowalk, 200);
    if (noWalk.find("_guildWeaponSentTo.erase(name)") == std::string::npos ||
        noWalk.find("return;") == std::string::npos)
        return Fail("no walkable vendor means no walk, exactly as if no offer had ranked");
    std::size_t const walk =
        text.find("GoToNpc(bot, botAI, name, spot, \"to buy a better weapon with its own gold\")", nowalk);
    if (walk == std::string::npos || walk - nowalk > 400)
        return Fail("the walk must start after the water read, not before it");

    std::cout << "vendor route source: all checks passed\n";
    return EXIT_SUCCESS;
}
