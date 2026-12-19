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

    <!-- 已连接、等系统配对完成 -->
    <view v-if="connected && !paired" class="card hint">
      <text class="big">在手机蓝牙里完成配对</text>
      <text class="muted">手机系统会弹出配对框，请输入设备屏幕上显示的 6 位配对码</text>
      <text class="muted">（若无弹窗：打开 系统设置 → 蓝牙 → 找到 E-Badge 点一下配对）</text>
    </view>

    <!-- 未连接：不设按钮，自动找已绑定设备；没有就提示 -->
    <view v-if="!connected" class="card hint">
      <text class="big">未连接</text>
      <text class="muted">请先在手机「系统设置 → 蓝牙」里配对 E-Badge（输入设备屏幕上的 6 位配对码），配对好后回到这里会自动连上。</text>
      <text v-if="trying" class="accent">正在连接已配对的 E-Badge…</text>
    </view>
  </view>
</template>

<script>
import { state, savedPair, savePair, connectByDeviceId, connectSaved, findBondedDevice, onPacket, offPacket } from '../../utils/ble.js'
import { startPush } from '../../utils/push.js'

export default {
  data() {
    return {
      connected: false,
      paired: false,
      deviceName: '',
      battery: -1,
      freeKb: 0,
      trying: false,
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
    if (!this.connected && !this.autoBusy) this.tryAutoConnect()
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
    /* 自动连接：优先找系统蓝牙里已绑定的 E-Badge；没有再用上次连过的设备兜底 */
    async tryAutoConnect() {
      if (Date.now() - (this._autoAt || 0) < 5000) return
      this._autoAt = Date.now()
      this.autoBusy = true
      this.trying = true
      try {
        const b = findBondedDevice()
        if (b) {
          await connectByDeviceId(b.deviceId, b.name)
          savePair({ deviceId: b.deviceId, name: b.name })
        } else {
          const p = savedPair()
          if (!p) { this.autoBusy = false; this.trying = false; return }
          await connectSaved()
        }
        this.connected = true
        this.deviceName = state.deviceName
        this.paired = state.authed
        this.autoBusy = false
        this.trying = false
      } catch (e) {
        this.autoBusy = false
        this.trying = false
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
.hint { padding: 20px; }
.big { display: block; font-size: 18px; margin-bottom: 6px; }
</style>
