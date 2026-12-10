#ifndef OVERSEER_STILLNESS_HOLD_H
#define OVERSEER_STILLNESS_HOLD_H

// THE STILLNESS HOLD REGISTER (#1841).
//
// Who this module is holding still, and what each hold took away to do it,
// has lived in a function-local map inside src/mod_overseer.cpp that some
// seventy call sites read and write directly. The single-step questions were
// already pure (PlanCastHold, RetakeTheHold, DecideOwedHearth); the state
// between them was not, so the rules that span several polls could only be
// checked by reading the adapter's source:
//
// - a hold re-asserted mid-verb keeps the verb that placed it, so only that
//   verb's release lets go of it;
// - a hold that expired but was not yet collected hands its strategy debt
//   (stay added, follow / new rpg / mount removed, stood up, dismounted) to
//   the next hold placed on the same name, so the eventual release gives
//   back everything that was taken and nothing that was not;
// - a release names its verb and refuses another verb's hold;
// - the keep-still sweep re-anchors rather than re-pins a character on a
//   taxi, on a transport or on another map, and leaves alone one that is in
//   combat, in lethal liquid or walking on purpose under its own hold;
// - a re-assert ends a purposeful walk;
// - a `hearth` hold refused only for moving owes the cast, which is made
//   once the character stands.
//
// THE REGISTER OWNS THE STATE AND THE ORDER, THE PORT OWNS THE CHARACTER.
// Every effect on a character goes through HoldTargetPort, in the order the
// adapter has always made them: strategy changes first, then stop and clear
// chase/follow, then the pin, then stand, then dismount. PlayerHoldPort in
// src/mod_overseer.cpp is the real one; InMemoryHoldPort below records the
// same calls for tests. Logging stays in the adapter: each operation returns
// what happened so the adapter can say it.
//
// PURE C++17. No AzerothCore include and no clock read: `now` is a parameter,
// so tests/test_stillness_hold.cpp compiles this with overseer_decisions.cpp
// alone and steps time by hand.

#include "overseer_decisions.h"

