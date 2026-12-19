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
          <text v-if="battery >= 0">电量 {{ battery }}%</text>
          <text v-if="freeKb">剩余 {{ freeKb }}KB</text>
          <text class="help" @click="openHelp">使用说明</text>
        </view>
      </view>
    </view>

    <view class="card tip">
      <text class="muted">这个 App 只用来配置设备和给设备送数据（时间/天气/图片/设置）。卡片切换、按键操作都在设备上完成。</text>
    </view>

    <!-- 未连接：搜索 → 点设备 → App 发起系统配对（弹输入配对码框）→ 连接 -->
    <view v-if="!connected" class="card hint">
      <text class="big">未连接</text>
      <text class="muted">点「搜索设备」→ 选中 E-Badge → 自动完成配对并连接（不需要输配对码）。</text>
      <view v-if="bondStale" class="stale">
        <text class="warn">手机里的 E-Badge 绑定已失效（设备端清过配对）。</text>
        <text class="muted">请到系统蓝牙里「忽略/取消保存」E-Badge，再回来点「搜索设备」重新连接。</text>
        <view class="btn ghost" @click="openBtSettings">打开系统蓝牙设置</view>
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
      <text class="muted">可以到「图片」「卡片」「设置」页给设备送数据。</text>
    </view>
  </view>
</template>

<script>
import { state, savedPair, savePair, clearPair, connectByDeviceId, connectSaved, findBondedDevice, scan, connectAndBond, onPacket, offPacket, onProgress } from '../../utils/ble.js'
import { requestPermissions, blePermissions, openBluetoothSettings } from '../../utils/android-perm.js'
import { startPush } from '../../utils/push.js'

export default {
  data() {
    return {
      connected: false,
      deviceName: '',
      battery: -1,
      freeKb: 0,
      trying: false,
      autoBusy: false,
      scanning: false,
      devices: [],
      connectMsg: '',
      connErr: '',
      bondStale: false,
    }
  },
  created() {
    /* 连接过程分步提示（正在配对/连接/发现服务/订阅通知），避免卡住时不知道停在哪 */
    onProgress(msg => { this.connectMsg = msg })
    this._onPkt = pkt => {
      if (pkt && pkt.type === 0x08 && pkt.payload && pkt.payload[0] === 0) this.onDeviceAuthed()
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
    this.battery = state.battery
    this.freeKb = state.freeKb
    if (!this.connected && !this.autoBusy) this.tryAutoConnect()
  },
  methods: {
    openBtSettings() {
      openBluetoothSettings()
    },
    openHelp() {
      uni.navigateTo({ url: '/pages/help/help' })
    },
    onDeviceAuthed() {   /* 注意：不能叫 onReady（uni-app 页面生命周期同名，会被框架接管） */
      savePair({ deviceId: state.deviceId, name: state.deviceName || this.deviceName })
      startPush()
    },
    /* 自动连接：系统蓝牙里已绑定的 E-Badge 直接连；没有再试上次连过的 */
    async tryAutoConnect() {
      if (Date.now() - (this._autoAt || 0) < 5000) return
      this._autoAt = Date.now()
      this.autoBusy = true
      try {
        /* Android 12+ 读已绑定设备需要 BLUETOOTH_CONNECT：先申请权限，否则 getBondedDevices() 抛异常被吞掉 -> 误判未绑定 */
        try { await requestPermissions(blePermissions()) } catch (e2) { /* 权限失败后面会报 */ }
        const b = findBondedDevice()
        this._bondedTried = !!b
        if (b) {
          await connectByDeviceId(b.deviceId, b.name)
          savePair({ deviceId: b.deviceId, name: b.name })
        } else {
          const p = savedPair()
          if (!p) return
          await connectSaved()
        }
        this.connected = state.connected
        this.deviceName = state.deviceName
        this.connErr = ''
      } catch (e) {
        /* 连不上：把原因显示出来（权限/找不到已绑定/连接失败） */
        this.connErr = '自动连接失败：' + ((e && (e.errMsg || e.message)) || '未知原因')
        if (this._bondedTried) { this.bondStale = true; this.connErr = ''; clearPair() }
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
      this.connectMsg = '正在配对（手机若弹出「配对请求」，请点「配对/确定」）'
      try {
        await connectAndBond(d.deviceId, d.name)
        this.bondStale = false
        this.connected = state.connected
        this.deviceName = state.deviceName || d.name
        savePair({ deviceId: d.deviceId, name: this.deviceName })
        startPush()
        this.connectMsg = ''
        uni.showToast({ title: '已连接', icon: 'none' })
      } catch (e) {
        this.connectMsg = ''
        const m = (e && (e.errMsg || e.message)) || '连接失败'
        if (this._bondedTried) { this.bondStale = true; this.connErr = '' }
        else this.connErr = '连接失败：' + m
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
