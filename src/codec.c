#include "codec.h"

#include <limits.h>
#include <stddef.h>

void put_u16_le(uint8_t data[2], uint16_t value)
{
    data[0] = (uint8_t)(value & 0xFFU);
    data[1] = (uint8_t)(value >> 8U);
}

uint16_t get_u16_le(const uint8_t data[2])
{
    return (uint16_t)((uint16_t)data[0] |
                      ((uint16_t)data[1] << 8U));
}

void put_i16_le(uint8_t data[2], int16_t value)
{
    put_u16_le(data, (uint16_t)value);
}

int16_t get_i16_le(const uint8_t data[2])
{
    uint16_t bits = get_u16_le(data);

    if (bits <= (uint16_t)INT16_MAX) {
        return (int16_t)bits;
    }

    return (int16_t)(-1 - (int16_t)(UINT16_MAX - bits));
}

int encode_eps_telemetry(const eps_telemetry_t *telemetry,
                         uint8_t data[6])
{
    if (telemetry == NULL || data == NULL) {
        return -1;
    }

    put_u16_le(&data[0], telemetry->voltage_mv);
    put_u16_le(&data[2], telemetry->current_ma);
    put_i16_le(&data[4], telemetry->temp_cdeg);
    return 0;
}

int decode_eps_telemetry(const uint8_t data[6],
                         eps_telemetry_t *telemetry)
{
    if (data == NULL || telemetry == NULL) {
        return -1;
    }

    telemetry->voltage_mv = get_u16_le(&data[0]);
    telemetry->current_ma = get_u16_le(&data[2]);
    telemetry->temp_cdeg = get_i16_le(&data[4]);
    return 0;
}
