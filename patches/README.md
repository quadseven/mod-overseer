# Local patches against the pinned upstream trees

`realm-pins.env` at the repository root pins the upstream repositories by SHA
and the build compiles them **verbatim**. That is the right default, and it is
why the image is reproducible - but on its own it means a bug in upstream's
code has exactly two outcomes: open a PR upstream and wait, or live with it.

This directory is the third option. Each file here is a small, exactly-matching
diff applied to a pinned tree at build time, by the patch step of
`.github/workflows/build.yml` and `.github/workflows/check.adapter.yml`, after
the clone and before the compile.

A patch here is **temporary by construction**. It exists to hold a fix until
upstream takes it, and it is designed to break loudly the moment it stops being
needed.

## Layout

```
patches/
  <upstream-tree-name>/
    NNNN-short-description.patch
```

`<upstream-tree-name>` is exactly the directory the build clones that repo
into, which makes the target unambiguous:

| directory                     | tree it patches                          |
| ----------------------------- | ---------------------------------------- |
| `patches/azerothcore-wotlk/`  | the core fork (`CORE_*`)                 |
| `patches/mod-playerbots/`     | `modules/mod-playerbots` (`MODULE_*`)    |
| `patches/mod-ollama-chat/`    | `modules/mod-ollama-chat`                |
| `patches/mod-dungeon-clear/`  | `modules/mod-dungeon-clear`              |
| `patches/mod-junk-to-gold/`   | `modules/mod-junk-to-gold`               |

Only directories that hold at least one patch exist. `apply-patches.sh` refuses
a directory whose name does not match a tree in the build context, and refuses
a directory that holds no `*.patch` file, so a typo or a leftover cannot become
a silently-skipped patch.

Patches apply in filename order within a directory, hence the `NNNN-` prefix.

This repository is `mod-overseer` itself, so there is no
`patches/mod-overseer/`: a change to the module is an ordinary commit here, and
the deployment pins this repository by SHA the same way `realm-pins.env` pins
the modules above.

## Adding a patch

1. Fetch the tree at the pin it will be applied to:
   `git clone <repo> && git checkout <SHA from realm-pins.env>`
2. Make the change, then `git diff > NNNN-name.patch`.
3. Prepend the WHY block (see below) above the `--- a/` line. Everything before
   the first diff header is ignored by `git apply`, so it is free-form prose.
4. Drop it in the right directory. **Nothing else needs editing** - not the
   build workflow, not the check workflow, not `apply-patches.sh`.
5. `bash apply-patches.sh <acore-root> --check` proves it still matches the
   pinned tree. The pull request check (`check.adapter.yml`, or
   `scripts/check-locally.sh adapter`) lays out the build's exact tree and
   performs a **real** apply, which is the only step that proves the patch
   **changes bytes**: a dry run cannot tell "would change this file" from
   "never looked at this file" (see a private tracker item below).

## What every patch must carry

The diff says *what*. The header must say *why*, and above all **what would let
this file be deleted** - because these files are meant to be deleted, and a
patch nobody knows how to retire outlives its reason. Use the existing patches
as the template:

- `WHY THIS PATCH EXISTS` - the defect, cited to file:line at the pinned SHA,
  and the issue that holds the analysis if there is one.
- `WHAT WOULD LET THIS PATCH BE DELETED` - the upstream change that retires it,
  and the upstream PR link once one is open.
- `APPLIES TO` - repo, SHA, and the function or region touched.

## When a patch stops applying

The build fails. On purpose. See the header of `apply-patches.sh` for why
`git apply` was chosen for exactly this property, and never `patch -p1`.

> **That was not true between 2026-08-17 and 2026-08-25 (a private tracker item).**
> `git apply` resolves a patch's paths against the top level of the repository
> it *discovers*, not the directory it is pointed at with `-C`. The build
> deletes each module's `.git`, so git walked up, found the **core's**
> repository, and gave itself a path prefix of `modules/mod-playerbots/`.
> Every path outside that prefix was **skipped** - announced on stderr, and
> then **exit 0**, which `git apply --check` did too. Whether a patch's paths
> landed inside the prefix depended on whether it carried a `diff --git`
> header, so `0001`/`0002` applied and `0003`/`0004`/`0005` did not, for eight
> days, while both the build and the PR check reported all five applied.
>
> Nothing about the patch *files* was wrong, and nothing about them needs to be
> uniform: `apply-patches.sh` now pins `git apply` to the tree it was given
> (`GIT_CEILING_DIRECTORIES`), asserts that worked, treats any `Skipped patch`
> announcement as a hard failure, and - the check that does not depend on
> knowing any of this - **hashes every file a patch names before and after and
> fails unless the bytes moved**. Both header formats are fine. Do not "fix"
> this by reformatting patches.

A stale patch means upstream changed the code underneath it - very often by
taking the same fix. The only two correct responses are **delete the patch** or
**rebase it onto the new pin**. Do not add fuzz, do not add `|| true`, and do
not skip the step: a patch that quietly stops doing anything looks identical to
one that is still working, and the bug comes back with nobody watching.

