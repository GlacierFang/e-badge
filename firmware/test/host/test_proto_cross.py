#!/usr/bin/env python3
"""两端协议一致性对拍：App 的 JS 编解码 vs 固件的 C 编解码。

为什么需要它：
    协议是**跨语言**的（JS 打包 / C 解包），两边各测各的很容易漏掉
    「长度 / CRC / 字节序」这类不一致 —— 而这种不一致在现场表现为
    「连上了但数据全丢」，极难查。

做法：
    1) Python 按 **App 端 protocol.js 的逻辑** 生成一批包（同样的 CRC16-CCITT、
       小端长度、小端 seq）；
    2) 编译固件的 proto.c，用它的 proto_decode 解这些包，逐字段比对；
    3) 同时用 **App 端 decode 逻辑** 解一遍，确认两端解读一致。

用法（在仓库根执行）：
    python3 firmware/test/host/test_proto_cross.py
"""
import os
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))

PROTO_HDR_LEN = 7


def crc16(data):
    """CCITT，与固件 proto.c 的 proto_crc16 一致（初值 0xFFFF，无末尾取反）。"""
    crc = 0xFFFF
    for b in data:
        crc ^= (b << 8) & 0xFFFF
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc & 0xFFFF


def js_encode(ptype, payload, seq):
    """复刻 App 端 protocol.js 的 encode()：长度小端、seq 小端、CRC 小端。"""
    out = bytearray(PROTO_HDR_LEN + len(payload))
    out[0] = ptype
    out[1] = len(payload) & 0xFF
    out[2] = (len(payload) >> 8) & 0xFF
    out[3] = seq & 0xFF
    out[4] = (seq >> 8) & 0xFF
    c = crc16(payload)
    out[5] = c & 0xFF
    out[6] = (c >> 8) & 0xFF
    out[PROTO_HDR_LEN:] = payload
    return bytes(out)


def js_decode(buf):
    """复刻 App 端 protocol.js 的 decode()。"""
    if len(buf) < PROTO_HDR_LEN:
        return None
    plen = buf[1] | (buf[2] << 8)
    payload = buf[PROTO_HDR_LEN:PROTO_HDR_LEN + plen]
    crc = buf[5] | (buf[6] << 8)
    if crc16(payload) != crc:
        return None
    return {
        "type": buf[0],
        "seq": buf[3] | (buf[4] << 8),
        "len": plen,
        "payload": payload,
    }


PKG = {
    "HELLO": 0x01, "STATUS": 0x02, "HEARTBEAT": 0x03, "IMG_PROGRESS": 0x04,
    "BUTTON": 0x05, "STATE": 0x09, "SET_TIME": 0x10, "SET_WEATHER": 0x11,
    "SET_CARD": 0x13, "SET_CARDS_MASK": 0x14, "SET_IMG_META": 0x16,
    "IMG_CHUNK": 0x17, "PING": 0x19, "SET_LAMP": 0x1B, "SET_IDLE": 0x1C,
    "DEL_PHOTO": 0x1E, "SET_TIMER": 0x1F, "PHOTO_LIST": 0x20,
    "PHOTO_REQ": 0x21, "PHOTO_DATA": 0x22,
}


def build_cases():
    """一批覆盖各种长度与内容的包。"""
    cases = []
    cases.append(("PING 空负载", PKG["PING"], b"", 0))
    cases.append(("HEARTBEAT 3 字节", PKG["HEARTBEAT"], bytes([87, 200, 0]), 1))
    cases.append(("SET_TIME 6 字节", PKG["SET_TIME"],
                  bytes([0xE1, 0x8A, 0x69, 0x68, 0xE0, 0x01]), 2))
    cases.append(("SET_LAMP 5 字节", PKG["SET_LAMP"],
                  bytes([0x01, 0xFF, 0xC2, 0x4B, 0x50]), 3))
    cases.append(("SET_IDLE 2 字节", PKG["SET_IDLE"], bytes([0x3C, 0x00]), 4))
    cases.append(("SET_CARDS_MASK 4 字节", PKG["SET_CARDS_MASK"],
                  bytes([0xFF, 0x07, 0x0F, 0x00]), 5))
    cases.append(("PHOTO_LIST 1 字节", PKG["PHOTO_LIST"], bytes([0]), 6))
    cases.append(("SET_CARD 1 字节", PKG["SET_CARD"], bytes([3]), 7))
    cases.append(("SET_WEATHER JSON", PKG["SET_WEATHER"],
                  b'{"temp":28,"code":2,"isDay":1,"moon":85}', 8))
    cases.append(("SET_IMG_META JSON", PKG["SET_IMG_META"],
                  b'{"name":"pabc1234.jpg","size":20480,"crc32":3735928559}', 9))
    cases.append(("DEL_PHOTO JSON", PKG["DEL_PHOTO"], b'{"name":"pabc1234.jpg"}', 10))
    cases.append(("负载 1 字节", PKG["IMG_CHUNK"], bytes([0]), 11))
    cases.append(("负载 255 字节", PKG["IMG_CHUNK"], bytes(range(255)), 12))
    cases.append(("负载 256 字节", PKG["IMG_CHUNK"], bytes(range(256)), 13))
    cases.append(("PHOTO_REQ JSON", PKG["PHOTO_REQ"],
                  b'{"name":"pabc1234.jpg","off":0,"len":480}', 14))
    cases.append(("PHOTO_DATA 二进制", PKG["PHOTO_DATA"],
                  bytes([0, 0, 0, 0, 0xFF, 0xD8, 0xFF, 0xE0]), 15))
    return cases


