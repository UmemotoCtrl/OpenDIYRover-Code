#include "rover_servo.h"
#include "servo_packet.h"
#include <string.h>
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static rover_servo_config_t cfg;
static SemaphoreHandle_t mutex;
static bool ready, verified, moving;
static int64_t last_command;

static esp_err_t send_locked(const uint8_t *data, size_t n)
{
    if (uart_write_bytes(cfg.uart_num, data, n) != (int)n) return ESP_FAIL;
    return uart_wait_tx_done(cfg.uart_num, pdMS_TO_TICKS(100));
}

static esp_err_t speeds_locked(int left, int right)
{
    uint8_t p[14];
    servo_packet_speeds(p, cfg.left_id, left * cfg.left_direction,
                        cfg.right_id, right * cfg.right_direction);
    return send_locked(p, sizeof(p));
}

static esp_err_t read_locked(uint8_t id, uint8_t addr, uint8_t *value)
{
    uint8_t p[8], b, frame[7];
    uart_flush_input(cfg.uart_num);
    servo_packet_read(p, id, addr, 1);
    esp_err_t e = send_locked(p, sizeof(p));
    if (e != ESP_OK) return e;
    /* A one-byte READ response is FF FF ID 03 ERROR VALUE CHECKSUM.
       Ignore unrelated bytes, including any interface echo, until timeout. */
    size_t n = 0;
    int64_t deadline = esp_timer_get_time() + 100000;
    while (esp_timer_get_time() < deadline) {
        if (uart_read_bytes(cfg.uart_num, &b, 1, pdMS_TO_TICKS(5)) != 1) continue;
        if (n < 2 && b != 0xff) { n = 0; continue; }
        if (n == 2 && b == 0xff) continue;
        frame[n++] = b;
        if (n == 3 && b != id) { n = 0; continue; }
        if (n == 4 && b != 3) { n = 0; continue; }
        if (n == sizeof(frame)) {
            unsigned sum = 0;
            for (unsigned i = 2; i < sizeof(frame); ++i) sum += frame[i];
            if ((sum & 0xff) != 0xff || frame[4] != 0) return ESP_ERR_INVALID_RESPONSE;
            *value = frame[5];
            return ESP_OK;
        }
    }
    return ESP_ERR_TIMEOUT;
}

static void watchdog(void *arg)
{
    (void)arg;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(25));
        if (xSemaphoreTake(mutex, pdMS_TO_TICKS(25)) != pdTRUE) continue;
        if (moving && esp_timer_get_time() - last_command >= (int64_t)cfg.timeout_ms * 1000) {
            /* Retry on the next tick if the UART reports failure. */
            if (speeds_locked(0, 0) == ESP_OK) moving = false;
        }
        xSemaphoreGive(mutex);
    }
}

esp_err_t rover_servo_init(const rover_servo_config_t *c)
{
    if (ready || !c || c->left_id >= 0xfe || c->right_id >= 0xfe ||
        c->left_id == c->right_id || c->baud <= 0 || c->timeout_ms < 100 ||
        (c->left_direction != 1 && c->left_direction != -1) ||
        (c->right_direction != 1 && c->right_direction != -1)) return ESP_ERR_INVALID_ARG;
    cfg = *c;
    mutex = xSemaphoreCreateMutex();
    if (!mutex) return ESP_ERR_NO_MEM;
    const uart_config_t uart_cfg = {.baud_rate=c->baud, .data_bits=UART_DATA_8_BITS,
        .parity=UART_PARITY_DISABLE, .stop_bits=UART_STOP_BITS_1,
        .flow_ctrl=UART_HW_FLOWCTRL_DISABLE, .source_clk=UART_SCLK_DEFAULT};
    esp_err_t e = uart_param_config(c->uart_num, &uart_cfg);
    if (e == ESP_OK) e = uart_set_pin(c->uart_num, c->tx_pin, c->rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (e == ESP_OK) e = uart_driver_install(c->uart_num, 1024, 0, 0, NULL, 0);
    if (e != ESP_OK) { vSemaphoreDelete(mutex); mutex = NULL; return e; }
    ready = true;
    /* Send a stop immediately, before taking any new motion command. */
    e = speeds_locked(0, 0);
    if (e != ESP_OK || xTaskCreate(watchdog, "servo_watch", 3072, NULL, 9, NULL) != pdPASS) {
        ready = false; uart_driver_delete(c->uart_num); vSemaphoreDelete(mutex); mutex = NULL;
        return e != ESP_OK ? e : ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t rover_servo_read_register(uint8_t id, uint8_t address, uint8_t *value)
{
    if (!ready || !value || id >= 0xfe) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(300)) != pdTRUE) return ESP_ERR_TIMEOUT;
    if (moving) { xSemaphoreGive(mutex); return ESP_ERR_INVALID_STATE; }
    esp_err_t e = read_locked(id, address, value);
    xSemaphoreGive(mutex);
    return e;
}

esp_err_t rover_servo_verify(void)
{
    if (!ready) return ESP_ERR_INVALID_STATE;
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(300)) != pdTRUE) return ESP_ERR_TIMEOUT;
    if (moving) { xSemaphoreGive(mutex); return ESP_ERR_INVALID_STATE; }
    uint8_t a = 0xff, b = 0xff;
    esp_err_t e = read_locked(cfg.left_id, 33, &a);
    if (e == ESP_OK) e = read_locked(cfg.right_id, 33, &b);
    verified = e == ESP_OK && a == 1 && b == 1;
    if (!verified && e == ESP_OK) e = ESP_ERR_INVALID_STATE;
    xSemaphoreGive(mutex);
    return e;
}

