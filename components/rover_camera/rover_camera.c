#include "rover_camera.h"

#include <stdlib.h>
#include <stdio.h>
#include "esp_camera.h"
#include "esp_log.h"
#include "img_converters.h"

static const char *TAG = "rover_camera";
static bool camera_ready;

esp_err_t rover_camera_init(void)
{
    if (camera_ready) return ESP_OK;
    /* DFR1154 DVP pins; RGB565 also works on GC2145 (no JPEG encoder). */
    const camera_config_t config = {
        .pin_pwdn = -1, .pin_reset = -1,
        .pin_xclk = 5, .pin_sccb_sda = 8, .pin_sccb_scl = 9,
        .pin_d0 = 16, .pin_d1 = 18, .pin_d2 = 21, .pin_d3 = 17,
        .pin_d4 = 14, .pin_d5 = 7, .pin_d6 = 6, .pin_d7 = 4,
        .pin_vsync = 1, .pin_href = 2, .pin_pclk = 15,
        /* GC2145 capture was verified at 10 MHz on DFR1154 with IDF 6.0.3. */
        .xclk_freq_hz = 10000000, .ledc_timer = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_RGB565, .frame_size = FRAMESIZE_QVGA,
        .fb_count = 1, .fb_location = CAMERA_FB_IN_PSRAM,
        .grab_mode = CAMERA_GRAB_WHEN_EMPTY,
    };
    esp_err_t err = esp_camera_init(&config);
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

/* One viewer occupies the camera HTTP task until it disconnects. Control and
 * audio run on separate servers, and capture buffers are always returned. */
static esp_err_t camera_stream(httpd_req_t *req)
{
    if (!camera_ready) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Camera unavailable");
    httpd_resp_set_type(req, "multipart/x-mixed-replace; boundary=roverframe");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    for (;;) {
        camera_fb_t *frame = esp_camera_fb_get();
        if (!frame) return ESP_FAIL;
        uint8_t *jpg = NULL;
        size_t len = 0;
        bool ok = frame2jpg(frame, 75, &jpg, &len);
        esp_camera_fb_return(frame);
        if (!ok || !jpg) { free(jpg); return ESP_FAIL; }
        char header[100];
        int n = snprintf(header, sizeof header, "--roverframe\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", (unsigned)len);
        esp_err_t err = httpd_resp_send_chunk(req, header, n);
        if (err == ESP_OK) err = httpd_resp_send_chunk(req, (const char *)jpg, len);
        if (err == ESP_OK) err = httpd_resp_send_chunk(req, "\r\n", 2);
        free(jpg);
        if (err != ESP_OK) return err;
    }
}

esp_err_t rover_camera_register(httpd_handle_t server)
{
    if (!server) return ESP_ERR_INVALID_ARG;
    const httpd_uri_t uri = { .uri = "/camera.jpg", .method = HTTP_GET, .handler = camera_get };
    esp_err_t err = httpd_register_uri_handler(server, &uri);
    if (err != ESP_OK) return err;
    const httpd_uri_t stream = { .uri = "/stream", .method = HTTP_GET, .handler = camera_stream };
    return httpd_register_uri_handler(server, &stream);
}
