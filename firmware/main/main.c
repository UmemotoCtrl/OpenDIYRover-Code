#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rover_audio.h"
#include "rover_camera.h"
#include "rover_servo.h"
#include "rover_wifi.h"

static const char *TAG = "rover";
static bool servo_ready, camera_ready, audio_ready;
extern const unsigned char html_start[] asm("_binary_index_html_start");
extern const unsigned char html_end[] asm("_binary_index_html_end");

static esp_err_t index_handler(httpd_req_t *r) {
    httpd_resp_set_type(r,"text/html; charset=utf-8");
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    return httpd_resp_send(r,(const char *)html_start,html_end-html_start-1);
}
static esp_err_t stop_handler(httpd_req_t *r) {
    rover_servo_stop(); return httpd_resp_sendstr(r,"stopped");
}
static esp_err_t drive_handler(httpd_req_t *r) {
    char buf[128];
    if (r->content_len <= 0 || r->content_len >= sizeof(buf)) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid size");
    int n=0; while(n<r->content_len) { int got=httpd_req_recv(r,buf+n,r->content_len-n); if(got<=0) return ESP_FAIL; n+=got; } buf[n]=0;
    cJSON *j=cJSON_Parse(buf), *l=j?cJSON_GetObjectItemCaseSensitive(j,"left"):NULL, *right=j?cJSON_GetObjectItemCaseSensitive(j,"right"):NULL;
    if (!cJSON_IsNumber(l) || !cJSON_IsNumber(right) || l->valuedouble < -ROVER_SERVO_MAX_SPEED || l->valuedouble > ROVER_SERVO_MAX_SPEED || right->valuedouble < -ROVER_SERVO_MAX_SPEED || right->valuedouble > ROVER_SERVO_MAX_SPEED) { cJSON_Delete(j); rover_servo_stop(); return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid speeds"); }
    int a=l->valueint,b=right->valueint; cJSON_Delete(j);
    if (!servo_ready || rover_servo_set(a,b)!=ESP_OK) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"servo unavailable");
    return httpd_resp_sendstr(r,"ok");
}
static esp_err_t status_handler(httpd_req_t *r) {
    char s[128]; snprintf(s,sizeof s,"{\"servo\":%s,\"camera\":%s,\"audio\":%s}",servo_ready?"true":"false",camera_ready?"true":"false",audio_ready?"true":"false");
    httpd_resp_set_type(r,"application/json"); return httpd_resp_sendstr(r,s);
}
static esp_err_t audio_get(httpd_req_t *r) {
    httpd_resp_set_hdr(r,"Access-Control-Allow-Origin","*"); httpd_resp_set_hdr(r,"Cache-Control","no-store");
    if(!audio_ready) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"audio unavailable");
    uint8_t data[1600]; size_t got=0; esp_err_t e=audio_read(data,sizeof data,&got,200);
    if(e!=ESP_OK || !got) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"audio read failed");
    httpd_resp_set_type(r,"application/octet-stream"); return httpd_resp_send(r,(const char *)data,got);
}
static esp_err_t audio_post(httpd_req_t *r) {
    httpd_resp_set_hdr(r,"Access-Control-Allow-Origin","*");
    if(!audio_ready) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"audio unavailable");
    if(r->content_len<=0 || r->content_len>3200 || (r->content_len&1)) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid audio size");
    uint8_t data[3200]; int n=0; while(n<r->content_len){int got=httpd_req_recv(r,(char*)data+n,r->content_len-n);if(got<=0)return ESP_FAIL;n+=got;}
    size_t written=0; esp_err_t e=audio_write(data,n,&written,250);
    if(e!=ESP_OK || written!=n) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"audio write failed");
    return httpd_resp_sendstr(r,"ok");
}
static void disconnect(void *arg, esp_event_base_t base, int32_t id, void *data) { if(id==WIFI_EVENT_AP_STADISCONNECTED) rover_servo_stop(); }
static httpd_handle_t start_server(int port, int ctrl) { httpd_config_t cfg=HTTPD_DEFAULT_CONFIG(); cfg.server_port=port; cfg.ctrl_port=ctrl; cfg.stack_size=8192; cfg.max_uri_handlers=10; cfg.max_open_sockets=5; cfg.lru_purge_enable=true; httpd_handle_t s=NULL; if(httpd_start(&s,&cfg)!=ESP_OK) return NULL; return s; }
static void add(httpd_handle_t s,const char *uri,httpd_method_t method,esp_err_t (*fn)(httpd_req_t*)) { httpd_uri_t u={.uri=uri,.method=method,.handler=fn}; ESP_ERROR_CHECK(httpd_register_uri_handler(s,&u)); }
void app_main(void) {
    const rover_servo_config_t cfg={.uart_num=1,.tx_pin=43,.rx_pin=44,.baud=1000000,.left_id=2,.right_id=1,.left_direction=-1,.right_direction=1,.timeout_ms=400};
    esp_err_t e=rover_servo_init(&cfg);
    if(e==ESP_OK) {
        /* Give servos powered on with the controller time to start. */
        vTaskDelay(pdMS_TO_TICKS(1000));
        e=rover_servo_stop();
        if(e==ESP_OK) e=rover_servo_verify();
        servo_ready=e==ESP_OK;
    }
    ESP_LOGI(TAG,"servo: %s",esp_err_to_name(e));
    e=rover_camera_init();camera_ready=e==ESP_OK;ESP_LOGI(TAG,"camera: %s",esp_err_to_name(e));
    e=audio_init();audio_ready=e==ESP_OK;ESP_LOGI(TAG,"audio: %s",esp_err_to_name(e));
    ESP_ERROR_CHECK(rover_wifi_start()); ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_AP_STADISCONNECTED,disconnect,NULL));
    httpd_handle_t control=start_server(80,32768), camera=start_server(81,32769), audio=start_server(82,32770);
    if(!control || !camera || !audio) { ESP_LOGE(TAG,"HTTP startup failed"); rover_servo_stop(); return; }
    add(control,"/",HTTP_GET,index_handler);add(control,"/api/drive",HTTP_POST,drive_handler);add(control,"/api/stop",HTTP_POST,stop_handler);add(control,"/api/status",HTTP_GET,status_handler);
    if(camera_ready) ESP_ERROR_CHECK(rover_camera_register(camera));
    add(audio,"/audio",HTTP_GET,audio_get);add(audio,"/audio",HTTP_POST,audio_post);
    ESP_LOGI(TAG,"UI: http://192.168.4.1/");
}

