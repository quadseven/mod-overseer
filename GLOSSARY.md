# mod-overseer

The control plane a mod-playerbots server runs its named characters through: an outside system writes what a character should do, the worldserver carries it out, and the world's answer is written back where the outside system can read it.

## Language

**Bridge**:
The outside system that writes work and reads results: a chat bot, a dashboard, or a script.
_Avoid_: outside system, client, caller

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

**roster**:
The set of named characters the **Bridge** drives.
_Avoid_: team, party (a party is a formed group inside a run)

**family**:
Characters that travel, fight and progress together as one unit, and are sent to work together.
_Avoid_: group, guild (a guild is a larger, looser affiliation)

**errand**:
A short piece of work one member does on their own, such as gathering a material, buying an item or finishing a quest, as part of what the **family** needs.
_Avoid_: task, job

**aim**:
Where a character is currently trying to get to, or what they are currently trying to reach, held where other writers can read it and take it over.
_Avoid_: destination, target (a target is a creature or object)

**hold**:
Keeping a character still while something else finishes, released by the work that asked for it.
_Avoid_: pause, freeze, stun

**staging point**:
Where a formed group waits, with a height above it, before it walks to the instance door.
_Avoid_: gathering point, start position

**dungeon run**:
One attempt by a formed group to enter and clear a dungeon, from assembly through the walk out, recorded with what happened on the way.
_Avoid_: dungeon, instance (those are the places)

**raid run**:
The same attempt for a raid, with seats, bosses and a timeline of what was credited.
_Avoid_: raid (that is the activity)

**loot council**:
The decisions about who receives a drop, recorded so a later reader can see why a character got it.
_Avoid_: loot roll, master loot (those are the core's own mechanics)

**snapshot**:
A presence row for an online **roster** member, replaced as presence changes and expired after logout.
_Avoid_: status, heartbeat
