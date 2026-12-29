#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/stream_buffer.h"
#include "rover_audio.h"
#include "rover_camera.h"
#include "rover_servo.h"
#include "rover_wifi.h"

static const char *TAG = "rover";
static bool servo_ready, servo_initialized, camera_ready, audio_ready;
static StreamBufferHandle_t speaker_buffer;
static bool ir_ready, ir_on;
static const rover_servo_config_t servo_cfg={.uart_num=1,.tx_pin=43,.rx_pin=44,.baud=1000000,.left_id=2,.right_id=1,.left_direction=-1,.right_direction=1,.timeout_ms=400};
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
static esp_err_t reconnect_handler(httpd_req_t *r) {
    servo_ready=false;
    esp_err_t e=ESP_OK;
    if (!servo_initialized) {
        e=rover_servo_init(&servo_cfg);
        servo_initialized=e==ESP_OK;
    }
    if (e==ESP_OK) e=rover_servo_stop();
    if (e==ESP_OK) e=rover_servo_verify();
    servo_ready=e==ESP_OK;
    if (!servo_ready) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"servo reconnect failed");
    return httpd_resp_sendstr(r,"ok");
}
static esp_err_t status_handler(httpd_req_t *r) {
    char s[128]; snprintf(s,sizeof s,"{\"servo\":%s,\"camera\":%s,\"audio\":%s}",servo_ready?"true":"false",camera_ready?"true":"false",audio_ready?"true":"false");
    httpd_resp_set_type(r,"application/json"); return httpd_resp_sendstr(r,s);
}
static esp_err_t ir_get(httpd_req_t *r) {
    if (!ir_ready) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"IR unavailable");
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    return httpd_resp_sendstr(r,ir_on?"1":"0");
}
static esp_err_t ir_post(httpd_req_t *r) {
    if (!ir_ready) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"IR unavailable");
    char value;
    if (r->content_len!=1 || httpd_req_recv(r,&value,1)!=1 || (value!='0' && value!='1'))
        return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid IR state");
    bool on=value=='1';
    if (gpio_set_level(GPIO_NUM_47,on)!=ESP_OK) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"IR control failed");
    ir_on=on;
    return httpd_resp_sendstr(r,on?"1":"0");
}
static esp_err_t audio_get(httpd_req_t *r) {
    httpd_resp_set_hdr(r,"Access-Control-Allow-Origin","*"); httpd_resp_set_hdr(r,"Cache-Control","no-store");
    if(!audio_ready) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"audio unavailable");
    uint8_t data[800]; size_t got=0; esp_err_t e=audio_read(data,sizeof data,&got,200);
    if(e!=ESP_OK || !got) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"audio read failed");
    httpd_resp_set_type(r,"application/octet-stream"); return httpd_resp_send(r,(const char *)data,got);
}
/* This server is dedicated to the microphone. A disconnected reader ends the loop. */
static esp_err_t audio_stream(httpd_req_t *r) {
    if(!audio_ready) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"audio unavailable");
    httpd_resp_set_hdr(r,"Access-Control-Allow-Origin","*");
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    httpd_resp_set_type(r,"application/octet-stream");
    uint8_t data[800];
    for (;;) {
        size_t got=0;
        if(audio_read(data,sizeof data,&got,200)!=ESP_OK || !got) return ESP_FAIL;
        if(httpd_resp_send_chunk(r,(const char *)data,got)!=ESP_OK) return ESP_FAIL;
    }
}
/* 8 kHz, 16-bit mono: buffer up to 300 ms, or start after 250 ms for short utterances. */
static void speaker_task(void *arg) {
    static uint8_t data[4800];
    for (;;) {
        size_t n=xStreamBufferReceive(speaker_buffer,data,800,portMAX_DELAY);
        TickType_t start=xTaskGetTickCount(), wait=pdMS_TO_TICKS(250);
        while(n<sizeof data) {
            TickType_t elapsed=xTaskGetTickCount()-start;
            if(elapsed>=wait) break;
            size_t got=xStreamBufferReceive(speaker_buffer,data+n,sizeof data-n,wait-elapsed);
            if(!got) break;
            n+=got;
        }
        do {
            size_t offset=0;
            while(offset<n) {
                size_t chunk=n-offset>800?800:n-offset, written=0;
                esp_err_t e=audio_write(data+offset,chunk,&written,250);
                if(e!=ESP_OK || written!=chunk) { ESP_LOGW(TAG,"speaker write failed: %s",esp_err_to_name(e)); break; }
                offset+=written;
            }
            /* On underrun return to prebuffering; short final chunks are already played. */
            n=xStreamBufferReceive(speaker_buffer,data,800,pdMS_TO_TICKS(75));
        } while(n);
    }
}
static esp_err_t audio_post(httpd_req_t *r) {
    httpd_resp_set_hdr(r,"Access-Control-Allow-Origin","*");
    if(!audio_ready) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"audio unavailable");
    if(r->content_len<=0 || r->content_len>1600 || (r->content_len&1)) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid audio size");
    uint8_t data[1600]; int n=0; while(n<r->content_len){int got=httpd_req_recv(r,(char*)data+n,r->content_len-n);if(got<=0)return ESP_FAIL;n+=got;}
    /* One HTTP server task is the sole producer. Reject whole packets on overflow. */
    if(!speaker_buffer || xStreamBufferSpacesAvailable(speaker_buffer)<(size_t)n ||
       xStreamBufferSend(speaker_buffer,data,n,0)!=(size_t)n)
        return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"speaker buffer full");
    return httpd_resp_sendstr(r,"ok");
}
static esp_err_t audio_ws(httpd_req_t *r) {
    if(r->method==HTTP_GET) {
        if(!audio_ready) return ESP_FAIL;
        int clients[5]; size_t count=5; int self=httpd_req_to_sockfd(r);
        if(httpd_get_client_list(r->handle,&count,clients)!=ESP_OK) return ESP_FAIL;
        for(size_t i=0;i<count;i++)
            if(clients[i]!=self && httpd_ws_get_fd_info(r->handle,clients[i])==HTTPD_WS_CLIENT_WEBSOCKET) return ESP_FAIL;
        return ESP_OK;
    }
    httpd_ws_frame_t frame={0};
    esp_err_t err=httpd_ws_recv_frame(r,&frame,0);
    if(err!=ESP_OK) return err;
    if(frame.type!=HTTPD_WS_TYPE_BINARY || !frame.final || !frame.len || frame.len>1600 || (frame.len&1)) return ESP_FAIL;
    uint8_t data[1600]; frame.payload=data;
    err=httpd_ws_recv_frame(r,&frame,sizeof data);
    if(err!=ESP_OK) return err;
    if(!speaker_buffer || xStreamBufferSpacesAvailable(speaker_buffer)<frame.len ||
       xStreamBufferSend(speaker_buffer,data,frame.len,0)!=frame.len) return ESP_FAIL;
    return ESP_OK;
}
static void disconnect(void *arg, esp_event_base_t base, int32_t id, void *data) { if(id==WIFI_EVENT_AP_STADISCONNECTED) rover_servo_stop(); }
static httpd_handle_t start_server(int port, int ctrl) { httpd_config_t cfg=HTTPD_DEFAULT_CONFIG(); cfg.server_port=port; cfg.ctrl_port=ctrl; cfg.stack_size=8192; cfg.max_uri_handlers=10; cfg.max_open_sockets=5; cfg.lru_purge_enable=true; httpd_handle_t s=NULL; if(httpd_start(&s,&cfg)!=ESP_OK) return NULL; return s; }
static void add(httpd_handle_t s,const char *uri,httpd_method_t method,esp_err_t (*fn)(httpd_req_t*)) { httpd_uri_t u={.uri=uri,.method=method,.handler=fn}; ESP_ERROR_CHECK(httpd_register_uri_handler(s,&u)); }
void app_main(void) {
    gpio_config_t ir_cfg={.pin_bit_mask=1ULL<<47,.mode=GPIO_MODE_OUTPUT};
    ir_ready=gpio_config(&ir_cfg)==ESP_OK && gpio_set_level(GPIO_NUM_47,0)==ESP_OK;
    ESP_LOGI(TAG,"IR: %s",ir_ready?"ready":"unavailable");
    esp_err_t e=rover_servo_init(&servo_cfg);
    servo_initialized=e==ESP_OK;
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
    if(audio_ready) {
        speaker_buffer=xStreamBufferCreate(8000,1);
        if(!speaker_buffer || xTaskCreate(speaker_task,"speaker",8192,NULL,5,NULL)!=pdPASS) {
            if(speaker_buffer) { vStreamBufferDelete(speaker_buffer); speaker_buffer=NULL; }
            audio_ready=false; ESP_LOGE(TAG,"speaker buffer initialization failed");
        }
    }
    ESP_ERROR_CHECK(rover_wifi_start()); ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_AP_STADISCONNECTED,disconnect,NULL));
    httpd_handle_t control=start_server(80,32768), camera=start_server(81,32769), audio=start_server(82,32770), speaker_server=start_server(83,32771);
    if(!control || !camera || !audio || !speaker_server) { ESP_LOGE(TAG,"HTTP startup failed"); rover_servo_stop(); return; }
    add(control,"/",HTTP_GET,index_handler);add(control,"/api/drive",HTTP_POST,drive_handler);add(control,"/api/stop",HTTP_POST,stop_handler);add(control,"/api/status",HTTP_GET,status_handler);add(control,"/api/reconnect",HTTP_POST,reconnect_handler);add(control,"/api/ir",HTTP_GET,ir_get);add(control,"/api/ir",HTTP_POST,ir_post);
    if(camera_ready) ESP_ERROR_CHECK(rover_camera_register(camera));
    add(audio,"/audio",HTTP_GET,audio_get);add(audio,"/stream",HTTP_GET,audio_stream);add(speaker_server,"/audio",HTTP_POST,audio_post);
    httpd_uri_t ws={.uri="/stream",.method=HTTP_GET,.handler=audio_ws,.is_websocket=true};
    ESP_ERROR_CHECK(httpd_register_uri_handler(speaker_server,&ws));
    ESP_LOGI(TAG,"UI: http://192.168.4.1/");
}

