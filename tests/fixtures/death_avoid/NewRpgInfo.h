/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NEWRPGINFO_H
#define PLAYERBOTS_NEWRPGINFO_H

#include <cmath>
#include <ctime>
#include <unordered_set>

#include "Define.h"
#include "ObjectGuid.h"
#include "ObjectMgr.h"
#include "QuestDef.h"
#include "Strategy.h"
#include "Timer.h"
#include "TravelMgr.h"

using NewRpgStatusTransitionProb = std::vector<std::vector<int>>;

// Where this bot died lately, so a grind spot that keeps killing it is not
// picked again. Two deaths within kRadius yards inside kWindow seconds make
// that ground "hot" for this bot; a hot spot, or a spot whose straight line
// from the bot passes through hot ground, is skipped while any other spot
// exists. In memory only: a restart forgets it, which is harmless.
struct NewRpgDeathMemory
{
    struct Mark
    {
        uint32 map{0};
        float x{0}, y{0};
        time_t at{0};
    };

    static constexpr time_t kWindow = 6 * 60 * 60;
    static constexpr float kRadius = 150.0f;
    static constexpr float kRouteRadius = 100.0f;
    static constexpr size_t kHot = 2;
    static constexpr size_t kCap = 24;

    std::vector<Mark> marks;

    void Record(uint32 map, float x, float y, time_t now)
    {
        std::vector<Mark> kept;
        for (Mark const& m : marks)
            if (now - m.at < kWindow)
                kept.push_back(m);
        kept.push_back(Mark{map, x, y, now});
        if (kept.size() > kCap)
            kept.erase(kept.begin(), kept.begin() + (kept.size() - kCap));
        marks = std::move(kept);
    }

    static float Dist2d(float ax, float ay, float bx, float by)
    {
        return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
    }

    // Distance from point p to the segment a-b.
    static float SegmentDist(float px, float py, float ax, float ay, float bx, float by)
    {
        float const dx = bx - ax, dy = by - ay;
        float const len2 = dx * dx + dy * dy;
        float t = len2 > 0.0f ? ((px - ax) * dx + (py - ay) * dy) / len2 : 0.0f;
        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        return Dist2d(px, py, ax + t * dx, ay + t * dy);
    }

    bool IsHot(Mark const& m, time_t now) const
    {
        if (now - m.at >= kWindow)
            return false;
        size_t near = 0;
        for (Mark const& o : marks)
            if (o.map == m.map && now - o.at < kWindow && Dist2d(o.x, o.y, m.x, m.y) <= kRadius)
                ++near;
        return near >= kHot;
    }

    // True when walking from (fx, fy) to (tx, ty) on `map` ends on, or crosses,
    // ground this bot has died on twice lately. A bot that already stands on
    // the hot ground is not refused the way out of it: only the end spot is
    // tested for that mark.
    bool Avoids(uint32 map, float fx, float fy, float tx, float ty, time_t now) const
    {
        for (Mark const& m : marks)
        {
            if (m.map != map || !IsHot(m, now))
                continue;
            if (Dist2d(m.x, m.y, tx, ty) <= kRadius)
                return true;
            if (Dist2d(m.x, m.y, fx, fy) <= kRouteRadius)
                continue;
            if (SegmentDist(m.x, m.y, fx, fy, tx, ty) <= kRouteRadius)
                return true;
        }
        return false;
    }
};

struct NewRpgInfo
{
    NewRpgInfo() : data(Idle{}) {}
    ~NewRpgInfo() = default;

