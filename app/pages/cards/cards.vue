<template>
  <view class="page">
    <!-- 氛围灯 -->
    <view class="card">
      <text class="t-title">氛围灯</text>
      <text class="t-tiny">颜色和亮度在这里设；设备上单击只切换效果（纯色 / 呼吸 / 跑马 / 渐变 / 彩虹 / 脉冲）。彩虹走自带色相环，不吃这里的颜色。</text>
      <view class="row effects">
        <text v-for="(e, i) in effects" :key="i" class="chip"
              :class="{ on: effect === i }" @click="pickEffect(i)">{{ e.name }}</text>
      </view>
      <view class="row swatches">
        <view v-for="c in colors" :key="c" class="sw" :style="{ background: c }" @click="pickColor(c)"></view>
      </view>
      <view class="row between">
        <text class="t-sub">亮度</text>
        <slider :value="brightness" :min="10" :max="100" class="sl" @change="onBrightness" />
        <text class="accent num">{{ brightness }}</text>
      </view>
      <text class="t-tiny">设备没连上时这里改不动；连上后再点一次即可。</text>
    </view>
  </view>
</template>

<script>
import { setLamp } from '../../utils/protocol.js'
import { send, state, onPacket, offPacket } from '../../utils/ble.js'

const LAMP_KEY = 'ebadge_lamp'

export default {
  data() {
    return {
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
  onShow() {
    /* 读回上次设好的灯效；连着设备就立刻同步一次（换 App / 重连后设备不会自己记住） */
    try {
      const saved = uni.getStorageSync(LAMP_KEY)
      if (saved) {
        this.effect = saved.effect != null ? saved.effect : this.effect
        this.color = saved.color || this.color
        this.brightness = saved.brightness != null ? saved.brightness : this.brightness
      }
    } catch (e) { /* 没存过就用默认值 */ }
    /* 这里**不**主动下发：进了页面就覆盖设备端的灯效选择没道理。
     * 连接建立时 push.js 会推一次；用户在这里改了颜色/亮度才下发。 */
  },
  created() {
    /* 设备上报的状态里带真实灯效 —— 设备端按键切了效果，这里跟着变 */
    this._onPkt = pkt => {
      if (!pkt || pkt.type !== 0x09 || !pkt.json) return
      const s = pkt.json
      if (s.lamp != null) this.effect = s.lamp
      if (s.lampBrightness != null) this.brightness = s.lampBrightness
      if (s.lampColor != null) {
        const v = s.lampColor
        const hex = '#' + [ (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF ]
          .map(n => n.toString(16).padStart(2, '0')).join('')
        this.color = hex
      }
    }
    onPacket(this._onPkt)
  },
  beforeDestroy() {
    if (this._onPkt) offPacket(this._onPkt)
  },
  methods: {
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
      if (!state.connected) {
        uni.showToast({ title: '设备未连接', icon: 'none' })
        return
      }
      this.saveLamp()
      const rgb = parseInt(this.color.slice(1), 16)
      send(setLamp(this.effect, rgb, this.brightness)).catch(() => {
        uni.showToast({ title: '下发失败，设备可能刚断开', icon: 'none' })
      })
    },
    saveLamp() {
      try {
        uni.setStorageSync(LAMP_KEY, {
          effect: this.effect, color: this.color, brightness: this.brightness,
        })
      } catch (e) { /* 存不了也不影响下发 */ }
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.card { margin-bottom: 16px; }
.effects { margin-top: 12px; flex-wrap: wrap; }
.chip {
  padding: 6px 12px; margin: 0 8px 8px 0; border-radius: 14px;
  background: #22242A; color: #8E919B; font-size: 13px;
}
.chip.on { background: #FFC24B; color: #1A1206; }
.swatches { margin-top: 12px; }
.sw { width: 36px; height: 36px; border-radius: 18px; margin-right: 12px; }
.sl { flex: 1; margin: 0 12px; }
.num { width: 40px; text-align: right; }
</style>
