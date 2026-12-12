/*
 * A raid bag-room gate that has timed out answers the timeout once per seat
 * (mod-overseer#1767). A run that waits in IDLE (the head has no game client)
 * re-enters the gate on every poll and the gate's clock never restarts, so a
 * seat still under the floor used to answer TimedOut on every poll, and each
 * answer released the seat's travel aim and counter hold again, ending the
 * errand the town trip had opened in between.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

using OverseerDecisions::RAID_HOLD_WAIT_SECONDS;
using OverseerDecisions::RaidBagStep;
using OverseerDecisions::RaidSeatBagStep;

namespace
{
int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

bool Has(std::string const& text, char const* needle)
{
    return text.find(needle) != std::string::npos;
}

// What the adapter keeps per gate: the free slots a seat had when it was
// answered TimedOut. Returns the step and records the answer the way the
// adapter does.
RaidBagStep Poll(std::map<std::string, unsigned>& released, std::string const& seat,
                 unsigned freeSlots, unsigned floor, long heldSeconds)
{
    auto const found = released.find(seat);
    bool const already = found != released.end() && found->second == freeSlots;
    RaidBagStep const step =
        RaidSeatBagStep(freeSlots, floor, heldSeconds, false, true, already);
    if (step == RaidBagStep::TimedOut)
        released[seat] = freeSlots;
    return step;
}
}  // namespace

int main()
{
    unsigned const floor = 6;
    std::map<std::string, unsigned> released;

    // Before the wait: as before.
    Check("a seat under the floor walks before the wait",
          Poll(released, "a", 2, floor, 10) == RaidBagStep::Walk);

    // The timeout, then a run that stays in IDLE for 1500 more polls.
    unsigned timedOut = 0;
    unsigned settled = 0;
    for (long poll = 0; poll < 1501; ++poll)
    {
        RaidBagStep const step =
            Poll(released, "a", 2, floor, RAID_HOLD_WAIT_SECONDS + poll * 5);
        if (step == RaidBagStep::TimedOut)
            ++timedOut;
        else if (step == RaidBagStep::Settled)
            ++settled;
    }
    Check("the timeout is answered exactly once while the run holds IDLE", timedOut == 1);
    Check("every later poll of the same gate is settled", settled == 1500);

    // A relevant change re-arms it once.
    Check("a change in the seat's free slots answers the timeout once more",
          Poll(released, "a", 3, floor, RAID_HOLD_WAIT_SECONDS + 9000) == RaidBagStep::TimedOut);
    Check("and is then settled again",
          Poll(released, "a", 3, floor, RAID_HOLD_WAIT_SECONDS + 9005) == RaidBagStep::Settled);

    // A fresh gate (the adapter clears the map) times out once again.
    released.clear();
    Check("a restarted gate times out once more",
          Poll(released, "a", 2, floor, RAID_HOLD_WAIT_SECONDS) == RaidBagStep::TimedOut);

    // Other seats and steps are untouched.
    Check("a second seat is answered on its own",
          Poll(released, "b", 0, floor, RAID_HOLD_WAIT_SECONDS + 1) == RaidBagStep::TimedOut);
    Check("a ready seat stays ready", RaidSeatBagStep(floor, floor, RAID_HOLD_WAIT_SECONDS + 1,
                                                     false, true, true) == RaidBagStep::Ready);
    Check("an unmovable seat stays unmovable",
          RaidSeatBagStep(2, floor, RAID_HOLD_WAIT_SECONDS + 1, false, false, true) ==
              RaidBagStep::Unmovable);
    Check("before the wait the already-answered flag changes nothing",
          RaidSeatBagStep(2, floor, 10, true, true, true) == RaidBagStep::Stand);
    Check("the default still times out",
          RaidSeatBagStep(2, floor, RAID_HOLD_WAIT_SECONDS, true) == RaidBagStep::TimedOut);

    // The gate's module (#1840) hands the decision what it already released,
    // and the settled step does nothing; the adapter delegates to it.
    std::ifstream moduleIn("src/overseer_raid_prep_gates.h");
    std::string const module((std::istreambuf_iterator<char>(moduleIn)),
                             std::istreambuf_iterator<char>());
    Check("the module passes what it already released for the seat",
          Has(module, "seat.movable,\n            timedOutAlready);"));
    Check("the module keeps the free slots a seat timed out at",
          Has(module, "state.bagTimedOutSaid[seat.name] = seat.freeSlots;"));
    Check("the settled step is handled", Has(module, "RaidBagStep::Settled:"));
    std::ifstream in("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
    Check("the adapter's bag gate delegates to the module",
          Has(source, "OverseerDecisions::RaidPrepGateKind::BagRoom") &&
              Has(source, "OverseerDecisions::StepPrepGates(run.prep, reading)"));

    if (failures)
        return 1;
    std::printf("ok\n");
    return 0;
}
