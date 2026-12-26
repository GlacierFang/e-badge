/* 电子吧唧 —— BLE 连接封装（uni-app / Android）
 *
 * 服务与特征见 docs/02-BLE通信协议.md：
 *   Service  0000fe60-0000-1000-8000-00805f9b34fb
 *   Write    0000fe61-...   （WRITE）
 *   Notify   0000fe62-...   （NOTIFY）
 */
import { decode, encode, PKG } from './protocol.js'
import { requestPermissions, blePermissions } from './android-perm.js'

/* 设备回包的 UUID 大小写不定，统一按大写比较 */
const SERVICE_UUID = '0000FE60-0000-1000-8000-00805F9B34FB'
const WRITE_UUID = '0000FE61-0000-1000-8000-00805F9B34FB'
const NOTIFY_UUID = '0000FE62-0000-1000-8000-00805F9B34FB'

const up = u => String(u || '').toUpperCase()

export const state = {
  deviceId: null,
  writeServiceId: null,
  writeCharId: null,
  notifyServiceId: null,
  notifyCharId: null,
  connected: false,
  deviceName: '',
  battery: -1,
  freeKb: 0,
  currentCard: -1,
  supportedMask: 0,
  status: {},          // 设备状态快照（0x09 STATE）
  enabledMask: 0,
  mtu: 23,
  notifyOk: false,
  imgProgress: null,   // 最近一次图片传输回执（0x04）
}

const listeners = []

/* 连接进度：把「当前卡在哪一步」报给界面，避免永远停在同一句话 */
let progressHandler = null
export function onProgress(fn) { progressHandler = fn }

/* 断线回调（由 push.js 注册 —— ble.js 不能反向 import push.js，会循环依赖） */
let onDisconnect = null
export function setDisconnectHandler(fn) { onDisconnect = fn }
function step(msg) { if (progressHandler) { try { progressHandler(msg) } catch (e) { /* ignore */ } } }

function withTimeout(promise, ms, label) {
  return Promise.race([
    promise,
    new Promise((_, rej) => setTimeout(() => rej(new Error(label + '超时（' + ms + 'ms）')), ms)),
  ])
}

export function onPacket(fn) {
  listeners.push(fn)
}

export function offPacket(fn) {
  const i = listeners.indexOf(fn)
  if (i >= 0) listeners.splice(i, 1)
}

function emit(pkt) {
  listeners.slice().forEach(fn => {
    try { fn(pkt) } catch (e) { console.error(e) }
  })
}

const wait = ms => new Promise(r => setTimeout(r, ms))

export function openAdapter() {
  return new Promise((resolve, reject) => {
    uni.openBluetoothAdapter({
      success: () => resolve(true),
      fail: e => reject(new Error('蓝牙不可用：' + ((e && e.errMsg) || ''))),
    })
  })
}

/* 扫描：必须用 onBluetoothDeviceFound 收设备；startBluetoothDevicesDiscovery 的 success 不返回列表 */
export function scan(timeout = 8000) {
  return new Promise(async (resolve, reject) => {
    try {
      /* Android 运行时权限：只对没授予的弹系统弹窗（Android 12+ = 附近设备） */
      const pr = await requestPermissions(blePermissions())
      if (!pr.granted.length && (pr.deniedPresent.length || pr.deniedAlways.length)) {
        if (pr.deniedAlways.length) {
          return reject(new Error('蓝牙权限被永久拒绝：到 系统设置→应用→小徽章→权限 打开「附近设备」'))
        }
        return reject(new Error('需要「附近设备」权限才能扫描设备'))
      }
      await openAdapter()
    } catch (e) {
      return reject(e)
    }
    const found = []
    let done = false
    const finish = err => {
      if (done) return
      done = true
      uni.stopBluetoothDevicesDiscovery({ fail: () => {} })
      if (typeof uni.offBluetoothDeviceFound === 'function') uni.offBluetoothDeviceFound()
      if (err) reject(err)
      else resolve(found.slice())
    }
    uni.onBluetoothDeviceFound(res => {
      const list = (res && res.devices) || []
      list.forEach(d => {
        const nm = d.name || d.localName || ''
        if (!/E-?Badge/i.test(nm)) return
        if (!found.some(x => x.deviceId === d.deviceId)) {
          found.push({ deviceId: d.deviceId, name: nm, RSSI: d.RSSI })
        }
      })
      if (found.length) finish()
    })
    uni.startBluetoothDevicesDiscovery({
      allowDuplicatesKey: false,
      powerLevel: 'high',
      fail: e => finish(new Error((e && e.errMsg) || '扫描失败')),
    })
    setTimeout(() => {
      finish(found.length ? null : new Error('没找到 E-Badge 设备'))
    }, timeout)
  })
}