**`mod-playerbots/0005-wander-npc-can-be-aimed.patch` is the one where deleting
is the wrong answer.** 0001-0004 fix upstream behaviour, so dropping one costs a
feature but still builds; 0005 ADDS an overload that `mod-overseer` calls
(`DriveTravel` -> `ChangeToWanderNpc(entry, pos)`), so dropping it breaks our own
compile 45 minutes into a build on `main`. Rebase it, or delete it and adapt the
call site in `mod_overseer.cpp` in the SAME commit. `realm-pins.env` carries
the full argument, and it is the file you are more likely to have open.

**`mod-playerbots/0006-wander-random-has-a-home-anchor.patch`** fixes
RPG_WANDER_RANDOM's random-walk-with-no-leash: `MoveRandomNear()` took a
`center` parameter that was never read, so every wander step originated from
the bot's own live position with nothing bounding how far the accumulated
walk could drift - which is how an under-20 family ended up standing next to
an elite in a high-level zone with nothing chasing them. Like 0001-0004, this
is a straight upstream-behaviour fix, not an added API: `mod-overseer` calls
nothing this patch adds, so dropping it (because upstream took an equivalent
fix, or because the pin moved and it no longer applies) costs the bound, not
the compile. Rebase it onto the new pin, or delete it once upstream's own fix
lands. See the patch's own header for the full trace to `NewRpgBaseAction.cpp`
and `NewRpgAction.cpp` at the pinned SHA.

**`mod-playerbots/0007-critical-health-out-of-combat-retreat.patch`** fixes
the death loop 0006 doesn't: a bot that revives at critical health right next
to what killed it has no self-preservation until combat resumes, because
`AddDefaultNonCombatStrategies` (`AiFactory.cpp`) never adds `"flee"`, and
even where the existing `"critical health"` trigger does fire, `FleeAction`
needs a combat target that doesn't exist yet. Two changes: `GrindTargetValue`'s
`attackers` loop gets the same level-gap/elite safety check `possible targets`
already has a few lines below it, so a bot stops choosing to re-engage
something that already proved lethal; and a new `RetreatFromDangerAction`
(calls `FleeManager` directly, which needs no target) is wired to `"critical
health"` and added to the non-combat engine, so a revived bot actually moves
away instead of standing still. Confirmed live against infra's wow-dev family
mid-death-loop before writing this, not guessed: `overseer_snapshot` showed
one bot motionless at 1/503 health, out of combat, for 20+ seconds straight
before being killed again by the same creature. Like 0006, a straight
upstream-behaviour fix - `mod-overseer` calls nothing this patch adds, so
dropping it costs the retreat, not the compile.

**`mod-playerbots/0008-bad-equip-is-a-greed-not-a-need.patch` fixes upstream
behaviour, same category as 0001-0004, 0006 and 0007** - dropping it costs the
fix but the build still compiles clean. `ITEM_USAGE_BAD_EQUIP` is the value
`ItemUsageValue` returns when a bot has decided it should NOT equip an item,
including when its CLASS cannot use it at all; `LootRollAction` listed it
alongside EQUIP and REPLACE and voted NEED on it, which is why a priest won a
two-handed axe she can never equip. Both roll sites now greed on it instead.
Originated and proven compiling in the public `quadseven/mod-overseer` repo
before landing here.

**`mod-playerbots/0010-quest-poi-unloaded-grid-is-not-a-bad-poi.patch` fixes
upstream behaviour, same category as 0001-0004 and 0006-0008** - dropping it
costs the fix but the build still compiles clean. A quest whose turn-in lies
in another zone was rejected outright, and the reason was not the distance cap
0003 already raised: the height lookup at the destination returned the
invalid-height sentinel, because a grid nobody has ever stood on is not paged
in and cannot answer for its own terrain. The rejection was circular - the
character could not travel there because the height was unknown, and the
height was unknown because nothing had travelled there. Confirmed live rather
than reasoned: a probe logged `POI reject: BAD-HEIGHT dz=-100000.0 at
(-10499,-1158) dist=1843` every twenty seconds for hours while the nearest
character sat 1,897 yards away. The fix forgives an unanswerable height ONLY
when `IsGridLoaded()` is false, so a loaded grid reporting a bad height is
still rejected exactly as before; it is safe because the POI struct carries
only x and y, so nothing downstream ever wanted that z. Cross-zone turn-ins
began completing within minutes of deploying it.

