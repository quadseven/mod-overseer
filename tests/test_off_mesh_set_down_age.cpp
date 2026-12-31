/*
 * THE AIRBORNE SET-DOWN REFUSES THE STONE ONLY WHILE THE STAND IS YOUNG
 * (mod-overseer#1952).
 *
 * The recorded case, dev realm, 2026-12-22: a family leader set down off the
 * mesh by the airborne guard stood at map 0 (515.8, -1801.5) with the nearest
 * polygon 15 yards away and no safe walk to it. Its errand was released about
 * once a minute, 682 times, and the hearthstone was refused at every one,
 * because the refusal written for a fresh landing (#1936) read no clock. The
 * whole family stopped with it.
 *
 * Every expected value below is the ticket's: the bound is 3600 seconds and the
 * refusal before it stands. The refusal for a bind farther from the leader
 * (#1936) has the same end, and holds only within 1000 yards of that leader:
 * it keeps a family together that is nearly together, and a follower farther
 * off, or one that has stood for the hour, is not.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdint>
#include <cstdio>
#include <string>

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

StallRecoveryLimits const LIM{};
constexpr std::int64_t HOUR = 3600;
constexpr std::int64_t LANDED = 1000000;
constexpr std::int64_t BETWEEN_RELEASES = 62;
constexpr int RECORDED_RELEASES = 682;

// The recorded stand. The leader is measured against no leader of its own, so
// hasFamilyLeader stays false; its stone is ready and bound on the same map.
StallRecoveryFacts RecordedStand(std::int64_t now)
{
    StallRecoveryFacts f;
    f.footing = StallFooting::OffMesh;
    f.now = now;
    f.x = 515.8f;
    f.y = -1801.5f;
    f.nearestPolygonYards = 15.f;
    f.walkSafe = false;
    f.hasStone = true;
    f.stoneReady = true;
    f.bindMap = 0;
    f.currentMap = 0;
    f.bindX = -8949.95f;
    f.bindY = -132.493f;
    f.stillRule = true;
    f.offMeshFromAirborneSetDown = true;
    return f;
}

struct Tally
{
    int hearths{0};
    int refusalsSaid{0};
    int readingsSaid{0};
    std::int64_t firstHearthAt{0};
    std::string hearthReason;
};

Tally Replay(StallRecoveryState& s, StallRecoveryFacts f, int releases)
{
    Tally tally;
    for (int i = 0; i < releases; ++i)
    {
        f.now = LANDED + i * BETWEEN_RELEASES;
        StallRecoveryVerdict const v = StallRecoveryStep(s, f, LIM);
        if (v.sayReading)
            ++tally.readingsSaid;
        if (v.action == StallRecoveryAction::SayNoRecovery)
            ++tally.refusalsSaid;
        if (v.action == StallRecoveryAction::Hearth)
        {
            if (tally.hearths == 0)
            {
                tally.firstHearthAt = f.now;
                tally.hearthReason = v.reason;
            }
            ++tally.hearths;
        }
    }
    return tally;
}

void AFreshLandingIsStillRefused()
{
    // 58 releases, 62 seconds apart, end 3534 seconds after the landing.
    StallRecoveryState s;
    Tally const t = Replay(s, RecordedStand(LANDED), 58);
    Check("inside the hour: no release starts the stone", t.hearths == 0);
    Check("inside the hour: the refusal is said once", t.refusalsSaid == 1);
    Check("inside the hour: the rung is not spent", !s.escalated);
}

void AnOldStandHearthsOnce()
{
    StallRecoveryState s;
    Tally const t = Replay(s, RecordedStand(LANDED), RECORDED_RELEASES);
    Check("the recorded stand: the stone is started, and once", t.hearths == 1);
    Check("the recorded stand: not before the hour", t.firstHearthAt >= LANDED + HOUR);
    Check("the recorded stand: on the first release past the hour",
          t.firstHearthAt != 0 && t.firstHearthAt < LANDED + HOUR + BETWEEN_RELEASES);
    Check("the recorded stand: the refusal is said once, before the hour",
          t.refusalsSaid == 1);
    // The line that says the stand is old enough is the hearth's own reason,
    // and the hearth comes once.
    Check("the recorded stand: the line says the bound the landing has passed",
          t.hearthReason.find("the airborne guard set it down here") != std::string::npos &&
              t.hearthReason.find("past the 3600s") != std::string::npos);
}

void TheReadingIsNotRepeatedOnEveryRelease()
{
    // A walker whose stone is never ready, so that nothing ends the stand. 682
    // releases 62 seconds apart last 42,222 seconds. The quick rule's 300
    // seconds pass at the sixth release (310 seconds), so five are said before
    // it. From there one is said per hour at the most: at 62-second steps the
    // next comes 59 releases (3,658 seconds) later, and 676 further releases
    // hold 11 of those. 5 + 1 + 11 = 17.
    StallRecoveryState s;
    StallRecoveryFacts f = RecordedStand(LANDED);
    f.stoneReady = false;
    Tally const t = Replay(s, f, RECORDED_RELEASES);
    Check("682 releases: the reading is said 17 times", t.readingsSaid == 17);
    Check("682 releases: the count itself is kept", s.offMeshReleases == 682);
}

void AFreshLandingOnAnOldStreakIsStillRefused()
{
    // It stood here before, flew off with the streak unread, and is set down
    // at the same spot two hours later: the streak is old, the landing is not.
    StallRecoveryState s;
    StallRecoveryFacts before = RecordedStand(LANDED);
    before.offMeshFromAirborneSetDown = false;
    before.stoneReady = false;
    Replay(s, before, 5);

    std::int64_t const again = LANDED + 2 * HOUR;
    StallRecoveryFacts f = RecordedStand(again + 60);
    f.airborneSetDownAt = again;
    Check("a new landing on an old streak: refused",
          StallRecoveryStep(s, f, LIM).action == StallRecoveryAction::SayNoRecovery);
    f.now = again + HOUR - 1;
    Check("a new landing on an old streak: refused to the last second of its hour",
          StallRecoveryStep(s, f, LIM).action != StallRecoveryAction::Hearth);
    f.now = again + HOUR;
    Check("a new landing on an old streak: the stone at its own hour",
          StallRecoveryStep(s, f, LIM).action == StallRecoveryAction::Hearth);
}

void TheRecordIsClearedBackOnTheMesh()
{
    AirborneSetDown const landing{515.8f, -1801.5f, LANDED};
    Check("off the mesh where it landed: the record stands",
          ReadAirborneSetDown(landing, StallFooting::OffMesh, 515.8f, -1801.5f, LIM) ==
              AirborneSetDownReading::Stands);
    Check("off the mesh 100 yards on: the landing does not explain it",
          ReadAirborneSetDown(landing, StallFooting::OffMesh, 615.8f, -1801.5f, LIM) ==
              AirborneSetDownReading::Elsewhere);
    Check("back on the mesh: the record is cleared",
          ReadAirborneSetDown(landing, StallFooting::OnMeshConnected, 515.8f, -1801.5f, LIM) ==
              AirborneSetDownReading::Clear);
    Check("on the mesh with no route: the record is cleared",
          ReadAirborneSetDown(landing, StallFooting::OnMeshDisconnected, 515.8f, -1801.5f,
                              LIM) == AirborneSetDownReading::Clear);
}

// The same stand as a follower whose bind is thousands of yards from its leader
// (#1936), with that leader `yards` to the east. No airborne set-down, so only
// the farther bind can refuse the stone.
StallRecoveryFacts FartherBindFollower(float yards)
{
    StallRecoveryFacts f = RecordedStand(LANDED);
    f.offMeshFromAirborneSetDown = false;
    f.hasFamilyLeader = true;
    f.leaderX = 515.8f + yards;
    f.leaderY = -1801.5f;
    return f;
}

void AFollowerNearItsLeaderIsRefusedForTheHourOnly()
{
    StallRecoveryState young;
    Tally const inside = Replay(young, FartherBindFollower(100.f), 58);
    Check("a farther bind, near the leader: refused inside the hour", inside.hearths == 0);
    Check("a farther bind, near the leader: the refusal is said", inside.refusalsSaid == 1);
    Check("a farther bind, near the leader: the rung is not spent", !young.escalated);

    StallRecoveryState old;
    Tally const t = Replay(old, FartherBindFollower(100.f), RECORDED_RELEASES);
    Check("a farther bind, near the leader: the stone once, past the hour", t.hearths == 1);
    Check("a farther bind, near the leader: on the first release past the hour",
          t.firstHearthAt >= LANDED + HOUR &&
              t.firstHearthAt < LANDED + HOUR + BETWEEN_RELEASES);
    Check("a farther bind, near the leader: the line says why the bind no longer refuses",
          t.hearthReason.find("its bind is farther from its family leader") !=
              std::string::npos);
}

void AFollowerFarFromItsLeaderIsNotRefused()
{
    // The quick rule makes the stand due after 300 seconds, and there is no
    // family near enough for the stone to split.
    StallRecoveryState s;
    Tally const t = Replay(s, FartherBindFollower(1001.f), 58);
    Check("a farther bind, 1001 yards from the leader: the stone, and once", t.hearths == 1);
    Check("a farther bind, 1001 yards from the leader: as soon as the stand is due",
          t.firstHearthAt >= LANDED + LIM.stillSeconds &&
              t.firstHearthAt < LANDED + LIM.stillSeconds + BETWEEN_RELEASES);

    StallRecoveryState edge;
    Tally const at = Replay(edge, FartherBindFollower(999.f), 58);
    Check("a farther bind, 999 yards from the leader: still refused inside the hour",
          at.hearths == 0);
}

void AFarFollowerJustSetDownStillWaitsItsHour()
{
    // The landing's own refusal is not touched by the distance.
    StallRecoveryState s;
    StallRecoveryFacts f = FartherBindFollower(3000.f);
    f.offMeshFromAirborneSetDown = true;
    Check("a fresh landing far from the leader: refused inside the hour",
          Replay(s, f, 58).hearths == 0);
}

void BackOnTheMeshStartsANewStand()
{
    StallRecoveryState s;
    Replay(s, RecordedStand(LANDED), 50);
    StallRecoveryFacts on = RecordedStand(LANDED + 50 * BETWEEN_RELEASES);
    on.footing = StallFooting::OnMeshConnected;
    on.offMeshFromAirborneSetDown = false;
    StallRecoveryStep(s, on, LIM);

    // A second landing at the same spot, still inside its own hour although
    // more than an hour has passed since the first.
    std::int64_t const again = on.now + 60;
    bool stone = false;
    for (int i = 0; i < 30; ++i)
        if (StallRecoveryStep(s, RecordedStand(again + i * BETWEEN_RELEASES), LIM).action ==
            StallRecoveryAction::Hearth)
            stone = true;
    Check("back on the mesh: the next landing has its own hour", !stone);
}
}  // namespace

int main()
{
    AFreshLandingIsStillRefused();
    AnOldStandHearthsOnce();
    TheReadingIsNotRepeatedOnEveryRelease();
    AFreshLandingOnAnOldStreakIsStillRefused();
    TheRecordIsClearedBackOnTheMesh();
    AFollowerNearItsLeaderIsRefusedForTheHourOnly();
    AFollowerFarFromItsLeaderIsNotRefused();
    AFarFollowerJustSetDownStillWaitsItsHour();
    BackOnTheMeshStartsANewStand();
    if (failures)
        std::printf("off-mesh set-down age: %d failures\n", failures);
    else
        std::printf("off-mesh set-down age: ok\n");
    return failures ? 1 : 0;
}
