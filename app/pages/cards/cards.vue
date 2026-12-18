<template>
  <view class="page">
    <!-- 遥控器 -->
    <view id="sec-remote" class="card">
      <text>遥控器当前键</text>
      <view class="row effects">
        <view v-for="(k, i) in hidKeys" :key="i" class="chip kchip"
              :class="{ on: hidKey === i }" @click="pickHid(i)">
          <image class="kico" :src="'/static/icons/key/' + k.icon + '.png'" mode="aspectFit" />
          <text>{{ k.name }}</text>
        </view>
      </view>
      <text class="muted">在设备遥控器卡上单击，会把当前选中的键发给手机（音量/上下曲/相机）。</text>
    </view>

    <!-- 倒计时 -->
    <view id="sec-timer" class="card">
      <text>倒计时时长</text>
      <view class="row effects">
        <text v-for="m in timerPresets" :key="m.v" class="chip"
              :class="{ on: timerMin === m.v }" @click="pickTimer(m.v)">{{ m.name }}</text>
      </view>
      <text class="muted">设备上单击开始/暂停，双击回菜单。</text>
    </view>

    <!-- 通知文本 -->
    <view id="sec-notify" class="card">
      <text>发一条通知（显示在通知卡）</text>
      <input v-model="notice" class="inp" placeholder="例如：今天也要好好吃饭" />
      <view class="btn" @click="sendNotice">发送</view>
    </view>

    <!-- 转盘选项 -->
    <view id="sec-wheel" class="card">
      <view class="row between">
        <text>转盘选项</text>
        <text class="accent" @click="addWheel">＋ 添加</text>
      </view>
      <view v-for="(w, i) in wheel" :key="i" class="row between item">
        <input :value="w" @blur="editWheel(i, $event.detail.value)" class="inp" />
        <text class="muted" @click="wheel.splice(i, 1)">删除</text>
      </view>
      <text class="muted">改完自动下发；最多 8 项。</text>
    </view>

    <!-- 氛围灯 -->
    <view id="sec-lamp" class="card">
      <text>氛围灯 / 应援灯</text>
      <view class="row effects">
        <text v-for="(e, i) in effects" :key="i" class="chip"
              :class="{ on: effect === i }" @click="pickEffect(i)">{{ e.name }}</text>
      </view>
      <view class="row swatches">
        <view v-for="c in colors" :key="c" class="sw" :style="{ background: c }" @click="pickColor(c)"></view>
      </view>
      <view class="row between">
        <text class="muted">亮度</text>
        <slider :value="brightness" :min="10" :max="100" style="flex:1;margin-left:12px"
                @change="onBrightness" />
        <text class="accent">{{ brightness }}</text>
      </view>
      <text class="muted">在设备氛围灯卡上单击切换效果。</text>
    </view>

    <!-- 木鱼（只读展示） -->
    <view class="card row between">
      <text>木鱼功德</text>
      <text class="accent">{{ realMerit }}</text>
    </view>
  </view>
</template>

<script>
import { setWheel, setLamp, setKey, setNotice, setTimer } from '../../utils/protocol.js'
import { send, state } from '../../utils/ble.js'

export default {
  data() {
    return {
      notice: '',
      effect: 1,
      hidKey: 0,
      timerMin: 25,
      color: '#FFC24B',
      brightness: 80,
      hidKeys: [
        { name: '音量+', icon: 'key_vol_up' },
        { name: '音量-', icon: 'key_vol_down' },
        { name: '下一曲', icon: 'key_page' },
        { name: '上一曲', icon: 'key_page' },
        { name: '相机', icon: 'key_camera' },
      ],
      timerPresets: [
        { name: '25分钟', v: 25 }, { name: '45分钟', v: 45 },
        { name: '5分钟', v: 5 }, { name: '90分钟', v: 90 },
      ],
      effects: [
        { name: '纯色', v: 0 }, { name: '呼吸', v: 1 }, { name: '跑马', v: 2 },
        { name: '渐变', v: 3 }, { name: '彩虹', v: 4 }, { name: '脉冲', v: 5 },
      ],
      colors: ['#FFC24B', '#4ADE80', '#60A5FA', '#F472B6', '#FFFFFF', '#FF6B6B'],
      wheel: ['今天吃火锅', '加个鸡腿', '再来一次'],
    }
  },
  computed: {
    realMerit() {
      return state.status && state.status.merit != null ? state.status.merit : 0
    },
  },
  onLoad(options) {
    if (options && options.card) {
      setTimeout(() => {
        uni.pageScrollTo({ selector: '#sec-' + options.card, duration: 200, fail: () => {} })
      }, 300)
    }
  },
  methods: {
    pickHid(i) {
      this.hidKey = i
      send(setKey(i)).catch(() => {})
    },
    pickTimer(min) {
      this.timerMin = min
      send(setTimer(min * 60)).catch(() => {})
    },
    sendNotice() {
      if (!this.notice) return uni.showToast({ title: '写点什么', icon: 'none' })
      send(setNotice(this.notice)).then(() => {
        uni.showToast({ title: '已发送', icon: 'none' })
        this.notice = ''
      }).catch(e => uni.showToast({ title: e.message, icon: 'none' }))
    },
    addWheel() {
      if (this.wheel.length < 8) this.wheel.push('新选项')
      else return uni.showToast({ title: '最多 8 项', icon: 'none' })
      send(setWheel(this.wheel)).catch(() => {})
    },
    editWheel(i, v) {
      this.wheel[i] = v
      send(setWheel(this.wheel)).catch(() => {})
    },
    pickEffect(i) {
      this.effect = i
      this.pushLamp()
    },
    pickColor(c) {
      this.color = c
      this.pushLamp()
    },
    onBrightness(e) {
      this.brightness = e.detail.value
      this.pushLamp()
    },
    pushLamp() {
      const rgb = parseInt(this.color.slice(1), 16)
      send(setLamp(this.effect, rgb, this.brightness)).catch(() => {})
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.card { margin-bottom: 16px; }
.item { margin-top: 10px; }
.inp { border-bottom: 1px solid #333B4A; padding: 6px 0; margin-right: 12px; }
.effects { margin-top: 12px; flex-wrap: wrap; }
.chip {
  padding: 6px 12px; margin: 0 8px 8px 0; border-radius: 14px;
  background: #232936; color: #8A94A6; font-size: 13px;
}
.chip.on { background: #FFC24B; color: #1A1206; }
.kchip { display: flex; align-items: center; }
.kico { width: 18px; height: 18px; margin-right: 4px; }
.swatches { margin-top: 12px; }
.sw { width: 36px; height: 36px; border-radius: 18px; margin-right: 12px; }
</style>
