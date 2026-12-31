/*
 * A dungeon EXIT that cannot walk the party out hearths it out instead.
 *
 * THE READING THIS EXISTS FOR, measured on the dev realm 2026-09-24. The Horde
 * leader stood alone inside Ragefire Chasm (map 389) with the rest of the
 * family outside. For an hour, every five minutes, the coordinator adopted him
 * at STAGED_INSIDE, set EXIT because his job had left 'dungeon', gave up on the
 * walk to areatrigger 2226, returned to IDLE and adopted him again. The
 * operator got him out with the module's own kind='hearth' row.
 *
 * What is pinned here is who is cast for, who is held still first, who is
 * waited on and who cannot hearth at all; that the coordinator falls back to
 * IDLE and re-adopts only when nobody inside can hearth; and that the hold on
 * adoption has a ceiling.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

using OverseerDecisions::EXIT_HEARTH_ATTEMPTS;
using OverseerDecisions::EXIT_HEARTH_EPISODE_SECONDS;
using OverseerDecisions::ExitFailureHearthInPlay;
using OverseerDecisions::ExitFailureHearthStep;
using OverseerDecisions::ExitHearthFacts;
using OverseerDecisions::ExitHearthHoldsAdoption;
using OverseerDecisions::ExitHearthImpossibleReason;
using OverseerDecisions::ExitHearthLanding;
using OverseerDecisions::ExitHearthLandingWithinWalkRange;
using OverseerDecisions::ExitHearthStep;
using OverseerDecisions::ExitHearthStepWord;
using OverseerDecisions::EXIT_WALK_FAILING_GAP_SECONDS;
using OverseerDecisions::ExitWalkFailingSince;
using OverseerDecisions::OFF_CONTINENT_HEARTH_AFTER_SECONDS;
using OverseerDecisions::OffContinentHearthLetThrough;
using OverseerDecisions::SEALED_WALK_HEARTH_AFTER_SECONDS;
using OverseerDecisions::SitOutHearthDue;

namespace
{

int failures = 0;

void CheckStep(char const* what, ExitHearthStep got, ExitHearthStep want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, want %s\n", what, ExitHearthStepWord(got),
                ExitHearthStepWord(want));
    ++failures;
}

void CheckBool(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, want %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

void CheckText(char const* what, std::string const& got, std::string const& want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got '%s', want '%s'\n", what, got.c_str(), want.c_str());
    ++failures;
}

// The leader as he stood on map 389: alive, standing, out of combat, stone
// ready, nothing in flight.
ExitHearthFacts Stranded()
{
    ExitHearthFacts facts;
    facts.inWorld = true;
    facts.onInsideMap = true;
    facts.alive = true;
    facts.carriesStone = true;
    return facts;
}

}  // namespace

int main()
{
    // A member sent out by its hearthstone must land on the leader's map and
    // within the same 1,500-yard range the family catch-up walk can cover.
    {
        ExitHearthLanding const leader{true, 0, 0, 10.f, 20.f, 30.f};
        CheckBool("same-map landing inside the walk range is allowed",
                  ExitHearthLandingWithinWalkRange(
                      ExitHearthLanding{true, 0, 0, 1510.f, 20.f, 30.f}, leader, 1500.f),
                  true);
        CheckBool("a 2,517-yard landing is withheld",
                  ExitHearthLandingWithinWalkRange(
                      ExitHearthLanding{true, 0, 0, 2527.f, 20.f, 30.f}, leader, 1500.f),
                  false);
        CheckBool("a different-map landing is withheld",
                  ExitHearthLandingWithinWalkRange(
                      ExitHearthLanding{true, 1, 0, 10.f, 20.f, 30.f}, leader, 1500.f),
                  false);
        CheckBool("a different-instance landing is withheld",
                  ExitHearthLandingWithinWalkRange(
                      ExitHearthLanding{true, 0, 1, 10.f, 20.f, 30.f}, leader, 1500.f),
                  false);
        CheckBool("an unknown leader landing is withheld",
                  ExitHearthLandingWithinWalkRange(
                      ExitHearthLanding{true, 0, 0, 10.f, 20.f, 30.f},
                      ExitHearthLanding{false, 0, 0, 0.f, 0.f, 0.f}, 1500.f),
                  false);
    }

    // -- one member ------------------------------------------------------------
    CheckStep("the stranded leader is cast for", ExitFailureHearthStep(Stranded()),
              ExitHearthStep::Cast);
    {
        ExitHearthFacts split = Stranded();
        split.landingWithinLeaderWalkRange = false;
        CheckStep("a hearth beyond the leader's walk range is withheld",
                  ExitFailureHearthStep(split), ExitHearthStep::Impossible);
        CheckText("and says why it is withheld", ExitHearthImpossibleReason(split),
                  "hearth landing is outside the leader's walking catch-up range");

        // A stand-in guest does not walk on with the leader: its own inn is
        // where it belongs, however far from him (#1427).
        ExitHearthFacts guest = split;
        guest.standinGuest = true;
        CheckStep("a stand-in guest is cast for, however far its inn is",
                  ExitFailureHearthStep(guest), ExitHearthStep::Cast);
        CheckText("and nothing is impossible about it", ExitHearthImpossibleReason(guest), "");
    }

    {
        ExitHearthFacts outside = Stranded();
        outside.onInsideMap = false;
        CheckStep("a member outside the instance is left alone",
                  ExitFailureHearthStep(outside), ExitHearthStep::NotInside);
        ExitHearthFacts offline = Stranded();
        offline.inWorld = false;
        CheckStep("a member not in the world is left alone", ExitFailureHearthStep(offline),
                  ExitHearthStep::NotInside);
        CheckText("nothing is impossible about a member outside",
                  ExitHearthImpossibleReason(outside), "");
    }

    {
        // kind='hearth' refuses a moving character; the coordinator holds it
        // still first and casts on a later poll.
        ExitHearthFacts moving = Stranded();
        moving.moving = true;
        CheckStep("a moving member is stopped first", ExitFailureHearthStep(moving),
                  ExitHearthStep::StopFirst);
    }

    {
        ExitHearthFacts fighting = Stranded();
        fighting.inCombat = true;
        CheckStep("a member in combat is waited on", ExitFailureHearthStep(fighting),
                  ExitHearthStep::Waiting);
        ExitHearthFacts casting = Stranded();
        casting.pending = true;
        casting.onCooldown = true;  // its own cast put the cooldown on
        CheckStep("a hearth in flight is waited on, not judged by its own cooldown",
                  ExitFailureHearthStep(casting), ExitHearthStep::Waiting);
    }

    {
        ExitHearthFacts cooldown = Stranded();
        cooldown.onCooldown = true;
        CheckStep("a stone on cooldown cannot hearth", ExitFailureHearthStep(cooldown),
                  ExitHearthStep::Impossible);
        CheckText("and says so", ExitHearthImpossibleReason(cooldown),
                  "hearthstone on cooldown");

        ExitHearthFacts noStone = Stranded();
        noStone.carriesStone = false;
        CheckStep("no stone cannot hearth", ExitFailureHearthStep(noStone),
                  ExitHearthStep::Impossible);
        CheckText("and says so", ExitHearthImpossibleReason(noStone),
                  "carries no hearthstone");

        ExitHearthFacts dead = Stranded();
        dead.alive = false;
        CheckStep("a dead member cannot hearth", ExitFailureHearthStep(dead),
                  ExitHearthStep::Impossible);

        // A cast that never starts leaves the cooldown clear; the bound is what
        // stops the same member being asked every poll for ever.
        ExitHearthFacts spent = Stranded();
        spent.attempts = EXIT_HEARTH_ATTEMPTS;
        CheckStep("spent attempts cannot hearth", ExitFailureHearthStep(spent),
                  ExitHearthStep::Impossible);
        spent.attempts = EXIT_HEARTH_ATTEMPTS - 1;
        CheckStep("the last attempt is still cast", ExitFailureHearthStep(spent),
                  ExitHearthStep::Cast);

        // Impossible outranks moving and combat: stopping a character that
        // can never cast is a hold for nothing.
        ExitHearthFacts movingOnCooldown = cooldown;
        movingOnCooldown.moving = true;
        movingOnCooldown.inCombat = true;
        CheckStep("a moving member on cooldown is not held for nothing",
                  ExitFailureHearthStep(movingOnCooldown), ExitHearthStep::Impossible);
    }

    // -- a stone bound on another continent (#1142) ------------------------------
    {
        // Measured on the dev realm 2026-10-20: a member hearthed out of
        // Uldaman (map 70) to its bind on map 1 while the family stood on map 0,
        // the continent the door lets out on, and the family stayed split for
        // more than 21 hours.
        ExitHearthFacts farBind = Stranded();
        farBind.doorMapKnown = true;
        farBind.doorMapId = 0;
        farBind.bindMapId = 1;
        ExitHearthStep const step = ExitFailureHearthStep(farBind);
        CheckBool("a stone bound off the door's continent is not cast",
                  step == ExitHearthStep::Cast, false);
        CheckStep("it is impossible, so the existing walk-out path keeps it", step,
                  ExitHearthStep::Impossible);
        std::string const why = ExitHearthImpossibleReason(farBind);
        CheckBool("the reason names the bind's map",
                  why.find("map 1") != std::string::npos, true);
        CheckBool("the reason names the door's map",
                  why.find("map 0") != std::string::npos, true);
        CheckBool("the reason says the stone is withheld",
                  why.find("withheld") != std::string::npos, true);

        ExitHearthFacts moving = farBind;
        moving.moving = true;
        CheckStep("a member bound far away is not held still for a cast that never comes",
                  ExitFailureHearthStep(moving), ExitHearthStep::Impossible);

        ExitHearthFacts homeBind = farBind;
        homeBind.bindMapId = 0;
        CheckStep("a stone bound on the door's map is still cast",
                  ExitFailureHearthStep(homeBind), ExitHearthStep::Cast);
        CheckText("and nothing is impossible about it", ExitHearthImpossibleReason(homeBind),
                  "");

        ExitHearthFacts unread = Stranded();
        unread.bindMapId = 1;
        CheckStep("a caller with no door map keeps the old rule (crossing, regroup)",
                  ExitFailureHearthStep(unread), ExitHearthStep::Cast);

        // A WITHHOLD THAT NEVER ENDS IS A HELD INSTANCE (#1202). Measured on the
        // dev realm: four members 112 to 135 yards from the door with every
        // bearing refused and stones bound off the door's continent, 41 failed
        // resets in a row and an instance held for 24 hours.
        ExitHearthFacts trying = farBind;
        trying.failedWalkSeconds = OFF_CONTINENT_HEARTH_AFTER_SECONDS - 1;
        CheckStep("the stone stays withheld while the walk can still succeed",
                  ExitFailureHearthStep(trying), ExitHearthStep::Impossible);
        CheckBool("and no rule has let it through", OffContinentHearthLetThrough(trying), false);

        // AND NOT LET THROUGH ACROSS THE OCEAN AFTER IT EITHER (#1388): the
        // let-through split families bound wholly on the other continent on
        // every failed walk out. The member is held for the walk out instead.
        ExitHearthFacts failed = farBind;
        failed.failedWalkSeconds = OFF_CONTINENT_HEARTH_AFTER_SECONDS;
        CheckStep("the stone stays withheld once the walk has failed for the whole bound",
                  ExitFailureHearthStep(failed), ExitHearthStep::Impossible);
        CheckText("and the member is held for the walk out, with the reason",
                  ExitHearthImpossibleReason(failed),
                  "hearthstone bound on map 1, not on map 0 where the exit door lets out, "
                  "so the stone is withheld and the member is held for the walk out (#1388)");
        CheckBool("and no rule lets it through",
                  OffContinentHearthLetThrough(failed), false);

        // A SEALED WING HEARTHS OUT (#1478). Measured on the dev realm
        // 2026-11-09: a family in Maraudon's purple wing, every boss credited,
        // 885 yards from the door with no survey node in reach, looped 65 EXIT
        // cycles and 321 exit_no_hearth rows because every stone was withheld.
        ExitHearthFacts sealed = farBind;
        sealed.failedWalkSeconds = SEALED_WALK_HEARTH_AFTER_SECONDS;
        CheckStep("a walk that has failed for the sealed bound casts the stone",
                  ExitFailureHearthStep(sealed), ExitHearthStep::Cast);
        CheckText("and nothing is impossible about it", ExitHearthImpossibleReason(sealed), "");
        CheckBool("the let-through is the rule that says so",
                  OffContinentHearthLetThrough(sealed), true);
        ExitHearthFacts almost = farBind;
        almost.failedWalkSeconds = SEALED_WALK_HEARTH_AFTER_SECONDS - 1;
        CheckStep("a walk still inside the bound keeps the withhold",
                  ExitFailureHearthStep(almost), ExitHearthStep::Impossible);
        ExitHearthFacts sealedSpent = sealed;
        sealedSpent.attempts = EXIT_HEARTH_ATTEMPTS;
        CheckStep("the let-through is bounded by the attempts",
                  ExitFailureHearthStep(sealedSpent), ExitHearthStep::Impossible);
        ExitHearthFacts sealedCooling = sealed;
        sealedCooling.onCooldown = true;
        CheckStep("a stone on cooldown is still impossible",
                  ExitFailureHearthStep(sealedCooling), ExitHearthStep::Impossible);

        // A STAND-IN GUEST GOES HOME TO ITS OWN BIND (#1427). Measured on the
        // dev realm 2026-11-08: a guildmate in a family's damage seat, bound
        // on map 1, was withheld its stone by the rule above, could not be
        // walked (a guest has no roster row for a travel aim), and was left
        // alone inside Blackrock Depths after its stand-in ended.
        ExitHearthFacts guest = failed;
        guest.standinGuest = true;
        CheckStep("a stand-in guest bound off the door's continent is cast for",
                  ExitFailureHearthStep(guest), ExitHearthStep::Cast);
        CheckText("and nothing is impossible about it", ExitHearthImpossibleReason(guest), "");
        ExitHearthFacts guestEarly = farBind;
        guestEarly.standinGuest = true;
        CheckStep("from the first failed walk, not after a bound",
                  ExitFailureHearthStep(guestEarly), ExitHearthStep::Cast);
        ExitHearthFacts guestCooling = guest;
        guestCooling.onCooldown = true;
        CheckStep("a guest's stone on cooldown is still impossible",
                  ExitFailureHearthStep(guestCooling), ExitHearthStep::Impossible);
        CheckStep("and a family member with the same facts is still held for the walk",
                  ExitFailureHearthStep(failed), ExitHearthStep::Impossible);

        ExitHearthFacts sameContinent = homeBind;
        sameContinent.failedWalkSeconds = OFF_CONTINENT_HEARTH_AFTER_SECONDS;
        CheckBool("a stone bound on the door's map needs no such rule",
                  OffContinentHearthLetThrough(sameContinent), false);

        ExitHearthFacts unknownDoor = unread;
        unknownDoor.failedWalkSeconds = OFF_CONTINENT_HEARTH_AFTER_SECONDS;
        CheckBool("nor does a caller with no door map",
                  OffContinentHearthLetThrough(unknownDoor), false);

        // The clock of failed walking outlives one failed EXIT: each one ends
        // the coordinator, and the next adopts the same party at the same door.
        std::int64_t const start = 1000;
        CheckBool("the first failure starts the clock",
                  ExitWalkFailingSince(0, 0, true, start) == start, true);
        CheckBool("the next failure on the same map keeps it",
                  ExitWalkFailingSince(start, start, true, start + 315) == start, true);
        CheckBool("a failure on another map starts it again",
                  ExitWalkFailingSince(start, start, false, start + 315) == start + 315, true);
        std::int64_t const later = start + EXIT_WALK_FAILING_GAP_SECONDS + 1;
        CheckBool("a failure long after the last starts it again",
                  ExitWalkFailingSince(start, start, true, later) == later, true);

        // A member sitting out is outside the run party, so neither hearth names
        // it, and left inside it keeps the next reset from ever being possible.
        CheckBool("a member sitting out keeps walking inside the bound",
                  SitOutHearthDue(OFF_CONTINENT_HEARTH_AFTER_SECONDS - 1, 0), false);
        CheckBool("its stone is asked for at the bound",
                  SitOutHearthDue(OFF_CONTINENT_HEARTH_AFTER_SECONDS, 0), true);
        CheckBool("and no longer once its attempts are spent",
                  SitOutHearthDue(OFF_CONTINENT_HEARTH_AFTER_SECONDS, EXIT_HEARTH_ATTEMPTS),
                  false);

        // The attempts bound is unchanged by the new rule.
        CheckBool("the attempts bound is still three", EXIT_HEARTH_ATTEMPTS == 3u, true);
        ExitHearthFacts lastTry = homeBind;
        lastTry.attempts = EXIT_HEARTH_ATTEMPTS - 1;
        CheckStep("the last attempt on the door's map is still cast",
                  ExitFailureHearthStep(lastTry), ExitHearthStep::Cast);
        lastTry.attempts = EXIT_HEARTH_ATTEMPTS;
        CheckStep("and spent attempts still stop it", ExitFailureHearthStep(lastTry),
                  ExitHearthStep::Impossible);
        CheckText("with the same reason as before", ExitHearthImpossibleReason(lastTry),
                  "hearth attempts spent");
    }

    // -- the family ------------------------------------------------------------
    {
        // Ragefire: the leader inside, four outside.
        std::vector<ExitHearthStep> const zug = {
            ExitHearthStep::Cast, ExitHearthStep::NotInside, ExitHearthStep::NotInside,
            ExitHearthStep::NotInside, ExitHearthStep::NotInside};
        CheckBool("one member cast for is a hearth in play", ExitFailureHearthInPlay(zug), true);
        CheckBool("which holds adoption back", ExitHearthHoldsAdoption(zug, 0), true);

        std::vector<ExitHearthStep> const nobody = {
            ExitHearthStep::Impossible, ExitHearthStep::NotInside, ExitHearthStep::Impossible};
        CheckBool("nobody able to hearth falls back to IDLE", ExitFailureHearthInPlay(nobody),
                  false);
        CheckBool("and adoption goes on as before", ExitHearthHoldsAdoption(nobody, 0), false);

        std::vector<ExitHearthStep> const allOut = {ExitHearthStep::NotInside,
                                                    ExitHearthStep::NotInside};
        CheckBool("nobody inside holds nothing", ExitHearthHoldsAdoption(allOut, 0), false);

        std::vector<ExitHearthStep> const held = {ExitHearthStep::StopFirst,
                                                  ExitHearthStep::Impossible};
        CheckBool("a member being stopped still holds adoption",
                  ExitHearthHoldsAdoption(held, 60), true);
        std::vector<ExitHearthStep> const waiting = {ExitHearthStep::Waiting};
        CheckBool("a member waited on still holds adoption",
                  ExitHearthHoldsAdoption(waiting, EXIT_HEARTH_EPISODE_SECONDS - 1), true);
        CheckBool("but never past the episode's ceiling",
                  ExitHearthHoldsAdoption(waiting, EXIT_HEARTH_EPISODE_SECONDS), false);
    }

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("test_exit_hearth: all passed\n");
    return 0;
}
