/* BLE 协议编解码 —— 主机侧单测 */
#include "../../src/ble/proto.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;

static void ok(const char *name)
{
    printf("ok   %s", name);
    puts("");
}

static void bad(const char *name, const char *why)
{
    printf("FAIL %s -- %s", name, why);
    puts("");
    fails++;
}

int main(void)
{
    uint8_t buf[PROTO_HDR_LEN + 64];
    proto_pkt_t pkt;

    /* 1) 空负载往返 */
    int n = proto_encode(PKG_PING, NULL, 0, 7, buf, sizeof(buf));
    if (n != PROTO_HDR_LEN) bad("空负载长度", "header mismatch");
    else if (proto_decode(buf, n, &pkt) != 0) bad("空负载解码", "decode failed");
    else if (pkt.type != PKG_PING || pkt.seq != 7 || pkt.len != 0) bad("空负载字段", "field mismatch");
    else ok("空负载往返");

    /* 2) 有负载往返 */
    const char *msg = "hello";
    n = proto_encode(PKG_SET_WEATHER, (const uint8_t *)msg, 5, 1234, buf, sizeof(buf));
    if (proto_decode(buf, n, &pkt) != 0) bad("负载解码", "decode failed");
    else if (pkt.len != 5 || memcmp(pkt.payload, msg, 5) != 0) bad("负载内容", "payload mismatch");
    else if (pkt.seq != 1234) bad("序号", "seq mismatch");
    else ok("负载往返");

    /* 3) CRC 错误必须被发现 */
    buf[8] ^= 0xFF;
    if (proto_decode(buf, n, &pkt) == 0) bad("CRC 检错", "corrupted packet accepted");
    else ok("CRC 检错");

    /* 4) 太短的包 */
    if (proto_decode(buf, 3, &pkt) == 0) bad("短包拒绝", "short packet accepted");
    else ok("短包拒绝");

    /* 5) 长度字段被改大 -> 拒绝 */
    n = proto_encode(PKG_SET_WEATHER, (const uint8_t *)msg, 5, 1, buf, sizeof(buf));
    buf[1] = 200;
    if (proto_decode(buf, n, &pkt) == 0) bad("长度异常拒绝", "bad length accepted");
    else ok("长度异常拒绝");

    /* 6) 容量不足时组包要报错 */
    if (proto_encode(PKG_SET_WEATHER, (const uint8_t *)msg, 5, 1, buf, 8) >= 0)
        bad("容量不足报错", "should fail");
    else ok("容量不足报错");

    /* 7) CRC16 固定向量（CCITT，对 ASCII "123456789" -> 0x29B1） */
    uint16_t c = proto_crc16((const uint8_t *)"123456789", 9);
    if (c != 0x29B1) {
        printf("FAIL CRC16 向量 got=%04X want=29B1", c);
        puts("");
        fails++;
    } else {
        ok("CRC16 固定向量");
    }

    if (fails) {
        printf("%d failed", fails);
        puts("");
        return 1;
    }
    printf("all passed");
    puts("");
    return 0;
}
