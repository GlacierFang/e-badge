#include "proto.h"
#include <string.h>

uint16_t proto_crc16(const uint8_t *data, int len)
{
    uint16_t crc = 0xFFFF;
    for (int i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

int proto_encode(uint8_t type, const uint8_t *payload, int plen,
                 uint16_t seq, uint8_t *out, int out_cap)
{
    if (plen < 0 || plen > PROTO_MAX_PAYLOAD) return -1;
    if (out_cap < PROTO_HDR_LEN + plen) return -1;
    out[0] = type;
    out[1] = (uint8_t)(plen & 0xFF);
    out[2] = (uint8_t)(plen >> 8);
    out[3] = (uint8_t)(seq & 0xFF);
    out[4] = (uint8_t)(seq >> 8);
    uint16_t crc = proto_crc16(payload, plen);
    out[5] = (uint8_t)(crc & 0xFF);
    out[6] = (uint8_t)(crc >> 8);
    if (plen > 0 && payload) memcpy(out + PROTO_HDR_LEN, payload, (size_t)plen);
    return PROTO_HDR_LEN + plen;
}

int proto_decode(const uint8_t *buf, int len, proto_pkt_t *out)
{
    if (len < PROTO_HDR_LEN) return -1;
    int plen = buf[1] | (buf[2] << 8);
    if (plen > PROTO_MAX_PAYLOAD) return -2;
    if (len < PROTO_HDR_LEN + plen) return -1;
    uint16_t crc = (uint16_t)(buf[5] | (buf[6] << 8));
    if (proto_crc16(buf + PROTO_HDR_LEN, plen) != crc) return -1;
    out->type = buf[0];
    out->seq = (uint16_t)(buf[3] | (buf[4] << 8));
    out->len = (uint16_t)plen;
    if (plen > 0) memcpy(out->payload, buf + PROTO_HDR_LEN, (size_t)plen);
    return 0;
}
