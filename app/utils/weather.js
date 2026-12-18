/* 天气与对时数据源（App 端）
 *
 * 城市搜索: geocoding-api.open-meteo.com/v1/search
 * 实时天气: api.open-meteo.com/v1/forecast
 * 两者都免费免 Key；设备侧在"没有蓝牙"时才自己连 Wi-Fi 取同一份数据。
 */

const GEOCODE = 'https://geocoding-api.open-meteo.com/v1/search'
const FORECAST = 'https://api.open-meteo.com/v1/forecast'

export function searchCity(name) {
  return new Promise((resolve, reject) => {
    uni.request({
      url: GEOCODE + '?name=' + encodeURIComponent(name) + '&count=10&language=zh&format=json',
      success: res => {
        const list = (res.data && res.data.results) || []
        resolve(list.map(c => ({
          name: c.name,
          admin: c.admin1 || '',
          country: c.country || '',
          lat: Math.round(c.latitude * 10000) / 10000,
          lon: Math.round(c.longitude * 10000) / 10000,
        })))
      },
      fail: reject,
    })
  })
}

/* 取实时天气 + 日出日落 + 月相 */
export function fetchWeather(lat, lon) {
  return new Promise((resolve, reject) => {
    const url = FORECAST +
      '?latitude=' + lat + '&longitude=' + lon +
      '&current=temperature_2m,apparent_temperature,relative_humidity_2m,precipitation,weather_code,is_day' +
      '&daily=sunrise,sunset,moon_phase' +
      '&timezone=Asia%2FShanghai&forecast_days=1'
    uni.request({
      url,
      success: res => {
        if (!res.data || !res.data.current) return reject(new Error('天气数据为空'))
        const cur = res.data.current
        const daily = res.data.daily || {}
        resolve({
          temp: Math.round(cur.temperature_2m),
          feels: Math.round(cur.apparent_temperature),
          humidity: cur.relative_humidity_2m,
          code: cur.weather_code,
          isDay: cur.is_day,
          sunrise: (daily.sunrise && daily.sunrise[0] || '').slice(11, 16),
          sunset: (daily.sunset && daily.sunset[0] || '').slice(11, 16),
          moon: Math.round((daily.moon_phase && daily.moon_phase[0] || 0) * 100),
          ts: Math.floor(Date.now() / 1000),
        })
      },
      fail: reject,
    })
  })
}

/* 设备对时用：本地 unix 秒 + 时区偏移分钟 */
export function timePayload() {
  const now = new Date()
  return {
    unix: Math.floor(now.getTime() / 1000),
    tz: -now.getTimezoneOffset(),
  }
}
