/* 把 App 变成真正的数据源：连接后立刻推时间+天气，之后每 15 分钟推一次
 *
 * 设备侧收到就更新；设备没连上时，它会自己走 Wi-Fi 兜底取同一份数据（Open-Meteo）。
 */
import { send, state, setDisconnectHandler } from './ble.js'
import { setWeather, setTime, setLamp, setIdle } from './protocol.js'
import { fetchWeather, timePayload } from './weather.js'

const PUSH_INTERVAL = 15 * 60 * 1000
let timer = null
let city = { lat: 39.9042, lon: 116.4074, name: '北京' }

const CITY_KEY = 'ebadge_city'
const LAMP_KEY = 'ebadge_lamp'

/* 读已保存的城市（App 启动时调用） */
export function getCity() {
  try {
    const c = uni.getStorageSync(CITY_KEY)
    if (c && c.lat) {
      city = c
      return c
    }
  } catch (e) { /* 没存过 */ }
  return city
}

/* 选城市（设置页调用） */
export function setCity(c) {
  city = c
  try {
    uni.setStorageSync(CITY_KEY, c)
  } catch (e) { /* 存不了也不影响本次 */ }
  pushNow()
}

/* 立刻推一轮 */
export function pushNow() {
  if (!state.connected) return
  try {
    send(setTime(timePayload().unix, timePayload().tz))
  } catch (e) { /* 忽略：下次再推 */ }
  fetchWeather(city.lat, city.lon)
    .then(w => {
      send(setWeather(w))
      state.lastWeather = w
    })
    .catch(() => { /* 设备自己会走 Wi-Fi 兜底 */ })
}

/* 开始周期推送（连接成功后调用） */
export function startPush() {
  pushNow()
  pushLampOnce()
  pushIdleOnce()
  if (timer) return
  timer = setInterval(pushNow, PUSH_INTERVAL)
}

/* 连上后把上次设好的氛围灯颜色/亮度推给设备（只推一次：
 * 周期里不推，免得把用户在设备端按键切的效果覆盖回去） */
function pushLampOnce() {
  if (!state.connected) return
  let saved = null
  try { saved = uni.getStorageSync(LAMP_KEY) } catch (e) { /* 没存过 */ }
  if (!saved) return
  const rgb = parseInt(String(saved.color || '#FFC24B').slice(1), 16)
  send(setLamp(saved.effect != null ? saved.effect : 1, rgb,
              saved.brightness != null ? saved.brightness : 80)).catch(() => {})
}

/* 连上后把本机存的「降亮 / 息屏」设置推给设备（默认 60 秒 / 长亮） */
function pushIdleOnce() {
  if (!state.connected) return
  let idle = 60
  let sleep = 0
  try {
    const iv = uni.getStorageSync('ebadge_idle')
    if (iv != null && iv !== '') idle = iv
    const sv = uni.getStorageSync('ebadge_sleep')
    if (sv != null && sv !== '') sleep = sv
  } catch (e) { /* 用默认 */ }
  send(setIdle(idle, sleep)).catch(() => {})
}

export function stopPush() {
  if (timer) {
    clearInterval(timer)
    timer = null
  }
}

/* 设备断开 -> 停掉周期推送（ble.js 反向注册，避免循环依赖） */
setDisconnectHandler(() => stopPush())
