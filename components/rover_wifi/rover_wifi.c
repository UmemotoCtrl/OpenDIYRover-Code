#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "rover_wifi.h"
#include "rover_wifi_config.h"

esp_err_t rover_wifi_start(void)
{
    size_t n = strlen(ROVER_WIFI_PASSWORD);
    if (n < 8 || n > 63 || strlen(CONFIG_ROVER_WIFI_SSID) == 0 || strlen(CONFIG_ROVER_WIFI_SSID) > 32) return ESP_ERR_INVALID_ARG;
    esp_err_t e = nvs_flash_init();
    if (e != ESP_OK) return e;
    if ((e = esp_netif_init()) != ESP_OK) return e;
    if ((e = esp_event_loop_create_default()) != ESP_OK) return e;
    if (!esp_netif_create_default_wifi_ap()) return ESP_ERR_NO_MEM;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if ((e = esp_wifi_init(&init)) != ESP_OK) return e;
    wifi_config_t config = { .ap = { .channel = 1, .max_connection = 4, .authmode = WIFI_AUTH_WPA2_PSK } };
    memcpy(config.ap.ssid, CONFIG_ROVER_WIFI_SSID, strlen(CONFIG_ROVER_WIFI_SSID));
    config.ap.ssid_len = strlen(CONFIG_ROVER_WIFI_SSID);
    memcpy(config.ap.password, ROVER_WIFI_PASSWORD, n);
    if ((e = esp_wifi_set_mode(WIFI_MODE_AP)) != ESP_OK) return e;
    if ((e = esp_wifi_set_config(WIFI_IF_AP, &config)) != ESP_OK) return e;
    if ((e = esp_wifi_start()) != ESP_OK) return e;
    ESP_LOGI("rover_wifi", "AP %s: http://192.168.4.1/", CONFIG_ROVER_WIFI_SSID);
    return ESP_OK;
}
