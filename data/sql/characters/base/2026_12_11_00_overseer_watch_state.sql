-- The camera's confirmed viewpoint, one row per camera (#1889).
-- The module writes a row when the PLAYER_FARSIGHT read-back proves a view
-- took, and marks it detached when the view is given back: by `unwatch`, or
-- before the camera or its target leaves the map or logs out. The site's
-- Watcher card says "Now watching" only from a row whose `attached` is 1.
-- `attached_since` is epoch seconds, NULL while nothing is attached.
-- At startup every row is marked detached, because no view survives a restart.
CREATE TABLE IF NOT EXISTS `overseer_watch_state` (
    `watcher` VARCHAR(12) NOT NULL,
    `target` VARCHAR(64) NOT NULL DEFAULT '',
    `target_guild` VARCHAR(24) NOT NULL DEFAULT '',
    `zone` VARCHAR(64) NOT NULL DEFAULT '',
    `subzone` VARCHAR(64) NOT NULL DEFAULT '',
    `map_id` INT UNSIGNED NOT NULL DEFAULT 0,
    `instance_id` INT UNSIGNED NOT NULL DEFAULT 0,
    `attached` TINYINT(1) NOT NULL DEFAULT 0,
    `attached_since` BIGINT UNSIGNED NULL DEFAULT NULL,
    `last_replace_reason` VARCHAR(255) NOT NULL DEFAULT '',
    `refusal_reason` VARCHAR(255) NOT NULL DEFAULT '',
    `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    PRIMARY KEY (`watcher`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
