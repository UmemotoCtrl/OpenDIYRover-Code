idf_component_register(SRCS "main.c" INCLUDE_DIRS "." REQUIRES rover_servo rover_camera rover_audio rover_wifi esp_http_server espressif__cjson esp_event esp_wifi EMBED_TXTFILES "index.html")
