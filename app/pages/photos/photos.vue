<template>
  <view class="page">
    <!-- 设备上的图库 -->
    <view class="card">
      <view class="row between">
        <text class="t-title">设备上的图片</text>
        <text class="t-sub">{{ countText() }}</text>
      </view>

      <!-- 有图：缩略图网格（长按删除） -->
      <view v-if="deviceNames.length" class="grid">
        <view v-for="(p, i) in deviceNames" :key="p" class="cell">
          <image class="circle thumb" :src="thumb(p)" mode="aspectFill" @longpress="remove(p, i)" @error="onThumbErr(p)" />
          <text class="name ell">{{ p }}</text>
          <text v-if="thumbState[p]" class="hint">{{ thumbState[p] }}</text>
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
        <view class="row">
          <input class="num" type="number" v-model="intervalText" @blur="commitInterval" />
          <text class="t-sub">秒</text>
        </view>
      </view>
      <view class="chips">
        <view v-for="s in presets" :key="s"
              class="chip2" :class="interval === s ? 'chip2 on' : 'chip2'"
              @click="setInterval(s)">{{ s }}</view>
      </view>
      <text class="t-tiny">设备在图库卡上每隔这段时间自动换下一张。</text>
    </view>

    <!-- 版本对照：一眼看出设备上跑的固件、App 里跑的代码是哪个版本 -->
    <view class="card">
      <text class="t-tiny">设备固件 {{ fw || '未知' }} · App {{ APP_BUILD }}</text>
    </view>
  </view>
</template>

<script>
import { send, state, onPacket, offPacket } from '../../utils/ble.js'
import { setGalleryInterval, delPhoto, photoList, photoReq } from '../../utils/protocol.js'
import { writePersistent, removePersistent } from '../../utils/file.js'
import { APP_BUILD } from '../../utils/build.js'

const LOCAL_KEY = 'ebadge_local_photos'
const PAGE_SIZE = 12
const READ_CHUNK = 480      /* 一次向设备要多少字节（设备会按协商后的 MTU 收窄） */
const READ_TIMEOUT = 4000   /* 一段多久没回来就重问 */

