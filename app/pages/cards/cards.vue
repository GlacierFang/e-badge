<template>
  <view class="page">
    <!-- 通知文本 -->
    <view id="sec-notify" class="card">
      <text>发一条通知（显示在通知卡）</text>
      <input v-model="notice" class="inp" placeholder="例如：今天也要好好吃饭" maxlength="30" />
      <view class="btn" @click="sendNotice">发送</view>
      <text class="muted">最多一行（约 12 个汉字）；生僻字可能显示不出来。</text>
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
      <text class="muted">在设备氛围灯卡上单击切换效果；倒计时档位在设备上长按切换。</text>
    </view>
  </view>
</template>

<script>
import { setLamp, setNotice } from '../../utils/protocol.js'
import { send } from '../../utils/ble.js'

/* 通知单行宽 240 - 左右各 14 = 212px：汉字 17px、ASCII 9px */
const NOTICE_MAX_W = 212
function textWidth(s) {
  let w = 0
  for (const ch of String(s)) w += ch.charCodeAt(0) < 0x80 ? 9 : 17
  return w
}

export default {
  data() {
    return {
      notice: '',
      effect: 1,
      color: '#FFC24B',
      brightness: 80,
      effects: [
        { name: '纯色', v: 0 }, { name: '呼吸', v: 1 }, { name: '跑马', v: 2 },
        { name: '渐变', v: 3 }, { name: '彩虹', v: 4 }, { name: '脉冲', v: 5 },
      ],
      colors: ['#FFC24B', '#4ADE80', '#60A5FA', '#F472B6', '#FFFFFF', '#FF6B6B'],
    }
  },
  methods: {
    sendNotice() {
      const t = (this.notice || '').trim()
      if (!t) return uni.showToast({ title: '写点什么', icon: 'none' })
      if (textWidth(t) > NOTICE_MAX_W) {
        return uni.showToast({ title: '太长了，最多约 12 个汉字', icon: 'none' })
      }
      send(setNotice(t)).then(() => {
        uni.showToast({ title: '已发送', icon: 'none' })
        this.notice = ''
      }).catch(e => uni.showToast({ title: e.message, icon: 'none' }))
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
.inp { border-bottom: 1px solid #2A2C33; padding: 6px 0; margin-right: 12px; }
.effects { margin-top: 12px; flex-wrap: wrap; }
.chip {
  padding: 6px 12px; margin: 0 8px 8px 0; border-radius: 14px;
  background: #22242A; color: #8E919B; font-size: 13px;
}
.chip.on { background: #FFC24B; color: #1A1206; }
.swatches { margin-top: 12px; }
.sw { width: 36px; height: 36px; border-radius: 18px; margin-right: 12px; }
</style>