#include <cmath>
#include <cstdint>
#include <ctime>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace OverseerStillness
{

// The verb a `hearth` hold is recorded under. Owed-hearth scheduling reads it.
constexpr char const* HEARTH_HOLD_VERB = "hearth";

// One hold. The fields and their meaning are the adapter's HoldRecord, moved.
struct HoldRecord
{
    bool addedStay{false};
    bool removedFollow{false};
    bool removedNewRpg{false};
    bool removedMount{false};
    bool stoodItUp{false};
    bool dismountedIt{false};
    time_t until{0};
    std::string verb;
    // Where the hold means: where the character stood when it was last taken,
    // never a place it is walked back to (#358, #138). Two dimensions, with
    // the map, because a distance between two maps is not a number.
    std::uint32_t anchorMapId{0};
    float anchorX{0.f};
    float anchorY{0.f};
    // A verb is walking this character under its own hold until this time
    // (#357); the keep-still sweep leaves it alone until then.
    time_t walkingUntil{0};
    // How many times the pin had to be re-taken while this hold stood.
    std::uint32_t retaken{0};
    // A `hearth` hold's last refusal, and whether it owes the cast (#1338).
    std::string hearthRefusal;
    bool hearthOwed{false};
    std::uint32_t hearthOwedMapId{0};
    time_t hearthAskedAt{0};
};

// What the register needs to know about one character at one moment.
struct HoldTargetReading
{
    // In the world and not mid-teleport: what the keep-still sweep and the
    // owed hearth ask before reading anything else.
    bool present{false};
    // A character with a bot AI whose strategies can be changed. Placing a
    // hold needs only this. A release without one still drops the record and
    // changes nothing; a relog rebuilds strategies.
    bool hasBotAI{false};
    bool inFlight{false};
    bool onTransport{false};
    bool inCombat{false};
    bool moving{false};
    bool feetInLethalLiquid{false};
    bool sitting{false};
    bool mounted{false};
    std::uint32_t mapId{0};
    float x{0.f};
    float y{0.f};
    bool hasStay{false};
    bool hasFollow{false};
    bool hasNewRpg{false};
    bool hasMount{false};
};

// The seam. Every read of and effect on a character the register makes.
class HoldTargetPort
{
public:
    virtual ~HoldTargetPort() = default;
    virtual HoldTargetReading Read(std::string const& name) = 0;
    // A non-combat strategy diff such as "+stay" or "-follow".
    virtual void ChangeStrategy(std::string const& name, std::string const& diff) = 0;
    virtual void StopMoving(std::string const& name) = 0;
    virtual void ClearChaseAndFollow(std::string const& name) = 0;
    // Take the active motion slot where it stands. True only when a walk was
    // in that slot and the pin replaced it (PinTookTheSlot).
    virtual bool PinWhereItStands(std::string const& name) = 0;
    virtual void StandUp(std::string const& name) = 0;
    virtual void Dismount(std::string const& name) = 0;
};

enum class HoldOutcome
{
    NoTarget,        // no character with a bot AI: nothing done
    RefusedInFlight, // on a taxi: stopping a flight strands the rider; nothing done
    Placed,          // a fresh record now stands under this verb
    Reasserted,      // a live hold under its own verb was taken again
};

struct HoldResult
{
    HoldOutcome outcome{HoldOutcome::NoTarget};
    // For RefusedInFlight: a hold was already standing and is kept.
    bool alreadyHeld{false};
    OverseerDecisions::CastHoldPlan plan;
    bool pinned{false};
    bool stoodUp{false};
    bool dismounted{false};
    // The verb of the record that stands after the call. On a re-assert this
    // is the verb that placed it, not the caller's.
    std::string verb;
    std::uint32_t retaken{0};
};

enum class ReleaseOutcome
{
    NotHeld,
    WrongVerb,     // another verb's hold; untouched
    DroppedNoAI,   // the record is gone, but no strategy could be restored
    Released,      // the record is gone and its strategy debt was repaid
};

struct ReleaseResult
{
    ReleaseOutcome outcome{ReleaseOutcome::NotHeld};
    HoldRecord record;  // the record released, or the one refused for WrongVerb
};

// One re-taken pin from the keep-still sweep, for the adapter to say.
struct RetakenPin
{
    std::string name;
    std::string verb;
    float driftYards{0.f};
    std::uint32_t retaken{0};
};

class StillnessHoldRegister
{
public:
    using RowOwnsHold = std::function<bool(std::string const&)>;

    // Hold `name` still for `verb`, for at most `ceilingSeconds` from `now`.
    // `readyToCast` false leaves the stand state and mount alone (a hold that
    // lets a character eat).
    HoldResult Hold(HoldTargetPort& port, std::string const& name, std::string const& verb,
                    std::uint32_t ceilingSeconds, bool readyToCast, time_t now)
    {
        HoldResult result;
        HoldTargetReading const before = port.Read(name);
        if (!before.hasBotAI)
            return result;
        auto const existing = _holds.find(name);
        if (before.inFlight)
        {
            result.outcome = HoldOutcome::RefusedInFlight;
            result.alreadyHeld = existing != _holds.end();
            return result;
        }
        bool const fresh = existing == _holds.end() || now >= existing->second.until;

        OverseerDecisions::CastHoldFacts facts;
        facts.hasStay = before.hasStay;
        facts.hasFollow = before.hasFollow;
        facts.hasNewRpg = before.hasNewRpg;
        facts.hasMount = before.hasMount;
        facts.readyToCast = readyToCast;
        result.plan = OverseerDecisions::PlanCastHold(facts);

        if (result.plan.addStay)
            port.ChangeStrategy(name, "+stay");
        if (result.plan.dropFollow)
            port.ChangeStrategy(name, "-follow");
        if (result.plan.dropNewRpg)
            port.ChangeStrategy(name, "-new rpg");
        if (result.plan.dropMount)
            port.ChangeStrategy(name, "-mount");

        port.StopMoving(name);
        port.ClearChaseAndFollow(name);
        result.pinned = port.PinWhereItStands(name);

        result.stoodUp = readyToCast && before.sitting;
        if (result.stoodUp)
            port.StandUp(name);
        result.dismounted = readyToCast && before.mounted;
        if (result.dismounted)
            port.Dismount(name);

        if (fresh)
        {
            HoldRecord record;
            record.addedStay = result.plan.addStay;
            record.removedFollow = result.plan.dropFollow;
            record.removedNewRpg = result.plan.dropNewRpg;
            record.removedMount = result.plan.dropMount;
            if (existing != _holds.end())
            {
                // The debt an expired, uncollected hold still owes is carried:
                // its release never ran, so nothing gave those back.
                HoldRecord const& owed = existing->second;
                record.addedStay = record.addedStay || owed.addedStay;
                record.removedFollow = record.removedFollow || owed.removedFollow;
                record.removedNewRpg = record.removedNewRpg || owed.removedNewRpg;
                record.removedMount = record.removedMount || owed.removedMount;
                record.stoodItUp = owed.stoodItUp;
                record.dismountedIt = owed.dismountedIt;
            }
            record.stoodItUp = record.stoodItUp || result.stoodUp;
            record.dismountedIt = record.dismountedIt || result.dismounted;
            record.until = now + ceilingSeconds;
            record.verb = verb;
            Anchor(record, port.Read(name));
            _holds[name] = record;
            result.outcome = HoldOutcome::Placed;
            result.verb = verb;
            return result;
        }

        HoldRecord& record = existing->second;
        Anchor(record, port.Read(name));
        record.walkingUntil = 0;
        if (result.stoodUp)
            record.stoodItUp = true;
        if (result.dismounted)
            record.dismountedIt = true;
        // Whatever this re-assert took off or put on is debt the release owes
        // too, the same four flags a fresh placement records.
        if (result.plan.addStay)
            record.addedStay = true;
        if (result.plan.dropFollow)
            record.removedFollow = true;
        if (result.plan.dropNewRpg)
            record.removedNewRpg = true;
        if (result.plan.dropMount)
            record.removedMount = true;
        if (result.pinned)
            ++record.retaken;
        result.outcome = HoldOutcome::Reasserted;
        result.verb = record.verb;
        result.retaken = record.retaken;
        return result;
    }

    // Let go of `name`'s hold, repaying its strategy debt in the adapter's
    // order. With an `expectedVerb`, another verb's hold is refused untouched.
    ReleaseResult Release(HoldTargetPort& port, std::string const& name,
                          char const* expectedVerb = nullptr)
    {
        ReleaseResult result;
        auto const hold = _holds.find(name);
        if (hold == _holds.end())
            return result;
        result.record = hold->second;
        if (expectedVerb && hold->second.verb != expectedVerb)
        {
            result.outcome = ReleaseOutcome::WrongVerb;
            return result;
        }
        _holds.erase(hold);
        if (!port.Read(name).hasBotAI)
        {
            result.outcome = ReleaseOutcome::DroppedNoAI;
            return result;
        }
        HoldRecord const& record = result.record;
        if (record.addedStay)
            port.ChangeStrategy(name, "-stay");
        if (record.removedFollow)
            port.ChangeStrategy(name, "+follow");
        if (record.removedNewRpg)
            port.ChangeStrategy(name, "+new rpg");
        if (record.removedMount)
            port.ChangeStrategy(name, "+mount");
        result.outcome = ReleaseOutcome::Released;
        return result;
    }

    // Held right now. Past its deadline the answer is false even though the
    // record is still there, so an uncollected hold never holds a poll longer.
    bool HeldStill(std::string const& name, time_t now) const
    {
        auto const hold = _holds.find(name);
        return hold != _holds.end() && now < hold->second.until;
    }

    // The record, live or expired-but-uncollected, or nullptr.
    HoldRecord const* Find(std::string const& name) const
    {
        auto const hold = _holds.find(name);
        return hold == _holds.end() ? nullptr : &hold->second;
    }

    bool HeldBy(std::string const& name, std::string const& verb) const
    {
        HoldRecord const* const record = Find(name);
        return record && record->verb == verb;
    }

    bool Empty() const { return _holds.empty(); }
    std::size_t Size() const { return _holds.size(); }

    // Read-only walk over every record, in name order.
    template <typename Visit>
    void ForEach(Visit visit) const
    {
        for (auto const& hold : _holds)
            visit(hold.first, hold.second);
    }

    // A verb walks `name` on purpose under its own hold for `seconds` (#357).
    void LetWalk(std::string const& name, std::uint32_t seconds, time_t now)
    {
        auto const hold = _holds.find(name);
        if (hold != _holds.end())
            hold->second.walkingUntil = now + seconds;
    }

    // A walk under the hold arrived: stop, pin, end the walk, re-anchor, and
    // hold for `seconds` more (HoldAtTheMailbox, HoldAtTheObjective).
    bool HoldHere(HoldTargetPort& port, std::string const& name, std::uint32_t seconds,
                  time_t now)
    {
        auto const hold = _holds.find(name);
        if (hold == _holds.end())
            return false;
        port.StopMoving(name);
        port.PinWhereItStands(name);
        hold->second.walkingUntil = 0;
        hold->second.until = now + seconds;
        Anchor(hold->second, port.Read(name));
        return true;
    }

    // Names past their ceiling that no parked row still answers for. The
    // adapter releases each, so its ceiling line can be said first.
    std::vector<std::string> DueForRelease(time_t now, RowOwnsHold const& rowOwns) const
    {
        std::vector<std::string> due;
        for (auto const& hold : _holds)
            if (now >= hold.second.until && !(rowOwns && rowOwns(hold.first)))
                due.push_back(hold.first);
        return due;
    }

    // The keep-still sweep (#358): re-take the pin of every held character
    // that drifted off its anchor, under the exemptions RetakeTheHold names.
    std::vector<RetakenPin> KeepStill(HoldTargetPort& port, time_t now, float slackYards)
    {
        std::vector<RetakenPin> retaken;
        for (auto& entry : _holds)
        {
            HoldRecord& record = entry.second;
            std::string const& name = entry.first;
            HoldTargetReading const reading = port.Read(name);

            OverseerDecisions::HeldStillFacts facts;
            facts.present = reading.present;
            facts.pastDeadline = now >= record.until;
            facts.walkingOnPurpose = now < record.walkingUntil;
            facts.inCombat = reading.present && reading.inCombat;
            facts.inFlight = reading.present && reading.inFlight;

            // A taxi, a transport or a map change moves the character with
            // the hold's blessing: re-anchor, never pin.
            if (facts.inFlight ||
                (reading.present && (reading.onTransport || reading.mapId != record.anchorMapId)))
            {
                Anchor(record, reading);
                continue;
            }
            if (reading.present)
                facts.driftYards = std::hypot(reading.x - record.anchorX, reading.y - record.anchorY);
            facts.feetInLethalLiquid = reading.present && reading.feetInLethalLiquid;
            if (!OverseerDecisions::RetakeTheHold(facts, slackYards))
                continue;

            port.StopMoving(name);
            port.ClearChaseAndFollow(name);
            bool const pinned = port.PinWhereItStands(name);
            Anchor(record, port.Read(name));
            if (!pinned)
                continue;
            ++record.retaken;
            retaken.push_back({name, record.verb, facts.driftYards, record.retaken});
        }
        return retaken;
    }

    // Records on a standing `hearth` hold why it has no cast and whether that
    // owes the cast (#1338). Another verb's hold is not touched.
    void NoteHearth(std::string const& name, std::string const& refusal, std::uint32_t mapId,
                    time_t now)
    {
        auto const hold = _holds.find(name);
        if (hold == _holds.end() || hold->second.verb != HEARTH_HOLD_VERB)
            return;
        hold->second.hearthRefusal = refusal;
        hold->second.hearthOwed = OverseerDecisions::HearthRefusalOwesACast(refusal);
        hold->second.hearthOwedMapId = mapId;
        hold->second.hearthAskedAt = now;
    }

    // Live `hearth` holds that owe their cast.
    std::vector<std::string> OwedHearths(time_t now) const
    {
        std::vector<std::string> owed;
        for (auto const& hold : _holds)
            if (hold.second.verb == HEARTH_HOLD_VERB && hold.second.hearthOwed &&
                now < hold.second.until)
                owed.push_back(hold.first);
        return owed;
    }

    // What to do about one owed hearth now. A Cast clears the debt first, so
    // a cast that fails again re-notes it rather than repeating on the next
    // poll unasked.
    OverseerDecisions::OwedHearthStep StepOwedHearth(HoldTargetPort& port,
                                                     std::string const& name, bool rowOwnsIt,
                                                     time_t now)
    {
        auto const hold = _holds.find(name);
        if (hold == _holds.end())
            return OverseerDecisions::OwedHearthStep::None;
        HoldTargetReading const reading = port.Read(name);
        OverseerDecisions::OwedHearthFacts facts;
        facts.owed = hold->second.hearthOwed;
        facts.rowOwnsIt = rowOwnsIt;
        facts.found = reading.present;
        facts.moving = facts.found && reading.moving;
        facts.sameMap = facts.found && reading.mapId == hold->second.hearthOwedMapId;
        facts.secondsSinceAsked = now > hold->second.hearthAskedAt
                                      ? static_cast<unsigned>(now - hold->second.hearthAskedAt)
                                      : 0;
        OverseerDecisions::OwedHearthStep const step = OverseerDecisions::DecideOwedHearth(facts);
        if (step == OverseerDecisions::OwedHearthStep::Cast)
            hold->second.hearthOwed = false;
        return step;
    }

private:
    static void Anchor(HoldRecord& record, HoldTargetReading const& reading)
    {
        record.anchorMapId = reading.mapId;
        record.anchorX = reading.x;
        record.anchorY = reading.y;
    }

    std::map<std::string, HoldRecord> _holds;
};

// The port for tests: characters are readings set by hand, and every effect
// is appended to `effects` as "<name> <effect>" in the order it was made.
class InMemoryHoldPort final : public HoldTargetPort
{
public:
    std::map<std::string, HoldTargetReading> characters;
    std::vector<std::string> effects;
    // What PinWhereItStands answers: true when a walk was in the slot.
    std::map<std::string, bool> walkInSlot;

    HoldTargetReading Read(std::string const& name) override
    {
        auto const found = characters.find(name);
        return found == characters.end() ? HoldTargetReading{} : found->second;
    }

    void ChangeStrategy(std::string const& name, std::string const& diff) override
    {
        effects.push_back(name + " " + diff);
        HoldTargetReading& c = characters[name];
        bool const on = !diff.empty() && diff[0] == '+';
        std::string const strategy = diff.empty() ? std::string() : diff.substr(1);
        if (strategy == "stay")
            c.hasStay = on;
        else if (strategy == "follow")
            c.hasFollow = on;
        else if (strategy == "new rpg")
            c.hasNewRpg = on;
        else if (strategy == "mount")
            c.hasMount = on;
    }

    void StopMoving(std::string const& name) override
    {
        effects.push_back(name + " stop");
        characters[name].moving = false;
    }

    void ClearChaseAndFollow(std::string const& name) override
    {
        effects.push_back(name + " clear-chase-follow");
    }

    bool PinWhereItStands(std::string const& name) override
    {
        bool const took = walkInSlot[name];
        effects.push_back(name + (took ? " pin" : " pin-nothing"));
        walkInSlot[name] = false;
        return took;
    }

    void StandUp(std::string const& name) override
    {
        effects.push_back(name + " stand");
        characters[name].sitting = false;
    }

    void Dismount(std::string const& name) override
    {
        effects.push_back(name + " dismount");
        characters[name].mounted = false;
    }
};

}  // namespace OverseerStillness

#endif  // OVERSEER_STILLNESS_HOLD_H
