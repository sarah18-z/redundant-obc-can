#ifndef CODEC_H
#define CODEC_H

#include "protocol.h"

#include <stdint.h>

void put_u16_le(uint8_t data[2], uint16_t value);
uint16_t get_u16_le(const uint8_t data[2]);
void put_i16_le(uint8_t data[2], int16_t value);
int16_t get_i16_le(const uint8_t data[2]);

int encode_eps_telemetry(const eps_telemetry_t *telemetry,
                         uint8_t data[6]);
int decode_eps_telemetry(const uint8_t data[6],
                         eps_telemetry_t *telemetry);

#endif
