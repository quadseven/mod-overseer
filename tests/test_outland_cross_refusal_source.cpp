#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    if (text.find("D::CrossNoRouteReason(routeDetails, request.map, who->GetLevel())") ==
            std::string::npos ||
        text.find("OverseerDecisions::CrossNoRouteReason(why, destination, p->GetLevel())") ==
            std::string::npos)
    {
        std::cerr << "the level hint must reach both the initial refusal and the crossing drive\n";
        return 1;
    }
    return 0;
}
