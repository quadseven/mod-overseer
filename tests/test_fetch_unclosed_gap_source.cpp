#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main()
{
    std::ifstream input("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(input)), {});
    auto const drive = source.find("    void DriveFetch(");
    auto const read = source.find("OverseerDecisions::WalkBackNotClosing(", drive);
    auto const pick = source.find("OverseerDecisions::PickFetchTarget(candidates", drive);
    if (drive == std::string::npos || read == std::string::npos || pick == std::string::npos ||
        read > pick || source.find("member.stalledWalkingBack = true;", read) > pick ||
        source.find("its own walk back has stopped closing the gap", pick) == std::string::npos)
    {
        std::cerr << "FAIL the fetch must read each walk back for closing before it picks, "
                     "and say so when that is why it goes\n";
        return 1;
    }
    std::cout << "ok\n";
    return 0;
}
