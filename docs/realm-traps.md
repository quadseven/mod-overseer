# Realm traps

How the realm behaves where the code alone would mislead you. Each one cost a live fault. Read this before you change what a bot does in `src/`; `AGENTS.md` at the root points here. It lies in `docs/` because any file under `src/` starts the worldserver image build on a pull request.

## `delivered` is not `done`. Read the world back.

The command surface reports that a command reached a character, not that
anything happened. Two verbs have been observed returning `delivered` with a
null result while changing nothing at all: dropping a quest by id, and sending
a character home. Both looked like clean successes in every table.

This is not a bug in the reporting so much as a fact about the target: much of
what a bot is asked to do ends in a call that reports its failure to a *client*,
and a bot has no client to show it to. `Trainer::TeachSpell` returns void and
does exactly this, which is why the learn path already asks `HasSkill` afterwards
instead of trusting the call.

**So: after any command that should change the world, query the world.** A test
that asserts on command status is asserting on a postmark, not delivery.

## An areatrigger cannot fire for a character with no client

The teleport at an instance portal is reached from `CMSG_AREATRIGGER`, a packet
the *client* sends when it notices it has touched one. The server never sweeps
player positions against triggers. A bot can therefore stand exactly on a portal
forever and nothing happens - measured, with four characters at 5, 7, 10 and 10
yards from a trigger of radius 7.

Walking in "like a player" turns out to depend on a part of the player a bot does
not have. The packet has to be sent deliberately, to the same handler, which
re-checks the radius itself so nothing can be teleported that did not walk there.

## Arrival tolerance depends on what is being arrived at

A creature is found via its spawn point while it patrols away from that point, so
the tolerance has to absorb the gap. An aimed position does not move, and the
thing standing on one is often an areatrigger *smaller* than a creature-sized
tolerance. Arriving "successfully" outside the thing you were sent to is worse
than not arriving: the errand completes, the drive that sent you resumes, and the
character walks away from the door it was touching.

## The random-bot gate is the first thing to suspect

`PlayerbotFactory::InitTradeSkills` opens with a return if the bot is not a random
bot. So do several other upstream systems. Roster characters use named accounts
and are therefore never random bots, so any upstream feature that "just does not
run for our characters" is worth checking against that gate before anything else.
It has now been the answer for professions, talents, bag grants, trainer spells,
the dungeon finder, and the dead-bot rescue.

## Zones are not levels, and travel does not know that

An aim across a continent is routed without regard for what it crosses. Sending a
level 17 party from one safe zone to another has put them through a level 20-30
zone and, unaided, into a level 50-58 one. Deaths went from a six-hour quiet
streak to 24 in fifteen minutes.

Aim the party **leader** only, and watch the death table while it walks. If deaths
exceed roughly three in five minutes, clear the aim - the destination is not worth
the crossing.

The opposite lever, for when the party is dying where it already is: write
`guard:<map>:<x>,<y>,<z>` into each roster row's `travel_npc`, in whole yards
(the column is 32 characters), instead of an `at:` aim. An `at:` aim is an errand
like any other and was released, written over and called off as lethal within
minutes of being applied (#163). A guard is walked to and held: no release,
claim or death count in this module ends it, and the quest drive stands down for every
character carrying one, followers included. The log says when each guard is
first seen and when it is cleared. Clear the column by hand to end it; the quest
drive takes the character back on its next poll.

## "Is there ground here" and "which ground" are two questions

The map's height field under and beside Stormwind is a flat placeholder at z
59.457, the city is models above it, and the navmesh has polygons on the
placeholder because it is built from that terrain. A character that leaves the
city floor lands on a plane every "is there ground" instrument agrees is ground:
Detour finds a polygon at its feet, the footing fan holds on flat ground, and
the terrain drive once logged that as the detector being wrong while the leader
rode two thousand yards under the city and the sea beside it. Measure it before
believing a reading: the raw terrain height (`Map::GetGridHeight`) at the
character's own x and y, and a ring of it 25 yards out. Feet on the terrain and
a ring that does not move is the plane, whatever a navmesh says
(`OverseerDecisions::OnTheHiddenPlane`).

## Combat wedges travel

A character can sit at full health, in combat, not dying and not moving, with a
valid travel errand it never executes. Removing the strategies that make it pick
fights is what unsticks it; the errand then runs.
