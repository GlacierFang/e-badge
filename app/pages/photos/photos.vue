<template>
  <view class="page">
    <view class="row between card">
      <text>图片切换间隔</text>
      <slider :value="interval" :min="5" :max="300" @change="onInterval" style="flex:1;margin-left:16px" />
      <text class="accent">{{ interval }}s</text>
    </view>

    <view class="grid">
      <view v-for="(p, i) in photos" :key="i" class="cell">
        <image class="circle thumb" :src="p" mode="aspectFill" @longpress="remove(p, i)" />
      </view>
      <view class="cell">
        <view class="circle thumb add" @click="pick">＋</view>
      </view>
    </view>

    <view class="card muted tip">
      照片在手机端就裁成圆形，设备上铺满整块圆屏。单击设备可手动切下一张。
    </view>
  </view>
</template>

<script>
import { send } from '../../utils/ble.js'
import { setCardsMask } from '../../utils/protocol.js'

export default {
  data() {
    return { interval: 15, photos: [], mask: 0b000011111 }
  },
  methods: {
    pick() {
      uni.navigateTo({ url: '/pages/crop/crop' })
    },
    onInterval(e) {
      this.interval = e.detail.value
      // 间隔随 SET_CARDS_MASK 一起下发（协议里那个 u16 就是图库图片切换间隔）
      send(setCardsMask(this.mask, this.interval)).catch(() => {})
    },
    remove(p, i) {
      uni.showModal({
        title: '删除这张图？',
        success: r => {
          if (r.confirm) this.photos.splice(i, 1)
        },
      })
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.grid { display: flex; flex-wrap: wrap; margin-top: 16px; }
.cell { width: 33.33%; text-align: center; margin-bottom: 16px; }
.thumb { width: 96px; height: 96px; }
.add { border: 2px dashed #333B4A; color: #8A94A6; font-size: 28px; }
.tip { font-size: 12px; margin-top: 8px; }
</style>
