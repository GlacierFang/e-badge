/* BLE 协议编解码（纯逻辑，不碰硬件 —— 可主机侧单测）
 *
 * 包格式（docs/02-BLE通信协议.md §2）：
 *   [0]      类型码 u8
 *   [1..2]   负载长度 u16 LE
 *   [3..4]   序号 u16 LE
 *   [5..6]   负载 CRC16 (CCITT) LE
 *   [7..]    负载
 */
#ifndef PROTO_H
#define PROTO_H

#include <stdint.h>

#define PROTO_HDR_LEN 7
#define PROTO_MAX_PAYLOAD 512

/* 类型码 */
#define PKG_HELLO         0x01
#define PKG_STATUS        0x02
#define PKG_HEARTBEAT     0x03
#define PKG_IMG_PROGRESS  0x04
#define PKG_BUTTON        0x05
#define PKG_NET_STATUS    0x06
#define PKG_WIFI_CRED     0x07
#define PKG_AUTH_RESULT   0x08
#define PKG_STATE         0x09

#define PKG_SET_TIME      0x10
#define PKG_SET_WEATHER   0x11
#define PKG_SET_TEXT      0x12
#define PKG_SET_CARD      0x13
#define PKG_SET_CARDS_MASK 0x14
#define PKG_SET_WHEEL     0x15
#define PKG_SET_IMG_META  0x16
#define PKG_IMG_CHUNK     0x17
#define PKG_SET_WIFI      0x18
#define PKG_PING          0x19
#define PKG_AUTH          0x1A
#define PKG_SET_LAMP      0x1B
#define PKG_SET_IDLE      0x1C
#define PKG_SET_KEY       0x1D
#define PKG_DEL_PHOTO     0x1E
#define PKG_SET_TIMER     0x1F

typedef struct {
    uint8_t  type;
    uint16_t seq;
    uint16_t len;
    uint8_t  payload[PROTO_MAX_PAYLOAD];
} proto_pkt_t;

uint16_t proto_crc16(const uint8_t *data, int len);

/* 组包：写进 out，返回总长度；容量不足返回 -1 */
int proto_encode(uint8_t type, const uint8_t *payload, int plen,
                  uint16_t seq, uint8_t *out, int out_cap);

/* 解包：0 = 成功；-1 = 太短/CRC 不符；-2 = 负载超长 */
int proto_decode(const uint8_t *buf, int len, proto_pkt_t *out);

#endif /* PROTO_H */
