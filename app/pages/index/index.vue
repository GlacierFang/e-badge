<template>
  <view class="page">
    <!-- 状态胶囊 -->
    <view class="status card">
      <view class="row between">
        <view class="row">
          <view class="dot" :class="{ on: connected }"></view>
          <text>{{ connected ? (deviceName || 'E-Badge') : '未连接' }}</text>
          <text v-if="connected && !paired" class="warn">· 等待蓝牙配对</text>
        </view>
        <view class="row muted">
          <text v-if="battery >= 0">电量 {{ battery }}%</text>
          <text v-if="freeKb">剩余 {{ freeKb }}KB</text>
          <text class="help" @click="openHelp">使用说明</text>
        </view>
      </view>
    </view>

    <view class="card tip">
      <text class="muted">这个 App 只用来配置设备和给设备送数据（时间/天气/图片/设置）。卡片切换、按键操作都在设备上完成。</text>
    </view>

    <!-- 未连接：连接按钮 -->
    <view v-if="!connected" class="card connect" @click="doConnect">
      <text class="big">连接设备</text>
      <text class="muted">长按 E-Badge 电源键开机后靠近扫描</text>
    </view>

    <!-- 已连接、等系统配对完成 -->
    <view v-if="connected && !paired" class="card pair">
      <text class="big">在手机蓝牙里完成配对</text>
      <text class="muted">手机系统会弹出配对框，请输入设备屏幕上显示的 6 位配对码</text>
      <text class="muted">（若无弹窗：打开 系统设置 → 蓝牙 → 找到 E-Badge 点一下配对）</text>
    </view>
  </view>
</template>

<script>
import { scan, connect, state, savedPair, savePair, connectSaved, onPacket, offPacket } from '../../utils/ble.js'
import { startPush } from '../../utils/push.js'

export default {
  data() {
    return {
      connected: false,
      paired: false,
      deviceName: '',
      battery: -1,
      freeKb: 0,
      autoBusy: false,
    }
  },
  created() {
    this._onPkt = pkt => {
      /* 0x08 AUTH_RESULT(0) 在新固件里是“链路已加密、可以开始了”的就绪信号 */
      if (pkt && pkt.type === 0x08 && pkt.payload && pkt.payload[0] === 0) this.onPaired()
    }
    onPacket(this._onPkt)
  },
  beforeDestroy() {
    if (this._onPkt) offPacket(this._onPkt)
  },
  onShow() {
    this.connected = state.connected
    this.paired = state.authed
    this.deviceName = state.deviceName
    this.battery = state.battery
    this.freeKb = state.freeKb
    if (!this.connected && !this.autoBusy && savedPair()) this.autoReconnect()
  },
  methods: {
    openHelp() {
      uni.navigateTo({ url: '/pages/help/help' })
    },
    onPaired() {
      if (this.paired) return
      this.paired = true
      savePair({ deviceId: state.deviceId, name: this.deviceName })
      startPush()
      uni.showToast({ title: '配对成功', icon: 'none' })
    },
    async doConnect() {
      uni.showLoading({ title: '扫描中' })
      try {
        const list = await scan()
        await connect(list[0].deviceId)
        this.connected = true
        this.deviceName = list[0].name
        this.paired = state.authed
        uni.hideLoading()
      } catch (e) {
        uni.hideLoading()
        uni.showToast({ title: e.message || '连接失败', icon: 'none' })
      }
    },
    async autoReconnect() {
      const p = savedPair()
      if (!p) return
      if (Date.now() - (this._autoAt || 0) < 15000) return
      this._autoAt = Date.now()
      this.autoBusy = true
      this._autoFail = 0
      try {
        await connectSaved()
        this.connected = true
        this.deviceName = state.deviceName
        this.paired = state.authed
        this.autoBusy = false
      } catch (e) {
        this.autoBusy = false
        this._autoFail = (this._autoFail || 0) + 1
        if (this._autoFail >= 3) this._autoAt = Date.now() + 600000
      }
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.status { margin-bottom: 16px; }
.dot { width: 10px; height: 10px; border-radius: 50%; background: #555; margin-right: 8px; }
.dot.on { background: #4ADE80; }
.warn { color: #FFC24B; margin-left: 6px; font-size: 12px; }
.help { margin-left: 14px; color: #FFC24B; font-size: 13px; }
.tip { margin-bottom: 16px; }
.connect { text-align: center; padding: 28px; }
.pair { text-align: center; padding: 20px; }
.big { display: block; font-size: 18px; margin-bottom: 6px; }
</style>
