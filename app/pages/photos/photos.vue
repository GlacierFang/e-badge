<template>
  <view class="page">
    <view class="row between card">
      <text>图片切换间隔</text>
      <slider :value="interval" :min="5" :max="300" style="flex:1;margin-left:16px" @change="onInterval" />
      <text class="accent">{{ interval }}s</text>
    </view>

    <view class="row between card">
      <text>设备上的图片</text>
      <text class="muted">{{ deviceNames.length }} 张</text>
    </view>

    <view class="grid">
      <view v-for="(p, i) in deviceNames" :key="p" class="cell">
        <image class="circle thumb" :src="localThumb(p)" mode="aspectFill" @longpress="remove(p, i)" />
        <text class="name muted">{{ p }}</text>
      </view>
      <view v-if="!deviceNames.length" class="cell empty">
        <view class="circle thumb add" @click="pick">＋</view>
        <text class="name muted">还没有图片</text>
      </view>
    </view>

    <view class="card">
      <view class="row between">
        <text>上传新图片</text>
        <view class="accent" @click="pick">去相册选一张 ＋</view>
      </view>
      <text class="muted">照片在手机端裁成圆形，压缩成 240x240 JPG 后直传设备。</text>
    </view>
  </view>
</template>

<script>
import { send, state, onPacket, offPacket } from '../../utils/ble.js'
import { setCardsMask, delPhoto } from '../../utils/protocol.js'

const LOCAL_KEY = 'ebadge_local_photos'

export default {
  data() {
    return {
      interval: 15,
      mask: 0b000011111,
      deviceNames: [],
      local: {},        // name -> 本地缩略路径
    }
  },
  created() {
    this._onPkt = pkt => { if (pkt && pkt.type === 0x09) this.sync() }
    onPacket(this._onPkt)
  },
  beforeDestroy() {
    if (this._onPkt) offPacket(this._onPkt)
  },
  onShow() {
    this.sync()
  },
  methods: {
    /* 设备上报的图片名 + 本地缩略，两者对上才显示图 */
    sync() {
      const st = state.status || {}
      const names = (st.names || '').split(',').filter(x => x)
      this.deviceNames = names
      try {
        const raw = uni.getStorageSync(LOCAL_KEY)
        this.local = raw || {}
      } catch (e) {
        this.local = {}
      }
    },
    localThumb(name) {
      return this.local[name] || ''
    },
    pick() {
      uni.navigateTo({ url: '/pages/crop/crop' })
    },
    onInterval(e) {
      this.interval = e.detail.value
      send(setCardsMask(this.mask, this.interval)).catch(() => {})
    },
    remove(name, i) {
      uni.showModal({
        title: '删除这张图？',
        content: name,
        success: r => {
          if (!r.confirm) return
          send(delPhoto(name)).then(() => {
            uni.showToast({ title: '已删除', icon: 'none' })
            setTimeout(() => this.sync(), 500)
          }).catch(e => uni.showToast({ title: e.message, icon: 'none' }))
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
.cell.empty { opacity: 0.7; }
.thumb { width: 96px; height: 96px; }
.add { border: 2px dashed #333B4A; color: #8A94A6; font-size: 28px; }
.name { font-size: 11px; display: block; margin-top: 4px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.tip { font-size: 12px; margin-top: 8px; }
</style>
