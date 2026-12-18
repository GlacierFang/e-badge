<template>
  <view class="page">
    <!-- 圆形遮罩实时预览 -->
    <view class="stage">
      <canvas canvas-id="c" id="c" class="cv"></canvas>
      <view class="mask"></view>
    </view>

    <view class="card row between">
      <text class="muted">输出 240x240 JPG</text>
      <text :class="size > 60 ? 'warn' : 'accent'">预计 {{ size }}KB</text>
    </view>

    <view class="row btns">
      <view class="btn ghost flex" @click="pick">换图</view>
      <view class="btn flex" @click="send">下发到设备</view>
    </view>

    <view v-if="sending" class="card">
      <text>传输中 {{ progress }}%</text>
      <progress :percent="progress" activeColor="#FFC24B" />
    </view>
    <view v-if="msg" class="card" :class="msg.includes('失败') || msg.includes('错误') ? 'warn' : 'accent'">
      <text>{{ msg }}</text>
    </view>
  </view>
</template>

<script>
import { send, state, maxChunkPayload } from '../../utils/ble.js'
import { PKG, encode } from '../../utils/protocol.js'
import { crc32 } from '../../utils/crc32.js'



export default {
  data() {
    return { src: '', size: 0, sending: false, progress: 0, msg: '' }
  },
  onLoad() {
    this.pick()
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
              this.size = Math.max(6, Math.round((info.width * info.height) / 9000))
              this.draw()
            },
          })
        },
      })
    },
    /* 把原图居中裁成圆形 240x240 画到 canvas */
    draw() {
      const ctx = uni.createCanvasContext('c', this)
      const W = 240
      ctx.clearRect(0, 0, W, W)
      uni.getImageInfo({
        src: this.src,
        success: info => {
          const side = Math.min(info.width, info.height)
          const sx = (info.width - side) / 2
          const sy = (info.height - side) / 2
          ctx.save()
          ctx.beginPath()
          ctx.arc(W / 2, W / 2, W / 2, 0, Math.PI * 2)
          ctx.clip()
          ctx.drawImage(this.src, sx, sy, side, side, 0, 0, W, W)
          ctx.restore()
          ctx.draw(false)
        },
      })
    },
    /* 导出 + 分包下发 */
    send() {
      if (!this.src) return (this.msg = '先选一张图')
      if (!state.connected) return (this.msg = '设备未连接')
      this.sending = true
      this.progress = 0
      this.msg = ''
      uni.canvasToTempFilePath({
        canvasId: 'c',
        destWidth: 240,
        destHeight: 240,
        fileType: 'jpg',
        quality: 0.8,
        success: res => {
          uni.getFileSystemManager().readFile({
            filePath: res.tempFilePath,
            success: file => {
              const bytes = new Uint8Array(file.data)
              const name = 'p_' + Date.now() + '.jpg'
              const meta = {
                name,
                size: bytes.length,
                crc32: crc32(bytes),
              }
              send(encode(PKG.SET_IMG_META, new TextEncoder().encode(JSON.stringify(meta))))
                .then(() => this.chunk(bytes, name))
                .catch(e => this.fail(e.message || '下发失败'))
            },
            fail: e => this.fail('读取文件失败'),
          })
        },
        fail: () => this.fail('导出图片失败'),
      })
    },
    chunk(bytes, name) {
      const CHUNK = maxChunkPayload()   /* 按协商后的 MTU 算：MTU-3(ATT)-7(包头) */
      let off = 0
      let seq = 0
      const step = () => {
        if (off >= bytes.length) {
          this.progress = 100
          this.sending = false
          this.msg = '已下发 ' + name
          this.rememberLocal(name, this.src)
          return
        }
        const end = Math.min(off + CHUNK, bytes.length)
        const slice = bytes.slice(off, end)
        send(encode(PKG.IMG_CHUNK, slice, seq++))
          .then(() => {
            off = end
            this.progress = Math.round((off / bytes.length) * 100)
            setTimeout(step, 30)
          })
          .catch(e => this.fail(e.message || '传输中断'))
      }
      step()
    },
    /* 记下本地缩略路径：图库页按名字对上就能显示缩略图 */
    rememberLocal(name, path) {
      try {
        const raw = uni.getStorageSync('ebadge_local_photos') || {}
        raw[name] = path
        uni.setStorageSync('ebadge_local_photos', raw)
      } catch (e) { /* 存不了也不影响下发 */ }
    },
    fail(msg) {
      this.sending = false
      this.msg = '失败：' + msg
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.stage { display: flex; justify-content: center; margin: 16px 0; position: relative; }
.cv { width: 240px; height: 240px; }
.mask {
  position: absolute; left: 50%; top: 16px; margin-left: -120px;
  width: 240px; height: 240px; border-radius: 50%;
  border: 2px solid #FFC24B; pointer-events: none;
}
.btns { margin-top: 16px; }
.flex { flex: 1; text-align: center; margin: 0 4px; }
.warn { color: #FF6B6B; }
</style>