export default {
  data() {
    return {
      interval: 15,
      intervalText: '15',
      presets: [5, 10, 15, 30, 60, 120, 300],
      fw: '',              // 设备固件版本（来自设备状态包）
      APP_BUILD: APP_BUILD, /* 模板里要用：模块常量必须挂到 data 上，
                              否则 Vue 报 "APP_BUILD is not defined on the instance" */
      deviceNames: [],
      total: 0,
      free: -1,        // 还能存几张（设备 0x09 状态里的 free，按 16KB/张估）
      local: {},        // name -> 本地缩略路径
      thumbs: {},       // name -> 设备回传的真实图片（data URL）
      thumbState: {},   // name -> '读取中' | '失败'
      fetching: {},    // name -> 正在读回中
      pending: null,   // 当前在读的那一张 { name, off, chunks }
      pendingTimer: null,
      lastPhotos: -1,  // 上次看到的设备图库张数（变了才重拉名单）
    }
  },
  created() {
    this._onPkt = pkt => {
      if (!pkt) return
      if (pkt.type === 0x09) {
        if (pkt.json && pkt.json.fw) this.fw = pkt.json.fw
        if (pkt.json && pkt.json.free != null) this.free = pkt.json.free
        /* 设备状态包（0x09）每 5 秒来一次（心跳）。只在**图库张数变了**时才重拉名单 ——
         * 否则固件每 5 秒就会收到一个 0x20，白白刷屏。 */
        const n = pkt.json && pkt.json.photos
        if (n != null && n !== this.lastPhotos) {
          this.lastPhotos = n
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
    if (state.status && state.status.free != null) this.free = state.status.free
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
        this.pruneLocal()
        this.fetchNextThumb()
      }
    },
    /* 从设备读回图片（一次一张，读完再下一张 —— 设备端是单队列） */
    fetchNextThumb() {
      if (this.pending) return
      for (let i = 0; i < this.deviceNames.length; i++) {
        const nm = this.deviceNames[i]
        /* 本机已有缓存（上传时存的或上次读回存的）就不再向设备要 */
        if (!nm || this.thumbs[nm] || this.local[nm] || this.fetching[nm]) continue
        this.fetching[nm] = true
        this.thumbState = Object.assign({}, this.thumbState, { [nm]: '读取中' })
        this.pending = { name: nm, off: 0, chunks: [] }
        this.requestChunk()
        return
      }
    },
    requestChunk() {
      const pend = this.pending
      if (!pend) return
      if (this.pendingTimer) clearTimeout(this.pendingTimer)
      /* 一段时间没回音就重问这一段（别把整张图卡死） */
      this.pendingTimer = setTimeout(() => {
        if (this.pending === pend) {
          console.log('[ebadge][photos] 读回超时，重问 offset=' + pend.off)
          this.requestChunk()
        }
      }, READ_TIMEOUT)
      send(photoReq(pend.name, pend.off, READ_CHUNK)).catch(e => {
        console.log('[ebadge][photos] 读回图片失败：' + ((e && (e.errMsg || e.message)) || e))
        if (this.pendingTimer) { clearTimeout(this.pendingTimer); this.pendingTimer = null }
        this.fetching[pend.name] = false
        this.pending = null
        this.thumbState = Object.assign({}, this.thumbState, { [pend.name]: '失败' })
      })
    },
    /* 设备回传的一段：payload = offset(4B LE) + total(4B LE) + 图片字节 */
    onPhotoData(pkt) {
      const p = pkt.payload
      const pend = this.pending
      if (!p || p.length < 8 || !pend) return
      if (this.pendingTimer) { clearTimeout(this.pendingTimer); this.pendingTimer = null }
      const off = p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24)
      const total = p[4] | (p[5] << 8) | (p[6] << 16) | (p[7] << 24)
      const n = p.length - 8
      if (n > 0) pend.chunks.push(p.slice(8))
      pend.off = off + n
      if (total > 0 && pend.off >= total) {
        /* 收齐了（按设备给的总字节数判定，不靠短包猜） */
        this.pending = null
        this.fetching[pend.name] = false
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
          /* 读回来的真图存一份到本机（_doc/ebadge_thumbs），下次进页面直接显示 */
          writePersistent(bytes, pend.name)
            .then(p => this.rememberLocalThumb(pend.name, p))
            .catch(e => console.log('[ebadge][photos] 缓存缩略图失败：' + ((e && (e.message || e.errMsg)) || e)))
          if (b64) {
            this.thumbs = Object.assign({}, this.thumbs, {
              [pend.name]: 'data:image/jpeg;base64,' + b64,
            })
            /* 读回来了：清掉状态标记（缩略图已经是设备上那张裁剪后的图） */
            const st = Object.assign({}, this.thumbState)
            delete st[pend.name]
            this.thumbState = st
          }
        }
        setTimeout(() => this.fetchNextThumb(), 30)
      } else {
        if (n <= 0) {
          /* 设备说这段读不到（文件没了？）：停，别死循环 */
          this.pending = null
          this.fetching[pend.name] = false
          this.thumbState = Object.assign({}, this.thumbState, { [pend.name]: '失败' })
        } else {
          this.requestChunk()
        }
      }
    },
    countText() {
      let s = this.deviceNames.length + ' / ' + this.total + ' 张'
      if (this.free >= 0) s += ' · 还能存约 ' + this.free + ' 张'
      return s
    },
    /* 把读回的缩略图记进本机缓存表 */
    rememberLocalThumb(name, path) {
      try {
        const raw = uni.getStorageSync(LOCAL_KEY) || {}
        raw[name] = path
        uni.setStorageSync(LOCAL_KEY, raw)
      } catch (e) { /* ignore */ }
      this.local = Object.assign({}, this.local, { [name]: path })
    },
    /* 以设备名单为准：名单里没有的本机缓存清掉（图上删了 / 重刷固件清空图库） */
    pruneLocal() {
      const keep = {}
      this.deviceNames.forEach(n => { keep[n] = true })
      const stale = Object.keys(this.local).filter(n => !keep[n])
      if (!stale.length) return
      const next = Object.assign({}, this.local)
      stale.forEach(n => {
        const p = next[n]
        delete next[n]
        removePersistent(p)
      })
      this.local = next
      try { uni.setStorageSync(LOCAL_KEY, next) } catch (e) { /* ignore */ }
      console.log('[ebadge][photos] 清理失效本地缩略图：' + stale.length + ' 张')
    },
    /* 本地缓存文件读不出来（被清数据/换手机）-> 丢掉这条缓存，重新从设备读 */
    onThumbErr(name) {
      if (!name || !this.local[name]) return
      const next = Object.assign({}, this.local)
      delete next[name]
      this.local = next
      try { uni.setStorageSync(LOCAL_KEY, next) } catch (e) { /* ignore */ }
      const th = Object.assign({}, this.thumbs)
      delete th[name]
      this.thumbs = th
      this.fetchNextThumb()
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
    /* 轮播间隔：A 方案 = 常用档位按钮 + 数字输入框 */
    setInterval(s) {
      this.interval = s
      this.intervalText = String(s)
      send(setGalleryInterval(this.interval)).catch(() => {})
    },
    commitInterval() {
      let v = parseInt(this.intervalText, 10)
      if (!v || v < 1) v = 15
      if (v > 3600) v = 3600
      this.interval = v
      this.intervalText = String(v)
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
.hint { font-size: 11px; color: #C9A96B; display: block; margin-top: 2px; }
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
.chips { display: flex; flex-wrap: wrap; margin: 10px 0 6px; }
.chip2 {
  padding: 6px 12px; margin: 0 8px 8px 0; border-radius: 16px;
  background: #F4EFF6; color: #6A6280; font-size: 13px;
}
.chip2.on { background: #FFD98E; color: #B07C14; }
.num {
  width: 64px; height: 32px; padding: 0 8px; margin-right: 6px;
  border-radius: 8px; background: #F4EFF6; color: #4B4459;
  font-size: 14px; text-align: right;
}
</style>
