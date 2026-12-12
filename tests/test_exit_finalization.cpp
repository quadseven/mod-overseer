/*
 * A failed EXIT that the family hearthed out of ends with every member outside
 * the instance, and the run is finalized with the right outcome and reason.
 *
 * THE READING THIS EXISTS FOR, measured on the dev realm. A failed EXIT's walk
 * to the door gives up, every member still inside hearths out instead, and once
 * IDLE observes nobody left on the instance map it closes the run row: 'complete'
 * when CLEARING proved the run, 'stalled' when the clearing watchdog gave up,
 * 'evacuated' when the family's bags ended it, 'left' otherwise, and 'client_lost'
 * when the leader's client was lost. The episode is erased exactly once.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>
#include <vector>

using OverseerDecisions::ExitFinalized;
using OverseerDecisions::ExitFinalizationEffect;
using OverseerDecisions::ExitFinalizationReading;
using OverseerDecisions::ExitFinalizedMember;

namespace
{

int failures = 0;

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

ExitFinalizedMember Member(char const* name, bool outside)
{
    ExitFinalizedMember m;
    m.name = name;
    m.outside = outside;
    return m;
}

} // namespace

int main()
{
    // NOBODY LEFT: an empty roster is not proof of an exit, so the episode is
    // not over and there is no outcome or reason to record.
    {
        ExitFinalizationReading reading;
        ExitFinalizationEffect const effect = ExitFinalized(reading);
        CheckBool("an empty roster is not complete", effect.complete, false);
        CheckText("and no outcome", effect.outcome, "");
        CheckText("and no reason", effect.reason, "");
    }

    // A MEMBER STILL INSIDE holds the episode open, however clear the run was.
    {
        ExitFinalizationReading reading;
        reading.members = {Member("Leader", true), Member("Straggler", false)};
        reading.provedComplete = true;
        ExitFinalizationEffect const effect = ExitFinalized(reading);
        CheckBool("one inside member keeps the episode open", effect.complete, false);
        CheckText("and no outcome yet", effect.outcome, "");
        CheckText("and no reason yet", effect.reason, "");
    }

    // EVERYBODY OUT, THE RUN PROVED ITSELF COMPLETE: CLEARING credited every
    // encounter, so the row says 'complete' and the reason is the recovery line.
    {
        ExitFinalizationReading reading;
        reading.members = {Member("Leader", true), Member("Second", true)};
        reading.provedComplete = true;
        ExitFinalizationEffect const effect = ExitFinalized(reading);
        CheckBool("everybody outside is complete", effect.complete, true);
        CheckText("the outcome is complete", effect.outcome, "complete");
        CheckText("and the recovery reason", effect.reason,
                  "the failed exit recovered by hearth; every member is outside");
    }

    // EVERYBODY OUT, THE RUN STALLED: the clearing watchdog gave up, so the row
    // says 'stalled' and the reason is the stall, not the recovery line.
    {
        ExitFinalizationReading reading;
        reading.members = {Member("Leader", true), Member("Second", true)};
        reading.stalled = true;
        reading.stalledReason = "dungeon clear stopped: the party never became ready after 180s";
        ExitFinalizationEffect const effect = ExitFinalized(reading);
        CheckBool("everybody outside is complete", effect.complete, true);
        CheckText("the outcome is stalled", effect.outcome, "stalled");
        CheckText("the reason is the stall, not the recovery line", effect.reason,
                  "dungeon clear stopped: the party never became ready after 180s");
    }

    // EVERYBODY OUT, BAGS ENDED IT: 'evacuated' so the campaign counter does not
    // spend a slot on a run that killed nothing.
    {
        ExitFinalizationReading reading;
        reading.members = {Member("Leader", true), Member("Second", true)};
        reading.evacuated = true;
        ExitFinalizationEffect const effect = ExitFinalized(reading);
        CheckBool("everybody outside is complete", effect.complete, true);
        CheckText("the outcome is evacuated", effect.outcome, "evacuated");
        CheckText("and the recovery reason", effect.reason,
                  "the failed exit recovered by hearth; every member is outside");
    }

    // EVERYBODY OUT, THE LEADER'S CLIENT WAS LOST: 'client_lost' wins over the
    // other outcome words.
    {
        ExitFinalizationReading reading;
        reading.members = {Member("Leader", true), Member("Second", true)};
        reading.leaderClientLost = true;
        reading.provedComplete = true;
        ExitFinalizationEffect const effect = ExitFinalized(reading);
        CheckBool("everybody outside is complete", effect.complete, true);
        CheckText("the outcome is client_lost", effect.outcome, "client_lost");
        CheckText("and the recovery reason", effect.reason,
                  "the failed exit recovered by hearth; every member is outside");
    }

    // EVERYBODY OUT, PLAIN: no completion, no stall, no evacuation - 'left'.
    {
        ExitFinalizationReading reading;
        reading.members = {Member("Leader", true), Member("Second", true)};
        ExitFinalizationEffect const effect = ExitFinalized(reading);
        CheckBool("everybody outside is complete", effect.complete, true);
        CheckText("the outcome is left", effect.outcome, "left");
        CheckText("and the recovery reason", effect.reason,
                  "the failed exit recovered by hearth; every member is outside");
    }

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("test_exit_finalization: all passed\n");
    return 0;
}
