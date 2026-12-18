/* 电子吧 —— BLE 连接封装（uni-app / Android）
 *
 * 服务与特征见 docs/02-BLE通信协议.md：
 *   Service  0000fe60-0000-1000-8000-00805f9b34fb
 *   Write    0000fe61-...   （WRITE）
 *   Notify   0000fe62-...   （NOTIFY）
 */
import { decode } from './protocol.js'

const SERVICE_UUID = '0000fe60-0000-1000-8000-00805f9b34fb'
const WRITE_UUID = '0000fe61-0000-1000-8000-00805f9b34fb'
const NOTIFY_UUID = '0000fe62-0000-1000-8000-00805f9b34fb'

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
  status: {},          // 设备状态快照（0x09 STATE）
  enabledMask: 0,
}

const listeners = []

export function onPacket(fn) {
  listeners.push(fn)
}

function emit(pkt) {
  listeners.forEach(fn => {
    try { fn(pkt) } catch (e) { console.error(e) }
  })
}

export function isAndroid() {
  // #ifdef APP-PLUS
  return true
  // #endif
  return false
}

export function scan(timeout = 8000) {
  return new Promise((resolve, reject) => {
    uni.startBluetoothDevicesDiscovery({
      allowDuplicatesKey: false,
      powerLevel: 'high',
      success: res => {
        const list = (res.devices || []).filter(d => /E-?Badge/i.test(d.name || ''))
        if (list.length) {
          uni.stopBluetoothDevicesDiscovery({})
          resolve(list)
        } else {
          uni.stopBluetoothDevicesDiscovery({})
          reject(new Error('没找到 E-Badge 设备'))
        }
      },
      fail: err => reject(err),
    })
    setTimeout(() => {
      uni.stopBluetoothDevicesDiscovery({})
      reject(new Error('扫描超时'))
    }, timeout)
  })
}

export function connect(deviceId) {
  return new Promise((resolve, reject) => {
    state.deviceId = deviceId
    uni.createBLEConnection({
      deviceId,
      timeout: 10000,
      success: () => {
        state.connected = true
        uni.getBLEDeviceServices({
          deviceId,
          success: res => {
            const svc = (res.services || []).find(s => s.uuid.toUpperCase() === SERVICE_UUID)
            if (!svc) return reject(new Error('设备上没有 e-badge 服务'))
            state.writeServiceId = svc.uuid
            state.notifyServiceId = svc.uuid
            uni.getBLEDeviceCharacteristics({
              deviceId,
              serviceId: svc.uuid,
              success: cr => {
                const chars = cr.characteristics || []
                const w = chars.find(c => c.uuid.toUpperCase() === WRITE_UUID)
                const n = chars.find(c => c.uuid.toUpperCase() === NOTIFY_UUID)
                if (!w || !n) return reject(new Error('特征不完整'))
                state.writeCharId = w.uuid
                state.notifyCharId = n.uuid
                uni.notifyBLEDeviceCharacteristics({
                  deviceId,
                  serviceId: svc.uuid,
                  characteristicId: n.uuid,
                  state: true,
                  success: () => resolve(state),
                })
              },
              fail: e => reject(e),
            })
          },
          fail: e => reject(e),
        })
      },
      fail: e => reject(e),
    })
  })
}

export function onNotify() {
  uni.onBLECharacteristicValueChange(res => {
    const pkt = decode(res.value)
    if (!pkt) return
    if (pkt.type === 0x03) {
      state.battery = pkt.payload[0]
      state.freeKb = pkt.payload[1] | (pkt.payload[2] << 8)
    } else if (pkt.type === 0x09 && pkt.json) {
      // 设备状态快照：当前卡 / 木鱼功德 / 倒计时 / 灯效 / 图库张数
      state.status = pkt.json
    } else if (pkt.type === 0x08) {
      // AUTH_RESULT: 0 成功 / 1 码错 / 2 未认证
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

export function send(buffer) {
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

/* 分包发送：data 太大时自动切片（单包 <= 180 字节） */
export async function sendChunked(makeChunk, total) {
  let sent = 0
  while (sent < total) {
    const chunk = makeChunk(sent)
    await send(chunk)
    sent += chunk.length - 7
    await new Promise(r => setTimeout(r, 20))
  }
}

export function disconnect() {
  if (!state.deviceId) return
  uni.closeBLEConnection({ deviceId: state.deviceId, fail: () => {} })
  state.connected = false
}
