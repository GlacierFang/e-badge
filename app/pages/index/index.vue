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
      <view v-if="connected" class="row cur">
        <text class="muted">设备当前卡片：</text>
        <text class="accent">{{ currentCard.name }}</text>
      </view>
    </view>

    <!-- 九宫格：卡片配置入口（切卡在设备按键上操作） -->
    <view class="grid">
      <view v-for="c in cards" :key="c.id" class="cell" @click="openCard(c.id)">
        <image class="thumb" :src="'/static/icons/card/' + c.icon + '.png'" mode="aspectFit" />
        <text class="name muted">{{ c.name }}</text>
      </view>
    </view>
    <text class="hint muted">点击卡片进入配置；切卡、翻页等操作都在设备按键上完成。</text>

    <!-- 未连接：连接按钮 -->
    <view v-if="!connected" class="card connect" @click="doConnect">
      <text class="big">连接设备</text>
      <text class="muted">长按 E-Badge 电源键开机后靠近扫描</text>
    </view>

    <!-- 已连接未配对：输入设备屏上的 6 位码 -->
    <view v-if="connected && !authed" class="card pair">
      <text class="big">输入配对码</text>
      <text class="muted">设备屏幕上会显示 6 位数字码</text>
      <input v-model="pin" type="number" maxlength="6" class="pinin" placeholder="000000" />
      <view class="btn" @click="doAuth">配对</view>
    </view>
  </view>
</template>

<script>
import { scan, connect, state, send } from '../../utils/ble.js'
import { auth } from '../../utils/protocol.js'
import { startPush } from '../../utils/push.js'

/* 有配置项的卡 -> 卡片页里的分区锚点 */
const CFG_ANCHOR = { 5: 'wheel', 6: 'lamp', 7: 'remote', 8: 'notify', 9: 'timer' }

export default {
  data() {
    return {
      connected: false,
      authed: false,
      deviceName: '',
      battery: -1,
      freeKb: 0,
      pin: '',
      allCards: [
        { id: 0, name: '图库', icon: 'card_gallery' },
        { id: 1, name: '时钟', icon: 'card_clock' },
        { id: 2, name: '天气', icon: 'card_weather' },
        { id: 3, name: '二维码', icon: 'card_qr' },
        { id: 4, name: '木鱼', icon: 'card_woodfish' },
        { id: 5, name: '转盘', icon: 'card_wheel' },
        { id: 6, name: '氛围灯', icon: 'card_lamp' },
        { id: 7, name: '遥控器', icon: 'card_remote' },
        { id: 8, name: '通知', icon: 'card_notify' },
        { id: 9, name: '倒计时', icon: 'card_timer' },
        { id: 10, name: '日历', icon: 'card_calendar' },
      ],
    }
  },
  computed: {
    cards() {
      const mask = state.supportedMask
      if (!mask) return this.allCards
      return this.allCards.filter(c => mask & (1 << c.id))
    },
    currentCard() {
      const id = (state.status && state.status.card != null) ? state.status.card : state.currentCard
      return this.allCards[id] || this.allCards[0]
    },
  },
  onShow() {
    this.connected = state.connected
    this.authed = state.authed
    this.deviceName = state.deviceName
    this.battery = state.battery
    this.freeKb = state.freeKb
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
        uni.hideLoading()
        /* 时间/天气要等配对成功后再推（未认证的包固件会丢）—— 在 doAuth 里调 startPush */
      } catch (e) {
        uni.hideLoading()
        uni.showToast({ title: e.message || '连接失败', icon: 'none' })
      }
    },
    doAuth() {
      if (!/^[0-9]{6}$/.test(this.pin)) {
        return uni.showToast({ title: '请输入 6 位数字', icon: 'none' })
      }
      send(auth(this.pin))
        .then(() => uni.showToast({ title: '已提交', icon: 'none' }))
        .catch(e => uni.showToast({ title: e.message, icon: 'none' }))
      setTimeout(() => {
        this.authed = state.authed
        if (this.authed) startPush()   /* 配对成功：推时间+天气，之后每 15 分钟一次 */
      }, 800)
    },
    openCard(id) {
      if (!this.connected) return this.doConnect()
      if (!state.authed) return uni.showToast({ title: '先完成配对', icon: 'none' })
      if (id === 0) {
        uni.switchTab({ url: '/pages/photos/photos' })
        return
      }
      const anchor = CFG_ANCHOR[id]
      if (anchor) {
        uni.navigateTo({ url: '/pages/cards/cards?card=' + anchor })
      } else {
        uni.showToast({ title: '此卡无配置项，在设备上按键操作', icon: 'none' })
      }
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; padding-bottom: 30px; }
.status { margin-bottom: 16px; }
.dot { width: 10px; height: 10px; border-radius: 50%; background: #555; margin-right: 8px; }
.dot.on { background: #4ADE80; }
.warn { color: #FFC24B; margin-left: 6px; font-size: 12px; }
.help { margin-left: 14px; color: #FFC24B; font-size: 13px; }
.cur { margin-top: 10px; font-size: 13px; }
.grid { display: flex; flex-wrap: wrap; }
.cell { width: 33.33%; text-align: center; margin-bottom: 18px; }
.thumb { width: 48px; height: 48px; margin: 0 auto 6px; display: block; }
.name { font-size: 12px; }
.hint { display: block; font-size: 11px; text-align: center; margin-top: 4px; }
.connect { text-align: center; margin-top: 24px; padding: 28px; }
.pair { text-align: center; margin-top: 16px; padding: 20px; }
.big { display: block; font-size: 18px; margin-bottom: 6px; }
.pinin { text-align: center; font-size: 28px; letter-spacing: 8px; margin: 16px 0; padding: 10px; border-bottom: 1px solid #333B4A; }
</style>