esp_err_t rover_servo_configure_wheel_mode(uint8_t id)
{
    if (!ready || (id != cfg.left_id && id != cfg.right_id)) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(300)) != pdTRUE) return ESP_ERR_TIMEOUT;
    verified = false;
    esp_err_t e = speeds_locked(0, 0);
    if (e == ESP_OK) moving = false;
    uint8_t mode = 0xff, p[8];
    if (e == ESP_OK) e = read_locked(id, 33, &mode);
    if (e == ESP_OK && mode != 1) {
        const uint8_t addresses[] = {55, 33};
        const uint8_t values[] = {0, 1};
        for (unsigned i = 0; i < 2; ++i) {
            servo_packet_write_byte(p, id, addresses[i], values[i]);
            e = send_locked(p, sizeof(p));
            if (e != ESP_OK) break;
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        /* Always attempt to relock EEPROM, even after an intermediate error. */
        servo_packet_write_byte(p, id, 55, 1);
        esp_err_t lock_result = send_locked(p, sizeof(p));
        if (e == ESP_OK) e = lock_result;
        vTaskDelay(pdMS_TO_TICKS(20));
        if (e == ESP_OK) e = read_locked(id, 33, &mode);
        if (e == ESP_OK && mode != 1) e = ESP_ERR_INVALID_RESPONSE;
    }
    xSemaphoreGive(mutex);
    return e;
}

esp_err_t rover_servo_change_id(uint8_t old_id, uint8_t new_id)
{
    if (!ready || old_id >= 0xfe || new_id >= 0xfe || old_id == new_id)
        return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(300)) != pdTRUE) return ESP_ERR_TIMEOUT;
    if (moving) { xSemaphoreGive(mutex); return ESP_ERR_INVALID_STATE; }
    verified = false;
    uint8_t value = 0xff, p[8];
    esp_err_t e = read_locked(old_id, 5, &value);
    if (e == ESP_OK && value != old_id) e = ESP_ERR_INVALID_RESPONSE;
    if (e == ESP_OK) {
        esp_err_t probe = read_locked(new_id, 5, &value);
        /* Only a timeout permits the attempt; this does NOT prove the bus has one servo. */
        if (probe == ESP_OK) e = ESP_ERR_INVALID_STATE;
        else if (probe != ESP_ERR_TIMEOUT) e = probe;
    }
    if (e == ESP_OK) {
        servo_packet_write_byte(p, old_id, 55, 0);
        e = send_locked(p, sizeof(p));
        vTaskDelay(pdMS_TO_TICKS(20));
        if (e == ESP_OK) {
            servo_packet_write_byte(p, old_id, 5, new_id);
            e = send_locked(p, sizeof(p));
            vTaskDelay(pdMS_TO_TICKS(30));
        }
        /* Best-effort relock both possible IDs if a write was interrupted. */
        servo_packet_write_byte(p, new_id, 55, 1);
        esp_err_t lock_new = send_locked(p, sizeof(p));
        vTaskDelay(pdMS_TO_TICKS(20));
        servo_packet_write_byte(p, old_id, 55, 1);
        esp_err_t lock_old = send_locked(p, sizeof(p));
        vTaskDelay(pdMS_TO_TICKS(20));
        if (e == ESP_OK && lock_new != ESP_OK) e = lock_new;
        if (e == ESP_OK && lock_old != ESP_OK) e = lock_old;
        if (e == ESP_OK) {
            e = read_locked(new_id, 5, &value);
            if (e == ESP_OK && value != new_id) e = ESP_ERR_INVALID_RESPONSE;
        }
        if (e == ESP_OK) {
            esp_err_t old_probe = read_locked(old_id, 5, &value);
            if (old_probe == ESP_OK) e = ESP_ERR_INVALID_RESPONSE;
            else if (old_probe != ESP_ERR_TIMEOUT) e = old_probe;
        }
    }
    xSemaphoreGive(mutex);
    return e;
}

esp_err_t rover_servo_set(int left, int right)
{
    if (!ready || left < -ROVER_SERVO_MAX_SPEED || left > ROVER_SERVO_MAX_SPEED || right < -ROVER_SERVO_MAX_SPEED || right > ROVER_SERVO_MAX_SPEED) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(100)) != pdTRUE) return ESP_ERR_TIMEOUT;
    if (!verified && (left || right)) { xSemaphoreGive(mutex); return ESP_ERR_INVALID_STATE; }
    /* On write failure we cannot know whether a device received the command. */
    if (left || right) { last_command = esp_timer_get_time(); moving = true; }
    esp_err_t e = speeds_locked(left, right);
    if (e == ESP_OK && !left && !right) moving = false;
    xSemaphoreGive(mutex);
    return e;
}

esp_err_t rover_servo_stop(void) { return rover_servo_set(0, 0); }
