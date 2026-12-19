/* 电子吧唧 —— BLE 连接封装（uni-app / Android）
 *
 * 服务与特征见 docs/02-BLE通信协议.md：
 *   Service  0000fe60-0000-1000-8000-00805f9b34fb
 *   Write    0000fe61-...   （WRITE）
 *   Notify   0000fe62-...   （NOTIFY）
 */
import { decode } from './protocol.js'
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
  authed: false,
  authResult: null,   // AUTH_RESULT 最后一次结果: 0 成功 / 1 码错 / 2 未认证
  status: {},          // 设备状态快照（0x09 STATE）
  enabledMask: 0,
  mtu: 23,
  notifyOk: false,
}

const listeners = []

/* 连接进度：把「当前卡在哪一步」报给界面，避免永远停在同一句话 */
let progressHandler = null
export function onProgress(fn) { progressHandler = fn }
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
      if (!res.connected) state.authed = false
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
    } else if (pkt.type === 0x08) {
      // AUTH_RESULT: 0 成功 / 1 码错 / 2 未认证
      state.authResult = pkt.payload[0]
      state.authed = (pkt.payload[0] === 0)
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

/* 按协商后的 MTU 给出单包负载上限（留 3 字节 ATT 头 + 7 字节协议头） */
export function maxChunkPayload() {
  const mtu = state.mtu && state.mtu > 23 ? state.mtu : 23
  const n = mtu - 3 - 7
  return n > 20 ? Math.min(n, 240) : 13
}

/* 在系统已绑定的蓝牙设备里找 E-Badge（配对走系统蓝牙，绑定了就不用扫描/按钮） */
export function findBondedDevice() {
  // #ifdef APP-PLUS
  try {
    const main = plus.android.runtimeMainActivity()
    const BluetoothAdapter = plus.android.importClass('android.bluetooth.BluetoothAdapter')
    const adapter = BluetoothAdapter.getDefaultAdapter()
    if (!adapter) return null
    plus.android.importClass(adapter)
    plus.android.importClass('android.bluetooth.BluetoothDevice')
    plus.android.importClass('java.util.Set')
    const set = adapter.getBondedDevices()
    if (!set) return null
    const it = set.iterator()
    plus.android.importClass(it)
    while (it.hasNext()) {
      const d = it.next()
      plus.android.importClass(d)
      const name = d.getName()
      const addr = d.getAddress()
      if (name && /E-?Badge/i.test(String(name))) return { deviceId: String(addr), name: String(name) }
    }
  } catch (e) { /* 权限没给/API 不可用：返回 null */ }
  // #endif
  return null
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

/* 记住上一次配对成功的设备与配对码（本机存储，仅本 App 可见） */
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

/* 直接重连上次配对的设备（不扫描）—— 成功后调用方再自动发配对码 */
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
function androidBondDevice(deviceId) {
  // #ifdef APP-PLUS
  try {
    const BluetoothAdapter = plus.android.importClass('android.bluetooth.BluetoothAdapter')
    const adapter = BluetoothAdapter.getDefaultAdapter()
    if (!adapter) return null
    plus.android.importClass(adapter)
    const d = adapter.getRemoteDevice(deviceId)
    if (d) {
      plus.android.importClass('android.bluetooth.BluetoothDevice')
      plus.android.importClass(d)
    }
    return d
  } catch (e) { return null }
  // #endif
  return null
}

export function bondState(deviceId) {
  const d = androidBondDevice(deviceId)
  if (!d) return -1
  try { return d.getBondState() } catch (e) { return -1 }
}

export function createBond(deviceId) {
  const d = androidBondDevice(deviceId)
  if (!d) return false
  try {
    if (d.getBondState() === 12) return true   /* BOND_BONDED */
    return !!d.createBond()
  } catch (e) { return false }
}

export function waitBond(deviceId, timeoutMs = 30000) {
  return new Promise(resolve => {
    const t0 = Date.now()
    const tick = () => {
      if (bondState(deviceId) === 12) return resolve(true)
      if (Date.now() - t0 > timeoutMs) return resolve(false)
      setTimeout(tick, 500)
    }
    tick()
  })
}

/* 连接 + 系统配对：App 发起绑定 -> 用户输入屏上 6 位码 -> 绑定完成 -> 建 GATT 连接 */
export async function connectAndBond(deviceId, name) {
  const pr = await requestPermissions(blePermissions())
  if (!pr.granted.length && (pr.deniedPresent.length || pr.deniedAlways.length)) {
    throw new Error(pr.deniedAlways.length
      ? '蓝牙权限被永久拒绝：到 系统设置→应用→小徽章→权限 打开「附近设备」'
      : '需要「附近设备」权限才能连接设备')
  }
  await openAdapter()
  step('正在配对…');
  if (bondState(deviceId) !== 12) {
    /* Just Works：没有配对码，手机上会弹「配对请求」，用户点「配对/确定」才完成绑定 */
    if (!createBond(deviceId)) {
      throw new Error('无法触发系统配对（手机侧拒绝了绑定请求；当前绑定状态 ' + bondState(deviceId) + '）')
    }
    this._pairMsg = '等待你在手机上确认配对…'
    const ok = await waitBond(deviceId, 30000)
    if (!ok) {
      throw new Error('配对未完成：请在手机弹出的「配对请求」里点「配对/确定」，再回来点一次连接（当前绑定状态 ' + bondState(deviceId) + '）')
    }
  }
  return connectByDeviceId(deviceId, name)
}

