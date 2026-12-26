#include <math.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rover_audio.h"

/* A fixed 100 ms chunk. Its 1600 samples contain exactly 100 cycles at 1 kHz. */
#define N 1600
#define CHUNKS 10
#define TONE_HZ 1000
#define TONE_AMPLITUDE 2000
#define PI 3.14159265358979323846
static int16_t recorded[N];
static int16_t tone[N];
static int16_t cos_lut[16];
static int16_t sin_lut[16];
static TaskHandle_t main_task;
static volatile esp_err_t speaker_result;
static volatile size_t speaker_total;

typedef struct {
    size_t samples;
    uint32_t peak;
    double rms;
    double tone_amplitude;
} measurement_t;

static void speaker_task(void *arg)
{
    (void)arg;
    speaker_total = 0;
    speaker_result = ESP_OK;
    /* Three seconds provide time to discard old DMA buffers, then measure. */
    for (int i = 0; i < 30; ++i) {
        size_t written = 0;
        esp_err_t err = audio_write(tone, sizeof(tone), &written, 500);
        speaker_total += written;
        if (err != ESP_OK || written != sizeof(tone)) {
            speaker_result = err == ESP_OK ? ESP_FAIL : err;
            break;
        }
    }
    xTaskNotifyGive(main_task);
    vTaskDelete(NULL);
}

static esp_err_t read_chunk(void)
{
    size_t bytes = 0;
    esp_err_t err = audio_read(recorded, sizeof(recorded), &bytes, 500);
    if (err != ESP_OK) return err;
    return bytes == sizeof(recorded) ? ESP_OK : ESP_FAIL;
}

static esp_err_t measure(measurement_t *m)
{
    double squares = 0, re = 0, im = 0;
    *m = (measurement_t){0};
    /* Flush older DMA data before each 1 s measurement. */
    for (int chunk = 0; chunk < 4; ++chunk) {
        esp_err_t err = read_chunk();
        if (err != ESP_OK) return err;
    }
    for (int chunk = 0; chunk < CHUNKS; ++chunk) {
        esp_err_t err = read_chunk();
        if (err != ESP_OK) return err;
        for (size_t i = 0; i < N; ++i) {
            int32_t v = recorded[i];
            uint32_t abs_v = (uint32_t)abs(v);
            if (abs_v > m->peak) m->peak = abs_v;
            squares += (double)v * v;
            re += (double)v * cos_lut[i % 16] / 32767.0;
            im += (double)v * sin_lut[i % 16] / 32767.0;
        }
        m->samples += N;
    }
    m->rms = sqrt(squares / m->samples);
    m->tone_amplitude = 2.0 * sqrt(re * re + im * im) / m->samples;
    return ESP_OK;
}

void app_main(void)
{
    main_task = xTaskGetCurrentTaskHandle();
    for (int i = 0; i < 16; ++i) {
        sin_lut[i] = (int16_t)(32767 * sin(2 * PI * i / 16));
        cos_lut[i] = (int16_t)(32767 * cos(2 * PI * i / 16));
    }
    for (int i = 0; i < N; ++i) tone[i] = (int16_t)((int32_t)sin_lut[i % 16] * TONE_AMPLITUDE / 32767);
    esp_err_t err = audio_init();
    printf("AUDIO init=%s\n", esp_err_to_name(err));
    if (err != ESP_OK) return;

    for (;;) {
        measurement_t quiet, playing;
        printf("AUDIO quiet: measuring ambient for 1 s\n");
        err = measure(&quiet);
        if (err != ESP_OK) { printf("AUDIO quiet error=%s\n", esp_err_to_name(err)); break; }
        printf("AUDIO quiet samples=%u rms=%.1f peak=%" PRIu32 " tone_1khz=%.1f\n",
               (unsigned)quiet.samples, quiet.rms, quiet.peak, quiet.tone_amplitude);
        printf("AUDIO tone: playing 1 kHz; measuring for 1 s\n");
        if (xTaskCreate(speaker_task, "audio_tone", 3072, NULL, 5, NULL) != pdPASS) {
            printf("AUDIO tone task allocation failed\n");
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(300));
        err = measure(&playing);
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
        printf("AUDIO speaker=%s bytes=%u\n", esp_err_to_name(speaker_result), (unsigned)speaker_total);
        if (err != ESP_OK) { printf("AUDIO tone measurement error=%s\n", esp_err_to_name(err)); break; }
        printf("AUDIO tone samples=%u rms=%.1f peak=%" PRIu32 " tone_1khz=%.1f\n",
               (unsigned)playing.samples, playing.rms, playing.peak, playing.tone_amplitude);
        printf("AUDIO ratio tone_1khz=%.2f (reference floor 1.0)\n",
               playing.tone_amplitude / fmax(quiet.tone_amplitude, 1.0));
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
