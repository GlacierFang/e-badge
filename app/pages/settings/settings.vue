<template>
  <view class="page">
    <view class="card">
      <view class="row between"><text>设备名</text><text class="muted">{{ deviceName || 'E-Badge' }}</text></view>
      <view class="row between"><text>固件版本</text><text class="muted">{{ fw || '未知' }}</text></view>
      <view class="row between"><text>协议版本</text><text class="muted">v0.1</text></view>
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
import { state, send, onPacket } from '../../utils/ble.js'
import { setWifi } from '../../utils/protocol.js'

export default {
  data() {
    return { deviceName: '', fw: '', ssid: '', pwd: '', showLog: false, logs: [] }
  },
  created() {
    onPacket(pkt => {
      this.logs.unshift('[' + new Date().toLocaleTimeString() + '] type=0x' + pkt.type.toString(16))
      if (this.logs.length > 100) this.logs.pop()
    })
  },
  methods: {
    saveWifi() {
      send(setWifi({ ssid: this.ssid, pwd: this.pwd, tzOffsetMin: new Date().getTimezoneOffset() * -1 }))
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
</style>
