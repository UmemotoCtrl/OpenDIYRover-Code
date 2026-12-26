#pragma once
#include <stddef.h>
#include <stdint.h>

/* STS sync write: two IDs, two signed-magnitude speed values. */
size_t servo_packet_speeds(uint8_t out[14], uint8_t left_id, int left,
                           uint8_t right_id, int right);
size_t servo_packet_read(uint8_t out[8], uint8_t id, uint8_t address, uint8_t count);
size_t servo_packet_write_byte(uint8_t out[8], uint8_t id, uint8_t address, uint8_t value);
