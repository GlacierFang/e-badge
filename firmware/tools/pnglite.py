#!/usr/bin/env python3
"""极简 PNG 编解码（纯 python + zlib，无第三方依赖）。

本机没有 ImageMagick / PIL / ffmpeg / SVG 渲染器，
素材管线又要处理 PNG，所以自己实现这一小段：
  - decode: 支持 color type 0/2/3/4/6，bit depth 8 或 16（16 降为 8），非隔行
  - encode: 只写 RGBA8（color type 6）

用不到的地方直接抛错，不猜。
"""
import struct
import zlib


def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def decode(path):
    """返回 (w, h, bytearray RGBA8)"""
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("%s 不是 PNG" % path)
    pos = 8
    idat = b""
    plte = None
    trns = None
    w = h = bitdepth = colortype = interlace = None
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        ctag = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctag == b"IHDR":
            w, h, bitdepth, colortype, comp, filt, interlace = struct.unpack(">IIBBBBB", body)
        elif ctag == b"PLTE":
            plte = body
        elif ctag == b"tRNS":
            trns = body
        elif ctag == b"IDAT":
            idat += body
        elif ctag == b"IEND":
            break
    if interlace:
        raise ValueError("%s 是隔行 PNG，本工具不支持" % path)
    if bitdepth not in (8, 16):
        raise ValueError("%s 位深 %d 不支持（只支持 8/16）" % (path, bitdepth))
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[colortype]
    raw = zlib.decompress(idat)
    bpp = channels * (bitdepth // 8)
    stride = w * bpp
    out = bytearray()
    prev = bytearray(stride)
    p = 0
    for _ in range(h):
        ft = raw[p]
        p += 1
        line = bytearray(raw[p:p + stride])
        p += stride
        if ft == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 0xFF
        elif ft == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 0xFF
        elif ft == 3:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif ft == 4:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                c = prev[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + _paeth(a, prev[i], c)) & 0xFF
        elif ft != 0:
            raise ValueError("未知过滤器 %d" % ft)
        out += line
        prev = line

    rgba = bytearray(w * h * 4)
    step = bitdepth // 8
    for y in range(h):
        base = y * stride
        for x in range(w):
            o = base + x * bpp
            if colortype == 6:
                r, g, b, a = out[o], out[o + 1], out[o + 2], out[o + 3]
            elif colortype == 2:
                r, g, b = out[o], out[o + 1], out[o + 2]
                a = trns[2] if (trns and len(trns) > 2) else 255
            elif colortype == 0:
                r = g = b = out[o]
                a = trns[0] if (trns and len(trns) > 0) else 255
            elif colortype == 4:
                r = g = b = out[o]
                a = out[o + 1]
            else:  # palette
                idx = out[o]
                r, g, b = plte[idx * 3], plte[idx * 3 + 1], plte[idx * 3 + 2]
                a = trns[idx] if (trns and idx < len(trns)) else 255
            if step == 2:
                r >>= 8
                g >>= 8
                b >>= 8
                a >>= 8
            d = (y * w + x) * 4
            rgba[d] = r
            rgba[d + 1] = g
            rgba[d + 2] = b
            rgba[d + 3] = a
    return w, h, rgba


def _chunk(tag, body):
    return (struct.pack(">I", len(body)) + tag + body +
            struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF))


def encode_rgba(path, w, h, rgba):
    """写 RGBA8 PNG"""
    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw += rgba[y * stride:(y + 1) * stride]
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) +
                _chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + _chunk(b"IEND", b""))
    return path
