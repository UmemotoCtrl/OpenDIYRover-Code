#include "rover_camera.h"

#include <stdlib.h>
#include "driver/ledc.h"
#include "esp_camera.h"
#include "esp_log.h"
#include "img_converters.h"

static const char *TAG = "rover_camera";
static bool camera_ready;

esp_err_t rover_camera_init(void)
{
    if (camera_ready) return ESP_OK;
    /* esp32-camera 2.2.0 routes XCLK through LCD_CAM on S3; supply the
       sensor clock independently throughout probe and capture instead. */
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_2_BIT, .freq_hz = 20000000,
        .clk_cfg = LEDC_USE_APB_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer);
    if (err != ESP_OK) return err;
    const ledc_channel_config_t clock = {
        .gpio_num = 5, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0, .duty = 2,
    };
    err = ledc_channel_config(&clock);
    if (err != ESP_OK) return err;
    /* DFR1154 DVP pins; RGB565 also works on GC2145 (no JPEG encoder). */
    const camera_config_t config = {
        .pin_pwdn = -1, .pin_reset = -1,
        .pin_xclk = -1, .pin_sccb_sda = 8, .pin_sccb_scl = 9,
        .pin_d0 = 16, .pin_d1 = 18, .pin_d2 = 21, .pin_d3 = 17,
        .pin_d4 = 14, .pin_d5 = 7, .pin_d6 = 6, .pin_d7 = 4,
        .pin_vsync = 1, .pin_href = 2, .pin_pclk = 15,
        .xclk_freq_hz = 20000000, .ledc_timer = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_RGB565, .frame_size = FRAMESIZE_240X240,
        .fb_count = 1, .fb_location = CAMERA_FB_IN_PSRAM,
        .grab_mode = CAMERA_GRAB_WHEN_EMPTY,
    };
    err = esp_camera_init(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "camera initialization failed: %s", esp_err_to_name(err));
        return err;
    }
    sensor_t *sensor = esp_camera_sensor_get();
    if (sensor) ESP_LOGI(TAG, "camera sensor PID=0x%04x", sensor->id.PID);
    camera_ready = true;
    return ESP_OK;
}

static esp_err_t camera_get(httpd_req_t *req)
{
    if (!camera_ready) {
        httpd_resp_set_status(req, "503 Service Unavailable");
        return httpd_resp_sendstr(req, "Camera unavailable");
    }
    camera_fb_t *frame = esp_camera_fb_get();
    if (!frame) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Capture failed");
    uint8_t *jpg = NULL;
    size_t len = 0;
    bool ok = frame2jpg(frame, 75, &jpg, &len);
    esp_camera_fb_return(frame);
    if (!ok || !jpg) {
        free(jpg);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "JPEG conversion failed");
    }
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_send(req, (const char *)jpg, len);
    free(jpg);
    return err;
}

esp_err_t rover_camera_register(httpd_handle_t server)
{
    if (!server) return ESP_ERR_INVALID_ARG;
    const httpd_uri_t uri = { .uri = "/camera.jpg", .method = HTTP_GET, .handler = camera_get };
    return httpd_register_uri_handler(server, &uri);
}
