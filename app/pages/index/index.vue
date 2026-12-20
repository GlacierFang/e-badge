<template>
  <view class="page">
    <!-- 状态胶囊 -->
    <view class="status card">
      <view class="row between">
        <view class="row">
          <view class="dot" :class="{ on: connected }"></view>
          <text>{{ connected ? (deviceName || 'E-Badge') : '未连接' }}</text>
        </view>
        <view class="row muted">
          <text class="help" @click="openHelp">使用说明</text>
        </view>
      </view>
    </view>

    <view class="card tip">
      <text class="t-tiny">这个 App 只负责连接设备和给设备送数据（图片 / 氛围灯 / 时间 / 天气）。卡片切换、按键操作都在设备上完成。</text>
    </view>

    <!-- 未连接：搜索 → 点设备 → 连接（无配对码、无绑定） -->
    <view v-if="!connected" class="card hint">
      <text class="big">未连接</text>
      <text class="t-tiny">点「搜索设备」→ 选中 E-Badge → 连上就能配置（没有配对码、没有绑定）。</text>
      </view>
      <view class="btn" @click="doScan">{{ scanning ? '搜索中…' : '搜索设备' }}</view>
      <view v-if="devices.length" class="devlist">
        <view v-for="d in devices" :key="d.deviceId" class="dev" @click="doConnect(d)">
          <text>{{ d.name || 'E-Badge' }}</text>
          <text class="muted sub">{{ d.deviceId }} · {{ d.RSSI }}</text>
        </view>
      </view>
      <text v-if="trying" class="accent">{{ connectMsg || '正在连接…' }}</text>
      <text v-if="connErr" class="warn">{{ connErr }}</text>
    </view>

    <!-- 已连接 -->
    <view v-else class="card hint">
      <text class="big">已连接</text>
      <text class="t-tiny">可以到「图片」「卡片」「设置」页给设备送数据。</text>
    </view>
  </view>
</template>

<script>
import { state, savedPair, savePair, connectByDeviceId, connectSaved, scan, onPacket, offPacket, onProgress } from '../../utils/ble.js'
import { startPush } from '../../utils/push.js'

export default {
  data() {
    return {
      connected: false,
      deviceName: '',
      trying: false,
      autoBusy: false,
      scanning: false,
      devices: [],
      connectMsg: '',
      connErr: '',
    }
  },
  created() {
    /* 连接过程分步提示（连接/发现服务/订阅通知），避免卡住时不知道停在哪 */
    onProgress(msg => { this.connectMsg = msg })
    this._onPkt = pkt => {
      /* 收到设备 HELLO 才算真正连上（服务可用） */
      if (pkt && pkt.type === 0x01) this.onDeviceAuthed()
    }
    onPacket(this._onPkt)
  },
  beforeDestroy() {
    if (this._onPkt) offPacket(this._onPkt)
    onProgress(null)
  },
  onShow() {
    this.connected = state.connected
    this.deviceName = state.deviceName
    if (!this.connected && !this.autoBusy) this.tryAutoConnect()
  },
  methods: {
    openHelp() {
      uni.navigateTo({ url: '/pages/help/help' })
    },
    onDeviceAuthed() {   /* 注意：不能叫 onReady（uni-app 页面生命周期同名，会被框架接管） */
      savePair({ deviceId: state.deviceId, name: state.deviceName || this.deviceName })
      this.deviceName = state.deviceName || this.deviceName
    },
    /* 自动连接：用 App 上次记住的设备直连（不再有系统绑定概念） */
    async tryAutoConnect() {
      if (Date.now() - (this._autoAt || 0) < 5000) return
      this._autoAt = Date.now()
      this.autoBusy = true
      try {
        const p = savedPair()
        if (!p) return
        await connectSaved()
        this.connected = state.connected
        this.deviceName = state.deviceName
        /* 自动重连也必须推数据：不然设备拿不到对时和天气 */
        startPush()
      } catch (e) {
        this.connErr = '自动连接失败：' + ((e && (e.errMsg || e.message)) || '未知原因')
      } finally {
        this.autoBusy = false
      }
    },
    async doScan() {
      if (this.scanning) return
      this.scanning = true
      this.devices = []
      try {
        const list = await scan(8000)
        this.devices = list || []
        if (!this.devices.length) uni.showToast({ title: '没找到 E-Badge', icon: 'none' })
      } catch (e) {
        uni.showToast({ title: (e && e.message) || '搜索失败', icon: 'none' })
      } finally {
        this.scanning = false
      }
    },
    async doConnect(d) {
      if (this.trying) return
      this.trying = true
      this.connectMsg = '正在连接…'
      try {
        await connectByDeviceId(d.deviceId, d.name)
        this.connected = state.connected
        this.deviceName = state.deviceName || d.name
        savePair({ deviceId: d.deviceId, name: this.deviceName })
        this.connected = true
        startPush()
        this.connectMsg = ''
        uni.showToast({ title: '已连接', icon: 'none' })
      } catch (e) {
        this.connectMsg = ''
        const m = (e && (e.errMsg || e.message)) || '连接失败'
        this.connErr = '连接失败：' + m
        uni.showToast({ title: m, icon: 'none', duration: 3000 })
      } finally {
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
.help { margin-left: 14px; color: #FFC24B; font-size: 13px; }
.tip { margin-bottom: 16px; }
.hint { padding: 20px; }
.big { display: block; font-size: 18px; margin-bottom: 6px; }
.devlist { margin-top: 8px; }
.dev { padding: 12px; border-radius: 10px; background: #22242A; margin-bottom: 8px; display: flex; flex-direction: column; }
.sub { font-size: 12px; }
.warn { color: #FF6B6B; display: block; font-size: 12px; margin-top: 8px; }
.stale { margin-top: 10px; }
.stale .muted { display: block; font-size: 12px; margin-top: 4px; }
</style>
