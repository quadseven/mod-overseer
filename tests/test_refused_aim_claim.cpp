/*
 * A claim of an aim the travel drive is still refusing is not written
 * (mod-overseer#1573, #1788).
 *
 * MEASURED ON THE DEV REALM, 2026-12-05, worldserver clock. The raid head was
 * sent to the Molten Core door at 15:42:57, its only route crossed zones
 * flagged for the party's deaths, and the drive refused the door aim for
 * fifteen minutes. The raid run claimed the same aim again at 15:44:29, the
 * leader intent book granted it, and five seconds later the drive called it
 * off again ("an errand refused earlier was written again"). The intent's flap
 * cool-off is 90 seconds, so the run claimed it again at 15:46:06, 15:47:38,
 * 15:49:15 and so on: 65 granted and failed door walks in two hours across the
 * two raid heads, which the read API reports as the door walk "ended and
 * restarted 40 times". None of those claims walked a yard.
 *
 * The rule is the breaker's own: a claim is refused exactly when the breaker
 * would answer RefuseReissue on the drive's next poll. A run that answers for
 * its aim, a catch-up walk and an operator's guard keep their existing paths.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using OverseerDecisions::ErrandDeathLimits;
using OverseerDecisions::ErrandDeathToll;
using OverseerDecisions::ReadRefusedAimClaim;
using OverseerDecisions::RefusedAimClaim;
using OverseerDecisions::RefusedAimClaimLine;

namespace
{

int failures = 0;

void Check(char const* what, bool got)
{
    if (got)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

constexpr ErrandDeathLimits LIMITS{};

// 15:42:57 refused, 15:44:29 claimed again: 92 seconds into a 900 second
// cool-off, on the first strike.
ErrandDeathToll MeasuredReClaim()
{
    ErrandDeathToll toll;
    toll.sinceRefused = 92;
    toll.strikes = 0;
    return toll;
}

void TheMeasuredReClaimIsRefusedBeforeItIsWritten()
{
    RefusedAimClaim const claim = ReadRefusedAimClaim(MeasuredReClaim(), LIMITS);
    Check("a claim 92 s into a 900 s refusal is refused", claim.refuse);
    Check("and it names the 808 s the refusal still has to run",
          claim.coolOffRemaining == 808);
}

void EveryReClaimInsideTheCoolOffIsRefused()
{
    // The run asked every 92 s or so; each of those polls is inside the window.
    for (std::int64_t since = 0; since < LIMITS.cooloffSeconds; since += 92)
    {
        ErrandDeathToll toll = MeasuredReClaim();
        toll.sinceRefused = since;
        RefusedAimClaim const claim = ReadRefusedAimClaim(toll, LIMITS);
        if (!claim.refuse || claim.coolOffRemaining != LIMITS.cooloffSeconds - since)
        {
            std::printf("FAIL a claim %lld s into the refusal was let through\n",
                        static_cast<long long>(since));
            ++failures;
        }
    }
}

void TheClaimIsWrittenOnceTheCoolOffEnds()
{
    ErrandDeathToll toll = MeasuredReClaim();
    toll.sinceRefused = LIMITS.cooloffSeconds;
    Check("a claim at the end of the cool-off is written",
          !ReadRefusedAimClaim(toll, LIMITS).refuse);
}

void ARepeatedStrikeHoldsTheClaimForTheDoubledCoolOff()
{
    // A second lethal release doubles the cool-off (#776); the claim honours it.
    ErrandDeathToll toll = MeasuredReClaim();
    toll.strikes = 2;
    toll.sinceRefused = LIMITS.cooloffSeconds + 60;
    RefusedAimClaim const claim = ReadRefusedAimClaim(toll, LIMITS);
    Check("a claim past one cool-off but inside the doubled one is refused", claim.refuse);
    Check("and the remainder is counted against the doubled cool-off",
          claim.coolOffRemaining == 2 * LIMITS.cooloffSeconds - toll.sinceRefused);
}

void AnAimNeverRefusedIsWritten()
{
    ErrandDeathToll toll;
    Check("an aim with no refusal is written", !ReadRefusedAimClaim(toll, LIMITS).refuse);
}

void ARunThatAnswersForItsAimKeepsItsClaim()
{
    // The breaker declines a live run's own aim rather than releasing it, so
    // the claim stays: the run's own phase timer ends it.
    ErrandDeathToll toll = MeasuredReClaim();
    toll.runOwned = true;
    Check("a live run's claim inside the cool-off is written",
          !ReadRefusedAimClaim(toll, LIMITS).refuse);
}

void AnOperatorsGuardIsNeverRefused()
{
    ErrandDeathToll toll = MeasuredReClaim();
    toll.guard = true;
    Check("an operator's guard is written", !ReadRefusedAimClaim(toll, LIMITS).refuse);
}

void TheLineNamesTheAimTheReasonAndTheWait()
{
    std::string const line = RefusedAimClaimLine(
        "Grug", "at:0:-7508.3,-1039.7,180.9",
        "its only route crosses zone 267 (Hillsbrad Foothills)", 808);
    Check("the line names the character", line.find("'Grug'") != std::string::npos);
    Check("the line names the aim",
          line.find("'at:0:-7508.3,-1039.7,180.9'") != std::string::npos);
    Check("the line carries the drive's reason",
          line.find("its only route crosses zone 267") != std::string::npos);
    Check("the line says how long the claim waits", line.find("808s") != std::string::npos);
    Check("the line says nothing was written", line.find("not written") != std::string::npos);
}

}  // namespace

int main()
{
    TheMeasuredReClaimIsRefusedBeforeItIsWritten();
    EveryReClaimInsideTheCoolOffIsRefused();
    TheClaimIsWrittenOnceTheCoolOffEnds();
    ARepeatedStrikeHoldsTheClaimForTheDoubledCoolOff();
    AnAimNeverRefusedIsWritten();
    ARunThatAnswersForItsAimKeepsItsClaim();
    AnOperatorsGuardIsNeverRefused();
    TheLineNamesTheAimTheReasonAndTheWait();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("a refused aim is not claimed again until its cool-off ends\n");
    return EXIT_SUCCESS;
}
