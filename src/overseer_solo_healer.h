#ifndef OVERSEER_SOLO_HEALER_H
#define OVERSEER_SOLO_HEALER_H

// A HEALER ALONE IN OPEN-WORLD COMBAT MUST FIGHT.
//
// Upstream mod-playerbots (AiFactory::AddDefaultCombatStrategies) adds solo
// damage strategies to healing specs only when `!player->GetGroup()` at AI
// build time. That leaves a healer stranded with a heal strategy and no damage
// strategy in two ways: (1) roster families keep `Group*` intact across
// continents under KeepRosterGrouped, and (2) leaving a group does not rebuild
// strategies, so an ungrouped healer still carries the heal strategy left over
// from its earlier group. In both cases the healer stays in its healing
// strategy (disc, holy heal, resto, holy), heals itself on every hit, and
// never strikes back. Because health changes on both sides, the #1390 /
// #1411 stale-combat standoff rule never releases the fight, locking the
// character in combat for hours and blocking every hearth, walk, and errand.
//
// Switching on an active heal strategy therefore does NOT require `inGroup`,
// covering both grouped-alone healers and ungrouped healers carrying a
// leftover heal strategy. Lost-record recovery DOES require `inGroup` so
// ungrouped solo-leveling healers that upstream gave damage are left alone.
//
// Engine::addStrategy removes sibling strategies inside the class's
// CombatStrategyFactoryInternal, so adding the class damage strategy replaces
// the heal strategy. This header remembers the exact replaced heal strategy
// name and restores it via "+" + savedHeal when combat ends, a living
// groupmate comes within SOLO_HEALER_GROUPMATE_YARDS on the same map, health
// drops to SOLO_HEALER_LOW_HEALTH_PCT (so classes whose damage strategy lacks
// direct heals still heal themselves), or immediately on entering an instance,
// raid group, dungeon/raid run, or battleground/arena.
//
// LOST-RECORD / LOGOUT RECOVERY. On logout/relog, mod-playerbots rebuilds
// strategies from spent talents via AiFactory::AddDefaultCombatStrategies and
// the adapter prunes offline GUIDs. If the in-memory book is lost while a
// grouped character stays online carrying the solo damage strategy with no
// heal strategy, the spent talent tree (DominantTree) identifies the healer's
// own heal strategy and restores it once outside solo combat (or on low health
// or entering a protected zone). Ungrouped healers (inGroup == false) are left
// alone because upstream AiFactory legitimately gives them solo damage.
//
// No AzerothCore include: tests/test_solo_healer_combat.cpp compiles this alone.

#include <cstdint>
#include <ctime>
#include <string>

