<template>
  <view class="page">
    <!-- 循环池勾选 -->
    <view class="card">
      <text>循环池（只让常关注的卡进单键循环）</text>
      <checkbox-group @change="onMask">
        <view v-for="c in cards" :key="c.id" class="row item">
          <label class="row">
            <checkbox :value="c.id" :value="c.id" :checked="mask & (1 << c.id)" />
            <text style="margin-left:8px">{{ c.name }}</text>
          </label>
        </view>
      </checkbox-group>
    </view>

    <!-- 木鱼 -->
    <view class="card row between">
      <text>木鱼功德</text>
      <text class="accent">{{ merit }}</text>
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
      <text>氛围灯</text>
      <view class="row swatches">
        <view v-for="c in colors" :key="c" class="sw" :style="{ background: c }" @click="setColor(c)"></view>
      </view>
    </view>
  </view>
</template>

<script>
import { setCardsMask, setWheel } from '../../utils/protocol.js'
import { send, state } from '../../utils/ble.js'

export default {
  data() {
    return {
      mask: 0b000011111,
      merit: 0,
      wheel: ['今天吃火锅', '加个鸡腿', '再来一次'],
      color: '#FFC24B',
      colors: ['#FFC24B', '#4ADE80', '#60A5FA', '#F472B6', '#FFFFFF'],
      cards: [
        { id: 0, name: '图库' }, { id: 1, name: '时钟' }, { id: 2, name: '天气' },
        { id: 3, name: '二维码' }, { id: 4, name: '木鱼' }, { id: 5, name: '转盘' },
        { id: 6, name: '氛围灯' }, { id: 7, name: '遥控器' }, { id: 8, name: '通知' },
      ],
    }
  },
  methods: {
    onMask(e) {
      let m = 0
      e.detail.value.forEach(v => { m |= 1 << v })
      this.mask = m
      send(setCardsMask(m, 15)).catch(() => {})
    },
    addWheel() {
      if (this.wheel.length < 16) this.wheel.push('新选项')
      send(setWheel(this.wheel)).catch(() => {})
    },
    editWheel(i, v) {
      this.wheel[i] = v
      send(setWheel(this.wheel)).catch(() => {})
    },
    setColor(c) {
      this.color = c
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.card { margin-bottom: 16px; }
.item { margin-top: 10px; }
.inp { flex: 1; border-bottom: 1px solid #333B4A; padding: 6px 0; margin-right: 12px; }
.swatches { margin-top: 12px; }
.sw { width: 36px; height: 36px; border-radius: 18px; margin-right: 12px; }
</style>
