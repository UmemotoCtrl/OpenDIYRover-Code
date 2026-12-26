#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "servo_limits.h"

typedef struct {
    int uart_num, tx_pin, rx_pin, baud;
    uint8_t left_id, right_id;
    int left_direction, right_direction; /* each +1 or -1 */
    unsigned timeout_ms; /* watchdog sends stop after this interval */
} rover_servo_config_t;

/* Initializes UART and starts watchdog. Does not change servo EEPROM. */
esp_err_t rover_servo_init(const rover_servo_config_t *config);
/* Verify presence and mode=1 on both devices. Required before moving. */
esp_err_t rover_servo_verify(void);
/* Explicit persistent change to mode=1, per device; requires confirmation by caller. */
esp_err_t rover_servo_configure_wheel_mode(uint8_t id);
/* Connect exactly one servo: target must not respond. Persists in EEPROM. */
esp_err_t rover_servo_change_id(uint8_t old_id, uint8_t new_id);
/* Set both speeds in encoder steps/second, range +/- ROVER_SERVO_MAX_SPEED. */
esp_err_t rover_servo_set(int left, int right);
esp_err_t rover_servo_stop(void);
/* Diagnostic read. No ownership or liveness can be inferred from write-only commands. */
esp_err_t rover_servo_read_register(uint8_t id, uint8_t address, uint8_t *value);
