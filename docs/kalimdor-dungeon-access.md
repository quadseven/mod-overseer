# Kalimdor dungeon access, per faction

Which pre-Molten-Core dungeons on Kalimdor the dungeon runner can reach, for each faction, and what stands in the way. Every number comes from a table: the portal rows in `DungeonPortals()` (`src/mod_overseer.cpp`), the world database's `areatrigger`, `areatrigger_teleport`, `dungeon_access_template`, `gameobject` and `creature` rows, `Lock.dbc` and `DungeonEncounter.dbc`, the shipped navmesh tiles, and the travel survey (`playerbots_travelnode*`). The live record in the main table is the dev realm's `overseer_dungeon_run` table on 2026-09-24. The rows #579 tracks, on both continents, have a later record in [Live outcomes for the #579 rows](#live-outcomes-for-the-579-rows), read on 2026-12-02, which supersedes the main table's live column for them.

Eastern Kingdoms doors are covered only in that section.

## How to read the table

- **Rows**: the portal keywords a `dungeon:<keyword>` job may name.
- **Door level**: the core's `dungeon_access_template.min_level`. The core refuses a member under it at the knock. Since #674 the coordinator refuses to open the run first and logs who is under it.
- **Key**: a locked gameobject on the approach, and the item its lock names in `Lock.dbc`. Since #674 a run is not opened until one member carries it.
- **Approach**: whether the row carries a measured corridor and a home inn. With none, the leader is routed by the survey and then walked straight at the derived staging point.
- **Survey reach**: whether any overworld survey node links into the door's own exit node. When none does, the survey cannot plan the last stretch, and the walk to the door is an unsurveyed step.
- **Completion**: whether `DungeonRunCompletion` can prove a run finished. "Provable" means the map's encounter mask is the whole run. "Unknowable" means the map is split into wings the DBC does not tell apart, so a run ends by the watchdog, a job change or the map emptying, and is never recorded `complete`.

## The table

