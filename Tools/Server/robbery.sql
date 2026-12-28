CREATE TABLE IF NOT EXISTS merchants (
    id INT PRIMARY KEY,
    strength INT NOT NULL,
    coins INT NOT NULL,
    inventory JSON NOT NULL,
    safe_until BIGINT NOT NULL DEFAULT 0,
    market VARCHAR(255) NOT NULL DEFAULT '',
    revision BIGINT NOT NULL DEFAULT 1
) ENGINE=InnoDB;
INSERT IGNORE INTO merchants(id,strength,coins,inventory) VALUES(1,8,50,'[[1,5],[2,3],[3,2]]');
CREATE TABLE IF NOT EXISTS robberies (
    battle_id CHAR(32) CHARACTER SET ascii PRIMARY KEY,
    login_key VARBINARY(64) NOT NULL,
    npc_id INT NOT NULL,
    won TINYINT NOT NULL,
    coins INT NOT NULL, wheat INT NOT NULL, fish INT NOT NULL,
    created_at TIMESTAMP(3) DEFAULT CURRENT_TIMESTAMP(3)
) ENGINE=InnoDB;
