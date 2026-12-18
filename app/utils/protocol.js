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

  SET_TIME: 0x10,
  SET_WEATHER: 0x11,
  SET_TEXT: 0x12,
  SET_CARD: 0x13,
  SET_CARDS_MASK: 0x14,
  SET_WHEEL: 0x15,
  SET_IMG_META: 0x16,
  IMG_CHUNK: 0x17,
  SET_WIFI: 0x18,
  PING: 0x19,
  SET_LAMP: 0x1B,
  SET_IDLE: 0x1C,
  SET_KEY: 0x1D,
  DEL_PHOTO: 0x1E,
  SET_TIMER: 0x1F,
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
    const txt = new TextDecoder('utf-8').decode(payload)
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
  return encode(PKG.SET_WEATHER, new TextEncoder().encode(JSON.stringify(obj)))
}

export function setText(obj) {
  return encode(PKG.SET_TEXT, new TextEncoder().encode(JSON.stringify(obj)))
}

export function setCard(id) {
  return encode(PKG.SET_CARD, new Uint8Array([id]))
}

export function setCardsMask(mask, intervalSec) {
  const p = new Uint8Array(4)
  p[0] = mask & 0xff
  p[1] = (mask >> 8) & 0xff
  p.set(u16(intervalSec), 2)
  return encode(PKG.SET_CARDS_MASK, p)
}

export function setWheel(items) {
  return encode(PKG.SET_WHEEL, new TextEncoder().encode(JSON.stringify(items)))
}

export function setWifi(cfg) {
  return encode(PKG.SET_WIFI, new TextEncoder().encode(JSON.stringify(cfg)))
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
  return encode(PKG.AUTH, new TextEncoder().encode(JSON.stringify({ pin: String(pin) })))
}

/* 遥控器：指定当前选中的键（0 音量+ 1 音量- 2 下一曲 3 上一曲 4 相机） */
export function setKey(key) {
  return encode(PKG.SET_KEY, new Uint8Array([key & 0xff]))
}

/* 通知/歌词文本 */
export function setNotice(text) {
  return encode(PKG.SET_TEXT, new TextEncoder().encode(JSON.stringify({ text: String(text) })))
}

/* 倒计时：设定总秒数（设备上开始/暂停由按键控制） */
export function setTimer(totalSec) {
  return encode(PKG.SET_TIMER, new Uint8Array([
    (totalSec >> 8) & 0xff, totalSec & 0xff ]))
}

/* 删除设备上的某张图 */
export function delPhoto(name) {
  return encode(PKG.DEL_PHOTO, new TextEncoder().encode(JSON.stringify({ name: String(name) })))
}
