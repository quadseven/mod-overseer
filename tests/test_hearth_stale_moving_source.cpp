/* Source contract for the stale moving flag in the hearth verb (see
 * test_hearth_stale_moving.cpp): DoHearth calls ClearUndrivenMovingFlag before
 * it refuses a moving member. That helper asks HearthMovingIsStale, clears the
 * flag when it is stale and says the flags the first time; the refusal stays for
 * a member that is really moving. The summon calls the same helper for both
 * clickers between its hold and its refusal (wow-overseer#2571).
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

    std::size_t const start = text.find("static char const* DoHearth(");
    std::size_t const end = text.find("character is already casting", start);
    if (start == std::string::npos || end == std::string::npos)
        return Fail("cannot find DoHearth up to its casting refusal");
    std::string const body = text.substr(start, end - start);

    std::size_t const helperStart = text.find("static void ClearUndrivenMovingFlag(");
    std::size_t const helperEnd = text.find("\n    }\n", helperStart);
    if (helperStart == std::string::npos || helperEnd == std::string::npos)
        return Fail("cannot find ClearUndrivenMovingFlag");
    std::string const helper = text.substr(helperStart, helperEnd - helperStart);

    std::size_t const stale = helper.find("!OverseerDecisions::HearthMovingIsStale(");
    std::size_t const clears = helper.find("RemoveUnitMovementFlag(MOVEMENTFLAG_MASK_MOVING)");
    if (stale == std::string::npos || clears == std::string::npos || clears < stale)
        return Fail("a stale moving flag must be cleared, and only a stale one");

    std::size_t const ask = body.find("ClearUndrivenMovingFlag(who, ");
    std::size_t const refusal = body.find("refuse(\"character is moving\")");
    if (ask == std::string::npos)
        return Fail("DoHearth must ask whether the moving read is stale");
    if (refusal == std::string::npos)
        return Fail("a member that is really moving must keep the refusal");
    if (helper.find("movespline->Finalized()") == std::string::npos)
        return Fail("stale means no spline in flight");
    if (helper.find("GetUnitMovementFlags()") == std::string::npos)
        return Fail("the log must say what the movement flags held");
    if (body.find("TeleportTo") != std::string::npos)
        return Fail("the hearth verb must never teleport");
    std::size_t const hold = body.find("HoldStillAndReport(who, ev.character, \"hearth\", ev.hold);");
    if (hold == std::string::npos || hold < ask)
        return Fail("the hold is placed only after the stale check says the member is really moving");

    // The summon: both are held, then the flag comes off both, then it refuses.
    std::size_t at = text.find("HoldStillAndReport(helper, helper->GetName(), \"summon\", ev.helperHold);\n"
                               "        if (ev.helperHold.applied)\n"
                               "            ev.heldHelper = helper->GetName();\n\n"
                               "        // ---- and the walls");
    for (char const* step : {"ClearUndrivenMovingFlag(who, ", "ClearUndrivenMovingFlag(helper, ",
                             "return \"summoner is moving\";",
                             "return \"the second clicker is moving\";"})
    {
        at = at == std::string::npos ? at : text.find(step, at);
        if (at == std::string::npos)
            return Fail("the summon must clear a stale flag off both clickers it has held "
                        "before it refuses one for moving");
    }

    std::cout << "hearth stale moving source: ok\n";
    return EXIT_SUCCESS;
}
