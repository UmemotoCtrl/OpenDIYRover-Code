#include "esp_log.h"
#include "rover_wifi.h"
void app_main(void) { ESP_ERROR_CHECK(rover_wifi_start()); }