**`mod-playerbots/0012-an-aimed-wander-may-name-a-place.patch` fixes upstream
behaviour, same category as 0001-0004 and 0006-0008, 0010** - dropping it costs
the fix but the build still compiles clean. Nothing could put a party inside a
dungeon: the clear command refuses outside an instance and has no travel verb,
the dungeon finder draws its list from the random-bot manager so roster
characters never queue, and the map holds zero `quest_poi` rows so no held quest
can lead the way either. That left walking in, which the travel machinery was
already capable of - except an aim could only name a CREATURE, and an instance
portal is an areatrigger with no entry to name (the nearest spawn to the one
this was written for is 22.8 yards away, outside the trigger's 7 yard radius,
so aiming at it stops short). This makes the aimed-wander branch gate on the
POSITION rather than the entry, so an aim may say "go here" and mean it. A
wander the bot chose for itself still carries an empty position and is
untouched. The walk itself needed no change; it was always positional, and the
entry was only ever consulted on arrival. Pairs with `at:<map>:<x>,<y>,<z>` in
this module's own travel aim.

**`mod-playerbots/0019-dismount-fall-keeps-its-flags-and-its-bound.patch` fixes
upstream behaviour** - dropping it costs the fix but the build still compiles
clean, as long as all of it goes: the `CompleteDismount` return value and
`PlayerbotAI::FinishDismountDescent` are one change. `CompleteDismount` cleared
the falling flag under the spline `MoveFall` had just started, and `MoveFall`'s
search has no real bound, so one dismount could commit to any drop. The flag now
stays while a fall spline runs, and the settle is held to 50 yards unless the
bot has a flight flag. Keeping the flag is only safe with the landing clear in
the same patch: the core clears it at the end of a fall spline for creatures
only, so a bot with no client would otherwise keep it, and routing with it.

**`mod-playerbots/0023-a-key-or-quest-item-is-not-left-for-a-full-bag.patch`
fixes upstream behaviour** - dropping it costs the fix and nothing else.
`StoreLootAction::Execute` skipped every non-stacking item once "bag space" read
over 80 percent for a bot whose master is not a real player, which is every
family member. A key goes to the keyring, which that value does not count, and a
quest item is the reason the corpse was opened, so neither is skipped that way
any more (#1424: Blackrock Depths' Prison Cell Key and Ironfel). The core's own
store check still refuses an item with no room.

**`mod-playerbots/0030-a-class-wears-its-own-armor-first.patch` fixes
upstream behaviour** - dropping it costs the fix and nothing else.
`ItemUsageValue::QueryItemUsageForEquip` judged an armor upgrade on the stat
score alone, and that score prices armor at 0.001 a point, so a paladin kept a
cloth or mail piece over a plate one that scored a hair lower, and swapped worn
plate for cloth that scored 10 percent more (wow-overseer#2623). Between two
body armor pieces of different subclasses the class's own armor now wins unless
the lighter piece scores more than 1.25 times it; cloaks, shields, jewelry,
weapons and same-subclass pieces are scored as before. Proven by
`tests/replay_armor_class.py`.

**`mod-playerbots/0023-a-full-quest-log-is-trimmed-not-wiped.patch` and
`mod-playerbots/0023-an-off-zone-quest-is-trimmed-with-the-rest-of-the-log.patch`
fix upstream behaviour** - dropping them costs the trim, and 0024 then no longer
applies. Once a bot's log has fewer than two free slots,
`NewRpgBaseAction::OrganizeQuestLog` dropped every quest of another zone and
then wiped the whole log, finished quests included, so the log refilled at the
next giver and was wiped again. The two patches keep finished quests and drop
only enough of the least-progressed quests to leave three slots free. They are
the image's own patches 0033 and 0034, ported so this module tests the tree that
ships.

**`mod-playerbots/0024-the-legacy-quests-keep-their-log-slot.patch` fixes
upstream behaviour** - dropping it costs the fix and nothing else.
`NewRpgBaseAction::OrganizeQuestLog` removes every dungeon-type quest once a
bot's log has fewer than two free slots, and then trims the log. Dark Iron
Legacy (3801, 3802) is a dungeon-type quest of another zone, so a family member
that took 3802 at Franclorn Forgewright lost it before the Fineous Darkvire kill
and never earned the Shadowforge Key (#1444). Attunement to the Core (7848, 7487)
is one too, so a raid seat that took it lost it and fetched it again (#1948).
Both removal passes (the unworthy pass and the trim, after the two 0023 patches)
now skip those four quests; every other quest is tidied as before. It changes the
same lines as the image's patch 0047, and the two are changed together: the realm
builds 0047, so a change here alone reaches no bot. Proven by `tests/replay_legacy_quest_log.py`.

**`mod-playerbots/0025-the-guild-advertisements-are-pruned-from-bot-speech.patch`
fixes upstream data** - dropping it costs the prune and nothing else. It adds
one update file to `data/sql/playerbots/updates/`, the folder the module's own
database updater applies, deleting the four `suggest_something` rows of
`ai_playerbot_texts` that are guild searches (741, 743, 801, 816): a bot already
in a guild said it was looking for one. The prune had been merged in the site's
repository, where nothing applies it (site #2252). Proven by
`tests/replay_guild_ads_prune.py`, which applies the patch and runs the SQL
against the seed rows.