/* 连上之后：协商 MTU（Android 主动请求；默认 23 只能写 20 字节）→ 发现服务/特征 → 订阅通知 */
/* 连上之后：协商 MTU -> 找服务（找不到就用已知 UUID 兜底）-> 订阅通知。
 * 每步都有超时，任何一步不通都会 reject 并说明卡在哪，不再无限等待。 */
async function afterConnect(deviceId, resolve, reject) {
  try {
    await wait(300);
    step('正在发现服务…');
    let svc = null;
    try {
      for (let i = 0; i < 3; i++) {
        const res = await withTimeout(new Promise((rs, rj) => {
          uni.getBLEDeviceServices({ deviceId, success: rs, fail: rj })
        }), 5000, '服务发现');
        const hit = (res.services || []).find(s => up(s.uuid) === SERVICE_UUID);
        if (hit) { svc = hit; break; }
        await wait(400);
      }
    } catch (e) { svc = null; }

    if (svc) {
      state.writeServiceId = svc.uuid;
      state.notifyServiceId = svc.uuid;
      try {
        const cr = await withTimeout(new Promise((rs, rj) => {
          uni.getBLEDeviceCharacteristics({ deviceId, serviceId: svc.uuid, success: rs, fail: rj })
        }), 5000, '特征发现');
        const chars = cr.characteristics || [];
        const w = chars.find(c => up(c.uuid) === WRITE_UUID);
        const n = chars.find(c => up(c.uuid) === NOTIFY_UUID);
        if (w) state.writeCharId = w.uuid;
        if (n) state.notifyCharId = n.uuid;
      } catch (e) { /* 用固定 UUID 兜底 */ }
    } else {
      /* 兜底：不依赖服务发现，直接用我们已知的 UUID */
      state.writeServiceId = SERVICE_UUID;
      state.notifyServiceId = SERVICE_UUID;
    }
    if (!state.writeCharId) state.writeCharId = WRITE_UUID;
    if (!state.notifyCharId) state.notifyCharId = NOTIFY_UUID;

    /* 订阅通知：不同基础库 API 名不一样，运行时探测；订阅失败不阻断连接（写数据不依赖通知） */
    step('正在订阅通知…');
    state.notifyOk = false;
    /* App 端(app-plus)社区实测可用的是 notifyBLECharacteristicValueChange；
     notifyBLECharacteristicValue 是小程序端的同名（App 端运行库里没有，会报 not a function） */
    const NOTIFY_APIS = ['notifyBLECharacteristicValueChange', 'notifyBLECharacteristicValue', 'setBLENotify'];
    const fnName = NOTIFY_APIS.find(n => typeof uni[n] === 'function');
    if (fnName) {
      try {
        await withTimeout(new Promise((rs, rj) => {
          uni[fnName]({
            deviceId,
            serviceId: state.notifyServiceId,
            characteristicId: state.notifyCharId,
            state: true,
            success: rs,
            fail: rj,
          })
        }), 5000, '订阅通知');
        state.notifyOk = true;
        /* 订阅成功后立刻写一次（预热写通道）。
         * 官方文档原文：「在调用 notifyBLECharacteristicValueChange 成功后立即调用
         * writeBLECharacteristicValue 接口，**在部分机型上会发生 10008 系统错误**」。
         * 我们的传图分片用 sendOnce（不能重试，写两遍 CRC 就废了），
         * 所以这第一次「订阅后的第一写」必须由一个可重试的包来扛：
         * 这里发一个 PING（幂等、能重试），把机型的问题挡在这里，
         * 别让它砸在传图的第一片上。 */
        /* 安卓 App 端在 notify 订阅后**立刻写**容易报 10007（property not support）
         * 或 10008 system error —— 系统缓存的特征属性还没刷新（uni 文档与社区都踩过）。
         * 先等 300ms 再预热写；失败隔 300ms 再试一次，仍失败也不致命（正式写有 send() 重试）。 */
        await wait(300)
        let warm = false
        for (let i = 0; i < 2 && !warm; i++) {
          try {
            await writeOnce(encode(PKG.PING, new Uint8Array(0)))
            warm = true
          } catch (e) {
            console.warn('[ebadge] 写通道预热失败（不致命）：' + ((e && (e.errMsg || e.message)) || e))
            if (i === 0) await wait(300)
          }
        }
        if (warm) console.log('[ebadge] 写通道预热完成')
      } catch (e) {
        console.warn('[ebadge] 订阅通知失败：' + ((e && (e.errMsg || e.message)) || e));
      }
    } else {
      console.warn('[ebadge] 当前运行库没有可用的通知订阅 API：' + NOTIFY_APIS.join('/'));
    }

    try {
      const names = ['createBLEConnection', 'closeBLEConnection', 'setBLEMTU', 'getBLEDeviceServices',
        'getBLEDeviceCharacteristics', 'notifyBLECharacteristicValueChange',
        'notifyBLECharacteristicValue', 'writeBLECharacteristicValue',
        'readBLECharacteristicValue', 'getBLEDeviceRSSI', 'onBLECharacteristicValueChange']
      const have = names.filter(n => typeof uni[n] === 'function')
      console.log('[ebadge] 运行库可用 BLE API：' + have.join(', '))
    } catch (e) { /* ignore */ }

    step(state.notifyOk ? '已连接' : '已连接（通知未开启）');
    resolve(state);
  } catch (e) {
    reject(e instanceof Error ? e : new Error((e && (e.errMsg || e.message)) || '连接失败'));
  }
}

