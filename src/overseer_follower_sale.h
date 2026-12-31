#ifndef OVERSEER_FOLLOWER_SALE_H
#define OVERSEER_FOLLOWER_SALE_H

// A GROUPED FOLLOWER WITH FULL BAGS MAY TAKE ITS SALE WALK (#1395).
//
// The walk gate refuses every grouped follower (MailWalkRefusal::Follower): a
// follower moves by following, and the module does not steer it away from its
// leader. For a quester that never ends: questers stay grouped for many hours,
// and in one 30 hour bridge log 651 of 1229 quester sale passes were held for
// this reason while twelve questers sat at 0 free bag slots and could not take
// quests that hand over an item.
//
// THE RULE. A grouped follower's `walk-to-vendor any` (the sale walk: the
// nearest vendor that buys, for the `sell` rows that follow it) passes the
// follower wall when the module itself reads FOLLOWER_SALE_FREE_SLOT_FLOOR or
// fewer free bag slots. The floor is the bridge's quester SELL_FLOOR, so the
// walk the bridge asks for at full bags is the walk let through, and a row
// written for a follower with room is still refused. Every other wall of the
// gate still applies, and every other walk of a follower (an item vendor walk,
// a mailbox, a trainer, a spawn that is not a banker) is still refused as
// before. The walk to a banker has its own rule below (wow-overseer#3745).
//
// No AzerothCore include: tests/test_follower_sale.cpp compiles this alone.

#include <cstdint>

namespace OverseerDecisions
{

constexpr uint32_t FOLLOWER_SALE_FREE_SLOT_FLOOR = 1;

// Whether a grouped follower's vendor walk passes the follower wall: only the
// sale walk (`any`), and only at the floor or under.
inline bool FollowerSaleWalkPasses(bool anyVendor, uint32_t freeBagSlots)
{
    return anyVendor && freeBagSlots <= FOLLOWER_SALE_FREE_SLOT_FLOOR;
}

// THE BANK WALK GOES THROUGH TOO, UNDER THE RAID FLOOR (wow-overseer#3745).
//
// A raid seat sits in the head's raid group from FORM until the order ends,
// and on the dev realm orders stand back to back, so a seat is a grouped
// follower nearly all day. Its bag loop (the bridge's seat-bank step) asks a
// `walk-to-spawn` to a banker and `deposit` rows after it; the wall refused
// that walk, and seats sat at 0 free slots for days with 20 or more stacks the
// item plan would bank. Selling alone does not clear them: on 2026-12-05 the
// plan's sales reached the raid floor for 21 of 127 seats, its deposits for
// 123.
//
// THE RULE. A grouped follower's walk to a spawn that is a banker passes the
// follower wall when the module itself reads FOLLOWER_BANK_FREE_SLOT_FLOOR or
// fewer free bag slots: one under the raid's free-slot floor
// (RAID_FREE_SLOT_FLOOR_DEFAULT, 6), the room a seat needs before the pull.
// Every other wall still applies; in particular a seat inside an instance is
// refused, so nobody leaves Molten Core to bank. A roster character never
// reaches this rule (the gate refuses it as OnRoster first).
constexpr uint32_t FOLLOWER_BANK_FREE_SLOT_FLOOR = 5;

// Whether a grouped follower's spawn walk passes the follower wall: only to a
// banker, and only under the raid floor.
inline bool FollowerBankWalkPasses(bool toBanker, uint32_t freeBagSlots)
{
    return toBanker && freeBagSlots <= FOLLOWER_BANK_FREE_SLOT_FLOOR;
}

// THE MEETING-STONE WALK GOES THROUGH WHILE A RAID GATHERS (wow-overseer#2571).
//
// While a raid order gathers (FORM, ASSEMBLE or RESTAGE), the bridge sends up
// to two non-leader raid seats to the door's meeting stone so they can summon
// far raiders. Once the raid forms, every non-leader seat is a grouped
// follower, and a family member is also on the roster, so MailWalkGate refused
// both walls. Only a GAMEOBJECT_TYPE_MEETINGSTONE spawn passes, never the raid
// leader, only while the raid gathers, and for a family (roster) member only
// within FAMILY_MEETING_STONE_MAX_YARDS on the same map. Every other wall of
// MailWalkGate (alive, in combat, in flight, in instance, already walking,
// held by another verb) still applies; KeepRosterFollowing respects
// MAIL_WALK_HOLD_VERB while they walk, stand and click.
constexpr float FAMILY_MEETING_STONE_MAX_YARDS = 200.0f;

// Whether a raid member's spawn walk to a meeting stone passes the follower
// (and, for a family member, roster) wall.
inline bool FollowerMeetingStoneWalkPasses(bool isMeetingStone, bool isRaidLeader,
                                           bool raidGathers, bool onRoster,
                                           bool sameMap, float distanceYards)
{
    if (!isMeetingStone || isRaidLeader || !raidGathers)
        return false;
    if (onRoster)
        return sameMap && distanceYards >= 0.0f &&
               distanceYards <= FAMILY_MEETING_STONE_MAX_YARDS;
    return true;
}

// A SEAT THAT STANDS AT A MEETING STONE FOR THE OTHERS STAYS THERE DURING
// ASSEMBLE (mod-overseer#2032 / wow-overseer#2571) until its stand ends, the
// raid goes in, or it is told to let go -- unless the door is short of its
// quorum by no more than the seats standing at the stone, in which case those
// last seats walk to the door so the raid reaches its quorum.
inline bool RaidKeepAtMeetingStone(bool standingAtStone, unsigned seatsAtDoor,
                                   unsigned quorumSeats, unsigned standingCount)
{
    if (!standingAtStone)
        return false;
    if (quorumSeats > 0 && seatsAtDoor < quorumSeats &&
        (quorumSeats - seatsAtDoor) <= standingCount)
        return false;
    return true;
}

}  // namespace OverseerDecisions

#endif  // OVERSEER_FOLLOWER_SALE_H
