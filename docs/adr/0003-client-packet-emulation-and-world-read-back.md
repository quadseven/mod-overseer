# Emulate client packets and require world read-back instead of admin shortcuts

When a roster bot needs an action that a normal player client triggers (entering an instance areatrigger, activating a spirit healer, dismounting, using an item), the module dispatches the core's own packet or handler so game rules and radius checks remain enforced, and never substitutes GM teleports, GM revives, or direct database edits. Every world-changing command or errand must verify its effect by reading world state back rather than trusting a `delivered` status.

## Considered Options

- **Use GM teleport, revive, or direct DB mutations to unstick characters**: rejected because shortcuts mask underlying pathing, trigger, and upstream random-bot bugs and leave them broken on every future run.
- **Trust `overseer_command.status = 'delivered'` or void core calls like `TeachSpell`**: rejected because bot calls frequently report failure only to a non-existent client while leaving the world unchanged.

## Consequences

- Bot drives must handle real game choreography (stillness holds, stand/dismount, walking into trigger radius) and deferred read-back verification (durability, `GetFreeInventorySpace`, `HasSkill`, map change).
- Stuck states surface as reproducible bugs with measured evidence rather than silently disappearing.
