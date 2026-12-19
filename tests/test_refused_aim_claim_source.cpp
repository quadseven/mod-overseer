/*
 * Source contract for the refused-aim claim (mod-overseer#1573, #1788).
 *
 * The rule is proved in test_refused_aim_claim.cpp. What only the adapter can
 * get wrong is whether it is asked, and when: TravelAimBook::Claim must ask
 * before the module's claim (which is where the leader intent is taken), the
 * toll must carry the same run deference the drive's breaker gives, and the
 * run check must be the one query the world script also asks.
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

std::string Between(std::string const& text, char const* from, char const* to)
{
    std::size_t const start = text.find(from);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find(to, start + 1);
    if (end == std::string::npos)
        return std::string();
    return text.substr(start, end - start);
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::string const claim =
        Between(text, "    bool Claim(std::string const& name, std::string const& target,",
                "    bool ClaimReArmsRefusal(");
    if (claim.empty())
        return Fail("cannot find TravelAimBook::Claim");
    std::size_t const askAt = claim.find("if (ClaimReArmsRefusal(name, target, owner))");
    std::size_t const moduleAt = claim.find("MovementOwner().Claim(name, target, owner,");
    if (askAt == std::string::npos || moduleAt == std::string::npos)
        return Fail("Claim must ask ClaimReArmsRefusal and then the module");
    if (askAt > moduleAt)
        return Fail("the refusal must be asked before the leader intent is taken");
    if (claim.substr(askAt, moduleAt - askAt).find("return false;") == std::string::npos)
        return Fail("a claim that re-arms a refusal must not be written");

    std::ifstream header("src/overseer_travel_refusal.h");
    if (!header)
        return Fail("cannot read src/overseer_travel_refusal.h");
    std::string const moduleText((std::istreambuf_iterator<char>(header)),
                                 std::istreambuf_iterator<char>());

    std::string const ask = Between(text, "    bool ClaimReArmsRefusal(",
                                    "    // IS THE ERRAND STANDING IN THE COLUMN ONE THIS MODULE");
    if (ask.empty())
        return Fail("cannot find ClaimReArmsRefusal");
    if (ask.find("_refusals.CheckClaim(") == std::string::npos ||
        ask.find("AnyActiveDungeonRun") == std::string::npos)
        return Fail("ClaimReArmsRefusal must delegate to TravelRefusalBook::CheckClaim with AnyActiveDungeonRun");
    if (ask.find("if (verdict.shouldLog)") == std::string::npos)
        return Fail("the ledger must control repeated claim logging");
    if (ask.find("OverseerDecisions::RefusedAimClaimLine(") == std::string::npos)
        return Fail("a refused claim must be said");

    std::string const check = Between(moduleText, "    ClaimRefusalCheck CheckClaim(",
                                      "    std::uint32_t LethalStrikes(");
    if (check.empty())
        return Fail("cannot find TravelRefusalBook::CheckClaim");
    if (check.find("OverseerDecisions::ReadRefusedAimClaim(toll, _config.deathLimits)") ==
        std::string::npos)
        return Fail("the claim must be judged by the breaker's own rule and limits");
    if (check.find("toll.sinceRefused = SecondsSinceRefused(name, target, now);") ==
            std::string::npos ||
        check.find("toll.strikes = LethalStrikes(name, target, now);") == std::string::npos ||
        check.find("toll.guard = OverseerDecisions::IsTravelGuardAim(target);") ==
            std::string::npos)
        return Fail("the toll must carry the refusal, its strikes and the guard");
    if (check.find("OverseerDecisions::TravelOwnerIsALiveRun(owner)") == std::string::npos ||
        check.find("TravelOwner::CatchUp") == std::string::npos ||
        check.find("TravelOwner::HomeErrand") == std::string::npos ||
        check.find("anyActiveRun()") == std::string::npos)
        return Fail("the toll must give the run deference the drive gives");
    if (check.find("refused->second.fromMap") == std::string::npos)
        return Fail("a refusal scoped to one map must be left to the drive");

    if (text.find("static bool AnyActiveRun() { return AnyActiveDungeonRun(); }") ==
        std::string::npos)
        return Fail("the world script and the claim must ask one run query");

    std::cout << "a refused aim is fenced at the claim, before the leader is taken\n";
    return EXIT_SUCCESS;
}
