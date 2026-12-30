/*
 * A healer alone in open-world combat switches to its damage strategy and
 * restores its exact heal strategy afterwards.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_solo_healer.h"

#include <cstdio>
#include <cstdlib>

using OverseerDecisions::DecideSoloHealerCombat;
using OverseerDecisions::SOLO_HEALER_CLASS_DRUID;
using OverseerDecisions::SOLO_HEALER_CLASS_PALADIN;
using OverseerDecisions::SOLO_HEALER_CLASS_PRIEST;
using OverseerDecisions::SOLO_HEALER_CLASS_SHAMAN;
using OverseerDecisions::SOLO_HEALER_HOLD_SECONDS;
using OverseerDecisions::SOLO_HEALER_LOW_HEALTH_PCT;
using OverseerDecisions::SOLO_HEALER_MIN_FLIP_SECONDS;
using OverseerDecisions::SOLO_HEALER_RESUME_HEALTH_PCT;
using OverseerDecisions::SoloHealerAction;
using OverseerDecisions::SoloHealerBook;
using OverseerDecisions::SoloHealerDamageStrategy;
using OverseerDecisions::SoloHealerFacts;
using OverseerDecisions::SoloHealerStep;
using OverseerDecisions::SoloHealerTalentHealStrategy;

namespace
{

int failures = 0;

void Check(bool cond, char const* label)
{
    if (!cond)
    {
        std::fprintf(stderr, "FAIL: %s\n", label);
        ++failures;
    }
}

SoloHealerFacts SoloShaman(time_t now)
{
    SoloHealerFacts f;
    f.classId = SOLO_HEALER_CLASS_SHAMAN;
    f.dominantTree = 2;
    f.alive = true;
    f.inCombat = true;
    f.hasAttackableHostile = true;
    f.inGroup = true;
    f.healthPct = 95;
    f.activeHeal = "resto";
    f.now = now;
    return f;
}

void TestSwitchesAfterHoldAndRestoresExactHealWhenFightEnds()
{
    SoloHealerBook book;
    // t=1000: first poll in solo combat starts the 5s hold, does NOT switch yet.
    SoloHealerStep s1 = DecideSoloHealerCombat(SoloShaman(1000), book);
    Check(s1.action == SoloHealerAction::None, "first solo combat poll waits");
    Check(s1.next.soloCombatSince == 1000, "soloCombatSince recorded");

    // t=1000 + SOLO_HEALER_HOLD_SECONDS - 1: still inside hold.
    SoloHealerStep s2 =
        DecideSoloHealerCombat(SoloShaman(1000 + SOLO_HEALER_HOLD_SECONDS - 1), s1.next);
    Check(s2.action == SoloHealerAction::None, "4s still inside hold");

    // t=1000 + SOLO_HEALER_HOLD_SECONDS: reaches hold -> switches to "ele".
    time_t const switchedAt = 1000 + SOLO_HEALER_HOLD_SECONDS;
    SoloHealerStep s3 = DecideSoloHealerCombat(SoloShaman(switchedAt), s2.next);
    Check(s3.action == SoloHealerAction::SwitchToDamage, "switches after 5s hold");
    Check(s3.strategy == "ele", "shaman switches to ele");
    Check(s3.next.savedHeal == "resto", "saved exact replaced heal strategy");
    Check(s3.next.lastFlipAt == switchedAt, "lastFlipAt recorded");

    // Fight ends inside SOLO_HEALER_MIN_FLIP_SECONDS -> does not flip early.
    SoloHealerFacts outEarly = SoloShaman(switchedAt + SOLO_HEALER_MIN_FLIP_SECONDS - 1);
    outEarly.inCombat = false;
    outEarly.hasAttackableHostile = false;
    outEarly.activeHeal.clear();
    outEarly.hasDamageStrategy = true;
    SoloHealerStep s4 = DecideSoloHealerCombat(outEarly, s3.next);
    Check(s4.action == SoloHealerAction::None, "respects 10s min flip cooldown");

    // After SOLO_HEALER_MIN_FLIP_SECONDS: restores exact saved "resto".
    SoloHealerFacts outReady = outEarly;
    outReady.now = switchedAt + SOLO_HEALER_MIN_FLIP_SECONDS;
    SoloHealerStep s5 = DecideSoloHealerCombat(outReady, s4.next);
    Check(s5.action == SoloHealerAction::RestoreHeal, "restores heal after cooldown");
    Check(s5.strategy == "resto", "restores exact saved resto");
    Check(s5.next.savedHeal.empty(), "savedHeal cleared on restore");
}

void TestAllFourHealerClassesAndNonHealerExclusion()
{
    Check(SoloHealerDamageStrategy(SOLO_HEALER_CLASS_PALADIN) == "offheal", "paladin -> offheal");
    Check(SoloHealerDamageStrategy(SOLO_HEALER_CLASS_PRIEST) == "holy dps", "priest -> holy dps");
    Check(SoloHealerDamageStrategy(SOLO_HEALER_CLASS_SHAMAN) == "ele", "shaman -> ele");
    Check(SoloHealerDamageStrategy(SOLO_HEALER_CLASS_DRUID) == "balance", "druid -> balance");
    // Warriors (class 1) and other non-healers are never touched.
    Check(SoloHealerDamageStrategy(1).empty(), "warrior untouched");

    // Disc priest remembers "disc", Holy priest remembers "holy heal".
    for (char const* heal : {"disc", "holy heal"})
    {
        SoloHealerFacts f;
        f.classId = SOLO_HEALER_CLASS_PRIEST;
        f.dominantTree = (std::string(heal) == "disc") ? 0 : 1;
        f.alive = true;
        f.inCombat = true;
        f.hasAttackableHostile = true;
        f.healthPct = 100;
        f.activeHeal = heal;
        f.now = 2000;
        SoloHealerBook b;
        b = DecideSoloHealerCombat(f, b).next;
        f.now = 2008;
        SoloHealerStep sw = DecideSoloHealerCombat(f, b);
        Check(sw.action == SoloHealerAction::SwitchToDamage, "priest switches");
        Check(sw.strategy == "holy dps", "priest uses holy dps");
        Check(sw.next.savedHeal == heal, "priest saves exact heal name");

        // Groupmate arrives within 100y -> restores exact heal after 10s.
        f.activeHeal.clear();
        f.hasDamageStrategy = true;
        f.groupmateNear = true;
        f.now = 2018;
        SoloHealerStep back = DecideSoloHealerCombat(f, sw.next);
        Check(back.action == SoloHealerAction::RestoreHeal, "groupmate arrival restores");
        Check(back.strategy == heal, "priest restores exact disc/holy heal");
    }

    // Warrior in combat alone (class 1) produces None.
    SoloHealerFacts warrior = SoloShaman(3000);
    warrior.classId = 1;
    warrior.activeHeal = "prot";
    SoloHealerStep w = DecideSoloHealerCombat(warrior, SoloHealerBook{});
    Check(w.action == SoloHealerAction::None, "warrior ignored");
}

void TestLowHealthRestoresHealAndWaitsToResumeDamage()
{
    SoloHealerBook book;
    SoloHealerFacts f = SoloShaman(4000);
    book = DecideSoloHealerCombat(f, book).next;
    f.now = 4008;
    SoloHealerStep sw = DecideSoloHealerCombat(f, book);
    Check(sw.action == SoloHealerAction::SwitchToDamage, "enters ele");

    // Health drops to 44% (<= 45%) at t=4020 -> restores "resto" to self-heal.
    f.now = 4020;
    f.activeHeal.clear();
    f.hasDamageStrategy = true;
    f.healthPct = SOLO_HEALER_LOW_HEALTH_PCT - 1;
    SoloHealerStep low = DecideSoloHealerCombat(f, sw.next);
    Check(low.action == SoloHealerAction::RestoreHeal, "low health restores heal");
    Check(low.strategy == "resto", "restores resto on low health");

    // Healed only below SOLO_HEALER_RESUME_HEALTH_PCT: stays in heal strategy.
    f.now = 4035;
    f.activeHeal = "resto";
    f.hasDamageStrategy = false;
    f.healthPct = SOLO_HEALER_RESUME_HEALTH_PCT - 15;
    SoloHealerStep mid = DecideSoloHealerCombat(f, low.next);
    Check(mid.action == SoloHealerAction::None, "waits until >=75% health to resume damage");
    Check(mid.next.soloCombatSince == 0, "does not start hold below 75% health");

    // Healed above SOLO_HEALER_RESUME_HEALTH_PCT: starts hold, then flips back.
    f.now = 4040;
    f.healthPct = SOLO_HEALER_RESUME_HEALTH_PCT + 5;
    mid = DecideSoloHealerCombat(f, mid.next);
    Check(mid.action == SoloHealerAction::None, "starts 5s hold once healthy");
    f.now = 4045;
    SoloHealerStep again = DecideSoloHealerCombat(f, mid.next);
    Check(again.action == SoloHealerAction::SwitchToDamage, "resumes damage once healed");
}

void TestProtectedZonesNeverSwitchAndRestoreImmediately()
{
    SoloHealerBook switched;
    switched.savedHeal = "holy";
    switched.lastFlipAt = 5000;

    // Never switches in instance, raid group, dungeon/raid run, or battleground.
    for (int mode = 0; mode < 4; ++mode)
    {
        SoloHealerFacts f;
        f.classId = SOLO_HEALER_CLASS_PALADIN;
        f.dominantTree = 0;
        f.alive = true;
        f.inCombat = true;
        f.hasAttackableHostile = true;
        f.healthPct = 100;
        f.activeHeal = "holy";
        f.onInstanceMap = (mode == 0);
        f.inRaidGroup = (mode == 1);
        f.inRaidOrDungeonRun = (mode == 2);
        f.inBattleground = (mode == 3);
        f.now = 5000;
        SoloHealerBook b = DecideSoloHealerCombat(f, SoloHealerBook{}).next;
        f.now = 5020;
        SoloHealerStep s = DecideSoloHealerCombat(f, b);
        Check(s.action == SoloHealerAction::None, "never switches in protected zone");

        // Already switched and enters protected zone even 2s after flip -> restores NOW.
        f.activeHeal.clear();
        f.hasDamageStrategy = true;
        f.now = 5002;
        SoloHealerStep r = DecideSoloHealerCombat(f, switched);
        Check(r.action == SoloHealerAction::RestoreHeal, "protected zone restores immediately");
        Check(r.strategy == "holy", "restores saved holy immediately");
    }
}

void TestLostRecordRecoversFromTalentTreeAndDoesNotTouchTrueDpsSpec()
{
    // Empty book (simulating lost in-memory state) on a GROUPED Resto Shaman
    // carrying "ele" with no heal strategy after combat ends -> recovers "resto".
    SoloHealerFacts f = SoloShaman(6000);
    f.inGroup = true;
    f.inCombat = false;
    f.hasAttackableHostile = false;
    f.activeHeal.clear();
    f.hasDamageStrategy = true;
    f.dominantTree = 2;  // Restoration
    SoloHealerStep rec = DecideSoloHealerCombat(f, SoloHealerBook{});
    Check(rec.action == SoloHealerAction::RestoreHeal, "lost record recovers heal in group");
    Check(rec.strategy == "resto", "recovers resto from talent tree");
    Check(rec.recoveredFromLostRecord, "flags lost-record recovery");

    // Healer with NO group, damage strategy on, no record, out of combat:
    // upstream AiFactory legitimately gave it damage for solo leveling -> untouched.
    SoloHealerFacts ungrouped = f;
    ungrouped.inGroup = false;
    SoloHealerStep soloOut = DecideSoloHealerCombat(ungrouped, SoloHealerBook{});
    Check(soloOut.action == SoloHealerAction::None, "ungrouped healer out of combat untouched");
    Check(!soloOut.recoveredFromLostRecord, "ungrouped healer not flagged as recovered");

    // Healer with NO group, leftover heal strategy still active, alone in
    // open-world combat -> switches to damage after hold and restores heal
    // once the fight ends (leaving a group does not rebuild AI strategies).
    SoloHealerFacts leftover = SoloShaman(7000);
    leftover.inGroup = false;
    leftover.activeHeal = "resto";
    SoloHealerBook leftoverBook = DecideSoloHealerCombat(leftover, SoloHealerBook{}).next;
    leftover.now = 7000 + SOLO_HEALER_HOLD_SECONDS;
    SoloHealerStep leftoverSw = DecideSoloHealerCombat(leftover, leftoverBook);
    Check(leftoverSw.action == SoloHealerAction::SwitchToDamage,
          "ungrouped healer with active heal switches in combat");
    Check(leftoverSw.strategy == "ele", "ungrouped shaman switches to ele");
    Check(leftoverSw.next.savedHeal == "resto", "ungrouped shaman saves leftover heal");
    leftover.inCombat = false;
    leftover.hasAttackableHostile = false;
    leftover.activeHeal.clear();
    leftover.hasDamageStrategy = true;
    leftover.now = 7000 + SOLO_HEALER_HOLD_SECONDS + SOLO_HEALER_MIN_FLIP_SECONDS;
    SoloHealerStep leftoverBack = DecideSoloHealerCombat(leftover, leftoverSw.next);
    Check(leftoverBack.action == SoloHealerAction::RestoreHeal,
          "ungrouped healer restores saved heal after fight");
    Check(leftoverBack.strategy == "resto", "ungrouped healer restores exact resto");

    // True Elemental Shaman (dominantTree == 0) carrying "ele" is NEVER touched!
    SoloHealerFacts trueEle = f;
    trueEle.dominantTree = 0;  // Elemental
    SoloHealerStep eleStep = DecideSoloHealerCombat(trueEle, SoloHealerBook{});
    Check(eleStep.action == SoloHealerAction::None, "true Elemental shaman untouched");
    Check(SoloHealerTalentHealStrategy(SOLO_HEALER_CLASS_SHAMAN, 0).empty(),
          "elemental tree has no heal fallback");

    // Already restored on relog (activeHeal present while stale book had savedHeal):
    // clears stale book without issuing a redundant flip.
    SoloHealerBook stale;
    stale.savedHeal = "resto";
    SoloHealerFacts relogged = SoloShaman(6100);
    relogged.inCombat = false;
    relogged.activeHeal = "resto";
    SoloHealerStep clean = DecideSoloHealerCombat(relogged, stale);
    Check(clean.action == SoloHealerAction::None, "relogged healer needs no flip");
    Check(clean.next.savedHeal.empty(), "stale savedHeal cleared after relog");
}

}  // namespace

int main()
{
    TestSwitchesAfterHoldAndRestoresExactHealWhenFightEnds();
    TestAllFourHealerClassesAndNonHealerExclusion();
    TestLowHealthRestoresHealAndWaitsToResumeDamage();
    TestProtectedZonesNeverSwitchAndRestoreImmediately();
    TestLostRecordRecoversFromTalentTreeAndDoesNotTouchTrueDpsSpec();
    if (failures > 0)
    {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("solo healer combat: all tests passed\n");
    return EXIT_SUCCESS;
}
