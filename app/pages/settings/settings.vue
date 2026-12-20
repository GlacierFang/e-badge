<template>
  <view class="page">
    <view class="card row between" @click="openHelp">
      <text class="t-body">使用说明</text>
      <text class="accent">查看 ›</text>
    </view>


    <view class="card">
      <view class="row between">
        <text class="t-body">所在城市</text>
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
      <text class="t-tiny">城市决定 App 取天气用的经纬度；天气和时间都由 App 推给设备。</text>
    </view>

    <view class="card">
      <view class="row between">
        <text class="t-body">空闲降亮</text>
        <view class="row">
          <text v-for="o in idles" :key="o.v" class="chip" :class="{ on: idle === o.v }"
                @click="pickIdle(o.v)">{{ o.name }}</text>
        </view>
      </view>
      <text class="t-tiny">无操作超过这个时间，屏幕切到暗色待机（时钟仍在走）。长按按键是彻底熄屏。</text>
    </view>


    <view class="card">
      <text class="t-tiny">小徽章 · 电子吧唧 E-Badge 配置端</text>
    </view>
  </view>
</template>

<script>
import { send } from '../../utils/ble.js'
import { setIdle } from '../../utils/protocol.js'
import { searchCity } from '../../utils/weather.js'
import { setCity, getCity } from '../../utils/push.js'

export default {
  data() {
    return {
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
    const c = getCity()
    if (c) this.city = c
  },
  methods: {
    openHelp() {
      uni.navigateTo({ url: '/pages/help/help' })
    },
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

  },
}
</script>

<style scoped>
.page { padding: 16px; }
.card { margin-bottom: 16px; }
.inp { border-bottom: 1px solid #2A2C33; padding: 10px 0; margin: 12px 0; }
.log { display: block; font-size: 11px; color: #8E919B; }
.chip {
  padding: 4px 10px; margin-left: 8px; border-radius: 12px;
  background: #22242A; color: #8E919B; font-size: 12px;
}
.chip.on { background: #FFC24B; color: #1A1206; }
.wbuttons { margin-top: 12px; }
.wbuttons .chip:first-child { margin-left: 0; }
.wlist { margin: 10px 0; max-height: 220px; overflow-y: auto; }
.wlist .item { padding: 8px 0; border-bottom: 1px solid #22242A; }
.warn { display: block; color: #FF6B6B; font-size: 12px; margin-top: 8px; }
.goset { display: block; margin-top: 6px; font-size: 12px; }
.wres { display: block; margin-top: 8px; font-size: 13px; }
.citylist { margin: 8px 0; }
.citylist .item { padding: 8px 0; border-bottom: 1px solid #22242A; }
</style>
