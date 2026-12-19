/* 电子吧唧 —— BLE 协议编解码（与 docs/02-BLE通信协议.md 对齐）
 *
 * 包格式：
 *   [0]      类型码 u8
 *   [1..2]   负载长度 u16 LE
 *   [3..4]   序号 u16 LE
 *   [5..6]   负载 CRC16 (CCITT) LE
 *   [7..]    负载
 */

export const PKG = {
  HELLO: 0x01,
  STATUS: 0x02,
  HEARTBEAT: 0x03,
  IMG_PROGRESS: 0x04,
  BUTTON: 0x05,
  NET_STATUS: 0x06,
  WIFI_CRED: 0x07,
  STATE: 0x09,
  PHOTO_LIST: 0x20,

  SET_TIME: 0x10,
  SET_WEATHER: 0x11,
  SET_TEXT: 0x12,
  SET_CARD: 0x13,
  SET_CARDS_MASK: 0x14,
  SET_IMG_META: 0x16,
  IMG_CHUNK: 0x17,
  SET_WIFI: 0x18,
  PING: 0x19,
  SET_LAMP: 0x1B,
  SET_IDLE: 0x1C,
  DEL_PHOTO: 0x1E,
  AUTH: 0x1A,
  AUTH_RESULT: 0x08,
}

/* CRC16-CCITT */
function crc16(bytes) {
  let crc = 0xffff
  for (let i = 0; i < bytes.length; i++) {
    crc ^= (bytes[i] << 8) & 0xffff
    for (let b = 0; b < 8; b++) {
      crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) & 0xffff : (crc << 1) & 0xffff
    }
  }
  return crc & 0xffff
}

function u16(v) {
  return [v & 0xff, (v >> 8) & 0xff]
}


/* UTF-8 编码/解码（纯 JS，不依赖 TextEncoder / TextDecoder —— 部分 uni-app 运行环境没有） */
export function utf8Encode(str) {
  const s = String(str)
  const out = []
  for (let i = 0; i < s.length; i++) {
    let cp = s.charCodeAt(i)
    if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.length) {
      const lo = s.charCodeAt(i + 1)
      if (lo >= 0xDC00 && lo <= 0xDFFF) {
        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00)
        i++
      }
    }
    if (cp < 0x80) out.push(cp)
    else if (cp < 0x800) out.push(0xC0 | (cp >> 6), 0x80 | (cp & 0x3F))
    else if (cp < 0x10000) out.push(0xE0 | (cp >> 12), 0x80 | ((cp >> 6) & 0x3F), 0x80 | (cp & 0x3F))
    else out.push(0xF0 | (cp >> 18), 0x80 | ((cp >> 12) & 0x3F), 0x80 | ((cp >> 6) & 0x3F), 0x80 | (cp & 0x3F))
  }
  return new Uint8Array(out)
}

export function utf8Decode(bytes) {
  const b = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes)
  let s = ''
  let i = 0
  while (i < b.length) {
    const c = b[i++]
    let cp
    if (c < 0x80) cp = c
    else if (c < 0xE0) cp = ((c & 0x1F) << 6) | (b[i++] & 0x3F)
    else if (c < 0xF0) cp = ((c & 0x0F) << 12) | ((b[i++] & 0x3F) << 6) | (b[i++] & 0x3F)
    else cp = ((c & 0x07) << 18) | ((b[i++] & 0x3F) << 12) | ((b[i++] & 0x3F) << 6) | (b[i++] & 0x3F)
    if (cp > 0xFFFF) {
      cp -= 0x10000
      s += String.fromCharCode(0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF))
    } else {
      s += String.fromCharCode(cp)
    }
  }
  return s
}

/* 组包：payload 为 Uint8Array / ArrayBuffer */
export function encode(type, payload, seq = 0) {
  const data = payload instanceof ArrayBuffer
    ? new Uint8Array(payload)
    : (payload instanceof Uint8Array ? payload : new Uint8Array(payload))
  const out = new Uint8Array(7 + data.length)
  out[0] = type
  out.set(u16(data.length), 1)
  out.set(u16(seq), 3)
  out.set(u16(crc16(data)), 5)
  out.set(data, 7)
  return out.buffer
}