namespace OverseerDecisions
{

constexpr float SOLO_HEALER_GROUPMATE_YARDS = 100.0f;
constexpr time_t SOLO_HEALER_HOLD_SECONDS = 5;
constexpr time_t SOLO_HEALER_MIN_FLIP_SECONDS = 10;
constexpr unsigned SOLO_HEALER_LOW_HEALTH_PCT = 45;
constexpr unsigned SOLO_HEALER_RESUME_HEALTH_PCT = 75;

// Class IDs from SharedDefines.h (no core include).
constexpr uint8_t SOLO_HEALER_CLASS_PALADIN = 2;
constexpr uint8_t SOLO_HEALER_CLASS_PRIEST = 5;
constexpr uint8_t SOLO_HEALER_CLASS_SHAMAN = 7;
constexpr uint8_t SOLO_HEALER_CLASS_DRUID = 11;

// Combat strategy name to pass to ChangeStrategy("+" + name, BOT_STATE_COMBAT)
// when a healer of `classId` must fight alone, or "" for non-healer classes.
// Matches mod-playerbots CombatStrategyFactoryInternal keys:
//   Paladin: "offheal" (Retribution damage + Holy Light / Holy Shock self-heal)
//   Priest:  "holy dps" (Smite / Holy Fire + Shield / Flash Heal / Renew)
//   Shaman:  "ele" (Elemental damage; low-health restore covers self-healing)
//   Druid:   "balance" (Balance damage; low-health restore covers self-healing)
inline std::string SoloHealerDamageStrategy(uint8_t classId)
{
    switch (classId)
    {
        case SOLO_HEALER_CLASS_PALADIN:
            return "offheal";
        case SOLO_HEALER_CLASS_PRIEST:
            return "holy dps";
        case SOLO_HEALER_CLASS_SHAMAN:
            return "ele";
        case SOLO_HEALER_CLASS_DRUID:
            return "balance";
        default:
            return "";
    }
}

// The healing strategy name for a healer whose dominant spent talent tree is
// `dominantTree` (0..2 from DominantTree, 255 = none), or "" when the class or
// tree is not a healer spec. Used for lost-record recovery while online.
inline std::string SoloHealerTalentHealStrategy(uint8_t classId, uint8_t dominantTree)
{
    switch (classId)
    {
        case SOLO_HEALER_CLASS_PALADIN:
            return dominantTree == 0 ? "holy" : "";
        case SOLO_HEALER_CLASS_PRIEST:
            if (dominantTree == 0)
                return "disc";
            if (dominantTree == 1)
                return "holy heal";
            return "";
        case SOLO_HEALER_CLASS_SHAMAN:
            return dominantTree == 2 ? "resto" : "";
        case SOLO_HEALER_CLASS_DRUID:
            return dominantTree == 2 ? "resto" : "";
        default:
            return "";
    }
}

// Whether `strategy` is one of `classId`'s healing combat strategies in
// mod-playerbots CombatStrategyFactoryInternal.
inline bool SoloHealerIsHealStrategy(uint8_t classId, std::string const& strategy)
{
    switch (classId)
    {
        case SOLO_HEALER_CLASS_PALADIN:
            return strategy == "holy";
        case SOLO_HEALER_CLASS_PRIEST:
            return strategy == "disc" || strategy == "holy heal";
        case SOLO_HEALER_CLASS_SHAMAN:
            return strategy == "resto";
        case SOLO_HEALER_CLASS_DRUID:
            return strategy == "resto";
        default:
            return false;
    }
}

struct SoloHealerFacts
{
    uint8_t classId = 0;
    uint8_t dominantTree = 255;       // DominantTree(points); 255 = unread/none
    bool alive = false;
    bool inCombat = false;
    bool hasAttackableHostile = false;
    bool onInstanceMap = false;       // Map::Instanceable()
    bool inRaidGroup = false;         // group && group->isRaidGroup()
    bool inRaidOrDungeonRun = false;  // InDungeonRun(bot)
    bool inBattleground = false;      // InBattleground() || InArena()
    bool inGroup = false;             // player->GetGroup() != nullptr
    bool groupmateNear = false;       // living groupmate on same map <= 100y
    unsigned healthPct = 100;         // 0..100
    std::string activeHeal;           // currently present class heal strategy, or ""
    bool hasDamageStrategy = false;   // currently carrying SoloHealerDamageStrategy
    time_t now = 0;
};

struct SoloHealerBook
{
    std::string savedHeal;     // exact heal strategy replaced, or ""
    time_t soloCombatSince = 0;
    time_t lastFlipAt = 0;
};

enum class SoloHealerAction
{
    None,
    SwitchToDamage,  // ChangeStrategy("+" + strategy, BOT_STATE_COMBAT)
    RestoreHeal,     // ChangeStrategy("+" + strategy, BOT_STATE_COMBAT)
};

struct SoloHealerStep
{
    SoloHealerAction action = SoloHealerAction::None;
    std::string strategy;
    SoloHealerBook next;
    bool recoveredFromLostRecord = false;
};

inline bool SoloHealerFlipReady(time_t lastFlipAt, time_t now)
{
    if (lastFlipAt <= 0 || now < lastFlipAt)
        return true;
    return now - lastFlipAt >= SOLO_HEALER_MIN_FLIP_SECONDS;
}

inline SoloHealerStep DecideSoloHealerRestore(
    std::string const& healStrat, bool protectedZone, bool canFightSolo, unsigned healthPct,
    bool flipReady, time_t now, bool recovered, SoloHealerBook const& book)
{
    SoloHealerStep step;
    step.next = book;
    bool const needRestore =
        protectedZone || !canFightSolo || healthPct <= SOLO_HEALER_LOW_HEALTH_PCT;
    if (needRestore && (protectedZone || flipReady))
    {
        step.action = SoloHealerAction::RestoreHeal;
        step.strategy = healStrat;
        step.recoveredFromLostRecord = recovered;
        step.next.savedHeal.clear();
        step.next.soloCombatSince = 0;
        step.next.lastFlipAt = now;
    }
    return step;
}

inline SoloHealerStep DecideSoloHealerCombat(SoloHealerFacts const& f, SoloHealerBook const& book)
{
    SoloHealerStep step;
    step.next = book;

    std::string const damageStrat = SoloHealerDamageStrategy(f.classId);
    if (damageStrat.empty())
    {
        step.next = SoloHealerBook{};
        return step;
    }

    bool const protectedZone =
        f.onInstanceMap || f.inRaidGroup || f.inRaidOrDungeonRun || f.inBattleground;
    bool const canFightSolo =
        f.alive && f.inCombat && f.hasAttackableHostile && !protectedZone && !f.groupmateNear;
    bool const flipReady = SoloHealerFlipReady(book.lastFlipAt, f.now);

    if (!book.savedHeal.empty())
    {
        if (!f.activeHeal.empty())
        {
            // Already restored externally (e.g. relog or operator command).
            step.next.savedHeal.clear();
            step.next.soloCombatSince = 0;
            return step;
        }
        return DecideSoloHealerRestore(book.savedHeal, protectedZone, canFightSolo, f.healthPct,
                                       flipReady, f.now, false, book);
    }

    std::string const talentHeal = SoloHealerTalentHealStrategy(f.classId, f.dominantTree);
    // Lost-record recovery applies only to grouped healers: upstream AiFactory
    // legitimately gives ungrouped solo-leveling healers their damage strategy.
    if (f.inGroup && f.activeHeal.empty() && f.hasDamageStrategy && !talentHeal.empty())
        return DecideSoloHealerRestore(talentHeal, protectedZone, canFightSolo, f.healthPct,
                                       flipReady, f.now, true, book);

    if (!SoloHealerIsHealStrategy(f.classId, f.activeHeal) || !canFightSolo ||
        f.healthPct < SOLO_HEALER_RESUME_HEALTH_PCT)
    {
        step.next.soloCombatSince = 0;
        return step;
    }

    if (book.soloCombatSince <= 0 || book.soloCombatSince > f.now)
    {
        step.next.soloCombatSince = f.now;
        return step;
    }

    if (f.now - book.soloCombatSince < SOLO_HEALER_HOLD_SECONDS || !flipReady)
        return step;

    step.action = SoloHealerAction::SwitchToDamage;
    step.strategy = damageStrat;
    step.next.savedHeal = f.activeHeal;
    step.next.soloCombatSince = 0;
    step.next.lastFlipAt = f.now;
    return step;
}

}  // namespace OverseerDecisions

#endif  // OVERSEER_SOLO_HEALER_H
