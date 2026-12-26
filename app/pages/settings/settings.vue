<template>
  <view class="page">
    <!-- 城市（决定天气数据） -->
    <view class="card">
      <view class="row between">
        <text class="t-body">所在城市</text>
        <text class="accent">{{ city.name || '未设置' }}</text>
      </view>
      <view class="row search mt">
        <input v-model="cityQuery" placeholder="输入城市名，如 杭州" class="inp" />
        <view class="chip" @click="doSearch">搜索</view>
      </view>
      <view v-if="cityResults.length" class="citylist">
        <view v-for="(c, i) in cityResults" :key="i" class="row between item" @click="pickCity(c)">
          <text class="t-body">{{ c.name }}</text>
          <text class="t-tiny">{{ c.admin }} {{ c.country }}</text>
        </view>
      </view>
      <text class="t-tiny">城市决定 App 取天气用的经纬度；天气和时间都由 App 推给设备。</text>
    </view>

    <!-- 空闲降亮 -->
    <view class="card">
      <view class="row between">
        <text class="t-body">空闲降亮</text>
        <view class="row">
          <text v-for="o in idles" :key="o.v" class="chip" :class="{ on: idle === o.v }"
                @click="pickIdle(o.v)">{{ o.name }}</text>
        </view>
      </view>
      <text class="t-tiny">无操作超过这个时间，屏幕切到暗色待机（时钟仍在走）。</text>
    </view>

    <!-- 空闲息屏（可长亮） -->
    <view class="card">
      <view class="row between">
        <text class="t-body">空闲息屏</text>
        <view class="row" style="flex-wrap: wrap; justify-content: flex-end;">
          <text v-for="o in sleeps" :key="o.v" class="chip" :class="{ on: sleep === o.v }"
                @click="pickSleep(o.v)">{{ o.name }}</text>
        </view>
      </view>
      <text class="t-tiny">无操作超过这个时间就息屏省电；选「长亮」则一直亮着。息屏后按任意键只唤醒，不会误触发动作。</text>
    </view>

    <!-- 使用说明 -->
    <view class="card row between" @click="openHelp">
      <text class="t-body">使用说明</text>
      <text class="accent">查看 ›</text>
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
      sleep: 0,
      sleeps: [
        { name: '长亮', v: 0 }, { name: '1分', v: 60 },
        { name: '3分', v: 180 }, { name: '5分', v: 300 }, { name: '10分', v: 600 },
      ],
    }
  },
  created() {
    const c = getCity()
    if (c) this.city = c
    try {
      const iv = uni.getStorageSync('ebadge_idle')
      if (iv != null && iv !== '') this.idle = iv
      const sv = uni.getStorageSync('ebadge_sleep')
      if (sv != null && sv !== '') this.sleep = sv
    } catch (e) { /* 没存过用默认 */ }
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
      try { uni.setStorageSync('ebadge_idle', v) } catch (e) { /* ignore */ }
      send(setIdle(v, this.sleep)).catch(() => {})
    },
    pickSleep(v) {
      this.sleep = v
      try { uni.setStorageSync('ebadge_sleep', v) } catch (e) { /* ignore */ }
      send(setIdle(this.idle, v)).catch(() => {})
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.mt { margin-top: 12px; }
.search { align-items: flex-end; }
.inp {
  flex: 1; margin: 0 12px 0 0;
  border-bottom: 1px solid #E6DDE8; padding: 10px 0;
  font-size: 15px; color: #4B4459;
}
.chip {
  padding: 8px 14px; border-radius: 18px;
  background: #F4EFF6; color: #8C849C; font-size: 13px;
  margin-left: 8px;
}
.chip.on { background: #FFD98E; color: #4B4459; }
.citylist { margin-top: 8px; }
.item { padding: 10px 0; border-bottom: 1px solid #F1ECF3; }
</style>
