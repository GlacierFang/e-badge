<template>
  <view class="page">
    <!-- 循环池勾选 -->
    <view class="card">
      <text>循环池（只让常关注的卡进单键循环）</text>
      <checkbox-group @change="onMask">
        <view v-for="c in cards" :key="c.id" class="row item">
          <label class="row">
            <checkbox :value="c.id" :checked="mask & (1 << c.id)" />
            <text style="margin-left:8px">{{ c.name }}</text>
          </label>
        </view>
      </checkbox-group>
    </view>

    <!-- 木鱼 -->
    <view class="card row between">
      <text>木鱼功德</text>
      <text class="accent">{{ realMerit }}</text>
    </view>

    <!-- 遥控器 -->
    <view class="card">
      <text>遥控器当前键</text>
      <view class="row effects">
        <text v-for="(k, i) in hidKeys" :key="i" class="chip"
              :class="{ on: hidKey === i }" @click="pickHid(i)">{{ k.name }}</text>
      </view>
      <text class="muted">设备的按键会把这个键发给手机（音量/上下曲/相机）。</text>
    </view>

    <!-- 倒计时 -->
    <view class="card">
      <text>倒计时时长</text>
      <view class="row effects">
        <text v-for="m in timerPresets" :key="m.v" class="chip"
              :class="{ on: timerMin === m.v }" @click="pickTimer(m.v)">{{ m.name }}</text>
      </view>
      <text class="muted">设备上单击开始/暂停，双击回菜单。</text>
    </view>

    <!-- 通知文本 -->
    <view class="card">
      <text>发一条通知（显示在通知卡）</text>
      <input v-model="notice" class="inp" placeholder="例如：今天也要好好吃饭" />
      <view class="btn" @click="sendNotice">发送</view>
    </view>

    <!-- 转盘选项 -->
    <view class="card">
      <view class="row between">
        <text>转盘选项</text>
        <text class="accent" @click="addWheel">＋ 添加</text>
      </view>
      <view v-for="(w, i) in wheel" :key="i" class="row between item">
        <input :value="w" @blur="editWheel(i, $event.detail.value)" class="inp" />
        <text class="muted" @click="wheel.splice(i, 1)">删除</text>
      </view>
    </view>

    <!-- 氛围灯 -->
    <view class="card">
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
    </view>
  </view>
</template>

<script>
import { setCardsMask, setWheel, setLamp, setKey, setNotice, setTimer } from '../../utils/protocol.js'
import { send, state } from '../../utils/ble.js'

export default {
  data() {
    return {
      mask: 0b000011111,
      merit: 0,
      notice: '',
      effect: 1,
      hidKey: 4,
      timerMin: 25,
      color: '#FFC24B',
      brightness: 80,
      hidKeys: [
        { name: '音量+', v: 0 }, { name: '音量-', v: 1 },
        { name: '下一曲', v: 2 }, { name: '上一曲', v: 3 }, { name: '相机', v: 4 },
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
      cards: [
        { id: 0, name: '图库' }, { id: 1, name: '时钟' }, { id: 2, name: '天气' },
        { id: 3, name: '二维码' }, { id: 4, name: '木鱼' }, { id: 5, name: '转盘' },
        { id: 6, name: '氛围灯' }, { id: 7, name: '遥控器' }, { id: 8, name: '通知' },
        { id: 9, name: '倒计时' }, { id: 10, name: '日历' },
      ],
    }
  },
  computed: {
    realMerit() {
      return state.status && state.status.merit != null ? state.status.merit : this.merit
    },
  },
  methods: {
    onMask(e) {
      let m = 0
      e.detail.value.forEach(v => { m |= 1 << v })
      this.mask = m
      send(setCardsMask(m, 15)).catch(() => {})
    },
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
      if (this.wheel.length < 16) this.wheel.push('新选项')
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
.swatches { margin-top: 12px; }
.sw { width: 36px; height: 36px; border-radius: 18px; margin-right: 12px; }
</style>
