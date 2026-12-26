#include "esp_log.h"
#include "rover_camera.h"
#include "rover_wifi.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_camera.h"
#include "img_converters.h"
#include <stdlib.h>

static const char *TAG = "camera_test";
void app_main(void)
{
    ESP_ERROR_CHECK(rover_camera_init());
    /* Sample video sync/activity without reconfiguring the camera pins.
       Counts are diagnostic only; polling cannot measure PCLK frequency. */
    int last_v = gpio_get_level(1), last_h = gpio_get_level(2), last_p = gpio_get_level(15);
    unsigned v = 0, h = 0, p = 0;
    int64_t until = esp_timer_get_time() + 200000;
    while (esp_timer_get_time() < until) {
        int nv = gpio_get_level(1), nh = gpio_get_level(2), np = gpio_get_level(15);
        v += nv != last_v; h += nh != last_h; p += np != last_p;
        last_v = nv; last_h = nh; last_p = np;
    }
    ESP_LOGI(TAG, "200ms GPIO transitions VSYNC=%u HREF=%u PCLK=%u (sampled)", v, h, p);
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) { ESP_LOGE(TAG, "Camera capture failed"); return; }
    uint8_t *jpeg = NULL; size_t size = 0;
    bool ok = frame2jpg(fb, 75, &jpeg, &size);
    ESP_LOGI(TAG, "Capture %ux%u JPEG: %s, %u bytes", fb->width, fb->height, ok ? "OK" : "FAILED", (unsigned)size);
    esp_camera_fb_return(fb);
    free(jpeg);
    if (!ok) return;
    ESP_ERROR_CHECK(rover_wifi_start());
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    ESP_ERROR_CHECK(httpd_start(&server, &config));
    ESP_ERROR_CHECK(rover_camera_register(server));
    ESP_LOGI(TAG, "Connect to AP and open http://192.168.4.1/camera.jpg");
}
