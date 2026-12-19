<template>
  <view class="page">
    <view class="card row between" @click="openHelp">
      <text>使用说明</text>
      <text class="accent">查看 ›</text>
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
      <view class="row wbuttons">
        <view class="chip" @click="scanWifi">{{ wifiScanning ? '扫描中…' : '扫描附近 Wi-Fi' }}</view>
        <view class="chip" @click="useCurrentWifi">用手机当前网络</view>
      </view>
      <text v-if="wifiMsg" class="warn">{{ wifiMsg }}</text>
      <text v-if="wifiResult" class="accent wres">{{ wifiResult }}</text>
      <text v-if="wifiNeedSettings" class="accent goset" @click="goSettings">去系统设置里授权 ›</text>
      <view v-if="wifiList.length" class="wlist">
        <view v-for="(w, i) in wifiList" :key="i" class="row between item" @click="pickWifi(w)">
          <text>{{ w.SSID }}</text>
          <text class="muted">{{ w.signalStrength }} dBm</text>
        </view>
      </view>
      <input v-model="ssid" placeholder="SSID（扫不到时手动填）" class="inp" />
      <input v-model="pwd" placeholder="密码" password class="inp" />
      <text class="muted">ESP32-C3 只支持 2.4GHz 网络；扫描需要系统定位权限，软件开启时可能要求先打开系统定位。</text>
      <view class="btn" @click="saveWifi">保存并下发</view>
    </view>

    <view class="card muted">
      <text>小徽章 · 电子吧唧 E-Badge 配置端</text>
    </view>
  </view>
</template>

<script>
import { send, onPacket, offPacket } from '../../utils/ble.js'
import { requestPermissions, wifiPermissions, openAppSettings } from '../../utils/android-perm.js'
import { setWifi, setIdle } from '../../utils/protocol.js'
import { searchCity } from '../../utils/weather.js'
import { setCity, getCity } from '../../utils/push.js'

