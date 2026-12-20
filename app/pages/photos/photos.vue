<template>
  <view class="page">
    <view class="card row between">
      <text>图片切换间隔</text>
      <slider :value="interval" :min="5" :max="300" style="flex:1;margin-left:16px" @change="onInterval" />
      <text class="accent">{{ interval }}s</text>
    </view>

    <view class="card row between">
      <text>设备上的图片</text>
      <text class="muted">{{ deviceNames.length }} / {{ total }} 张</text>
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
      <text class="muted">照片在手机端裁成圆形，压缩成 240x240 JPG 后直传设备；长按缩略图可删除。</text>
    </view>
  </view>
</template>

<script>
import { send, state, onPacket, offPacket } from '../../utils/ble.js'
import { setGalleryInterval, delPhoto, photoList } from '../../utils/protocol.js'

const LOCAL_KEY = 'ebadge_local_photos'
const PAGE_SIZE = 12

export default {
  data() {
    return {
      interval: 15,
      deviceNames: [],
      total: 0,
      local: {},        // name -> 本地缩略路径
      _lastPhotos: -1,  // 上次看到的设备图库张数（变了才重拉名单）
    }
  },
  created() {
    this._onPkt = pkt => {
      if (!pkt) return
      if (pkt.type === 0x09) {
        /* 设备状态包（0x09）每 5 秒来一次（心跳）。只在**图库张数变了**时才重拉名单 ——
         * 否则固件每 5 秒就会收到一个 0x20，白白刷屏。 */
        const n = pkt.json && pkt.json.photos
        if (n != null && n !== this._lastPhotos) {
          this._lastPhotos = n
          this.sync()
        }
      } else if (pkt.type === 0x20) {
        this.onListPacket(pkt)
      }
    }
    onPacket(this._onPkt)
  },
  beforeDestroy() {
    if (this._onPkt) offPacket(this._onPkt)
  },
  onShow() {
    this.sync()
  },
  methods: {
    /* 设备名单分页拉取（每页 12 个）；本地缩略按名字对上 */
    sync() {
      try {
        const raw = uni.getStorageSync(LOCAL_KEY)
        this.local = raw || {}
      } catch (e) {
        this.local = {}
      }
      this.deviceNames = []
      this.total = 0
      this.fetchPage(0)
    },
    fetchPage(page) {
      send(photoList(page)).catch(() => {})
    },
    onListPacket(pkt) {
      const j = pkt.json
      if (!j) return
      const names = (j.names || '').split(',').filter(x => x)
      this.deviceNames = this.deviceNames.concat(names)
      this.total = j.total != null ? j.total : this.deviceNames.length
      if (this.deviceNames.length < this.total) {
        this.fetchPage(Math.floor(this.deviceNames.length / PAGE_SIZE))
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
      send(setGalleryInterval(this.interval)).catch(() => {})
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
.name { font-size: 12px; display: block; margin-top: 4px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
</style>
