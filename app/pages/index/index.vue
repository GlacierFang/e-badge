<template>
  <view class="page">
    <!-- 状态胶囊 -->
    <view class="status card">
      <view class="row between">
        <view class="row">
          <view class="dot" :class="{ on: connected }"></view>
          <text>{{ connected ? (deviceName || 'E-Badge') : '未连接' }}</text>
          <text v-if="connected && !authed" class="warn">· 待配对</text>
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

    <!-- 已连接未配对：输入设备屏上的 6 位码 -->
    <view v-if="connected && !authed" class="card pair">
      <text class="big">输入配对码</text>
      <text class="muted">设备屏幕上会显示 6 位数字码</text>
      <input v-model="pin" type="text" maxlength="6" class="pinin" placeholder="000000" />
      <view class="btn" @click="doAuth">配对</view>
    </view>
  </view>
</template>

<script>
import { scan, connect, state, send, savedPair, savePair, connectSaved } from '../../utils/ble.js'
import { auth } from '../../utils/protocol.js'
import { startPush } from '../../utils/push.js'

export default {
  data() {
    return {
      connected: false,
      authed: false,
      deviceName: '',
      battery: -1,
      freeKb: 0,
      pin: '',
      autoBusy: false,
    }
  },
  onShow() {
    this.connected = state.connected
    this.authed = state.authed
    this.deviceName = state.deviceName
    this.battery = state.battery
    this.freeKb = state.freeKb
    /* 上次配对过：回到首页时自动重连 + 自动配对，不用重新点连接、输码 */
    if (!this.connected && !this.autoBusy && savedPair()) this.autoReconnect()
  },
  methods: {
    openHelp() {
      uni.navigateTo({ url: '/pages/help/help' })
    },
    async doConnect() {
      uni.showLoading({ title: '扫描中' })
      try {
        const list = await scan()
        await connect(list[0].deviceId)
        this.connected = true
        this.deviceName = list[0].name
        this.authed = false
        state.authResult = null
        uni.hideLoading()
      } catch (e) {
        uni.hideLoading()
        uni.showToast({ title: e.message || '连接失败', icon: 'none' })
      }
    },
    doAuth() {
      const pin = String(this.pin || '').trim()
      if (!/^[0-9]{6}$/.test(pin)) {
        return uni.showToast({ title: '请输入 6 位数字', icon: 'none' })
      }
      state.authResult = null
      send(auth(pin))
        .then(() => uni.showToast({ title: '已提交，等待设备确认', icon: 'none' }))
        .catch(e => uni.showToast({ title: '发送失败：' + (e.message || e.errMsg || ''), icon: 'none' }))
      setTimeout(() => {
        this.authed = state.authed
        if (this.authed) {
          /* 记住设备与配对码：下次打开 App 自动重连 + 自动配对 */
          savePair({ deviceId: state.deviceId, name: this.deviceName, pin })
          startPush()   /* 配对成功：推时间+天气，之后每 15 分钟一次 */
          uni.showToast({ title: '配对成功', icon: 'none' })
        } else if (state.authResult === 1) {
          uni.showToast({ title: '配对码不对，看屏幕上的 6 位再试', icon: 'none' })
        } else if (state.authResult == null) {
          uni.showToast({ title: '设备没响应：确认已连接后再试', icon: 'none' })
        }
      }, 800)
    },
    async autoReconnect() {
      const p = savedPair()
      if (!p) return
      if (Date.now() - (this._autoAt || 0) < 15000) return   /* 15 秒内不重复试 */
      this._autoAt = Date.now()
      this.autoBusy = true
      this._autoFail = 0
      try {
        await connectSaved()
        this.connected = true
        this.deviceName = state.deviceName
        this.autoBusy = false
        /* 自动把保存的配对码发过去 */
        send(auth(p.pin)).catch(() => {})
        setTimeout(() => {
          this.authed = state.authed
          if (this.authed) startPush()
        }, 800)
      } catch (e) {
        this.autoBusy = false
        this._autoFail = (this._autoFail || 0) + 1
        /* 连着失败 3 次就停 10 分钟，别再反复试 */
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
.pinin { text-align: center; font-size: 28px; letter-spacing: 8px; margin: 16px 0; padding: 10px; border-bottom: 1px solid #2A2C33; }
</style>
