/*
 * Characterization tests for the Raid Preparation Gates module (#1840).
 *
 * The three gates used to live inline in DriveRaidRun and DriveRaidBagRoom.
 * Every recent regression there was multi-poll bookkeeping: a give-up branch
 * that forgot to latch the seat (#1760), or a timed-out bag-room gate that
 * released the seat on every poll while the run waited in IDLE (#1767). These
 * tests drive the module's own state across polls, with no worldserver.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_raid_prep_gates.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace OverseerDecisions;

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

bool HasLog(RaidPrepEffects const& effects, char const* needle)
{
    for (RaidPrepLog const& log : effects.logs)
        if (log.text.find(needle) != std::string::npos)
            return true;
    return false;
}

int CountLogs(RaidPrepEffects const& effects, char const* needle)
{
    int count = 0;
    for (RaidPrepLog const& log : effects.logs)
        if (log.text.find(needle) != std::string::npos)
            ++count;
    return count;
}

RaidPrepSeatReading Seat(std::string const& name)
{
    RaidPrepSeatReading seat;
    seat.name = name;
    seat.present = true;
    seat.alive = true;
    seat.movable = true;
    seat.lowestDurabilityPct = 100;
    seat.freeSlots = 20;
    return seat;
}

RaidPrepReading Reading(RaidPrepGateKind kind, std::time_t now,
                        std::vector<RaidPrepSeatReading> seats)
{
    RaidPrepReading reading;
    reading.kind = kind;
    reading.family = "family";
    reading.now = now;
    reading.ordered = true;
    reading.active = true;
    reading.seats = std::move(seats);
    return reading;
}

// A pre-FORM reading with the repair floor set, so a seat under it needs
// repair. The default floor of 0 disables the gate.
RaidPrepReading PreForm(std::time_t now, std::vector<RaidPrepSeatReading> seats)
{
    RaidPrepReading reading = Reading(RaidPrepGateKind::PreFormRepair, now, std::move(seats));
    reading.floorPct = 70;
    return reading;
}

// The adapter's brain step: record whether the module asked for a change, and
// report it accepted or refused the same way the world adapter does.
void ApplyBrain(RaidPrepEffects const& effects, RaidPrepGateState& state,
                std::time_t now, bool accepted)
{
    if (effects.brainChangeRequested)
        RecordRaidPrepBrainAnswer(state, effects.pauseBrain, accepted, now);
}

constexpr std::time_t T0 = 1794000000;

// ---- pre-FORM repair gate ------------------------------------------------

void PreFormBothGiveUpBranchesLatchTheSeat()
{
    {
        RaidPrepGateState state;
        RaidPrepSeatReading seat = Seat("walker");
        seat.lowestDurabilityPct = 40;
        seat.repairerInReach = false;

        RaidPrepEffects first =
            StepPrepGates(state, PreForm(T0, {seat}));
        Check("a pre-FORM walk holds FORM", first.hold);
        Check("a pre-FORM walk claims the repair aim",
              first.seats.size() == 1 && first.seats[0].claimRepair);

        RaidPrepReading late =
            PreForm(T0 + RAID_HOLD_WAIT_SECONDS, {seat});
        RaidPrepEffects timedOut = StepPrepGates(state, late);
        Check("a pre-FORM walk that never arrived stops holding FORM", !timedOut.hold);
        Check("a timed-out pre-FORM walk releases only its own repair aim",
              timedOut.seats.size() == 1 && timedOut.seats[0].releaseRepairIfCurrent);
        Check("the timed-out branch latches the seat attempted",
              state.repairAttempted.count("walker") == 1);
        Check("the timeout is named in the log", HasLog(timedOut, "gave up the pre-FORM"));
        Check("the timeout is named once", CountLogs(timedOut, "gave up the pre-FORM") == 1);

        RaidPrepEffects later = StepPrepGates(
            state, PreForm(T0 + 1200, {seat}));
        Check("a latched seat is not walked, released, or named again",
              later.seats.empty() && later.logs.empty() && !later.hold);
    }

    {
        RaidPrepGateState state;
        RaidPrepSeatReading seat = Seat("unmovable");
        seat.lowestDurabilityPct = 40;
        seat.movable = false;
        seat.repairerInReach = false;

        RaidPrepEffects first =
            StepPrepGates(state, PreForm(T0, {seat}));
        Check("an unmovable pre-FORM seat does not hold FORM", !first.hold);
        Check("the unmovable branch releases the repair aim",
              first.seats.size() == 1 && first.seats[0].releaseRepairIfCurrent);
        Check("the unmovable branch latches the seat attempted",
              state.repairAttempted.count("unmovable") == 1);
        Check("the unmovable seat is named once", HasLog(first, "does not steer it"));

        RaidPrepEffects later = StepPrepGates(
            state, PreForm(T0 + 60, {seat}));
        Check("an unmovable seat is never named again", later.seats.empty() && later.logs.empty());
    }
}

// ---- bag-room gate -------------------------------------------------------

void BagTimeoutSettlesOnceWhileIdle()
{
    RaidPrepGateState state;
    RaidPrepSeatReading seat = Seat("packrat");
    seat.freeSlots = 2;
    seat.vendorInReach = false;
    unsigned const gateKey = RAID_PREP_NO_KEY - 1;
    unsigned const floor = 6;

    RaidPrepReading base = Reading(RaidPrepGateKind::BagRoom, T0, {seat});
    base.gateKey = gateKey;
    base.floorPct = floor;

    RaidPrepEffects walk = StepPrepGates(state, base);
    Check("a bag-room seat under the floor holds the pull", walk.hold);
    Check("it is walked to a vendor", walk.seats.size() == 1 && walk.seats[0].claimVendor);

    int timeouts = 0;
    int aimReleases = 0;
    int warned = 0;
    for (int poll = 0; poll < 300; ++poll)
    {
        RaidPrepReading reading = base;
        reading.now = T0 + RAID_HOLD_WAIT_SECONDS + poll * 5;
        RaidPrepEffects effects = StepPrepGates(state, reading);
        if (HasLog(effects, "could not free bag room"))
            ++warned;
        for (RaidPrepSeatEffect const& effect : effects.seats)
            if (effect.releaseBagAim)
                ++aimReleases;
        if (!effects.hold)
            ++timeouts;
    }
    Check("the bag timeout is answered exactly once while the run holds IDLE",
          state.bagTimedOutSaid.count("packrat") == 1);
    Check("the bag timeout names the seat once", warned == 1);
    Check("the timed-out seat's travel aim is released exactly once", aimReleases == 1);
    Check("the gate stops holding the pull after its wait", timeouts == 300);

    RaidPrepReading changed = base;
    changed.seats[0].freeSlots = 3;
    changed.now = T0 + 9000;
    RaidPrepEffects again = StepPrepGates(state, changed);
    Check("a changed free-slot count answers the timeout once more",
          HasLog(again, "could not free bag room") && state.bagTimedOutSaid["packrat"] == 3);

    RaidPrepEffects settled = StepPrepGates(state, changed);
    Check("and is settled on the next poll",
          !HasLog(settled, "could not free bag room"));
}

void BagRestartsOnANewKey()
{
    RaidPrepGateState state;
    RaidPrepSeatReading seat = Seat("packrat");
    seat.freeSlots = 2;
    unsigned const floor = 6;

    RaidPrepReading first = Reading(RaidPrepGateKind::BagRoom, T0, {seat});
    first.gateKey = RAID_PREP_NO_KEY - 1;
    first.floorPct = floor;
    StepPrepGates(state, first);

    RaidPrepReading timedOut = first;
    timedOut.now = T0 + RAID_HOLD_WAIT_SECONDS;
    Check("the first gate times out once",
          HasLog(StepPrepGates(state, timedOut), "could not free bag room"));

    RaidPrepReading nextBoss = timedOut;
    nextBoss.gateKey = 3;
    RaidPrepEffects restarted = StepPrepGates(state, nextBoss);
    Check("a new boss count restarts the gate's clock",
          restarted.hold && !HasLog(restarted, "could not free bag room"));

    RaidPrepReading nextTimeout = nextBoss;
    nextTimeout.now = nextBoss.now + RAID_HOLD_WAIT_SECONDS;
    Check("the restarted gate times out again after a fresh bound",
          HasLog(StepPrepGates(state, nextTimeout), "could not free bag room"));

    RaidPrepReading after = nextTimeout;
    after.now = nextTimeout.now + 5;
    Check("the restarted gate then settles",
          !HasLog(StepPrepGates(state, after), "could not free bag room"));
}

// ---- pre-pull gate -------------------------------------------------------

RaidPrepReading Pull(std::time_t now, unsigned bossesDone,
                     std::vector<RaidPrepSeatReading> seats)
{
    RaidPrepReading reading = Reading(RaidPrepGateKind::PrePull, now, std::move(seats));
    reading.gateKey = bossesDone;
    reading.floorPct = 70;
    reading.clearPhase = true;
    reading.hasHead = true;
    return reading;
}

void PrePullBrainPausesBeforeMajordomoAndResumes()
{
    RaidPrepGateState state;
    RaidPrepSeatReading seat = Seat("tank");
    seat.lowestDurabilityPct = 40;
    seat.repairerInReach = false;

    RaidPrepEffects first = StepPrepGates(state, Pull(T0, 8, {seat}));
    Check("a short seat before Majordomo holds the pull", first.hold);
    Check("the seat is walked to a repairer",
          first.seats.size() == 1 && first.seats[0].claimRepair);
    Check("the brain is paused for the hold",
          first.brainChangeRequested && first.pauseBrain);
    ApplyBrain(first, state, T0, true);

    RaidPrepEffects second = StepPrepGates(state, Pull(T0 + 5, 8, {seat}));
    Check("the paused brain is not asked again", !second.brainChangeRequested);

    RaidPrepEffects timedOut = StepPrepGates(state, Pull(T0 + 300, 8, {seat}));
    Check("the repair hold times out once", HasLog(timedOut, "timed out after 300 seconds"));
    Check("the timed-out hold resumes the brain",
          timedOut.brainChangeRequested && !timedOut.pauseBrain);
    Check("the timed-out hold is named once",
          CountLogs(timedOut, "timed out after 300 seconds") == 1);
    ApplyBrain(timedOut, state, T0 + 300, true);

    RaidPrepEffects later = StepPrepGates(state, Pull(T0 + 305, 8, {seat}));
    Check("the decision is not said again", !HasLog(later, "timed out after 300 seconds"));
    Check("the resumed brain is not resumed again", !later.brainChangeRequested);

    // A bag-room hold still standing when the repair bound expires keeps the
    // run holding, but the brain resumes: a timed-out pull never stays paused.
    RaidPrepGateState bagState;
    RaidPrepReading bagFirst = Pull(T0, 9, {seat});
    bagFirst.bagHold = true;
    RaidPrepEffects bagPaused = StepPrepGates(bagState, bagFirst);
    Check("a bag hold before Ragnaros pauses the brain",
          bagPaused.hold && bagPaused.brainChangeRequested && bagPaused.pauseBrain);
    ApplyBrain(bagPaused, bagState, T0, true);
    RaidPrepReading bagLate = Pull(T0 + 300, 9, {seat});
    bagLate.bagHold = true;
    RaidPrepEffects bagTimedOut = StepPrepGates(bagState, bagLate);
    Check("the bag hold still holds after the repair bound", bagTimedOut.hold);
    Check("the brain resumes once the repair bound expires, even under a bag hold",
          bagTimedOut.brainChangeRequested && !bagTimedOut.pauseBrain);
}

void PrePullBrainResumesWhenTheLastSeatIsReady()
{
    RaidPrepGateState state;
    RaidPrepSeatReading shortSeat = Seat("tank");
    shortSeat.lowestDurabilityPct = 40;
    shortSeat.repairerInReach = true;

    RaidPrepEffects paused = StepPrepGates(state, Pull(T0, 9, {shortSeat}));
    Check("Ragnaros pauses the brain while a seat is short",
          paused.brainChangeRequested && paused.pauseBrain);
    ApplyBrain(paused, state, T0, true);

    RaidPrepSeatReading ready = shortSeat;
    ready.lowestDurabilityPct = 90;
    RaidPrepEffects resumed = StepPrepGates(state, Pull(T0 + 5, 9, {ready}));
    Check("a ready lineup resumes the brain",
          resumed.brainChangeRequested && !resumed.pauseBrain);
    Check("the completed hold is named once", HasLog(resumed, "repair hold before encounter 10 complete"));
    ApplyBrain(resumed, state, T0 + 5, true);
    Check("the brain is recorded resumed", !state.brainPaused);
}

void PrePullBrainRetriesAfterRefusal()
{
    RaidPrepGateState state;
    RaidPrepSeatReading seat = Seat("tank");
    seat.lowestDurabilityPct = 40;
    seat.repairerInReach = false;

    RaidPrepEffects refused = StepPrepGates(state, Pull(T0, 8, {seat}));
    Check("the first pause is requested", refused.brainChangeRequested && refused.pauseBrain);
    ApplyBrain(refused, state, T0, false);
    Check("a refusal is remembered", state.brainRefusedAt == T0);

    RaidPrepEffects soon = StepPrepGates(state, Pull(T0 + 10, 8, {seat}));
    Check("a refusal is not retried inside the retry window", !soon.brainChangeRequested);

    RaidPrepEffects retry = StepPrepGates(
        state, Pull(T0 + RAID_PREP_BRAIN_RETRY_SECONDS, 8, {seat}));
    Check("a refusal is retried after the window",
          retry.brainChangeRequested && retry.pauseBrain);
}

// The live fault before Majordomo: the pause was asked, one of forty refused, the
// refusal was written down as "not paused", and the resume was never sent.
void PrePullPauseThatMayHaveLandedIsAlwaysLifted()
{
    RaidPrepSeatReading shortSeat = Seat("tank");
    shortSeat.lowestDurabilityPct = 40;
    shortSeat.repairerInReach = false;
    RaidPrepSeatReading ready = shortSeat;
    ready.lowestDurabilityPct = 90;

    {
        RaidPrepGateState state;
        ApplyBrain(StepPrepGates(state, Pull(T0, 8, {shortSeat})), state, T0, false);
        std::time_t const later = T0 + RAID_PREP_BRAIN_RETRY_SECONDS;
        RaidPrepEffects const lifted = StepPrepGates(state, Pull(later, 8, {ready}));
        Check("a refused pause is lifted all the same",
              lifted.brainChangeRequested && !lifted.pauseBrain);
        ApplyBrain(lifted, state, later, false);
        std::time_t const again = later + RAID_PREP_BRAIN_RETRY_SECONDS;
        RaidPrepEffects const retried = StepPrepGates(state, Pull(again, 8, {ready}));
        Check("a refused resume is asked again", retried.brainChangeRequested && !retried.pauseBrain);
        ApplyBrain(retried, state, again, true);
        Check("once lifted nothing more is asked",
              !StepPrepGates(state, Pull(again + RAID_PREP_BRAIN_RETRY_SECONDS, 8, {ready}))
                   .brainChangeRequested);
    }
    {
        // The next boss starts a new gate. A pause of the last one is not forgotten.
        RaidPrepGateState state;
        ApplyBrain(StepPrepGates(state, Pull(T0, 8, {shortSeat})), state, T0, true);
        RaidPrepEffects const next = StepPrepGates(state, Pull(T0 + 5, 9, {ready}));
        Check("a pause outlives its gate until it is lifted",
              next.brainChangeRequested && !next.pauseBrain);
    }
    {
        RaidPrepGateState state;
        Check("a raid that never paused is sent no resume",
              !StepPrepGates(state, Pull(T0, 8, {ready})).brainChangeRequested);
    }
}

// The stall clock of CLEAR runs five minutes, as long as a repair hold may take.
// A hold the run itself asked for is no stall, and it is bounded.
void PrePullHoldStopsTheStallClockForItsOwnTimeOnly()
{
    RaidPrepGateState state;
    RaidPrepSeatReading shortSeat = Seat("tank");
    shortSeat.lowestDurabilityPct = 40;
    shortSeat.repairerInReach = false;
    Check("a hold stops the clock",
          RaidPrepHoldsPull(StepPrepGates(state, Pull(T0, 8, {shortSeat}))));
    Check("still inside its time",
          RaidPrepHoldsPull(StepPrepGates(state, Pull(T0 + 299, 8, {shortSeat}))));
    Check("a hold past its time lets the clock run",
          !RaidPrepHoldsPull(StepPrepGates(state, Pull(T0 + 301, 8, {shortSeat}))));
    Check("no hold, no stop",
          !RaidPrepHoldsPull(StepPrepGates(state, Pull(T0 + 302, 3, {shortSeat}))));
}

void PrePullConsumablesHoldOnceAndLogNothingToUseOnce()
{
    RaidPrepGateState state;
    RaidPrepSeatReading drinker = Seat("drinker");
    drinker.lowestDurabilityPct = 100;
    drinker.carried[RaidConsumableTable()[0].itemEntry] = 1;
    RaidPrepSeatReading empty = Seat("empty");
    empty.lowestDurabilityPct = 100;

    RaidPrepEffects first = StepPrepGates(state, Pull(T0, 8, {drinker, empty}));
    Check("a carried consumable holds the pull", first.hold);
    bool used = false;
    for (RaidPrepSeatEffect const& effect : first.seats)
        if (effect.useConsumable)
            used = true;
    Check("the module asks the adapter to use the consumable", used);
    Check("a seat with nothing to use is named once", HasLog(first, "has nothing to use"));

    RaidPrepEffects again = StepPrepGates(state, Pull(T0 + 5, 8, {drinker, empty}));
    Check("the nothing-to-use line is not repeated", !HasLog(again, "has nothing to use"));
}

void PrePullIgnoresOtherBosses()
{
    RaidPrepGateState state;
    RaidPrepSeatReading seat = Seat("tank");
    seat.lowestDurabilityPct = 40;
    RaidPrepEffects before = StepPrepGates(state, Pull(T0, 4, {seat}));
    Check("a short seat before an ordinary boss does not hold the pull",
          !before.hold && before.seats.empty() && before.logs.empty());
    Check("nor touches the brain", !before.brainChangeRequested);
}

void DispatcherRoutesEveryGate()
{
    RaidPrepGateState state;
    RaidPrepSeatReading seat = Seat("a");
    seat.lowestDurabilityPct = 40;
    seat.repairerInReach = false;
    Check("the dispatcher runs the pre-FORM gate",
          StepPrepGates(state, PreForm(T0, {seat})).hold);
    state = RaidPrepGateState{};
    seat.freeSlots = 2;
    RaidPrepReading bag = Reading(RaidPrepGateKind::BagRoom, T0, {seat});
    bag.floorPct = 6;
    Check("the dispatcher runs the bag gate",
          StepPrepGates(state, bag).hold);
    state = RaidPrepGateState{};
    Check("the dispatcher runs the pre-pull gate",
          StepPrepGates(state, Pull(T0, 8, {seat})).hold);
}

}  // namespace

int main()
{
    PreFormBothGiveUpBranchesLatchTheSeat();
    BagTimeoutSettlesOnceWhileIdle();
    BagRestartsOnANewKey();
    PrePullBrainPausesBeforeMajordomoAndResumes();
    PrePullBrainResumesWhenTheLastSeatIsReady();
    PrePullBrainRetriesAfterRefusal();
    PrePullPauseThatMayHaveLandedIsAlwaysLifted();
    PrePullHoldStopsTheStallClockForItsOwnTimeOnly();
    PrePullConsumablesHoldOnceAndLogNothingToUseOnce();
    PrePullIgnoresOtherBosses();
    DispatcherRoutesEveryGate();

    if (failures)
        return 1;
    std::printf("ok\n");
    return 0;
}
