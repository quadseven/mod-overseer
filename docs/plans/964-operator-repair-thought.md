# Plan: operator repair thought attribution (mod-overseer#964)

Ticket quadseven/mod-overseer#964 has one open box: an operator repair must record a durable intervention thought for the named character, attributed to the intervention and not to the character's own action. Nothing in the module records that today. The only item-grant trail, the retired kind='gm' command rows, carries a free-text source and no repair or authorization marker, so there is no trusted input to feed a durable write yet.

Files, in order:
1. src/overseer_decisions.h and src/overseer_decisions.cpp: declare and implement OperatorRepairThought next to MandateNextStep. It writes only for a record that is operator-authorized and completed, names a recipient, and carries a positive entry, a positive count and a record id. Its attribution is kind operator_intervention with via operator, distinct from the earned kinds (item_loot, quest_reward, craft, item_equip) and from mandate completion.
2. tests/test_loot_council.cpp: a synthetic-input test covering the positive attribution, each fail-closed field, and that the kind is neither an earned kind nor a mandate step. Register it in main.
3. No change to src/mod_overseer.cpp, DoGmCommand, ParseGmAdditem, or any SQL. The adapter does not call the decision, so the durable overseer_event write stays unwired.

Order: this plan commit, the draft PR, the two decision files, the test, the local checks, then push.

Checks: the Python checks in scripts/check-locally.sh decisions (version agreement and test wiring) run locally. The C++ build and test need g++, which this pod does not have, so the decisions job in CI is the first compile.

Risk: the C++ compiles only in CI, and a pure function with no caller repeats the pattern earlier slices were criticized for. The fail-closed gate and the unwired adapter keep it from changing live behaviour. Box one stays unticked until a trusted producer of an intervention record exists.