C_MAIN_LINES = [
    '#include "proto.h"',
    '#include <stdio.h>',
    '#include <string.h>',
    '#include <stdlib.h>',
    '',
    '/* 从 stdin 读：每行一条十六进制串；用固件的 proto_decode 解，打回字段。 */',
    'int main(void)',
    '{',
    '    char line[4096];',
    '    static uint8_t buf[2048];',
    '    static proto_pkt_t pkt;',
    '    while (fgets(line, sizeof(line), stdin)) {',
    '        int n = (int)strlen(line);',
    '        while (n > 0 && (line[n-1] == 10 || line[n-1] == 13)) line[--n] = 0;',
    '        if (n == 0) continue;',
    '        int len = n / 2;',
    '        for (int i = 0; i < len; i++) {',
    '            char h[3]; h[0] = line[i*2]; h[1] = line[i*2+1]; h[2] = 0;',
    '            buf[i] = (uint8_t)strtoul(h, NULL, 16);',
    '        }',
    '        int rc = proto_decode(buf, len, &pkt);',
    '        if (rc != 0) { printf("ERR %d' + chr(92) + 'n", rc); continue; }',
    '        printf("OK %d %d %d ", (int)pkt.type, (int)pkt.seq, (int)pkt.len);',
    '        for (int i = 0; i < (int)pkt.len; i++) printf("%02x", pkt.payload[i]);',
    '        printf("' + chr(92) + 'n");',
    '    }',
    '    return 0;',
    '}',
]


def main():
    fails = 0
    cases = build_cases()

    src = os.path.join(REPO, "firmware", "src", "ble", "proto.c")
    hdr = os.path.join(REPO, "firmware", "src", "ble", "proto.h")
    inc = os.path.dirname(hdr)

    with tempfile.TemporaryDirectory() as td:
        main_c = os.path.join(td, "main.c")
        with open(main_c, "w") as f:
            f.write("\n".join(C_MAIN_LINES) + "\n")
        exe = os.path.join(td, "proto_tool")
        cc = subprocess.run(
            ["gcc", "-Wall", "-Wextra", "-Werror", "-std=c11", "-I", inc,
             src, main_c, "-o", exe],
            capture_output=True, text=True,
        )
        if cc.returncode != 0:
            print("FAIL 编译固件 proto.c 失败")
            print(cc.stderr)
            return 1

        stdin_lines = []
        for _, ptype, payload, seq in cases:
            stdin_lines.append(js_encode(ptype, payload, seq).hex())
        proc = subprocess.run([exe], input="\n".join(stdin_lines) + "\n",
                              capture_output=True, text=True)
        out = [x for x in proc.stdout.strip().split("\n") if x]
        if len(out) != len(cases):
            print("FAIL 固件回包行数不符：期望 %d 实际 %d" % (len(cases), len(out)))
            print(proc.stdout)
            print(proc.stderr)
            return 1

        for (name, ptype, payload, seq), line in zip(cases, out):
            if not line.startswith("OK "):
                print("FAIL %s -- 固件解码失败：%s" % (name, line))
                fails += 1
                continue
            parts = line.split(" ", 4)
            if len(parts) < 5:
                print("FAIL %s -- 回包格式异常：%s" % (name, line))
                fails += 1
                continue
            _, t, s, l, hexpay = parts
            if int(t) != ptype or int(s) != seq or int(l) != len(payload):
                print("FAIL %s -- 字段不符：type %s seq %s len %s" % (name, t, s, l))
                fails += 1
                continue
            if bytes.fromhex(hexpay) != payload:
                print("FAIL %s -- 负载内容不符" % name)
                fails += 1
                continue
            d = js_decode(js_encode(ptype, payload, seq))
            if d is None or d["type"] != ptype or d["seq"] != seq or d["payload"] != payload:
                print("FAIL %s -- App 端自解码与固件不一致" % name)
                fails += 1
                continue
            print("ok   两端一致 %s" % name)

    print("")
    if fails:
        print("%d 项失败" % fails)
        return 1
    print("全部通过：%d 个包在两端编解码完全一致" % len(cases))
    return 0


if __name__ == "__main__":
    sys.exit(main())
