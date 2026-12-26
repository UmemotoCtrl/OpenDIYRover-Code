#pragma once
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

/* Signed PCM, 16 kHz, 16-bit little-endian, mono. Call init once before use. */
#define ROVER_AUDIO_RATE 16000
esp_err_t audio_init(void);
esp_err_t audio_read(void *buffer, size_t length, size_t *bytes_read, uint32_t timeout_ms);
esp_err_t audio_write(const void *buffer, size_t length, size_t *bytes_written, uint32_t timeout_ms);
