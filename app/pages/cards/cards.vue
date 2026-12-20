<template>
  <view class="page">
    <view class="card">
      <text class="t-title">氛围灯</text>
      <text class="t-tiny">颜色和亮度在这里设；设备上单击只切换效果。彩虹走自带色相环，不吃这里的颜色。</text>

      <!-- 效果 -->
      <view class="row effects">
        <text v-for="(e, i) in effects" :key="i" class="chip"
              :class="{ on: effect === i }" @click="pickEffect(i)">{{ e.name }}</text>
      </view>

      <!-- 颜色 -->
      <text class="t-sub mt">颜色</text>
      <view class="row swatches">
        <view v-for="c in colors" :key="c" class="sw" :style="{ background: c }"
             :class="{ on: color === c }" @click="pickColor(c)"></view>
      </view>

      <!-- 亮度 -->
      <view class="row between mt">
        <text class="t-sub">亮度</text>
        <text class="accent num">{{ brightness }}</text>
      </view>
      <slider :value="brightness" :min="10" :max="100" class="sl" @change="onBrightness" />
    </view>

    <view class="card">
      <text class="t-tiny">没连上时这里的设置不会生效；连上后会自动重新推送一次。</text>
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
      colors: ['#FFC24B', '#7FD6B0', '#8FB8F0', '#FFA8C0', '#FFFFFF', '#FF9B9B'],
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
.mt { margin-top: 14px; }
.effects { margin-top: 16px; flex-wrap: wrap; }
.chip {
  padding: 8px 14px; margin: 0 8px 8px 0; border-radius: 18px;
  background: #F4EFF6; color: #8C849C; font-size: 13px;
}
.chip.on { background: #FFD98E; color: #4B4459; }
.swatches { margin-top: 10px; }
.sw {
  width: 40px; height: 40px; border-radius: 20px; margin-right: 12px;
  border: 2px solid transparent;
}
.sw.on { border-color: #4B4459; }
.num { width: 40px; text-align: right; }
.sl { margin: 8px 0 2px; }
</style>
