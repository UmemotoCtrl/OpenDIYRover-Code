#include "rover_audio.h"
#include "driver/i2s_pdm.h"
#include "driver/i2s_std.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static i2s_chan_handle_t mic;
static i2s_chan_handle_t speaker;
static SemaphoreHandle_t mic_lock;
static SemaphoreHandle_t speaker_lock;
static bool initialized;

esp_err_t audio_init(void)
{
    if (initialized) return ESP_OK;
    esp_err_t err;
    mic_lock = xSemaphoreCreateMutex();
    speaker_lock = xSemaphoreCreateMutex();
    if (!mic_lock || !speaker_lock) { err = ESP_ERR_NO_MEM; goto fail; }
    i2s_chan_config_t rx_chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    err = i2s_new_channel(&rx_chan, NULL, &mic);
    if (err != ESP_OK) goto fail;
    i2s_pdm_rx_config_t rx = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(ROVER_AUDIO_RATE),
        .slot_cfg = I2S_PDM_RX_SLOT_PCM_FMT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = { .clk = GPIO_NUM_38, .din = GPIO_NUM_39 },
    };
    err = i2s_channel_init_pdm_rx_mode(mic, &rx);
    if (err != ESP_OK) goto fail;
    i2s_chan_config_t tx_chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    tx_chan.auto_clear_after_cb = true;
    err = i2s_new_channel(&tx_chan, &speaker, NULL);
    if (err != ESP_OK) goto fail;
    i2s_std_config_t tx = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(ROVER_AUDIO_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = { .mclk = I2S_GPIO_UNUSED, .bclk = GPIO_NUM_45, .ws = GPIO_NUM_46,
                      .dout = GPIO_NUM_42, .din = I2S_GPIO_UNUSED },
    };
    err = i2s_channel_init_std_mode(speaker, &tx);
    if (err != ESP_OK) goto fail;
    err = i2s_channel_enable(mic);
    if (err != ESP_OK) goto fail;
    err = i2s_channel_enable(speaker);
    if (err != ESP_OK) { i2s_channel_disable(mic); goto fail; }
    initialized = true;
    return ESP_OK;
fail:
    if (speaker) { i2s_del_channel(speaker); speaker = NULL; }
    if (mic) { i2s_del_channel(mic); mic = NULL; }
    if (mic_lock) { vSemaphoreDelete(mic_lock); mic_lock = NULL; }
    if (speaker_lock) { vSemaphoreDelete(speaker_lock); speaker_lock = NULL; }
    return err;
}

esp_err_t audio_read(void *buffer, size_t length, size_t *bytes_read, uint32_t timeout_ms)
{
    if (!initialized) return ESP_ERR_INVALID_STATE;
    if (!buffer || !bytes_read || !length || (length & 1)) return ESP_ERR_INVALID_ARG;
    *bytes_read = 0;
    if (xSemaphoreTake(mic_lock, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) return ESP_ERR_TIMEOUT;
    esp_err_t err = i2s_channel_read(mic, buffer, length, bytes_read, timeout_ms);
    xSemaphoreGive(mic_lock);
    return err;
}

esp_err_t audio_write(const void *buffer, size_t length, size_t *bytes_written, uint32_t timeout_ms)
{
    if (!initialized) return ESP_ERR_INVALID_STATE;
    if (!buffer || !bytes_written || !length || (length & 1)) return ESP_ERR_INVALID_ARG;
    *bytes_written = 0;
    if (xSemaphoreTake(speaker_lock, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) return ESP_ERR_TIMEOUT;
    esp_err_t err = i2s_channel_write(speaker, buffer, length, bytes_written, timeout_ms);
    xSemaphoreGive(speaker_lock);
    return err;
}
