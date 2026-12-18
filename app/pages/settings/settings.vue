<template>
  <view class="page">
    <view class="card">
      <view class="row between">
        <text>设备名</text>
        <text class="muted">{{ deviceName || 'E-Badge' }}</text>
      </view>
      <view class="row between">
        <text>固件版本</text>
        <text class="muted">{{ fw || '未知' }}</text>
      </view>
      <view class="row between">
        <text>协议版本</text>
        <text class="muted">v0.1</text>
      </view>
    </view>

    <view class="card">
      <view class="row between">
        <text>所在城市</text>
        <text class="accent">{{ city.name || '未设置' }}</text>
      </view>
      <view class="row" style="margin-top:10px">
        <input v-model="cityQuery" placeholder="输入城市名，如 杭州" class="inp" style="flex:1;margin:0" />
        <view class="chip" @click="doSearch">搜索</view>
      </view>
      <view v-if="cityResults.length" class="citylist">
        <view v-for="(c, i) in cityResults" :key="i" class="row between item" @click="pickCity(c)">
          <text>{{ c.name }}</text>
          <text class="muted">{{ c.admin }} {{ c.country }}</text>
        </view>
      </view>
      <text class="muted">城市决定天气的经纬度；设备没连手机时也会用这个位置自己去取天气。</text>
    </view>

    <view class="card">
      <view class="row between">
        <text>空闲降亮</text>
        <view class="row">
          <text v-for="o in idles" :key="o.v" class="chip" :class="{ on: idle === o.v }"
                @click="pickIdle(o.v)">{{ o.name }}</text>
        </view>
      </view>
      <text class="muted">无操作超过这个时间，屏幕切到暗色待机（时钟仍在走）。长按按键是彻底熄屏。</text>
    </view>

    <view class="card">
      <text>Wi-Fi 配网（手机不在时由设备自己取天气与对时）</text>
      <input v-model="ssid" placeholder="SSID" class="inp" />
      <input v-model="pwd" placeholder="密码" password class="inp" />
      <view class="btn" @click="saveWifi">保存并下发</view>
    </view>

    <view class="card">
      <view class="row between">
        <text>协议日志</text>
        <text class="accent" @click="showLog = !showLog">{{ showLog ? '隐藏' : '显示' }}</text>
      </view>
      <scroll-view v-if="showLog" scroll-y style="height:220px">
        <text v-for="(l, i) in logs" :key="i" class="log">{{ l }}</text>
      </scroll-view>
    </view>

    <view class="card muted">
      <text>小徽章 · 电子吧唧 E-Badge 遥控端</text>
    </view>
  </view>
</template>

<script>
import { send, onPacket } from '../../utils/ble.js'
import { setWifi, setIdle } from '../../utils/protocol.js'
import { searchCity } from '../../utils/weather.js'
import { setCity, getCity } from '../../utils/push.js'

export default {
  data() {
    return {
      deviceName: '', fw: '', ssid: '', pwd: '', showLog: false, logs: [],
      idle: 60,
      city: { name: '', lat: 0, lon: 0 },
      cityQuery: '',
      cityResults: [],
      idles: [
        { name: '30秒', v: 30 }, { name: '1分', v: 60 },
        { name: '3分', v: 180 }, { name: '永不', v: 0 },
      ],
    }
  },
  created() {
    onPacket(pkt => {
      this.logs.unshift('[' + new Date().toLocaleTimeString() + '] type=0x' + pkt.type.toString(16))
      if (this.logs.length > 100) this.logs.pop()
    })
    const c = getCity()
    if (c) this.city = c
  },
  methods: {
    doSearch() {
      const q = (this.cityQuery || '').trim()
      if (!q) return uni.showToast({ title: '输入城市名', icon: 'none' })
      uni.showLoading({ title: '搜索中' })
      searchCity(q)
        .then(list => {
          this.cityResults = list
          if (!list.length) uni.showToast({ title: '没找到', icon: 'none' })
        })
        .catch(() => uni.showToast({ title: '搜索失败', icon: 'none' }))
        .finally(() => uni.hideLoading())
    },
    pickCity(c) {
      this.city = c
      this.cityResults = []
      this.cityQuery = ''
      setCity(c)
      uni.showToast({ title: '已设为 ' + c.name, icon: 'none' })
    },
    pickIdle(v) {
      this.idle = v
      send(setIdle(v)).catch(() => {})
    },
    saveWifi() {
      /* 坐标按 ×10000 定点传（与固件 wifi.c 一致）；设备自己取天气时用 App 选的城市 */
      const lat = Math.round((this.city.lat || 39.9042) * 10000)
      const lon = Math.round((this.city.lon || 116.4074) * 10000)
      send(setWifi({ ssid: this.ssid, pwd: this.pwd, lat, lon, refreshSec: 1800 }))
        .then(() => uni.showToast({ title: '已下发', icon: 'none' }))
        .catch(e => uni.showToast({ title: e.message, icon: 'none' }))
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.card { margin-bottom: 16px; }
.inp { border-bottom: 1px solid #333B4A; padding: 10px 0; margin: 12px 0; }
.log { display: block; font-size: 11px; color: #8A94A6; }
.chip {
  padding: 4px 10px; margin-left: 8px; border-radius: 12px;
  background: #232936; color: #8A94A6; font-size: 12px;
}
.chip.on { background: #FFC24B; color: #1A1206; }
.citylist { margin: 8px 0; }
.citylist .item { padding: 8px 0; border-bottom: 1px solid #232936; }
</style>
