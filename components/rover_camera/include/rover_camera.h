#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

/* PSRAM must be enabled; call once before registering the HTTP endpoint. */
esp_err_t rover_camera_init(void);
/* Register GET /camera.jpg and /stream (one MJPEG viewer at a time). Camera errors are reported with HTTP 503. */
esp_err_t rover_camera_register(httpd_handle_t server);