    // RPG_GO_GRIND
    struct GoGrind
    {
        WorldPosition pos{};
    };
    // RPG_GO_CAMP
    struct GoCamp
    {
        WorldPosition pos{};
    };
    // RPG_WANDER_NPC
    struct WanderNpc
    {
        ObjectGuid npcOrGo{};
        uint32 lastReach{0};
        // an associated work item. AN AIMED WANDER. Both default to "unset", which is the
        // self-selecting wander this status has always been; set together they
        // name the NPC the bot was SENT to, and NewRpgWanderNpcAction walks
        // there instead of picking for itself. Entry-plus-position rather than
        // an ObjectGuid because a guid is not resolvable at range: the action's
        // MoveWorldObjectTo goes through ObjectAccessor, which finds a creature
        // only while its grid is loaded, so an aim carrying only a guid moves a
        // bot exactly as far as it can already see. TravelFlight solved the
        // same problem the same way and is the model here.
        uint32 npcEntry{0};
        WorldPosition pos{};
    };
    // RPG_WANDER_RANDOM
    struct WanderRandom
    {
        WanderRandom() = default;
        // Where the bot was standing when it entered WANDER_RANDOM.
        // MoveRandomNear() leashes each step to stay within a bounded radius of
        // this point instead of drifting from wherever the bot happens to be.
        WorldPosition anchor{};
    };
    // RPG_DO_QUEST
    struct DoQuest
    {
        Quest const* quest{nullptr};
        uint32 questId{0};
        int32 objectiveIdx{0};
        WorldPosition pos{};
        uint32 lastReachPOI{0};
    };
    // RPG_TRAVEL_FLIGHT
    struct TravelFlight
    {
        uint32 flightMasterEntry{0};
        WorldPosition flightMasterPos{};
        std::vector<uint32> path;
        bool inFlight{false};
    };
    // RPG_REST
    struct Rest
    {
        Rest() = default;
    };
    // RPG_OUTDOOR_PVP
    struct OutdoorPvP
    {
        ObjectGuid::LowType capturePointSpawnId{0};
    };
    // RPG_DO_GATHER
    struct DoGather
    {
        ObjectGuid::LowType nodeSpawnId{0};
        WorldPosition nodePos{};
        std::unordered_set<ObjectGuid::LowType> visited;
        uint32 lastReach{0};
        uint32 lastPassiveCheck{0};
        ObjectGuid::LowType lastSwitchedFrom{0};
    };
    struct Idle
    {
    };

    uint32 startT{0};  // start timestamp of the current status

    // Survives Reset() and every status change: it is about the bot, not the status.
    NewRpgDeathMemory deaths;

    // MOVE_FAR
    float nearestMoveFarDis{FLT_MAX};
    uint32 stuckTs{0};
    uint32 stuckAttempts{0};
    WorldPosition moveFarPos;
    // END MOVE_FAR

    using RpgData = std::variant<
        Idle,
        GoGrind,
        GoCamp,
        WanderNpc,
        WanderRandom,
        DoQuest,
        Rest,
        TravelFlight,
        OutdoorPvP,
        DoGather
    >;
    RpgData data;

    NewRpgStatus GetStatus();
    static NewRpgStatus StatusFromString(std::string const& name);
    bool HasStatusPersisted(uint32 maxDuration) { return GetMSTimeDiffToNow(startT) > maxDuration; }
    void ChangeToGoGrind(WorldPosition pos);
    void ChangeToGoCamp(WorldPosition pos);
    void ChangeToWanderNpc();
    // an associated work item: the aimable form. See WanderNpc above.
    void ChangeToWanderNpc(uint32 npcEntry, WorldPosition pos);
    void ChangeToWanderRandom(WorldPosition anchor);
    void ChangeToDoQuest(uint32 questId, Quest const* quest);
    void ChangeToTravelFlight(uint32 flightMasterEntry, WorldPosition flightMasterPos, std::vector<uint32> path);
    void ChangeToOutdoorPvp(ObjectGuid::LowType capturePointSpawnId = 0);
    void ChangeToDoGather();
    void ChangeToRest();
    void ChangeToIdle();
    bool CanChangeTo(NewRpgStatus status);
    void Reset();
    void SetMoveFarTo(WorldPosition pos);
    std::string ToString();
};

struct NewRpgStatistic
{
    uint32 questAccepted{0};
    uint32 questCompleted{0};
    uint32 questAbandoned{0};
    uint32 questRewarded{0};
    uint32 questDropped{0};
    // Which OrganizeQuestLog pass dropped the quest. Each drop
    // there also counts in questDropped, so these split it, never add to it.
    uint32 dropUnworthy{0};
    uint32 dropOffZone{0};
    uint32 dropWipe{0};
    NewRpgStatistic operator+(NewRpgStatistic const& other) const
    {
        NewRpgStatistic result;
        result.questAccepted = this->questAccepted + other.questAccepted;
        result.questCompleted = this->questCompleted + other.questCompleted;
        result.questAbandoned = this->questAbandoned + other.questAbandoned;
        result.questRewarded = this->questRewarded + other.questRewarded;
        result.questDropped = this->questDropped + other.questDropped;
        result.dropUnworthy = this->dropUnworthy + other.dropUnworthy;
        result.dropOffZone = this->dropOffZone + other.dropOffZone;
        result.dropWipe = this->dropWipe + other.dropWipe;
        return result;
    }
    NewRpgStatistic& operator+=(NewRpgStatistic const& other)
    {
        this->questAccepted += other.questAccepted;
        this->questCompleted += other.questCompleted;
        this->questAbandoned += other.questAbandoned;
        this->questRewarded += other.questRewarded;
        this->questDropped += other.questDropped;
        this->dropUnworthy += other.dropUnworthy;
        this->dropOffZone += other.dropOffZone;
        this->dropWipe += other.dropWipe;
        return *this;
    }
};

#endif
