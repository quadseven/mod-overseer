#ifndef OVERSEER_RAID_PREP_GATES_H
#define OVERSEER_RAID_PREP_GATES_H

// RAID PREPARATION GATES (#1840).
//
// Three seat-preparation loops used to live inline in DriveRaidRun and
// DriveRaidBagRoom: the pre-FORM repair gate, the pre-FORM and post-boss
// bag-room gate, and the pre-pull repair, consumable, and dungeon-brain hold
// before Majordomo Executus and Ragnaros. They share one shape: read every
// seat, bound the wait, mark a seat attempted when it is given up on, release
// exactly once when the bound expires, and hold the run while any seat still
// owes an action.
//
// Every regression in this area (#1758, #1760, #1767, #1768, #1799) was in the
// multi-poll bookkeeping, not in a single-poll verdict: a give-up branch that
// forgot to latch the seat, or a timed-out gate that released the seat on every
// poll while the run waited in IDLE. This header owns that bookkeeping. The
// adapter only reads the world and applies the returned effects.
//
// No AzerothCore include. tests/test_raid_prep_gates.cpp compiles this with
// src/overseer_decisions.cpp and nothing else.

#include "overseer_decisions.h"

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace OverseerDecisions
{

// A gate that has not been keyed yet. The pre-FORM bag-room gate uses
// NO_KEY - 1 so it cannot collide with a boss count, matching the adapter's
// old sentinel.
constexpr unsigned RAID_PREP_NO_KEY = static_cast<unsigned>(~0u);

// The dungeon-brain pause request is retried no more often than this after a
// refusal, so a bot that will not take `dc pause` is not asked every poll.
constexpr long RAID_PREP_BRAIN_RETRY_SECONDS = 30;

enum class RaidPrepGateKind : std::uint8_t
{
    PreFormRepair,
    BagRoom,
    PrePull,
};

// One seat as the adapter reads it for this poll. A seat that is not in the
// world is still listed, because the gates name it and latch it as attempted.
struct RaidPrepSeatReading
{
    std::string name;
    bool present{false};
    bool alive{true};
    bool movable{true};
    bool inCombat{false};
    unsigned lowestDurabilityPct{100};
    unsigned freeSlots{0};
    bool repairerInReach{false};
    bool vendorInReach{false};
    std::map<std::uint32_t, unsigned> carried;
    std::map<std::uint32_t, long> auraSecondsLeft;
};

struct RaidPrepReading
{
    RaidPrepGateKind kind{RaidPrepGateKind::PreFormRepair};
    std::string family;
    // The bag gate key (a boss count or the pre-FORM sentinel) or, for the
    // pre-pull gate, the boss count the hold is before.
    unsigned gateKey{RAID_PREP_NO_KEY};
    // The repair percentage floor, or the free-slot floor for the bag gate.
    unsigned floorPct{0};
    bool ordered{false};
    // The gate's own phase and configuration admit it this poll.
    bool active{false};
    // The pre-pull gate also owns the dungeon-brain hold while the run is in
    // CLEAR, so it needs that phase even when the gate itself is not active.
    bool clearPhase{false};
    bool hasHead{false};
    // The bag-room hold already computed earlier in the same poll, carried
    // into the pre-pull brain hold.
    bool bagHold{false};
    std::time_t now{0};
    std::vector<RaidPrepSeatReading> seats;
};

enum class RaidPrepLogLevel : std::uint8_t
{
    Info,
    Warn,
};

struct RaidPrepLog
{
    RaidPrepLogLevel level{RaidPrepLogLevel::Info};
    std::string text;
};

enum class RaidPrepRepairGate : std::uint8_t
{
    PreForm,
    PrePull,
};

// What the adapter must do for one seat. The booleans are applied in the
// order the old inline loops used: a release of a gate-owned aim, a claim, a
// counter hold, a repair, then the releases that repair owes.
struct RaidPrepSeatEffect
{
    std::string name;

    bool releaseBagCounter{false};
    bool releaseBagAim{false};

    bool releaseRepairIfCurrent{false};
    bool claimRepair{false};
    bool claimVendor{false};
    bool holdAtRepairer{false};
    bool doRepair{false};
    bool releaseRepair{false};
    bool releaseCounter{false};
    bool holdAtCounter{false};

    // The adapter uses the item and, unless the seat was busy, records it in
    // RaidPrepGateState::consumableTried, since only it knows the refusal.
    bool useConsumable{false};
    std::uint32_t itemEntry{0};
    std::string itemName;

    RaidPrepRepairGate repairGate{RaidPrepRepairGate::PreForm};
    unsigned lowestPct{0};
    std::string reason;
};

struct RaidPrepEffects
{
    // The run does not move on while this is true (the old `repairPending` or
    // `hold`).
    bool hold{false};
    // The pre-pull repair bound expired this poll. Consumables do not hold on
    // that poll and the brain resumes instead of pausing.
    bool pullHoldTimedOut{false};

    bool brainChangeRequested{false};
    bool pauseBrain{false};

    bool prePullDecisionNow{false};
    bool prePullDecisionTimedOut{false};

    std::vector<RaidPrepSeatEffect> seats;
    std::vector<RaidPrepLog> logs;
};

// The multi-poll state the adapter used to keep in RaidRunState. It lives per
// raid run, so one family's gate never answers another's timeout.
struct RaidPrepGateState
{
    // Pre-FORM repair and pre-pull repair share these, as the old run state
    // did; the pre-pull gate clears them when its boss count starts.
    std::set<std::string> repairAttempted;
    std::set<std::string> repairWalkSaid;
    // The pre-FORM gate's clock. 0 while the gate is open.
    std::time_t repairGateSince{0};

    // The bag-room gate.
    unsigned bagGateKey{RAID_PREP_NO_KEY};
    std::time_t bagGateSince{0};
    std::set<std::string> bagSlotsSaid;
    std::set<std::string> bagWalkSaid;
    std::map<std::string, unsigned> bagTimedOutSaid;
    std::set<std::string> bagUnmovableSaid;
    std::size_t bagUnmovableCounted{0};

    // The pre-pull gate.
    unsigned prePullBossesDone{RAID_PREP_NO_KEY};
    std::time_t prePullSince{0};
    bool prePullDecisionSaid{false};
    std::map<std::string, std::set<std::uint32_t>> consumableTried;
    std::set<std::string> consumableNothingSaid;

    // The dungeon-brain pause. `brainRefusedAt` bounds the retry after a
    // refusal (or when no bot would take the action). `brainPauseAsked` stays
    // set from the first pause sent until a resume is accepted, whatever the
    // pause was answered with: a pause written down as refused can have landed.
    bool brainPaused{false};
    bool brainPauseAsked{false};
    std::time_t brainRefusedAt{0};
};

// Whether the pull waits for the run's own gate, which ends by itself. CLEAR's
// stall clock does not run meanwhile.
inline bool RaidPrepHoldsPull(RaidPrepEffects const& effects)
{
    return effects.hold && !effects.pullHoldTimedOut;
}

// What the run remembers of a pause or resume it sent. `accepted` is the answer
// of the head, whose brain drives the raid.
inline void RecordRaidPrepBrainAnswer(RaidPrepGateState& state, bool pause, bool accepted,
                                      std::time_t now)
{
    if (pause)
        state.brainPauseAsked = true;
    if (!accepted)
    {
        state.brainRefusedAt = now;
        return;
    }
    state.brainPaused = pause;
    if (!pause)
        state.brainPauseAsked = false;
}

inline void AddRaidPrepLog(RaidPrepEffects& effects, RaidPrepLogLevel level,
                           std::string text)
{
    effects.logs.push_back(RaidPrepLog{level, std::move(text)});
}

inline RaidPrepSeatEffect& RaidPrepSeatEffectFor(RaidPrepEffects& effects,
                                                 std::string const& name)
{
    for (RaidPrepSeatEffect& effect : effects.seats)
        if (effect.name == name)
            return effect;
    effects.seats.push_back(RaidPrepSeatEffect{});
    effects.seats.back().name = name;
    return effects.seats.back();
}

// THE PRE-FORM REPAIR GATE (#1757). Bounded by RAID_HOLD_WAIT_SECONDS. A seat
// this module does not steer is latched attempted immediately; a walk that has
// not reached a repairer when the bound expires is latched attempted once and
// its own `repair` aim is released. Only Walk and Repair hold FORM.
inline RaidPrepEffects StepPreFormRepairGates(RaidPrepGateState& state,
                                              RaidPrepReading const& reading)
{
    RaidPrepEffects effects;
    if (!reading.active)
    {
        state.repairGateSince = 0;
        return effects;
    }
    long const held =
        state.repairGateSince ? long(reading.now - state.repairGateSince) : 0;
    for (RaidPrepSeatReading const& seat : reading.seats)
    {
        if (state.repairAttempted.count(seat.name))
            continue;
        if (!seat.present)
        {
            state.repairAttempted.insert(seat.name);
            AddRaidPrepLog(effects, RaidPrepLogLevel::Warn,
                           "overseer: raid run for family '" + reading.family +
                               "' cannot check '" + seat.name +
                               "' for pre-FORM repair because the seat is not in the world");
            continue;
        }
        if (!RaidSeatNeedsRepair(seat.lowestDurabilityPct, reading.floorPct))
            continue;

        RaidFormRepairStep const step = RaidPreFormRepairStep(
            seat.lowestDurabilityPct, reading.floorPct, held, seat.repairerInReach,
            seat.movable);
        if (step == RaidFormRepairStep::Unmovable)
        {
            state.repairAttempted.insert(seat.name);
            RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
            effect.releaseRepairIfCurrent = true;
            effect.reason = "raid pre-FORM repair: seat not steered";
            AddRaidPrepLog(effects, RaidPrepLogLevel::Info,
                           "overseer: raid run for family '" + reading.family +
                               "' cannot move '" + seat.name + "' to a repairer (lowest durability " +
                               std::to_string(seat.lowestDurabilityPct) + "%, floor " +
                               std::to_string(reading.floorPct) +
                               "%): this module does not steer it, so FORM does not wait for it");
            continue;
        }
        if (step == RaidFormRepairStep::TimedOut)
        {
            state.repairAttempted.insert(seat.name);
            RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
            effect.releaseRepairIfCurrent = true;
            effect.reason = "raid pre-FORM repair walk timed out";
            AddRaidPrepLog(effects, RaidPrepLogLevel::Warn,
                           "overseer: raid run for family '" + reading.family +
                               "' gave up the pre-FORM repair walk for '" + seat.name + "' after " +
                               std::to_string(held) + " s (lowest durability " +
                               std::to_string(seat.lowestDurabilityPct) + "%, floor " +
                               std::to_string(reading.floorPct) +
                               "%); the raid forms without it");
            continue;
        }
        if (step == RaidFormRepairStep::Walk)
        {
            effects.hold = true;
            RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
            effect.claimRepair = true;
            if (state.repairWalkSaid.insert(seat.name).second)
                AddRaidPrepLog(effects, RaidPrepLogLevel::Info,
                               "overseer: raid run for family '" + reading.family +
                                   "' repair walk for '" + seat.name +
                                   "' - lowest durability " +
                                   std::to_string(seat.lowestDurabilityPct) + "%, floor " +
                                   std::to_string(reading.floorPct) + "%");
            continue;
        }

        // Repair: at a repairer, at any time. The adapter reads durability back
        // after the core handler and logs the result.
        effects.hold = true;
        state.repairAttempted.insert(seat.name);
        RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
        effect.holdAtRepairer = true;
        effect.doRepair = true;
        effect.releaseRepair = true;
        effect.releaseCounter = true;
        effect.repairGate = RaidPrepRepairGate::PreForm;
        effect.lowestPct = seat.lowestDurabilityPct;
        effect.reason = "raid pre-FORM repair completed";
    }
    if (!effects.hold)
        state.repairGateSince = 0;
    else if (!state.repairGateSince)
        state.repairGateSince = reading.now;
    return effects;
}

// THE BAG-ROOM GATE (#1461, #1547, #1767). Keyed by boss count so the gate
// restarts on each new boss, bounded by RAID_HOLD_WAIT_SECONDS, and settled
// once per seat per free-slot count so a run waiting in IDLE does not keep
// releasing whatever errand the town trip has since opened.
inline RaidPrepEffects StepBagRoomGates(RaidPrepGateState& state,
                                        RaidPrepReading const& reading)
{
    RaidPrepEffects effects;
    if (!reading.active)
        return effects;

    // A gate with no clock yet starts one even when the key matches the
    // unkeyed default, so a first poll never reads as held since the epoch.
    if (state.bagGateKey != reading.gateKey || !state.bagGateSince)
    {
        state.bagGateKey = reading.gateKey;
        state.bagGateSince = reading.now;
        state.bagSlotsSaid.clear();
        state.bagWalkSaid.clear();
        state.bagTimedOutSaid.clear();
        state.bagUnmovableSaid.clear();
        state.bagUnmovableCounted = 0;
    }
    long const held = long(reading.now - state.bagGateSince);
    std::vector<unsigned> seatFree;
    for (RaidPrepSeatReading const& seat : reading.seats)
    {
        if (!seat.present)
            continue;
        if (seat.movable)
            seatFree.push_back(seat.freeSlots);
        if (state.bagSlotsSaid.insert(seat.name).second)
            AddRaidPrepLog(effects, RaidPrepLogLevel::Info,
                           "overseer: raid run for family '" + reading.family +
                               "': free slots " + seat.name + " " +
                               std::to_string(seat.freeSlots));
        if (reading.floorPct == 0)
            continue;
        auto const timedOut = state.bagTimedOutSaid.find(seat.name);
        bool const timedOutAlready =
            timedOut != state.bagTimedOutSaid.end() &&
            timedOut->second == seat.freeSlots;
        RaidBagStep const step = RaidSeatBagStep(
            seat.freeSlots, reading.floorPct, held, seat.vendorInReach, seat.movable,
            timedOutAlready);
        switch (step)
        {
            case RaidBagStep::Unmovable:
                if (state.bagUnmovableSaid.insert(seat.name).second)
                    AddRaidPrepLog(
                        effects, RaidPrepLogLevel::Info,
                        "overseer: raid run for family '" + reading.family +
                            "' cannot move '" + seat.name + "' to a vendor (" +
                            std::to_string(seat.freeSlots) + " free, floor " +
                            std::to_string(reading.floorPct) +
                            "): this module does not steer it, so the pull does not wait for it");
                break;
            case RaidBagStep::Ready:
            {
                RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
                effect.releaseBagCounter = true;
                effect.releaseBagAim = true;
                effect.reason = "raid bag room freed";
                break;
            }
            case RaidBagStep::TimedOut:
            {
                RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
                effect.releaseBagCounter = true;
                effect.releaseBagAim = true;
                effect.reason = "raid bag room hold timed out";
                state.bagTimedOutSaid[seat.name] = seat.freeSlots;
                AddRaidPrepLog(
                    effects, RaidPrepLogLevel::Warn,
                    "overseer: raid run for family '" + reading.family +
                        "' could not free bag room for '" + seat.name + "' (" +
                        std::to_string(seat.freeSlots) + " free, floor " +
                        std::to_string(reading.floorPct) + "); the pull goes on");
                break;
            }
            case RaidBagStep::Settled:
                // Released and named on an earlier poll of this gate; the run
                // may sit in IDLE for hours, so nothing is redone here.
                break;
            case RaidBagStep::Walk:
            {
                RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
                effect.claimVendor = true;
                if (state.bagWalkSaid.insert(seat.name).second)
                    AddRaidPrepLog(effects, RaidPrepLogLevel::Info,
                                   "overseer: raid run for family '" + reading.family +
                                       "' bag walk for '" + seat.name + "' - " +
                                       std::to_string(seat.freeSlots) + " free slots, floor " +
                                       std::to_string(reading.floorPct));
                break;
            }
            case RaidBagStep::Stand:
            {
                RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
                effect.holdAtCounter = true;
                break;
            }
        }
    }
    if (state.bagUnmovableSaid.size() != state.bagUnmovableCounted)
    {
        state.bagUnmovableCounted = state.bagUnmovableSaid.size();
        AddRaidPrepLog(
            effects, RaidPrepLogLevel::Info,
            "overseer: raid run for family '" + reading.family + "': " +
                std::to_string(state.bagUnmovableCounted) + " of " +
                std::to_string(reading.seats.size()) +
                " seats under the free-slot floor cannot move to a vendor and are not waited for");
    }
    effects.hold = RaidBagHold(seatFree, reading.floorPct, held);
    if (!effects.hold)
        for (RaidPrepSeatReading const& seat : reading.seats)
        {
            RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
            if (!effect.releaseBagCounter)
            {
                effect.releaseBagCounter = true;
                effect.reason = "raid bag room gate ended";
            }
        }
    return effects;
}

// THE PRE-PULL GATE (#1460, #1757, #1760, #1767). Before Majordomo Executus
// (eight bosses done) and Ragnaros (nine), every readable seat under the
// repair floor gets one walk or repair attempt, each seat uses one carried
// consumable whose aura is missing or nearly out, and the dungeon brain is
// paused while anything still holds the pull. The same five-minute bound ends
// both the repair and the consumable hold.
inline RaidPrepEffects StepPrePullGates(RaidPrepGateState& state,
                                        RaidPrepReading const& reading)
{
    RaidPrepEffects effects;
    bool repairHold = false;
    bool holdTimedOut = false;
    // The same boss decision the adapter gated on: only Majordomo and Ragnaros.
    bool const gateActive =
        reading.active && reading.ordered &&
        RaidPullRepairDecision(reading.gateKey, false, 0, 300) != RaidPullRepairAction::Ignore;
    if (gateActive)
    {
        if (state.prePullBossesDone != reading.gateKey)
        {
            state.prePullBossesDone = reading.gateKey;
            state.prePullSince = reading.now;
            state.repairAttempted.clear();
            state.repairWalkSaid.clear();
            state.prePullDecisionSaid = false;
            state.brainPaused = false;
            state.brainRefusedAt = 0;
            state.consumableTried.clear();
            state.consumableNothingSaid.clear();
        }
        long const held = long(reading.now - state.prePullSince);
        holdTimedOut = RaidPullRepairDecision(reading.gateKey, true, held, 300) ==
                       RaidPullRepairAction::TimedOut;
        effects.pullHoldTimedOut = holdTimedOut;

        std::vector<unsigned> seatPcts;
        for (RaidPrepSeatReading const& seat : reading.seats)
        {
            if (!seat.present)
                continue;
            seatPcts.push_back(seat.lowestDurabilityPct);
            bool const attempted = state.repairAttempted.count(seat.name) > 0;
            RaidPullSeatStep const step = RaidPullSeatRepairStep(
                seat.lowestDurabilityPct, reading.floorPct, holdTimedOut, attempted,
                seat.repairerInReach);
            if (step == RaidPullSeatStep::Ready || step == RaidPullSeatStep::TimedOut)
                continue;
            repairHold = true;
            if (step == RaidPullSeatStep::Attempted)
                continue;
            if (step == RaidPullSeatStep::Walk)
            {
                RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
                effect.claimRepair = true;
                if (state.repairWalkSaid.insert(seat.name).second)
                    AddRaidPrepLog(effects, RaidPrepLogLevel::Info,
                                   "overseer: raid run for family '" + reading.family +
                                       "' pre-pull repair walk for '" + seat.name +
                                       "' - lowest durability " +
                                       std::to_string(seat.lowestDurabilityPct) + "%, floor " +
                                       std::to_string(reading.floorPct) + "%");
                continue;
            }
            // Repair: at a repairer. The adapter reads durability back and
            // names the seat if it is still short.
            state.repairAttempted.insert(seat.name);
            RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
            effect.holdAtRepairer = true;
            effect.doRepair = true;
            effect.releaseRepair = true;
            effect.releaseCounter = true;
            effect.repairGate = RaidPrepRepairGate::PrePull;
            effect.lowestPct = seat.lowestDurabilityPct;
            effect.reason = "raid pre-pull repair completed";
        }

        bool consumableHold = false;
        for (RaidPrepSeatReading const& seat : reading.seats)
        {
            if (!seat.present || !seat.alive)
                continue;
            RaidConsumableSeatFacts facts;
            facts.inCombat = seat.inCombat;
            facts.tried = state.consumableTried[seat.name];
            facts.carried = seat.carried;
            facts.auraSecondsLeft = seat.auraSecondsLeft;
            RaidConsumableDecision const decision = RaidSeatConsumableStep(
                facts, RAID_CONSUMABLE_MIN_REMAINING_SECONDS);
            if (decision.step == RaidConsumableStep::NothingToUse &&
                state.consumableNothingSaid.insert(seat.name).second)
                AddRaidPrepLog(effects, RaidPrepLogLevel::Info,
                               "overseer: raid run for family '" + reading.family + "': " +
                                   seat.name + " has nothing to use before " +
                                   RaidPullBossName(reading.gateKey));
            if (!RaidConsumableHoldsPull(decision.step) || holdTimedOut)
                continue;
            consumableHold = true;
            if (decision.step != RaidConsumableStep::Use)
                continue;
            RaidPrepSeatEffect& effect = RaidPrepSeatEffectFor(effects, seat.name);
            effect.useConsumable = true;
            effect.itemEntry = decision.item->itemEntry;
            effect.itemName = decision.item->name;
        }

        RaidPullRepairAction const action = RaidPullRepairForSeats(
            reading.gateKey, seatPcts, reading.floorPct, held, 300);
        if (!state.prePullDecisionSaid && action != RaidPullRepairAction::Hold)
        {
            effects.prePullDecisionNow = true;
            effects.prePullDecisionTimedOut = action == RaidPullRepairAction::TimedOut;
            if (action == RaidPullRepairAction::TimedOut)
                AddRaidPrepLog(
                    effects, RaidPrepLogLevel::Warn,
                    "overseer: raid run for family '" + reading.family +
                        "' repair hold before encounter " +
                        std::to_string(reading.gateKey + 1) +
                        " timed out after 300 seconds");
            else
                AddRaidPrepLog(
                    effects, RaidPrepLogLevel::Info,
                    "overseer: raid run for family '" + reading.family +
                        "' repair hold before encounter " +
                        std::to_string(reading.gateKey + 1) +
                        " complete - every seat is at or above " +
                        std::to_string(reading.floorPct) + "%");
            state.prePullDecisionSaid = true;
        }
        repairHold = action == RaidPullRepairAction::Hold || consumableHold;
    }

    effects.hold = repairHold || reading.bagHold;
    if (reading.clearPhase && reading.hasHead)
    {
        bool const shouldPause = RaidPrepHoldsPull(effects);
        bool const change = shouldPause ? !state.brainPaused
                                        : state.brainPaused || state.brainPauseAsked;
        if (change &&
            reading.now - state.brainRefusedAt >= RAID_PREP_BRAIN_RETRY_SECONDS)
        {
            effects.brainChangeRequested = true;
            effects.pauseBrain = shouldPause;
        }
    }
    return effects;
}

// One poll of whichever gate the adapter is reading. The state is the run's,
// so the pre-FORM and pre-pull gates share their attempted set exactly as the
// old run state did.
inline RaidPrepEffects StepPrepGates(RaidPrepGateState& state,
                                     RaidPrepReading const& reading)
{
    switch (reading.kind)
    {
        case RaidPrepGateKind::PreFormRepair:
            return StepPreFormRepairGates(state, reading);
        case RaidPrepGateKind::BagRoom:
            return StepBagRoomGates(state, reading);
        case RaidPrepGateKind::PrePull:
            return StepPrePullGates(state, reading);
    }
    return RaidPrepEffects{};
}

}  // namespace OverseerDecisions

#endif  // OVERSEER_RAID_PREP_GATES_H
