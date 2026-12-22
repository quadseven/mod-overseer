-- overseer_command: index the lookup of one (kind, holder, taker, command).
--
-- WHY. The bridge's read of answered quest shares wants the rows of a few
-- recent (target_name, target_arg, command) triples of kind 'share'. No key
-- names target_arg or command, so it reads every share row of each holder: on
-- the dev realm on 2026-12-22 that was 12,282 rows to keep 185 for one family,
-- about 33,000 for a guild, and it ran past the bridge's 10 second limit.
--
-- WHAT. A key on the triple behind `kind`. `command` is a 16 character prefix:
-- the longest share command is `quest:` and a 32-bit quest id, 16 characters,
-- so a share is indexed whole. Other kinds hold longer text (chat averages 60
-- characters), which the full column would copy into the key for no reader. A
-- prefix never changes an answer: the server checks the whole column on the
-- row. No column, row or reader changes; the reader's statement changes later.
--
-- GUARDED, like 2026_10_10_00: AzerothCore's updater re-applies a file whose
-- hash changes, and an unconditional ADD KEY run twice is ERROR 1061.
SET @command_triple_index_missing = (
    SELECT COUNT(*) = 0 FROM INFORMATION_SCHEMA.STATISTICS
    WHERE TABLE_SCHEMA = DATABASE()
      AND TABLE_NAME = 'overseer_command'
      AND INDEX_NAME = 'idx_kind_target_arg_command'
);
SET @add_command_triple_index = IF(
    @command_triple_index_missing,
    "ALTER TABLE `overseer_command` ADD KEY `idx_kind_target_arg_command` (`kind`, `target_name`, `target_arg`, `command`(16))",
    "SELECT 1"
);
PREPARE add_command_triple_index_stmt FROM @add_command_triple_index;
EXECUTE add_command_triple_index_stmt;
DEALLOCATE PREPARE add_command_triple_index_stmt;
