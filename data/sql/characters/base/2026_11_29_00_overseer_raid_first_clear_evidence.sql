-- The first final-boss kill observed for each raid tier and guild.
-- The module records the raid leader's guild when a player or pet lands the
-- killing blow. The guild name survives later membership changes and renames.
CREATE TABLE IF NOT EXISTS `overseer_raid_first_clear_evidence` (
    `raid_keyword` VARCHAR(32) NOT NULL,
    `guild_id` INT UNSIGNED NOT NULL,
    `guild_name` VARCHAR(24) NOT NULL,
    `boss_entry` INT UNSIGNED NOT NULL,
    `recorded_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (`raid_keyword`, `guild_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
