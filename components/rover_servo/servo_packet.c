#include "servo_packet.h"
#include "servo_limits.h"

static uint16_t encode_speed(int speed)
{
    if (speed > ROVER_SERVO_MAX_SPEED) speed = ROVER_SERVO_MAX_SPEED;
    if (speed < -ROVER_SERVO_MAX_SPEED) speed = -ROVER_SERVO_MAX_SPEED;
    return speed < 0 ? (uint16_t)(-speed) | 0x8000 : (uint16_t)speed;
}

static uint8_t checksum(const uint8_t *packet, size_t length)
{
    unsigned sum = 0;
    for (size_t i = 2; i < length - 1; ++i) sum += packet[i];
    return (uint8_t)~sum;
}

size_t servo_packet_speeds(uint8_t out[14], uint8_t left_id, int left,
                           uint8_t right_id, int right)
{
    const uint16_t l = encode_speed(left), r = encode_speed(right);
    const uint8_t p[] = {0xff,0xff,0xfe,10,0x83,46,2,
                         left_id,(uint8_t)l,(uint8_t)(l >> 8),
                         right_id,(uint8_t)r,(uint8_t)(r >> 8),0};
    for (size_t i = 0; i < sizeof(p); ++i) out[i] = p[i];
    out[13] = checksum(out, sizeof(p));
    return sizeof(p);
}

size_t servo_packet_read(uint8_t out[8], uint8_t id, uint8_t address, uint8_t count)
{
    const uint8_t p[] = {0xff,0xff,id,4,2,address,count,0};
    for (size_t i = 0; i < sizeof(p); ++i) out[i] = p[i];
    out[7] = checksum(out, sizeof(p));
    return sizeof(p);
}

size_t servo_packet_write_byte(uint8_t out[8], uint8_t id, uint8_t address, uint8_t value)
{
    const uint8_t p[] = {0xff,0xff,id,4,3,address,value,0};
    for (size_t i = 0; i < sizeof(p); ++i) out[i] = p[i];
    out[7] = checksum(out, sizeof(p));
    return sizeof(p);
}
