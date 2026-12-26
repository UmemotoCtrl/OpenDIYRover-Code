#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rover_audio.h"

void app_main(void)
{
    esp_err_t err = audio_init();
    printf("AUDIO init=%s\n", esp_err_to_name(err));
    if (err != ESP_OK) return;
    static int16_t pcm[1600];
    size_t count = 0;
    for (;;) {
        err = audio_read(pcm, sizeof(pcm), &count, 500);
        uint32_t peak = 0;
        for (size_t i = 0; i < count / sizeof(pcm[0]); ++i) {
            uint32_t a = abs((int)pcm[i]);
            if (a > peak) peak = a;
        }
        printf("AUDIO read=%s bytes=%u peak=%" PRIu32 "\n", esp_err_to_name(err), (unsigned)count, peak);
        if (err == ESP_OK) {
            size_t written = 0;
            err = audio_write(pcm, count, &written, 500);
            printf("AUDIO write=%s bytes=%u\n", esp_err_to_name(err), (unsigned)written);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
