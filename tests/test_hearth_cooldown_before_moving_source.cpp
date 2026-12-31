/* Source contract for the order of the hearth verb's questions (#1338).
 *
 * A hearth refused because the character is moving places a hold, and the hold
 * casts the stone ten seconds later. With the stone on cooldown that hold can
 * cast nothing: the character was held for it, the row said "moving", and the
 * sender asked again and again. So DoHearth asks for the stone and its cooldown
 * first, and a stone that is not ready holds nobody.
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
    std::size_t const end = text.find("session->HandleUseItemOpcode(raw);", start);
    if (start == std::string::npos || end == std::string::npos)
        return Fail("cannot find DoHearth up to its cast");
    std::string const body = text.substr(start, end - start);

    std::size_t const combat = body.find("refuse(\"character is in combat\")");
    std::size_t const noStone = body.find("refuse(\"character carries no hearthstone\")");
    std::size_t const cooldown = body.find("refuse(\"hearthstone is on cooldown\")");
    std::size_t const stale = body.find("OverseerDecisions::HearthMovingIsStale(");
    std::size_t const hold = body.find("HoldStillAndReport(");
    std::size_t const moving = body.find("refuse(\"character is moving\")");
    std::size_t const casting = body.find("refuse(\"character is already casting\")");
    if (combat == std::string::npos || noStone == std::string::npos ||
        cooldown == std::string::npos || stale == std::string::npos ||
        hold == std::string::npos || moving == std::string::npos ||
        casting == std::string::npos)
        return Fail("DoHearth must keep every one of its refusals");
    if (noStone < combat)
        return Fail("a character that is dead, in flight or in combat says that first");
    if (noStone > hold)
        return Fail("a character without a stone must not be held for one");
    if (cooldown < noStone || cooldown > hold)
        return Fail("a stone on cooldown must be said before the character is held");
    if (cooldown > stale)
        return Fail("nothing is changed on a character whose stone is not ready");
    if (moving < hold || casting < moving)
        return Fail("a character with a ready stone is still held and refused for moving");

    std::cout << "hearth cooldown before moving source: ok\n";
    return EXIT_SUCCESS;
}
