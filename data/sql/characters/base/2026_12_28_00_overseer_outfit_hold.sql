-- The outfit a raid seat is held in, one row per character (#2003).
-- The module writes the row before the first piece moves and deletes it when
-- the former set is back on, so a restart still owes the same gear back.
-- `pieces` and `former` are "<equipment slot>:<item guid>" words; guid 0 is a
-- slot that was empty. `former` loses a word as each slot is given back.
-- `hold_until` is epoch seconds.
CREATE TABLE IF NOT EXISTS `overseer_outfit_hold` (
    `owner_guid` INT UNSIGNED NOT NULL,
    `name` VARCHAR(12) NOT NULL,
    `family` VARCHAR(64) NOT NULL,
    `pieces` VARCHAR(320) NOT NULL,
    `former` VARCHAR(320) NOT NULL,
    `hold_until` BIGINT NOT NULL,
    `returning_gear` TINYINT(1) NOT NULL DEFAULT 0,
    PRIMARY KEY (`owner_guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