export default {
  data() {
    return {
      ssid: '', pwd: '',
      idle: 60,
      city: { name: '', lat: 0, lon: 0 },
      cityQuery: '',
      cityResults: [],
      wifiList: [],
      wifiScanning: false,
      wifiMsg: '',
      wifiResult: '',
      wifiNeedSettings: false,
      idles: [
        { name: '30秒', v: 30 }, { name: '1分', v: 60 },
        { name: '3分', v: 180 }, { name: '永不', v: 0 },
      ],
    }
  },
  created() {
    /* Wi-Fi 状态回执（PKG_NET_STATUS 0x06）→ 显示设备连没连上 */
    this._onPkt = pkt => {
      if (pkt && pkt.type === 0x06 && pkt.json) {
        const st = pkt.json.state
        if (st === 0) this.wifiResult = '已发送，设备正在连接 ' + (pkt.json.ssid || '') + '…'
        else if (st === 1) this.wifiResult = '设备已连上 Wi-Fi：' + (pkt.json.ssid || '')
        else this.wifiResult = '连接失败：' + (pkt.json.reason || '未知原因')
      }
    }
    onPacket(this._onPkt)
    const c = getCity()
    if (c) this.city = c
  },
  beforeDestroy() {
    if (this._onPkt) offPacket(this._onPkt)
  },
  methods: {
    openHelp() {
      uni.navigateTo({ url: '/pages/help/help' })
    },
    goSettings() {
      openAppSettings()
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

    /* ---- Wi-Fi：直接用 Android WifiManager（uni.startWifi 在部分环境/基础库里不存在） ---- */
    /* 系统定位总开关：没开的话 Android 10+ 扫描直接给空列表且不报错 */
    isLocationOn() {
      // #ifdef APP-PLUS
      try {
        const main = plus.android.runtimeMainActivity()
        const Context = plus.android.importClass('android.content.Context')
        const lm = main.getSystemService(Context.LOCATION_SERVICE)
        plus.android.importClass(lm)
        return !!lm.isLocationEnabled()
      } catch (e) { return true }
      // #endif
      // #ifndef APP-PLUS
      return false
      // #endif
    },
    /* 手机 Wi-Fi 总开关：没开时 startScan 直接返回 false（Android 10+ 也不允许 App 自己开） */
    isWifiEnabled() {
      // #ifdef APP-PLUS
      try {
        const main = plus.android.runtimeMainActivity()
        const Context = plus.android.importClass('android.content.Context')
        const wifi = main.getSystemService(Context.WIFI_SERVICE)
        plus.android.importClass(wifi)
        return !!wifi.isWifiEnabled()
      } catch (e) { return true }
      // #endif
      // #ifndef APP-PLUS
      return false
      // #endif
    },
    /* 用 WifiManager 取一次扫描结果（不保证已经有，可能返回空）
     * 返回 { list, total }：total 是系统给的原始条数，方便诊断 */
    readScanList() {
      const main = plus.android.runtimeMainActivity()
      const Context = plus.android.importClass('android.content.Context')
      plus.android.importClass('android.net.wifi.WifiManager')
      plus.android.importClass('android.net.wifi.ScanResult')
      plus.android.importClass('java.util.List')
      const wifi = main.getSystemService(Context.WIFI_SERVICE)
      plus.android.importClass(wifi)
      let results = null
      try { results = wifi.getScanResults() } catch (e) { results = null }
      if (!results) {
        try { results = plus.android.invoke(wifi, 'getScanResults') } catch (e) { results = null }
      }
      if (!results) return { list: [], total: -1 }
      let n = 0
      try { n = results.size() } catch (e) { n = -2 }
      if (n === -2) { try { n = plus.android.invoke(results, 'size') } catch (e) { n = -2 } }
      const attr = (o, k) => {
        let v = null
        try { v = plus.android.getAttribute(o, k) } catch (e) { v = null }
        if (v === undefined || v === null) { try { v = o[k] } catch (e2) { v = null } }
        return v
      }
      const seen = {}
      const list = []
      for (let i = 0; i < n; i++) {
        let r = null
        try { r = results.get(i) } catch (e) { break }
        if (!r) continue
        const ssid = attr(r, 'SSID')
        const level = attr(r, 'level')
        if (!ssid || seen[ssid]) continue
        seen[ssid] = 1
        list.push({ SSID: String(ssid), signalStrength: Number(level) || 0 })
      }
      list.sort((a, b) => b.signalStrength - a.signalStrength)
      return { list, total: n }
    },
    async scanWifi() {
      this.wifiMsg = ''
      this.wifiList = []
      // #ifndef APP-PLUS
      this.wifiMsg = 'Wi-Fi 扫描只在手机 App 里可用（H5 预览不支持）'
      return
      // #endif
      // #ifdef APP-PLUS
      this.wifiScanning = true
      this.wifiNeedSettings = false
      const pr = await requestPermissions(wifiPermissions())
      if (!pr.granted.length && (pr.deniedPresent.length || pr.deniedAlways.length)) {
        this.wifiScanning = false
        if (pr.deniedAlways.length) {
          this.wifiNeedSettings = true
          this.wifiMsg = '定位权限被永久拒绝：去 系统设置→应用→小徽章→权限→位置信息 设为允许'
        } else {
          this.wifiMsg = '需要「位置信息」权限才能扫描 Wi-Fi'
        }
        return
      }
      if (!this.isLocationOn()) {
        this.wifiScanning = false
        this.wifiMsg = '系统定位开关没开：下拉状态栏打开「位置信息」后再点扫描'
        return
      }
      if (!this.isWifiEnabled()) {
        this.wifiScanning = false
        this.wifiMsg = '手机 Wi-Fi 开关没开：先在状态栏/系统设置里打开 Wi-Fi，再回来点扫描'
        return
      }
      try {
        const main = plus.android.runtimeMainActivity()
        const Context = plus.android.importClass('android.content.Context')
        plus.android.importClass('android.net.wifi.WifiManager')
        const wifi = main.getSystemService(Context.WIFI_SERVICE)
        plus.android.importClass(wifi)

        /* 按 Android 文档：startScan 是异步的，结果走 SCAN_RESULTS_AVAILABLE_ACTION 广播 */
        let gotBroadcast = false
        let receiver = null
        try {
          const IntentFilter = plus.android.importClass('android.content.IntentFilter')
          const filter = new IntentFilter()
          filter.addAction('android.net.wifi.SCAN_RESULTS_AVAILABLE_ACTION')
          receiver = plus.android.implements('android.content.BroadcastReceiver', {
            onReceive: () => { gotBroadcast = true },
          })
          main.registerReceiver(receiver, filter)
        } catch (e5) { receiver = null }

        let started = null
        let startType = ''
        try {
          const r = wifi.startScan()
          startType = typeof r
          started = (r === true || r === 'true' || r === 1)
        } catch (e4) {
          startType = 'throw:' + ((e4 && e4.message) || e4)
        }

        /* 轮询最多 6.4 秒（0.4s 一次）；拿到就停 */
        let list = []
        let total = -1
        for (let k = 0; k < 16 && !list.length; k++) {
          await new Promise(r => setTimeout(r, 400))
          const rr = this.readScanList()
          list = rr.list
          total = rr.total
        }
        try { if (receiver) main.unregisterReceiver(receiver) } catch (e6) { /* ignore */ }

        this.wifiList = list
        this.wifiScanning = false
        if (!list.length) {
          this.wifiMsg = started
            ? '没扫到网络（定位/Wi-Fi 开关都已开）。可稍等 10 秒再点，或手动填 SSID'
            : 'startScan 返回 ' + String(started) + '（系统拒绝了本次扫描）：稍等 10 秒再点；仍不行请看下面诊断行'
        }
      } catch (e) {
        this.wifiScanning = false
        this.wifiMsg = '扫描失败：' + ((e && e.message) || e)
      }
      // #endif
    },
    async useCurrentWifi() {
      this.wifiMsg = ''
      // #ifndef APP-PLUS
      this.wifiMsg = '这个功能只在手机 App 里可用（H5 预览不支持）'
      return
      // #endif
      // #ifdef APP-PLUS
      this.wifiNeedSettings = false
      const pr = await requestPermissions(wifiPermissions())
      if (!pr.granted.length && (pr.deniedPresent.length || pr.deniedAlways.length)) {
        if (pr.deniedAlways.length) {
          this.wifiNeedSettings = true
          this.wifiMsg = '定位权限被永久拒绝：去 系统设置→应用→小徽章→权限→位置信息 设为允许'
        } else {
          this.wifiMsg = '需要「位置信息」权限才能读取当前网络'
        }
        return
      }
      if (!this.isLocationOn()) { this.wifiMsg = '系统定位开关没开：打开「位置信息」后才读得到当前网络'; return }
      try {
        const main = plus.android.runtimeMainActivity()
        const Context = plus.android.importClass('android.content.Context')
        plus.android.importClass('android.net.wifi.WifiManager')
        const wifi = main.getSystemService(Context.WIFI_SERVICE)
        plus.android.importClass(wifi)
        const info = wifi.getConnectionInfo()
        plus.android.importClass(info)
        let ssid = String(info.getSSID() || '').replace(/^"|"$/g, '')
        if (ssid && ssid !== '<unknown ssid>') {
          this.ssid = ssid
          this.wifiMsg = '已填入当前网络，请输入密码'
        } else {
          this.wifiMsg = '读不到当前网络（手机可能没连 Wi-Fi）'
        }
      } catch (e) {
        this.wifiMsg = '读取失败：' + ((e && e.message) || e)
      }
      // #endif
    },
    pickWifi(w) {
      this.ssid = w.SSID
      this.pwd = ''
    },

    saveWifi() {
      if (!this.ssid) return uni.showToast({ title: '先选或填一个 Wi-Fi', icon: 'none' })
      /* 坐标按 ×10000 定点传（与固件 wifi.c 一致）；设备自己取天气时用 App 选的城市 */
      const lat = Math.round((this.city.lat || 39.9042) * 10000)
      const lon = Math.round((this.city.lon || 116.4074) * 10000)
      this.wifiResult = ''
      send(setWifi({ ssid: this.ssid, pwd: this.pwd, lat, lon, refreshSec: 1800 }))
        .then(() => { this.wifiResult = '已发送，设备正在连接…' })
        .catch(e => { this.wifiResult = '发送失败：' + ((e && (e.errMsg || e.message)) || '未知'); uni.showToast({ title: (e && (e.errMsg || e.message)) || '发送失败', icon: 'none' }) })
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