export function connect(deviceId) {
  return new Promise((resolve, reject) => {
    state.deviceId = deviceId
    uni.createBLEConnection({
      deviceId,
      timeout: 10000,
      success: () => {
        state.connected = true
        // #ifdef APP-PLUS
        if (typeof uni.setBLEMTU === 'function') {
          uni.setBLEMTU({
            deviceId,
            mtu: 512,
            success: r => { state.mtu = (r && r.mtu) || 512 },
            complete: () => afterConnect(deviceId, resolve, reject),
          })
        } else {
          afterConnect(deviceId, resolve, reject)
        }
        // #endif
        // #ifndef APP-PLUS
        afterConnect(deviceId, resolve, reject)
        // #endif
      },
      fail: e => reject(e),
    })
  })
}

export function onNotify() {
  /* 连接断了（设备关机/走远）：同步状态，首页 onShow 会自动重连 */
  uni.onBLEConnectionStateChange(res => {
    if (res.deviceId === state.deviceId) {
      state.connected = !!res.connected
      if (!res.connected) {
        state.imgProgress = null
        /* 断线了：停掉周期推送，别每 15 分钟去撞一堵墙 */
        if (onDisconnect) { try { onDisconnect() } catch (e) { /* ignore */ } }
      }
    }
  })
  uni.onBLECharacteristicValueChange(res => {
    const pkt = decode(res.value)
    if (!pkt) return
    if (pkt.type === 0x03) {
      state.battery = pkt.payload[0]
      state.freeKb = pkt.payload[1] | (pkt.payload[2] << 8)
    } else if (pkt.type === 0x09 && pkt.json) {
      // 设备状态快照：当前卡 / 木鱼功德 / 倒计时 / 灯效 / 图库张数 / 图片名
      state.status = pkt.json
    } else if (pkt.type === 0x04) {
      // 图片传输进度回执：payload[0]=状态(0 收集中/1 完成/2 失败)
      // payload[1..3]=已收字节数 LE(24 位)
      state.imgProgress = {
        status: pkt.payload[0],
        written: (pkt.payload[1] | (pkt.payload[2] << 8) | (pkt.payload[3] << 16)),
      }
    } else if (pkt.type === 0x01 && pkt.json) {
      state.currentCard = pkt.json.card
      state.deviceName = pkt.json.name || state.deviceName
      state.supportedMask = pkt.json.supportedMask || 0
      state.enabledMask = pkt.json.enabledMask || 0
    }
    emit(pkt)
  })
}

function writeOnce(buffer) {
  return new Promise((resolve, reject) => {
    if (!state.connected) return reject(new Error('未连接'))
    uni.writeBLECharacteristicValue({
      deviceId: state.deviceId,
      serviceId: state.writeServiceId,
      characteristicId: state.writeCharId,
      value: buffer,
      /* 显式用 write（要 ATT 应答），不要用平台默认。
       * 官方文档原文：「iOS 优先 write，安卓优先 writeNoResponse」——
       * 不写这个参数时安卓走 writeNoResponse，手机**不等设备应答就当写成功**，
       * 连发分片时设备收包缓冲一满就丢片 -> 图传 CRC 不过 -> 「传输未通过」。
       * 走 write 就是真流控：上一片没被设备确认，下一片不���发。
       * 固件的写特征同时支持 WRITE 和 WRITE_NO_RSP，两种都收。 */
      writeType: 'write',
      success: resolve,
      fail: reject,
    })
  })
}

/* 写一个包：写特征要求加密，刚连上时可能还没加密完 -> 失败就等一会儿重试，最多 3 次 */
export async function send(buffer) {
  let lastErr = null
  for (let i = 0; i < 3; i++) {
    try { return await writeOnce(buffer) } catch (e) {
      lastErr = e
      if (!state.connected) break
      await wait(400)
    }
  }
  throw lastErr || new Error('发送失败')
}

