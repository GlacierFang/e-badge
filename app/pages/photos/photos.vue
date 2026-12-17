<template>
  <view class="page">
    <view class="row between card">
      <text>轮播间隔</text>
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
      长按图片可删除。圆形遮罩在裁剪页完成，压缩到 15~30KB 再下发。
    </view>
  </view>
</template>

<script>
export default {
  data() {
    return { interval: 15, photos: [] }
  },
  methods: {
    pick() {
      uni.navigateTo({ url: '/pages/crop/crop' })
    },
    onInterval(e) {
      this.interval = e.detail.value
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
