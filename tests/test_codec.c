#include "../src/codec.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static int test_unsigned_boundaries(void)
{
    uint8_t data[2];

    put_u16_le(data, 0U);
    if (data[0] != 0x00U || data[1] != 0x00U ||
        get_u16_le(data) != 0U) {
        return 1;
    }

    put_u16_le(data, UINT16_MAX);
    if (data[0] != 0xFFU || data[1] != 0xFFU ||
        get_u16_le(data) != UINT16_MAX) {
        return 1;
    }

    put_u16_le(data, 0x1234U);
    return data[0] != 0x34U || data[1] != 0x12U ||
           get_u16_le(data) != 0x1234U;
}

static int test_signed_boundaries(void)
{
    static const int16_t values[] = {
        INT16_MIN, -1, 0, 1, INT16_MAX
    };
    uint8_t data[2];
    size_t index;

    for (index = 0U; index < sizeof(values) / sizeof(values[0]); index++) {
        put_i16_le(data, values[index]);
        if (get_i16_le(data) != values[index]) {
            return 1;
        }
    }

    put_i16_le(data, -2);
    return data[0] != 0xFEU || data[1] != 0xFFU;
}

static int test_telemetry_round_trip(void)
{
    static const eps_telemetry_t values[] = {
        {0U, 0U, INT16_MIN},
        {UINT16_MAX, UINT16_MAX, INT16_MAX},
        {8399U, 900U, -125}
    };
    size_t index;

    for (index = 0U; index < sizeof(values) / sizeof(values[0]); index++) {
        uint8_t data[6];
        eps_telemetry_t decoded;

        if (encode_eps_telemetry(&values[index], data) == -1 ||
            decode_eps_telemetry(data, &decoded) == -1 ||
            decoded.voltage_mv != values[index].voltage_mv ||
            decoded.current_ma != values[index].current_ma ||
            decoded.temp_cdeg != values[index].temp_cdeg) {
            return 1;
        }
    }

    {
        const eps_telemetry_t telemetry = {0x1234U, 0xABCDU, -2};
        const uint8_t expected[6] = {
            0x34U, 0x12U, 0xCDU, 0xABU, 0xFEU, 0xFFU
        };
        uint8_t data[6];
        size_t index;

        if (encode_eps_telemetry(&telemetry, data) == -1) {
            return 1;
        }
        for (index = 0U; index < sizeof(expected); index++) {
            if (data[index] != expected[index]) {
                return 1;
            }
        }
    }

    return 0;
}

int main(void)
{
    if (test_unsigned_boundaries() != 0 ||
        test_signed_boundaries() != 0 ||
        test_telemetry_round_trip() != 0) {
        puts("TEST ECHEC : codec EPS");
        return 1;
    }

    puts("TEST OK : codec EPS");
    return 0;
}
