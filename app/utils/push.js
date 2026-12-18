/* 把 App 变成真正的数据源：连接后立刻推时间+天气，之后每 15 分钟推一次
 *
 * 设备侧收到就更新；设备没连上时，它会自己走 Wi-Fi 兜底取同一份数据（Open-Meteo）。
 */
import { send, state } from './ble.js'
import { setWeather, setTime } from './protocol.js'
import { fetchWeather, timePayload } from './weather.js'

const PUSH_INTERVAL = 15 * 60 * 1000
let timer = null
let city = { lat: 39.9042, lon: 116.4074, name: '北京' }

/* 选城市（设置页调用） */
export function setCity(c) {
  city = c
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
  if (timer) return
  timer = setInterval(pushNow, PUSH_INTERVAL)
}

export function stopPush() {
  if (timer) {
    clearInterval(timer)
    timer = null
  }
}
