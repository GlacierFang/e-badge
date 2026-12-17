<template>
  <view class="page">
    <!-- 圆形遮罩实时预览 -->
    <view class="stage">
      <view class="mask">
        <image v-if="src" class="img" :src="src" mode="aspectFill" :style="style" />
        <view class="ring"></view>
      </view>
    </view>

    <view class="card row between">
      <text class="muted">输出尺寸 240×240</text>
      <text :class="size > 60 ? 'warn' : 'accent'">预计 {{ size }}KB</text>
    </view>

    <view class="row btns">
      <view class="btn ghost flex" @click="pick">换图</view>
      <view class="btn flex" @click="send">下发到设备</view>
    </view>

    <view v-if="progress > 0" class="card">
      <text>传输中 {{ progress }}%</text>
      <progress :percent="progress" activeColor="#FFC24B" />
    </view>
  </view>
</template>

<script>
import { state, send } from '../../utils/ble.js'
import { PKG, encode } from '../../utils/protocol.js'

export default {
  data() {
    return { src: '', scale: 1, offsetX: 0, offsetY: 0, size: 0, progress: 0 }
  },
  computed: {
    style() {
      return 'transform: scale(' + this.scale + ') translate(' + this.offsetX + 'px,' + this.offsetY + 'px);'
    },
  },
  methods: {
    pick() {
      uni.chooseImage({
        count: 1,
        success: res => {
          this.src = res.tempFilePaths[0]
          uni.getImageInfo({
            src: this.src,
            success: info => {
              // 预估压缩后大小：240x240 JPG 经验值 ~18KB
              this.size = Math.max(6, Math.round((info.width * info.height) / 8000))
            },
          })
        },
      })
    },
    async send() {
      if (!this.src) return uni.showToast({ title: '先选一张图', icon: 'none' })
      if (!state.connected) return uni.showToast({ title: '设备未连接', icon: 'none' })
      // 实际流程：canvas 圆形裁剪 -> 压缩 240x240 JPG -> BLE 分包直写 LittleFS
      uni.showToast({ title: '裁剪与下发流程待接实现', icon: 'none' })
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.stage { display: flex; justify-content: center; margin: 16px 0; }
.mask { width: 240px; height: 240px; position: relative; overflow: hidden; border-radius: 50%; }
.img { width: 240px; height: 240px; }
.ring { position: absolute; left: 0; top: 0; width: 240px; height: 240px; border-radius: 50%; border: 2px solid #FFC24B; }
.btns { margin-top: 16px; }
.flex { flex: 1; text-align: center; margin: 0 4px; }
.warn { color: #FF6B6B; }
</style>