/* 只写一次、**不重试**。
 *
 * 通用 send() 失败会重发同一个 buffer，这对「幂等」的包（对时、天气、灯效）没问题，
 * 但**传图分片绝对不能重试**：固件端 photo_write 是追加写，
 * 同一片写两遍会让已收字节数超前，最后 CRC 校验不过 -> 整张图作废。
 * 写失败就当这丢了，中断本次传输。 */
export function sendOnce(buffer) {
  return writeOnce(buffer)
}

/* 按协商后的 MTU 给出单包负载上限（留 3 字节 ATT 头 + 7 字节协议头） */
export function maxChunkPayload() {
  const mtu = state.mtu && state.mtu > 23 ? state.mtu : 23
  const n = mtu - 3 - 7
  return n > 20 ? Math.min(n, 480) : 13
}

/* 用已知 deviceId 直连（跳过扫描） */
export function connectByDeviceId(deviceId, name) {
  return new Promise(async (resolve, reject) => {
    try {
      const pr = await requestPermissions(blePermissions())
      if (!pr.granted.length && (pr.deniedPresent.length || pr.deniedAlways.length)) {
        return reject(new Error(pr.deniedAlways.length
          ? '蓝牙权限被永久拒绝：到 系统设置→应用→小徽章→权限 打开「附近设备」'
          : '需要「附近设备」权限才能连接设备'))
      }
      await openAdapter()
    } catch (e) { return reject(e) }
    state.deviceId = deviceId
    state.deviceName = name || 'E-Badge'
    uni.createBLEConnection({
      deviceId,
      timeout: 8000,
      success: () => {
        state.connected = true
        // #ifdef APP-PLUS
        if (typeof uni.setBLEMTU === 'function') {
          uni.setBLEMTU({
            deviceId,
            mtu: 512,
            success: r => { state.mtu = (r && r.mtu) || 512 },
            complete: () => afterConnect(deviceId, resolve, reject),
          })
        } else {
          afterConnect(deviceId, resolve, reject)
        }
        // #endif
        // #ifndef APP-PLUS
        afterConnect(deviceId, resolve, reject)
        // #endif
      },
      fail: e => { state.connected = false; reject(e) },
    })
  })
}

/* 记住上一次连接过的设备（本机存储，仅本 App 可见） */
const PAIR_KEY = 'ebadge_pair'
export function savedPair() {
  try { return uni.getStorageSync(PAIR_KEY) || null } catch (e) { return null }
}
export function savePair(info) {
  try { uni.setStorageSync(PAIR_KEY, info) } catch (e) { /* 存不了就算了 */ }
}
export function clearPair() {
  try { uni.removeStorageSync(PAIR_KEY) } catch (e) { /* ignore */ }
}

/* 直接重连上次连过的设备（不扫描） */
export function connectSaved() {
  const p = savedPair()
  if (!p || !p.deviceId) return Promise.reject(new Error('没有保存的配对'))
  return new Promise(async (resolve, reject) => {
    try {
      const pr = await requestPermissions(blePermissions())
      if (!pr.granted.length && (pr.deniedPresent.length || pr.deniedAlways.length)) {
        return reject(new Error(pr.deniedAlways.length
          ? '蓝牙权限被永久拒绝：到 系统设置→应用→小徽章→权限 打开「附近设备」'
          : '需要「附近设备」权限才能重连设备'))
      }
      await openAdapter()
    } catch (e) {
      return reject(e)
    }
    state.deviceId = p.deviceId
    state.deviceName = p.name || 'E-Badge'
    uni.createBLEConnection({
      deviceId: p.deviceId,
      timeout: 8000,
      success: () => {
        state.connected = true
        // #ifdef APP-PLUS
        if (typeof uni.setBLEMTU === 'function') {
          uni.setBLEMTU({
            deviceId: p.deviceId,
            mtu: 512,
            success: r => { state.mtu = (r && r.mtu) || 512 },
            complete: () => afterConnect(p.deviceId, resolve, reject),
          })
        } else {
          afterConnect(p.deviceId, resolve, reject)
        }
        // #endif
        // #ifndef APP-PLUS
        afterConnect(p.deviceId, resolve, reject)
        // #endif
      },
      fail: e => { state.connected = false; reject(e) },
    })
  })
}

export function disconnect() {
  if (!state.deviceId) return
  uni.closeBLEConnection({ deviceId: state.deviceId, fail: () => {} })
  state.connected = false
}
/* ---------- 由 App 发起系统配对 ----------
 * 安卓「系统设置里点配对」不会连我们的设备（实测华为完全不发连接请求），
 * 所以改由 App 调 BluetoothDevice.createBond()：系统弹出 6 位配对码输入框，
 * 用户输入设备屏上显示的码，绑定完成后再建 GATT 连接。
 */
/* 连接 + 系统配对：App 发起绑定 -> 用户输入屏上 6 位码 -> 绑定完成 -> 建 GATT 连接 */

