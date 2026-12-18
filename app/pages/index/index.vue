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
        </view>
      </view>
    </view>

    <!-- 九宫格：远程直达 -->
    <view class="grid">
      <view v-for="c in cards" :key="c.id" class="cell" @click="goto(c.id)" @longpress="config(c.id)">
        <view class="circle thumb" :style="{ background: c.color }">
          <text class="glyph">{{ c.icon }}</text>
        </view>
        <text class="name muted">{{ c.name }}</text>
      </view>
    </view>

    <!-- 当前卡片快捷条 -->
    <view class="card bottom">
      <view class="row between">
        <view class="row">
          <view class="circle mini" :style="{ background: currentCard.color }"></view>
          <text>{{ currentCard.name }}</text>
        </view>
        <view class="row">
          <text class="muted" @click="act('next')">切图</text>
          <text class="muted" @click="act('sub')">切子项</text>
          <text class="muted" @click="act('exit')">退出</text>
        </view>
      </view>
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
      <input v-model="pin" type="number" maxlength="6" class="pinin" placeholder="000000" />
      <view class="btn" @click="doAuth">配对</view>
    </view>
  </view>
</template>

<script>
import { scan, connect, state, send } from '../../utils/ble.js'
import { setCard, auth } from '../../utils/protocol.js'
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
      allCards: [
        { id: 0, name: '图库', icon: '🖼', color: '#2C3444' },
        { id: 1, name: '时钟', icon: '🕐', color: '#243044' },
        { id: 2, name: '天气', icon: '⛅', color: '#25384A' },
        { id: 3, name: '二维码', icon: '▦', color: '#22323A' },
        { id: 4, name: '木鱼', icon: '🪘', color: '#3A2A22' },
        { id: 5, name: '转盘', icon: '🎯', color: '#3A2C22' },
        { id: 6, name: '氛围灯', icon: '💡', color: '#3A3322' },
        { id: 7, name: '遥控器', icon: '🎛', color: '#2A2A3A' },
        { id: 8, name: '通知', icon: '💬', color: '#2A3A30' },
        { id: 9, name: '倒计时', icon: '⏱', color: '#3A3322' },
        { id: 10, name: '日历', icon: '📅', color: '#2A3A3A' },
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
      return this.allCards[state.currentCard] || this.allCards[0]
    },
  },
  methods: {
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
    goto(id) {
      if (!this.connected) return this.doConnect()
      if (!state.authed) return uni.showToast({ title: '先完成配对', icon: 'none' })
      send(setCard(id)).catch(() => {})
    },
    config(id) {
      uni.navigateTo({ url: '/pages/cards/cards?card=' + id })
    },
    act(kind) {
      uni.showToast({ title: kind, icon: 'none' })
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; padding-bottom: 90px; }
.status { margin-bottom: 16px; }
.dot { width: 10px; height: 10px; border-radius: 50%; background: #555; margin-right: 8px; }
.dot.on { background: #4ADE80; }
.warn { color: #FFC24B; margin-left: 6px; font-size: 12px; }
.grid { display: flex; flex-wrap: wrap; }
.cell { width: 33.33%; text-align: center; margin-bottom: 18px; }
.thumb { width: 72px; height: 72px; margin: 0 auto 6px; }
.glyph { font-size: 30px; }
.name { font-size: 12px; }
.bottom { position: fixed; left: 16px; right: 16px; bottom: 16px; }
.mini { width: 24px; height: 24px; margin-right: 10px; }
.connect { text-align: center; margin-top: 24px; padding: 28px; }
.pair { text-align: center; margin-top: 16px; padding: 20px; }
.big { display: block; font-size: 18px; margin-bottom: 6px; }
.pinin { text-align: center; font-size: 28px; letter-spacing: 8px; margin: 16px 0; padding: 10px; border-bottom: 1px solid #333B4A; }
</style>
