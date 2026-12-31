/*
 * Source contract: a walk that ends at a vendor opens the vendor's window (wow-overseer#3731).
 *
 * The core stops a vendor that walks a route when a player opens its window (SendListInventory). A sale never opens
 * it, so such a vendor walked on and the rows after the first met nobody. Only the adapter can get this wrong, so the
 * wiring is pinned as text.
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
    std::string const text((std::istreambuf_iterator<char>(source)), std::istreambuf_iterator<char>());

    std::size_t const window = text.find("static void OpenVendorWindow(Player* who, Creature* vendor)");
    if (window == std::string::npos)
        return Fail("the vendor's window must be opened by one function");
    std::size_t const end = text.find("\n    }\n", window);
    if (text.substr(window, end - window).find("HandleListInventoryOpcode(listing)") == std::string::npos)
        return Fail("the window must be opened through the core's own handler, which stops the vendor");

    // The arrival of a walk to a mailbox or a vendor, up to the words of its log line.
    std::size_t const line = text.find("overseer: vendor walk {} - '{}' reached '{}'");
    std::size_t const arrival = text.rfind("HoldAtTheMailbox(bot, check.targetName);", line);
    if (line == std::string::npos || arrival == std::string::npos)
        return Fail("cannot find the arrival at a vendor");
    std::string const block = text.substr(arrival, line - arrival);
    if (block.find("ev.goal == D::WalkGoal::Vendor") == std::string::npos ||
        block.find("WalkCreatureInReach(bot, ev)") == std::string::npos ||
        block.find("OpenVendorWindow(bot, vendor)") == std::string::npos)
        return Fail("a walk that reached a vendor must open its window before the sale");

    std::cout << "OK: a walk that ends at a vendor opens its window\n";
    return EXIT_SUCCESS;
}
