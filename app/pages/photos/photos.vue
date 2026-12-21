<template>
  <view class="page">
    <!-- 设备上的图库 -->
    <view class="card">
      <view class="row between">
        <text class="t-title">设备上的图片</text>
        <text class="t-sub">{{ deviceNames.length }} / {{ total }} 张</text>
      </view>

      <!-- 有图：缩略图网格（长按删除） -->
      <view v-if="deviceNames.length" class="grid">
        <view v-for="(p, i) in deviceNames" :key="p" class="cell">
          <image class="circle thumb" :src="thumb(p)" mode="aspectFill" @longpress="remove(p, i)" />
          <text class="name ell">{{ p }}</text>
        </view>
      </view>

      <!-- 空态：引导 + 按钮放一起，不再拆成两块 -->
      <view v-else class="empty">
        <view class="circle add">＋</view>
        <text class="t-sub">设备上还没有图片</text>
        <text class="t-tiny">选一张照片，裁成圆形后下发到设备</text>
        <view class="btn mt" @click="pick">去相册选一张</view>
      </view>
    </view>

    <!-- 上传入口（有图时也在这） -->
    <view class="card row between">
      <text class="t-body">上传新图片</text>
      <view class="chip" @click="pick">＋ 去相册选一张</view>
    </view>

    <!-- 轮播间隔 -->
    <view class="card">
      <view class="row between">
        <text class="t-body">轮播间隔</text>
        <text class="t-sub">{{ interval }} 秒</text>
      </view>
      <slider :value="interval" :min="5" :max="300" class="sl" @change="onInterval" />
      <text class="t-tiny">设备在图库卡上每隔这段时间自动换下一张。</text>
    </view>
  </view>
</template>

<script>
import { send, state, onPacket, offPacket } from '../../utils/ble.js'
import { setGalleryInterval, delPhoto, photoList, photoReq } from '../../utils/protocol.js'

const LOCAL_KEY = 'ebadge_local_photos'
const PAGE_SIZE = 12
const READ_CHUNK = 480      /* 一次向设备要多少字节（单包上限 490，留协议头） */

export default {
  data() {
    return {
      interval: 15,
      deviceNames: [],
      total: 0,
      local: {},        // name -> 本地缩略路径
      thumbs: {},       // name -> 设备回传的真实图片（data URL）
      _fetching: {},    // name -> 正在读回中
      _pending: null,   // 当前在读的那一张 { name, off, chunks }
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
      } else if (pkt.type === 0x22) {
        this.onPhotoData(pkt)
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
      } else {
        this.fetchNextThumb()
      }
    },
    /* 从设备读回图片（一次一张，读完再下一张 —— 设备端是单队列） */
    fetchNextThumb() {
      if (this._pending) return
      for (let i = 0; i < this.deviceNames.length; i++) {
        const nm = this.deviceNames[i]
        if (!nm || this.thumbs[nm] || this._fetching[nm]) continue
        this._fetching[nm] = true
        this._pending = { name: nm, off: 0, chunks: [] }
        this.requestChunk()
        return
      }
    },
    requestChunk() {
      const pend = this._pending
      if (!pend) return
      send(photoReq(pend.name, pend.off, READ_CHUNK)).catch(e => {
        console.log('[ebadge][photos] 读回图片失败：' + ((e && (e.errMsg || e.message)) || e))
        this._fetching[pend.name] = false
        this._pending = null
      })
    },
    /* 设备回传的一段：payload = offset(4B LE) + 图片字节 */
    onPhotoData(pkt) {
      const p = pkt.payload
      const pend = this._pending
      if (!p || p.length < 4 || !pend) return
      const n = p.length - 4
      if (n > 0) pend.chunks.push(p.slice(4))
      pend.off += n
      if (n < READ_CHUNK) {
        /* 读完了（短包 = 到文件尾） */
        this._pending = null
        this._fetching[pend.name] = false
        const total = pend.chunks.reduce((a, c) => a + c.length, 0)
        if (total > 0) {
          const bytes = new Uint8Array(total)
          let o = 0
          pend.chunks.forEach(c => { bytes.set(c, o); o += c.length })
          let b64 = ''
          try {
            b64 = uni.arrayBufferToBase64(bytes.buffer)
          } catch (e) {
            b64 = ''
          }
          if (b64) {
            this.thumbs = Object.assign({}, this.thumbs, {
              [pend.name]: 'data:image/jpeg;base64,' + b64,
            })
          }
        }
        setTimeout(() => this.fetchNextThumb(), 30)
      } else {
        this.requestChunk()
      }
    },
    localThumb(name) {
      return this.local[name] || ''
    },
    /* 缩略图：优先用设备回传的真实图片，本地副本只作兜底 */
    thumb(name) {
      return this.thumbs[name] || this.local[name] || ''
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
.grid { display: flex; flex-wrap: wrap; margin-top: 14px; }
.cell { width: 33.33%; text-align: center; margin-bottom: 14px; }
.thumb { width: 92px; height: 92px; background: #F4EFF6; }
.name {
  font-size: 12px; color: #A29AB0; display: block; margin-top: 6px;
  overflow: hidden; text-overflow: ellipsis; white-space: nowrap;
}
.empty { padding: 10px 0 4px; }
.add {
  width: 92px; height: 92px; margin: 0 auto 10px;
  border: 2px dashed #E0D7E4; color: #A8A0B6; font-size: 28px;
}
.mt { margin-top: 16px; }
.chip {
  padding: 8px 14px; border-radius: 18px;
  background: #FFF0CF; color: #B07C14; font-size: 13px;
}
.sl { margin: 10px 0 4px; }
</style>
