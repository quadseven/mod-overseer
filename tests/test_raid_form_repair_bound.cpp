/*
 * The pre-FORM repair gate is bounded (mod-overseer#1757). Before FORM a raid
 * order walks every seat under the repair floor to a repairer and holds the run
 * in IDLE while any of them is still walking. A seat this module does not steer
 * never walked, and a walk that failed on the way never arrived, so one seat
 * could hold the whole order in IDLE with no end.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else; the gate's
 * module (src/overseer_raid_prep_gates.h, #1840) and the adapter's wiring are
 * pinned by reading their source.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::RAID_HOLD_WAIT_SECONDS;
using OverseerDecisions::RaidFormRepairStep;
using OverseerDecisions::RaidPreFormRepairStep;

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

// The text between two markers, so a pin reads only the gate it is about.
std::string Between(std::string const& text, char const* from, char const* to)
{
    std::size_t const start = text.find(from);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find(to, start);
    if (end == std::string::npos)
        return std::string();
    return text.substr(start, end - start);
}
}  // namespace

int main()
{
    unsigned const floor = 70;

    // A seat at or over the floor is ready, whatever else holds.
    Check("a seat at the floor is ready",
          RaidPreFormRepairStep(70, floor, 0, false, true) == RaidFormRepairStep::Ready);
    Check("a seat over the floor is ready after the wait too",
          RaidPreFormRepairStep(90, floor, RAID_HOLD_WAIT_SECONDS * 4, false, false) ==
              RaidFormRepairStep::Ready);

    // Under the floor with a repairer in reach: repaired, at any time.
    Check("a seat at a repairer is repaired",
          RaidPreFormRepairStep(40, floor, 0, true, true) == RaidFormRepairStep::Repair);
    Check("a seat that reached a repairer at the bound is still repaired",
          RaidPreFormRepairStep(40, floor, RAID_HOLD_WAIT_SECONDS, true, true) ==
              RaidFormRepairStep::Repair);
    Check("a seat the module does not steer, already at a repairer, is repaired",
          RaidPreFormRepairStep(40, floor, 0, true, false) == RaidFormRepairStep::Repair);

    // Under the floor with none in reach: walked, until the gate's wait ends.
    Check("a movable seat out of reach walks",
          RaidPreFormRepairStep(40, floor, 0, false, true) == RaidFormRepairStep::Walk);
    Check("it still walks one second before the bound",
          RaidPreFormRepairStep(40, floor, RAID_HOLD_WAIT_SECONDS - 1, false, true) ==
              RaidFormRepairStep::Walk);

    // THE DEFECT: the walk that never arrives held the order for ever.
    Check("a walk that has not arrived by the bound is given up on",
          RaidPreFormRepairStep(40, floor, RAID_HOLD_WAIT_SECONDS, false, true) ==
              RaidFormRepairStep::TimedOut);
    Check("and stays given up on long after",
          RaidPreFormRepairStep(40, floor, 6L * 3600L, false, true) ==
              RaidFormRepairStep::TimedOut);

    // THE DEFECT: a seat nothing steers was given an aim nothing carried out.
    Check("a seat the module does not steer is not waited for",
          RaidPreFormRepairStep(40, floor, 0, false, false) == RaidFormRepairStep::Unmovable);
    Check("nor after the bound",
          RaidPreFormRepairStep(40, floor, RAID_HOLD_WAIT_SECONDS, false, false) ==
              RaidFormRepairStep::Unmovable);

    // The gate's bookkeeping lives in the Raid Preparation Gates module
    // (#1840); its multi-poll behaviour is proven in test_raid_prep_gates.cpp.
    // These pins check the module asks the decision, latches each give-up
    // branch, and runs its clock from the first poll it held to the first it
    // did not; and that the adapter feeds it the seats and applies its answer.
    std::ifstream moduleIn("src/overseer_raid_prep_gates.h");
    std::string const module((std::istreambuf_iterator<char>(moduleIn)),
                             std::istreambuf_iterator<char>());
    std::string const gate = Between(module, "inline RaidPrepEffects StepPreFormRepairGates(",
                                     "inline RaidPrepEffects StepBagRoomGates(");
    Check("the pre-FORM repair gate is found in the module", !gate.empty());
    Check("the gate asks RaidPreFormRepairStep",
          Has(gate, "RaidPreFormRepairStep(") && Has(gate, "held"));
    Check("an unmovable seat is named and marked done",
          Has(gate, "RaidFormRepairStep::Unmovable") && Has(gate, "does not steer it"));
    Check("a timed-out walk is named and marked done",
          Has(gate, "RaidFormRepairStep::TimedOut") && Has(gate, "gave up the pre-FORM"));
    // Each branch that gives up on a seat latches it as done for the order, so a
    // later poll skips it rather than naming it again. Each is read from its own
    // test to its own continue, so the insert in the other branch or in the
    // repair path below cannot stand in for a missing one.
    std::string const unmovableBranch =
        Between(gate, "if (step == RaidFormRepairStep::Unmovable)", "continue;");
    Check("the unmovable branch is found", !unmovableBranch.empty());
    Check("the unmovable branch marks the seat done for the order",
          Has(unmovableBranch, "state.repairAttempted.insert(seat.name);") &&
              Has(unmovableBranch, "releaseRepairIfCurrent = true;"));
    std::string const timedOutBranch =
        Between(gate, "if (step == RaidFormRepairStep::TimedOut)", "continue;");
    Check("the timed-out branch is found", !timedOutBranch.empty());
    Check("the timed-out branch marks the seat done for the order",
          Has(timedOutBranch, "state.repairAttempted.insert(seat.name);") &&
              Has(timedOutBranch, "releaseRepairIfCurrent = true;"));
    Check("only a walk holds the order", Has(gate, "if (step == RaidFormRepairStep::Walk)"));
    Check("the clock starts on the first poll the gate holds",
          Has(gate, "else if (!state.repairGateSince)") &&
              Has(gate, "state.repairGateSince = reading.now;"));
    Check("the clock clears on the first poll the gate does not hold",
          Has(gate, "if (!effects.hold)\n        state.repairGateSince = 0;"));
    Check("the clock lives on the run's gate state", Has(module, "std::time_t repairGateSince{0};"));

    std::ifstream in("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
    std::string const adapter =
        Between(source, "REPAIR BEFORE FORM.", "// BAG ROOM BEFORE FORM (#1461).");
    Check("the pre-FORM repair gate is found in the adapter", !adapter.empty());
    Check("the adapter delegates to the module",
          Has(adapter, "OverseerDecisions::RaidPrepGateKind::PreFormRepair") &&
              Has(adapter, "StepPrepGates(run.prep, formRepair)"));
    Check("the adapter reads whether the module steers the seat",
          Has(adapter, "Steerable(member)"));
    Check("the run holds only while the module holds",
          Has(adapter, "bool const repairPending = formRepairEffects.hold;"));
    Check("only the gate's own repair aim is released",
          Has(source, "_travelAims.ReleaseIfCurrent(name, \"repair\", effect.reason);"));
    Check("the gate state lives on the run",
          Has(source, "OverseerDecisions::RaidPrepGateState prep;"));

    if (failures)
        return 1;
    std::printf("ok\n");
    return 0;
}
