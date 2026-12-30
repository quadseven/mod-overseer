/*
 * A grouped follower with full bags may take its sale walk, and nothing else
 * (#1395).
 *
 * The bridge asks a quester at 1 or fewer free bag slots to `walk-to-vendor
 * any` and sell. The walk gate refused every grouped follower, so a quester in
 * a quest group never sold: 651 of 1229 sale passes held in one 30 hour log.
 * The rule lets the sale walk through the follower wall at the floor and keeps
 * every other follower walk refused. The gate itself is unchanged: the adapter
 * clears the follower fact only when this rule says so, and the other walls
 * still apply in MailWalkGate's own order.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"
#include "overseer_follower_sale.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace D = OverseerDecisions;
using OverseerDecisions::FAMILY_MEETING_STONE_MAX_YARDS;
using OverseerDecisions::FOLLOWER_BANK_FREE_SLOT_FLOOR;
using OverseerDecisions::FOLLOWER_SALE_FREE_SLOT_FLOOR;
using OverseerDecisions::FollowerBankWalkPasses;
using OverseerDecisions::FollowerMeetingStoneWalkPasses;
using OverseerDecisions::FollowerSaleWalkPasses;
using OverseerDecisions::MailWalkGate;
using OverseerDecisions::MailWalkGateFacts;
using OverseerDecisions::RaidPhaseGathersForStone;
using OverseerDecisions::RaidRunPhase;
namespace R = OverseerDecisions::MailWalkRefusal;

namespace
{
std::string ReadAdapter()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::ostringstream all;
    all << in.rdbuf();
    return all.str();
}

int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

MailWalkGateFacts Follower()
{
    MailWalkGateFacts f;
    f.hasBotAI = true;
    f.inWorld = true;
    f.alive = true;
    f.groupedFollower = true;
    return f;
}

// What the adapter does: the follower fact is cleared only for a vendor walk
// the rule lets through.
char const* Gate(MailWalkGateFacts f, bool vendorWalk, bool anyVendor, uint32_t freeSlots)
{
    if (f.groupedFollower && vendorWalk && FollowerSaleWalkPasses(anyVendor, freeSlots))
        f.groupedFollower = false;
    return MailWalkGate(f);
}

bool Is(char const* got, char const* want)
{
    return std::strcmp(got, want) == 0;
}

void TheFloorIsTheBridgesSellFloor()
{
    Check("floor is 1, the bridge's quester SELL_FLOOR", FOLLOWER_SALE_FREE_SLOT_FLOOR == 1);
}

void AFullFollowersSaleWalkPasses()
{
    Check("0 free slots: the sale walk starts", Is(Gate(Follower(), true, true, 0), ""));
    Check("1 free slot: the sale walk starts", Is(Gate(Follower(), true, true, 1), ""));
}

void AFollowerWithRoomIsStillRefused()
{
    Check("2 free slots: refused as a follower",
          Is(Gate(Follower(), true, true, 2), R::Follower));
    Check("an empty bag: refused as a follower",
          Is(Gate(Follower(), true, true, 80), R::Follower));
}

void EveryOtherFollowerWalkIsStillRefused()
{
    Check("an item vendor walk at full bags", Is(Gate(Follower(), true, false, 0), R::Follower));
    Check("a mailbox, trainer or spawn walk at full bags",
          Is(Gate(Follower(), false, true, 0), R::Follower));
}

void TheOtherWallsStillApply()
{
    MailWalkGateFacts f = Follower();
    f.inCombat = true;
    Check("in combat is still refused", Is(Gate(f, true, true, 0), R::InCombat));
    f = Follower();
    f.heldByAnother = true;
    Check("held by another verb is still refused", Is(Gate(f, true, true, 0), R::HeldByAnother));
    f = Follower();
    f.alreadyWalking = true;
    Check("a walk under way is still refused", Is(Gate(f, true, true, 0), R::AlreadyWalking));
}

void ALeaderOrUngroupedCharacterIsUnchanged()
{
    MailWalkGateFacts f = Follower();
    f.groupedFollower = false;
    Check("ungrouped with room walks", Is(Gate(f, true, true, 40), ""));
    Check("the rule alone: an item walk never passes", !FollowerSaleWalkPasses(false, 0));
}

// THE BANK WALK (wow-overseer#3745). A raid seat is grouped in the head's raid
// from FORM until the order ends, and orders stand back to back, so its bag
// loop's deposit walk was refused as a follower's for days while it sat at 0
// free slots. A walk to a banker passes under the raid floor; the spawn must be
// a banker, and every other wall still applies.
char const* BankGate(MailWalkGateFacts f, bool toBanker, uint32_t freeSlots)
{
    if (f.groupedFollower && FollowerBankWalkPasses(toBanker, freeSlots))
        f.groupedFollower = false;
    return MailWalkGate(f);
}

void TheBankFloorIsUnderTheRaidFloor()
{
    Check("bank floor is one under the raid's free-slot floor of 6",
          FOLLOWER_BANK_FREE_SLOT_FLOOR + 1 == 6);
}

void AFollowerUnderTheRaidFloorWalksToItsBanker()
{
    Check("0 free slots: the bank walk starts", Is(BankGate(Follower(), true, 0), ""));
    Check("5 free slots: the bank walk starts", Is(BankGate(Follower(), true, 5), ""));
}

void AFollowerAtTheFloorOrToAnyOtherSpawnIsRefused()
{
    Check("6 free slots: refused as a follower", Is(BankGate(Follower(), true, 6), R::Follower));
    Check("a spawn that is not a banker: refused",
          Is(BankGate(Follower(), false, 0), R::Follower));
}

void TheBankWalkKeepsTheOtherWalls()
{
    MailWalkGateFacts f = Follower();
    f.inCombat = true;
    Check("a bank walk in combat is still refused", Is(BankGate(f, true, 0), R::InCombat));
    f = Follower();
    f.inInstance = true;
    Check("a bank walk inside Molten Core is still refused",
          Is(BankGate(f, true, 0), R::InInstance));
}

// THE MEETING-STONE WALK (wow-overseer#2571).
char const* StoneGate(MailWalkGateFacts f, bool isMeetingStone, bool isRaidLeader,
                      RaidRunPhase phase, bool sameMap, float distanceYards)
{
    if ((f.onRoster || f.groupedFollower) &&
        FollowerMeetingStoneWalkPasses(isMeetingStone, isRaidLeader,
                                       RaidPhaseGathersForStone(phase), f.onRoster,
                                       sameMap, distanceYards))
    {
        f.onRoster = false;
        f.groupedFollower = false;
    }
    return MailWalkGate(f);
}

void MeetingStoneWalkPassesForGatheringRaidSeatsAndNearbyFamily()
{
    Check("family stone distance cap is 200 yards", FAMILY_MEETING_STONE_MAX_YARDS == 200.0f);
    for (RaidRunPhase p : {RaidRunPhase::Form, RaidRunPhase::Assemble, RaidRunPhase::Restage})
    {
        Check("non-family grouped raid seat passes in gathering phase",
              Is(StoneGate(Follower(), true, false, p, true, 800.0f), ""));
    }
    MailWalkGateFacts fam = Follower();
    fam.onRoster = true;
    Check("family member at 105 yards passes during ASSEMBLE",
          Is(StoneGate(fam, true, false, RaidRunPhase::Assemble, true, 105.0f), ""));
    Check("family member at 200 yards passes during ASSEMBLE",
          Is(StoneGate(fam, true, false, RaidRunPhase::Assemble, true, 200.0f), ""));
    Check("family member at 201 yards is refused",
          Is(StoneGate(fam, true, false, RaidRunPhase::Assemble, true, 201.0f), R::OnRoster));
    Check("family member on another map is refused",
          Is(StoneGate(fam, true, false, RaidRunPhase::Assemble, false, 50.0f), R::OnRoster));
}

void MeetingStoneWalkRefusesNonStoneLeaderNonGatheringAndOtherWalls()
{
    Check("non-meeting-stone gameobject is refused",
          Is(StoneGate(Follower(), false, false, RaidRunPhase::Assemble, true, 50.0f), R::Follower));
    MailWalkGateFacts leader = Follower();
    leader.onRoster = true;
    leader.groupedFollower = false;
    Check("raid leader is never sent to the stone",
          Is(StoneGate(leader, true, true, RaidRunPhase::Assemble, true, 50.0f), R::OnRoster));
    for (RaidRunPhase p : {RaidRunPhase::Idle, RaidRunPhase::Enter, RaidRunPhase::Hold,
                           RaidRunPhase::Clear, RaidRunPhase::Recover})
    {
        Check("non-gathering raid phase is refused",
              Is(StoneGate(Follower(), true, false, p, true, 50.0f), R::Follower));
    }
    MailWalkGateFacts combat = Follower();
    combat.inCombat = true;
    Check("in combat is still refused",
          Is(StoneGate(combat, true, false, RaidRunPhase::Assemble, true, 50.0f), R::InCombat));
    MailWalkGateFacts inst = Follower();
    inst.inInstance = true;
    Check("inside an instance is still refused",
          Is(StoneGate(inst, true, false, RaidRunPhase::Assemble, true, 50.0f), R::InInstance));
    Check("grouped guild seat in another person's raid (no gathering leader) is refused",
          Is(StoneGate(Follower(), true, false, RaidRunPhase::Idle, true, 50.0f), R::Follower));
}

void AdapterLooksUpGatheringRaidLeaderForGuildSeats()
{
    std::ifstream in("src/mod_overseer.cpp");
    Check("opens src/mod_overseer.cpp for source check", in.good());
    std::ostringstream buf;
    buf << in.rdbuf();
    std::string const src = buf.str();
    std::size_t const pos = src.find("FollowerMeetingStoneWalkPasses(");
    Check("DoWalk calls FollowerMeetingStoneWalkPasses", pos != std::string::npos);
    if (pos == std::string::npos)
        return;
    std::string const window = src.substr(pos > 1600 ? pos - 1600 : 0, 1900);
    Check("adapter checks GAMEOBJECT_TYPE_MEETINGSTONE",
          window.find("GAMEOBJECT_TYPE_MEETINGSTONE") != std::string::npos);
    Check("adapter falls back to raid group leader in _raidRunPhaseByMember",
          window.find("group->isRaidGroup()") != std::string::npos &&
              window.find("group->GetLeaderName()") != std::string::npos &&
              window.find("_raidRunPhaseByMember.find(groupLeader)") != std::string::npos);
    Check("adapter checks RaidPhaseGathersForStone",
          window.find("RaidPhaseGathersForStone") != std::string::npos);
}

void MeetingStoneStandersStayUntilOnlyTheyRemainForQuorum()
{
    // A seat not standing at a stone is never kept.
    Check("non-stander is never kept",
          !D::RaidKeepAtMeetingStone(false, 2, 10, 2));
    // UBRS (quorum 10): 2 at stone, 3 at door -> 7 short > 2 -> stay at stone.
    Check("two standers stay while other seats are still missing (UBRS)",
          D::RaidKeepAtMeetingStone(true, 3, 10, 2));
    // UBRS (quorum 10): 2 at stone, 7 at door -> 3 short > 2 -> stay at stone.
    Check("two standers stay when 1 far seat still remains",
          D::RaidKeepAtMeetingStone(true, 7, 10, 2));
    // UBRS (quorum 10): 2 at stone, 8 at door -> 2 short <= 2 -> go to door last.
    Check("two standers go to the door when only two are short of quorum",
          !D::RaidKeepAtMeetingStone(true, 8, 10, 2));
    // UBRS (quorum 10): 1 at stone, 9 at door -> 1 short <= 1 -> go to door.
    Check("single stander goes when 1 seat is short of quorum",
          !D::RaidKeepAtMeetingStone(true, 9, 10, 1));
    // UBRS (quorum 10): 1 at stone, 8 at door -> 2 short > 1 -> stay.
    Check("single stander stays when 2 seats are still short",
          D::RaidKeepAtMeetingStone(true, 8, 10, 1));
    // Molten Core (quorum 30): 2 at stone, 28 at door -> 2 short <= 2 -> go to door.
    Check("MC two standers go to the door at 28 of 30 quorum",
          !D::RaidKeepAtMeetingStone(true, 28, 30, 2));
    // Already at quorum (10 of 10): stays on this poll; raid transitions to Enter.
    Check("stander stays once quorum is already met",
          D::RaidKeepAtMeetingStone(true, 10, 10, 2));
}

void AdapterKeepsMeetingStoneStandersForBothGuildAndFamilySeats()
{
    std::string const adapter = ReadAdapter();
    Check("HoldRecord tracks atMeetingStone",
          adapter.find("bool atMeetingStone{false};") != std::string::npos);
    Check("HasMeetingStoneStand checks MAIL_WALK_HOLD_VERB and atMeetingStone",
          adapter.find("HasMeetingStoneStand") != std::string::npos &&
              adapter.find("it->second.atMeetingStone") != std::string::npos);
    size_t const fnPos = adapter.find("void DriveRaidSeatWalks(");
    Check("found DriveRaidSeatWalks in mod_overseer.cpp", fnPos != std::string::npos);
    if (fnPos == std::string::npos)
        return;
    std::string const window = adapter.substr(fnPos, 20000);
    size_t const guardPos = window.find("RaidKeepAtMeetingStone");
    size_t const guildPos = window.find("THE GUILD FAR WALK BRINGS IT");
    Check("DriveRaidSeatWalks guards meeting-stone standers BEFORE guild/family split",
          guardPos != std::string::npos && guildPos != std::string::npos &&
              guardPos < guildPos);
    Check("DriveRaidSeatWalks releases stone standers when the raid goes in",
          window.find("\"the raid is going in\"") != std::string::npos);
    Check("DriveRaidSeatWalks releases stone standers when needed for quorum",
          window.find("\"the raid needs its last seats at the door\"") != std::string::npos);
}

}  // namespace

int main()
{
    TheBankFloorIsUnderTheRaidFloor();
    AFollowerUnderTheRaidFloorWalksToItsBanker();
    AFollowerAtTheFloorOrToAnyOtherSpawnIsRefused();
    TheBankWalkKeepsTheOtherWalls();
    TheFloorIsTheBridgesSellFloor();
    AFullFollowersSaleWalkPasses();
    AFollowerWithRoomIsStillRefused();
    EveryOtherFollowerWalkIsStillRefused();
    TheOtherWallsStillApply();
    ALeaderOrUngroupedCharacterIsUnchanged();
    MeetingStoneWalkPassesForGatheringRaidSeatsAndNearbyFamily();
    MeetingStoneWalkRefusesNonStoneLeaderNonGatheringAndOtherWalls();
    AdapterLooksUpGatheringRaidLeaderForGuildSeats();
    MeetingStoneStandersStayUntilOnlyTheyRemainForQuorum();
    AdapterKeepsMeetingStoneStandersForBothGuildAndFamilySeats();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("a grouped follower with full bags takes its sale walk and nothing else\n");
    return EXIT_SUCCESS;
}
