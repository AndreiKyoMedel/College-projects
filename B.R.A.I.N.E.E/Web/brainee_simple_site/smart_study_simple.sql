-- smart_study_simple.sql
-- Import this in phpMyAdmin (XAMPP) → Import

CREATE DATABASE IF NOT EXISTS smart_study_simple
  DEFAULT CHARACTER SET utf8mb4
  DEFAULT COLLATE utf8mb4_general_ci;
USE smart_study_simple;

-- Stores device heartbeat (last seen)
CREATE TABLE IF NOT EXISTS devices (
  device_id VARCHAR(32) PRIMARY KEY,
  api_key VARCHAR(128) NULL,
  last_seen_at DATETIME NULL
) ENGINE=InnoDB;

-- Raw sensor + actuator logs (one row per POST from ESP)
CREATE TABLE IF NOT EXISTS sensor_logs (
  id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
  device_id VARCHAR(32) NOT NULL,
  presence TINYINT(1) NOT NULL DEFAULT 0,
  temperature_c DECIMAL(6,2) NULL,
  ambient_lux INT NULL,
  lamp_on TINYINT(1) NOT NULL DEFAULT 0,
  fan_on TINYINT(1) NOT NULL DEFAULT 0,
  buzzer_on TINYINT(1) NOT NULL DEFAULT 0,
  client_epoch BIGINT NULL,
  source_uptime_ms BIGINT NULL,
  source_seq BIGINT NULL,
  created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  INDEX(device_id),
  INDEX(created_at),
  CONSTRAINT fk_logs_device FOREIGN KEY (device_id) REFERENCES devices(device_id)
    ON UPDATE CASCADE ON DELETE CASCADE
) ENGINE=InnoDB;