/* 解析设备回包 */
export function decode(buf) {
  const b = new Uint8Array(buf)
  if (b.length < 7) return null
  const len = b[1] | (b[2] << 8)
  const payload = b.slice(7, 7 + len)
  const crc = b[5] | (b[6] << 8)
  if (crc16(payload) !== crc) {
    console.warn('包校验失败，丢弃', b[0], len)
    return null
  }
  let json = null
  try {
    const txt = utf8Decode(payload)
    if (txt.startsWith('{')) json = JSON.parse(txt)
  } catch (e) {
    /* 非 JSON 负载（HEARTBEAT 等）*/
  }
  return { type: b[0], seq: (b[3] | (b[4] << 8)), payload, json }
}

/* ---- 常用负载构造 ---- */

export function setTime(unixSec, tzOffsetMin) {
  const p = new Uint8Array(6)
  p[0] = unixSec & 0xff
  p[1] = (unixSec >> 8) & 0xff
  p[2] = (unixSec >> 16) & 0xff
  p[3] = (unixSec >> 24) & 0xff
  p.set(u16(tzOffsetMin), 4)
  return encode(PKG.SET_TIME, p)
}

export function setWeather(obj) {
  return encode(PKG.SET_WEATHER, utf8Encode(JSON.stringify(obj)))
}

export function setText(obj) {
  return encode(PKG.SET_TEXT, utf8Encode(JSON.stringify(obj)))
}

/* 图库切换间隔（秒）。卡片掩码已废弃：payload[0..1] 固定占位，固件只读 [2..3] */
export function setGalleryInterval(intervalSec) {
  const p = new Uint8Array(4)
  p[0] = 0xFF
  p[1] = 0x07
  p.set(u16(intervalSec), 2)
  return encode(PKG.SET_CARDS_MASK, p)
}

export function setWifi(cfg) {
  return encode(PKG.SET_WIFI, utf8Encode(JSON.stringify(cfg)))
}

export function ping() {
  return encode(PKG.PING, new Uint8Array(0))
}

/* 氛围灯：效果 + 颜色 + 亮度 */
export function setLamp(effect, rgb, brightness) {
  const p = new Uint8Array(5)
  p[0] = effect & 0xff
  p[1] = (rgb >> 16) & 0xff
  p[2] = (rgb >> 8) & 0xff
  p[3] = rgb & 0xff
  p[4] = brightness & 0xff
  return encode(PKG.SET_LAMP, p)
}

/* 空闲降亮时间（秒，0 = 永不） */
export function setIdle(sec) {
  const p = new Uint8Array(2)
  p[0] = sec & 0xff
  p[1] = (sec >> 8) & 0xff
  return encode(PKG.SET_IDLE, p)
}

/* 配对：把设备屏上的 6 位码发给设备 */
export function auth(pin) {
  /* 6 位数字裸 ASCII：payload 只有 6 字节（整包 13 字节 <= MTU 23 的 20 字节写上限），
   * 不依赖 JSON / MTU 协商 */
  const d = String(pin).replace(/[^0-9]/g, '').slice(0, 6)
  return encode(PKG.AUTH, utf8Encode(d))
}

/* 通知/歌词文本 */
export function setNotice(text) {
  return encode(PKG.SET_TEXT, utf8Encode(JSON.stringify({ text: String(text) })))
}

/* 删除设备上的某张图 */
export function delPhoto(name) {
  return encode(PKG.DEL_PHOTO, utf8Encode(JSON.stringify({ name: String(name) })))
}


/* 请求图库名单（分页）：payload[0] = 页号，每页 12 个 */
export function photoList(page) {
  return encode(PKG.PHOTO_LIST, new Uint8Array([page & 0xff]))
}
