/* Source contract: a hearthstone that landed lifts a refusal about the ground the
 * character stood on (mod-overseer#1534). The rule is tested in
 * test_travel_refusal.cpp; this pins that only a stone read back as landed asks it.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::size_t const landed = text.find("case HearthOutcome::Arrived:\n                    status = \"applied\";");
    std::size_t const lift = text.find("_travelAims.LiftGroundRefusal(check.targetName)", landed);
    std::size_t const ends = text.find("\n                case HearthOutcome::", landed + 1);
    if (landed == std::string::npos || lift == std::string::npos || ends == std::string::npos ||
        lift > ends || text.find("_travelAims.LiftGroundRefusal(", lift + 1) != std::string::npos)
    {
        std::cerr << "only a landed hearth may lift a refusal about the ground\n";
        return EXIT_FAILURE;
    }
    std::cout << "errand after a stone source: ok\n";
    return EXIT_SUCCESS;
}
