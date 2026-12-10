# mod-overseer

The in-world AzerothCore control plane that drives coordinated bot families, natural guilds, dungeons, and raids from database tables and reports verified world state back.

## Language

### Actors & Groups

**Roster Character**:
A named-account character managed by the control plane rather than the upstream random-bot pool.
_Avoid_: Random bot, bot, player

**Family**:
A coordinated five-member party of **Roster Characters** that travels, takes **Town Trips**, quests, and enters dungeons together under one **Family Head**.
_Avoid_: Squad, team, group

**Family Head**:
The designated leader of a **Family** whose aim, **Leader Intent**, and location govern where the party walks and enters instances.
_Avoid_: Leader (ambiguous with group leader), master (ambiguous with bot master)

**Natural Guild**:
A configured guild of autonomous non-roster characters that plays the world on its own and supplies guild-finder dungeon parties and **Raid Seats**.
_Avoid_: Roster guild, NPC guild

**Stand-In**:
A temporary **Natural Guild** substitute slotted into a **Family** dungeon party while a regular member sits out on another job.
_Avoid_: Guest, fill, alt

**roster**:
The set of named characters the **Bridge** drives.
_Avoid_: team, party (a party is a formed group inside a run)

### Movement, Claims & Holds

**Bridge**:
The outside control plane that writes commands, lineups, and errands into shared tables and reads back snapshots, events, and run outcomes.
_Avoid_: Website, backend, controller

**Steerable**:
The state of a character that is both online in the world and eligible to be driven under the realm's client or headless policy.
_Avoid_: Online, connected

**Travel Column**:
The single shared destination slot on a character that both this module's drives and the **Bridge** may write, carrying role counters, positional aims, or **Guard Aims**.
_Avoid_: Destination, waypoint

**Claimed Aim**:
A destination in the **Travel Column** written by a named internal owner in this module, which that owner may later release when its work ends.
_Avoid_: Owned aim, internal errand

**Foreign Aim**:
A destination in the **Travel Column** written by the **Bridge** or an operator, fenced so internal drives cannot overwrite or erase it.
_Avoid_: External aim, user aim

**Guard Aim**:
An operator-written positional destination meaning "get out and stay out": walked to and held indefinitely until cleared by hand, overriding every internal drive and circuit breaker.
_Avoid_: Safe spot, hold point

**Leader Intent**:
The single arbitrated priority and dwell claim deciding which drive currently owns a **Family Head**'s wheel so competing drives do not flap the **Travel Column**.
_Avoid_: Aim lock, priority flag

**Hand-Back Clock**:
The short grace window stamped when travel releases a character, keeping the quest drive from seizing the character on the next poll.
_Avoid_: Cooldown, release timer

**Travel Refusal**:
A persistent memory that a destination was called off for lethality, lack of progress, or economy budget overspend, blocking immediate re-arming across polls and restarts for an escalating cool-off.
_Avoid_: Blacklist, ban, timeout

**Lethal Strike**:
A consecutive count of lethal call-offs against the same destination within memory, used to escalate the **Travel Refusal** cool-off without being disturbed by economy-budget refusals.
_Avoid_: Death count, failure count

**Poison-Aim Breaker**:
The circuit breaker that detects an unclaimed, unresolvable destination repeatedly refused across polls and clears it safely when it proves a loop.
_Avoid_: Stale aim cleaner

**Stillness Hold**:
A verb-scoped movement suppression that roots a character in place while an action completes, carrying strategy debt until released or expired.
_Avoid_: Hold (unqualified), freeze, pause

**Diverters**:
Autonomous non-combat strategies that pull a character off an errand or **Stillness Hold** unless temporarily stripped for travel focus.
_Avoid_: Idle strategies, wander flags

**Escort**:
A bounded exception permitting a follower to take an individual destination to cross a doorway, finish the last yards to a town counter, bind at an inn, or catch up to its **Family Head**.
_Avoid_: Solo walk, follower aim

**Corridor**:
A hand-measured sequence of approach points into a tricky instance entrance that cannot be skipped or dropped when close, reached through a surveyed join leg.
_Avoid_: Route, path

**Crossing**:
A cross-continent journey by ship, zeppelin, or mage portal, managed separately from same-map walking because no navigation mesh spans oceans.
_Avoid_: Travel leg, flight

**Hidden Plane**:
Flat placeholder terrain beneath city geometry that still carries valid navigation polygons, distinguished from real floors by sampling surrounding raw terrain height.
_Avoid_: Underworld, void, bad mesh

### Errands, Dungeons, Raids & Verification

**Command row**:
One instruction for one named character, written by the **Bridge** and answered in place with a status and a detail line.
_Avoid_: command, order, job (a job is one kind of it)

**kind**:
Which surface carries a **Command row** out: bot speech, chat speech, a read-only **probe**, an item hand-over, a quest share, a vendor sale, a bank action, an auction action, or mail. The game-master kind is retired.
_Avoid_: type, verb, category

**delivered**:
The terminal status on a **Command row** meaning the worldserver carried it out. It is not proof that the world changed.
_Avoid_: done, complete, success

**error**:
The terminal status on a **Command row** the module refused or could not carry out, always with a detail line that names the reason.
_Avoid_: failed, rejected

**probe**:
A read-only **Command row** that answers from the live character rather than from stored state.
_Avoid_: query, check, ping

**Town Trip**:
A need-driven **Family** journey to a repair, vendor, bank, or auction counter where the **Family Head** walks first, followers fan out at the counter, and before-and-after **Read-Back Proof** verifies progress.
_Avoid_: Vendor run, shopping trip

**Raid Seat**:
One of up to forty assigned slots in a **Bridge** raid lineup carrying subgroup, role, and combat duty across a raid run's formation, assembly, staging, entry, hold, and clear phases.
_Avoid_: Raider, member, slot

**raid run**:
The same attempt for a raid, with seats, bosses and a timeline of what was credited.
_Avoid_: raid (that is the activity)

**Dungeon Brain**:
The upstream instance-clearing engine armed once a party is assembled inside a dungeon or raid, supervised by watchdogs and paused during pre-pull preparation gates.
_Avoid_: Clear bot, dungeon AI

**Loot Council**:
The drop-allocation process that steers need-before-greed votes in five-member parties and performs master-loot hand-over in raids, falling back to a deterministic heuristic if no **Bridge** verdict arrives in time.
_Avoid_: Loot roller, loot bot

**Death-Loop Hold**:
A **Bridge**-flagged protection that steers autonomous play away from a zone where a character is repeatedly dying, distinct from a **Stillness Hold**.
_Avoid_: Hold (unqualified), zone ban

**Free Inventory Space**:
The count of empty item slots inside equipped bags, distinct from empty container slots on the character bar.
_Avoid_: Free bag slots

**staging point**:
Where a formed group waits, with a height above it, before it walks to the instance door.
_Avoid_: gathering point, start position

**snapshot**:
A presence row for an online **roster** member, replaced as presence changes and expired after logout.
_Avoid_: status, heartbeat

**Read-Back Proof**:
A post-action measurement of live world state confirming that a command or errand actually changed the world, because a delivered status only proves invocation.
_Avoid_: Delivery confirmation, command result
