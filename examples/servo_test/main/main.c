#include <stdio.h>
#include <assert.h>
#include <fcntl.h>
#include <string.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rover_servo.h"
#include "servo_packet.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"

static void test_packets(void)
{
    uint8_t p[14];
    const uint8_t expected[] = {0xff,0xff,0xfe,10,0x83,46,2,1,150,0,2,150,128,0x95};
    assert(servo_packet_speeds(p, 1, 150, 2, -150) == sizeof(expected));
    assert(memcmp(p, expected, sizeof(expected)) == 0);
    const uint8_t read_expected[] = {0xff,0xff,1,4,2,33,1,0xd6};
    assert(servo_packet_read(p, 1, 33, 1) == sizeof(read_expected));
    assert(memcmp(p, read_expected, sizeof(read_expected)) == 0);
    servo_packet_speeds(p, 1, 9999, 2, -9999);
    assert(p[8] == 0x0f && p[9] == 0x27 && p[11] == 0x0f && p[12] == 0xa7);
    servo_packet_speeds(p, 1, 10000, 2, -10000);
    assert(p[8] == 0x0f && p[9] == 0x27 && p[11] == 0x0f && p[12] == 0xa7);
    printf("Packet self-test passed\n");
}

void app_main(void)
{
    usb_serial_jtag_vfs_set_rx_line_endings(ESP_LINE_ENDINGS_CR);
    usb_serial_jtag_driver_config_t usb_config = {
        .tx_buffer_size = 256, .rx_buffer_size = 256
    };
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb_config));
    usb_serial_jtag_vfs_use_driver();
    fcntl(fileno(stdin), F_SETFL, 0);
    setvbuf(stdin, NULL, _IONBF, 0);
    test_packets();
    const rover_servo_config_t c = { .uart_num=1, .tx_pin=43, .rx_pin=44,
        .baud=1000000, .left_id=2, .right_id=1, .left_direction=1,
        .right_direction=1, .timeout_ms=400 };
    esp_err_t e = rover_servo_init(&c);
    if (e != ESP_OK) { printf("Init failed: %s\n", esp_err_to_name(e)); return; }
    printf("Servo test: p=read modes; 1/2=configure wheel mode (persistent); "
           "l/r=low speed pulse; s=stop; w=watchdog test; "
           "ID1TO2=change ID (ONE SERVO ONLY, persistent)\n");
    char line[32];
    while (fgets(line, sizeof(line), stdin)) {
        char op = line[0];
        if (strcmp(line, "ID1TO2\n") == 0 || strcmp(line, "ID1TO2\r\n") == 0) {
            e = rover_servo_change_id(1, 2);
            printf("ID change 1 -> 2: %s\n", esp_err_to_name(e));
        } else if (op == 'p') {
            for (int id = 1; id <= 2; ++id) {
                uint8_t mode = 255;
                e = rover_servo_read_register(id, 33, &mode);
                printf("ID %d mode=%u result=%s\n", id, mode, esp_err_to_name(e));
            }
            e = rover_servo_verify();
            printf("verify: %s\n", esp_err_to_name(e));
        } else if (op == '1' || op == '2') {
            e = rover_servo_configure_wheel_mode((uint8_t)(op - '0'));
            printf("configure ID %c: %s (persistent)\n", op, esp_err_to_name(e));
        } else if (op == 'l' || op == 'r' || op == 'w') {
            e = rover_servo_verify();
            if (e == ESP_OK) e = rover_servo_set(op == 'r' ? 0 : 150, op == 'r' ? 150 : 0);
            printf("start: %s\n", esp_err_to_name(e));
            vTaskDelay(pdMS_TO_TICKS(op == 'w' ? 1200 : 200));
            if (op != 'w') rover_servo_stop();
            printf("%s\n", op == 'w' ? "watchdog interval elapsed; observe stopped wheel" : "stop sent");
        } else if (op == 's') {
            printf("stop: %s\n", esp_err_to_name(rover_servo_stop()));
        }
        fflush(stdout);
    }
}