| Dungeon | Rows | Door level | Key | Approach | Survey reach | Completion | Alliance | Horde | Live record |
|---|---|---|---|---|---|---|---|---|---|
| Ragefire Chasm (map 389) | `ragefire` | 8 | none | corridor of 11 points from the Orgrimmar inn down the Cleft of Shadow, home Innkeeper Gryshka (#668) | Vol'jin (488) and the barracks (1713) | provable, 4 encounters | not sent: the door is inside Orgrimmar | yes | 30 attempts, 0 complete: 21 `staging_failed`, most with a member above the door |
| Wailing Caverns (map 43) | `wailing` | 10 | none | corridor of 17 points from the Ratchet inn, home Innkeeper Wiley (neutral) (#242, #342, #348) | none: only the corridor reaches the door | provable, 8 encounters | yes, through Ratchet, clear of the Crossroads guards | yes, the same corridor; Ratchet is neutral | 1 `complete` (Alliance, 2026-09-09); 29 `staging_failed`, the last on 2026-09-09 |
| Blackfathom Deeps (map 48) | `blackfathom` | 19 | none | none; door at z -23 in the sunken temple on the Zoram Strand | none | provable, 7 encounters | untried; nearest Alliance inns are 1,695 yards and more away | untried; Zoram'gar Outpost is Horde | never run |
| Razorfen Kraul (map 47) | `razorfen-kraul` | 17 | none | none | The Barrens Razorfen Kraul (3710), 79 yards | provable, 6 encounters | untried; the short way up is the Great Lift, a transport the walker cannot ride, and the long way passes Camp Taurajo | untried; walk south from Camp Taurajo, clear of the Bael'dun digsite | never run |
| Razorfen Downs (map 129) | `razorfen-downs` | 25 | none | none | The Barrens Razorfen Downs (2775), 404 yards | provable, 4 encounters | untried; same two ways up as Razorfen Kraul | untried; from Camp Taurajo | never run |
| Zul'Farrak (map 209) | `zulfarrak` | 35 | none | none; open desert, trigger radius 20 | Tanaris Zul'Farrak (3653), 83 yards | provable, 8 encounters; mod-dungeon-clear rings the gong for Gahz'rilla without the Mallet | yes; Gadgetzan (Innkeeper Fizzgrimble) is neutral | under the door level (family 26 to 29) | 17 attempts, 0 complete: 9 `staging_failed` on the walk from Un'Goro and Tanaris (#652), 3 `left`, 2 `evacuated`, 2 `emptied`, 1 `split_failed`; the party has been inside |
| Maraudon (map 349) | `maraudon-orange`, `maraudon-purple` | 30 | none for either door | none | purple (1722) from the Valley of Spears (2493), 198 yards; orange (1723) only through the purple node, 984 yards | provable, 8 encounters: the interior connects, so Pristine Waters and Princess Theradras are cleared from either door | untried; Nijel's Point | under the door level | never run |
| Dire Maul East (map 429) | `dire-maul-east-east`, `dire-maul-east-west`, `dire-maul-east-south` | 45 | none | none | each door node is linked; `east-east` from Lariss Pavilion (3311), 184 yards | unknowable: map 429 is three wings (#670) | untried | under the door level; Camp Mojache is 435 yards from `east-east` | never run |
| Dire Maul West (map 429) | `dire-maul-west-north`, `dire-maul-west-south` | 45 | gameobjects 177189 and 177188, lock 1562: item 18249, the Crescent Key, which drops in the East wing | none | both linked, from Dire Maul The Maul (3639) | unknowable (#670) | refused until a member carries the Crescent Key | under the door level | never run |
| Dire Maul North (map 429) | `dire-maul-north` | 45 | gameobject 177192, lock 1562: the Crescent Key | none | linked, from Dire Maul The Maul (3639) | unknowable (#670) | refused until a member carries the Crescent Key | under the door level | never run |

## What each faction could run on 2026-09-24

With the families as they stood on 2026-09-24 (Alliance level 60, Horde levels 26 to 29). This is a snapshot: the Horde family has since passed the Zul'Farrak door level and staged there from 2026-11-02, so for the #579 rows [Live outcomes for the #579 rows](#live-outcomes-for-the-579-rows) holds now.

- **Alliance**: Wailing Caverns, Blackfathom Deeps, Razorfen Kraul, Razorfen Downs, Zul'Farrak, both Maraudon doors and all three Dire Maul East doors pass every check the module makes. Dire Maul West and North wait for the Crescent Key, so a Dire Maul East run comes first. Ragefire Chasm is not a door the Alliance is sent to.
- **Horde**: Ragefire Chasm, Wailing Caverns, Blackfathom Deeps, Razorfen Kraul and Razorfen Downs pass every check. Zul'Farrak (35), Maraudon (30) and Dire Maul (45) are under the door level and are refused at IDLE.

"Passes every check" is not "proved live". Only Wailing Caverns has a `complete` run. Blackfathom Deeps, both Razorfen doors, Maraudon and Dire Maul have never been tried, and #579 records the outcome of each first attempt.

## Known gaps

- **No survey road reaches the Blackfathom Deeps or Wailing Caverns door.** Their exit nodes (1668, 1663) are linked only from their own entrance and paired exit nodes, never from the overworld. Wailing Caverns has its corridor for this reason; Blackfathom Deeps has none yet, and its door is at the bottom of a sunken temple.
- **The Great Lift** (gameobject 19844) is a transport the walker cannot ride, so an Alliance party reaches the Razorfen doors only by the long way past Camp Taurajo.
- **A Dire Maul run is never recorded `complete`.** The per-wing encounter mapping is in no table the module reads (#431).
- **Inner Maraudon has no row of its own and needs none.** The Portal to Inner Maraudon (gameobject 178404, which asks for the Scepter of Celebras) is a shortcut. A run from either outer door clears the same connected interior (#580).

## Live outcomes for the #579 rows

Read on 2026-12-02 with a SELECT on the dev realm's `overseer_dungeon_run`, grouped by map and by the faction of the leader's race. Every attempt below was an automatic run on the default route: none of these rows carries a corridor. Runs before the `portal_keyword` column was filled are attributed by map; a map with two rows says so.

How to read an outcome:

- **Staged** means a run opened at the door and its party entered the map. A `complete` run proves it; so does a run that ended inside with every boss cleared or walked back out through the door's exit trigger.
- **Refused** means the module will not open a run at the row, and names why.
- **Died** counts only what the table can show: `wipe` (every member who went in died inside) and a member named `(dead)` in a staging failure. The table does not record where on the approach a death happened, or the path the party took to the door.

| Row | Map | Alliance | Horde | Approach failures on record |
|---|---|---|---|---|
| `gnomeregan` | 0 to 90 | staged: 29 runs, 9 `complete`, first 2026-10-04 | staged: 61 runs, 43 `complete`, first 2026-10-22 | none |
| `gnomeregan-depot` | 0 to 90 | refused: IDLE opens no run until a member carries item 6893, the Workshop Key, for gameobject 90566 (#578) | refused, same reason | no run names this row |
| `razorfen-kraul` | 1 to 47 | staged: 43 runs, 4 `complete`, first 2026-09-30 | staged: 13 runs, 2 `complete`, 2026-10-27 | Alliance, 16 `staging_failed` on 2026-10-15 and 16: the leader still on map 0 or on a ship deck mid-crossing, the staging errand taken back 6 to 13 times, and a BARRIER with members up to 773 yards out and 133 yards below |
| `razorfen-downs` | 1 to 129 | staged: 34 runs, 19 `complete`, first 2026-10-24 | staged: 47 runs, 21 `complete`, first 2026-10-25; 3 `wipe` inside | none |
| `blackfathom` | 1 to 48 | entered once: one run, `client_lost` with members inside, 2026-10-15; never `complete` | staged: 71 runs, 12 `complete`, first 2026-10-16; 4 `wipe` inside | none |
| `uldaman` | 0 to 70 | staged: 132 runs, 25 `complete`, first 2026-11-03; 2 `wipe` inside | staged: 95 runs, 30 `complete`, first 2026-10-29 | Alliance, 11 `staging_failed` from 2026-10-20 to 2026-11-08, mostly BARRIER with members thousands of yards out and up to 338 yards above or below; Ugga `(dead)` on 2026-10-20 and 2026-10-23. Horde, 1 `staging_failed` on 2026-11-01. Map 70 also has the `uldaman-back` row; no run names it |
| `sunken-temple` | 0 to 109 | entered: 15 runs, none `complete`, two ended inside with every boss cleared (2026-11-15) | staged: 42 runs, 3 `complete`, first 2026-11-04 | Alliance, 1 `staging_failed` on 2026-11-12: the leader walked away from a leg 4,240 yards out |
| `blackrock-depths` | 0 to 230 | staged: 46 runs, 14 `complete`, first 2026-11-10 | staged: 50 runs, 13 `complete`, first 2026-11-08 | Alliance, 1 `staging_failed` on 2026-11-13: the leader walked away from a leg 1,560 yards out |
| `lower-blackrock-spire` | 0 to 229 | entered: 5 runs, none `complete`; one ended inside with every boss cleared (2026-11-17), one walked out through trigger 1470 | entered: 8 runs, none `complete`; three ended inside with every boss cleared, two walked out through trigger 1470 | Alliance, 1 `staging_failed` on 2026-11-17 with the leader 10,508 yards out |
| `stratholme-live` | 0 to 329 | refused: the row is withheld because its exit, trigger 2221, lands in a yard closed but for a locked gate (#582) | refused, same reason | map 329 has no run at all |
| `zulfarrak` | 1 to 209 | staged: 86 runs, 13 `complete`, first 2026-09-25 | staged: 54 runs, 22 `complete`, first 2026-11-02 | Alliance, 28 `staging_failed`, all but one from 2026-09-23 to 2026-09-25 (#652): GATHERING with the leader 959 to 1,974 yards out and BARRIER with members strung out up to 12,099 yards. Horde, 1 on 2026-10-27 with the leader 4,803 yards out |
| `deadmines` (Horde) | 0 to 36 | not part of #579 | staged: 40 runs, 4 `complete`, first 2026-10-02 | none |

### What this settles for #579

- Every row with a door a run may open has been staged or entered live on the default route, for both factions where the row is open to both. The approach failures on record were followed by later runs that staged at the same row.
- No row has a current approach failure, so none needs a surveyed corridor yet. A row that starts failing again gets one from `tools/corridor-survey/survey.py`.
- The two lifts did not block staging: the Gnomeregan front door and both Razorfen doors staged for the Alliance. The table cannot show whether a party rode gameobject 80023 or 19844, took the long way, or reached the door some other way, so neither lift is proven ridden.

### Still unproven

- `stratholme-live` and `gnomeregan-depot` have never been tried. Their refusals are in the code, not observed live.
- `blackfathom` for the Alliance, and `lower-blackrock-spire` and the Alliance side of `sunken-temple`, have no `complete` run.
- Deaths on the approach are not recorded unless a staging failure names a member `(dead)`.
