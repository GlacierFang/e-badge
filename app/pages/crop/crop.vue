<template>
  <view class="page">
    <!-- 240x240 画布 + 完全重合的圆环（就是设备圆屏的可视范围） -->
    <view class="stage">
      <view class="frame"
            @touchstart="onStart"
            @touchmove="onMove"
            @touchend="onEnd"
            @touchcancel="onEnd">
        <canvas canvas-id="c" id="c" class="cv"></canvas>
        <view class="ring"></view>
      </view>
    </view>

    <!-- 操作区 -->
    <view class="card">
      <text class="t-title">调整</text>
      <view class="row between slider-row">
        <text class="t-sub">缩放</text>
        <slider class="sl" :value="zoomPct" :min="100" :max="400" @changing="onSlider" @change="onSlider" />
        <text class="accent zh">{{ zoomPct }}%</text>
      </view>
    </view>

    <!-- 说明区：和操作区分开，不再挤在同一张卡片里 -->
    <view class="card">
      <text class="t-body">怎么用</text>
      <text class="t-sub">单指拖动、双指捏合；黄圈就是设备圆屏看到的范围。</text>
    </view>

    <view class="card row between">
      <text class="t-body">输出 240x240 JPG</text>
      <text :class="size > 60 ? 'warn' : 'accent'">预计 {{ size }}KB</text>
    </view>

    <view class="row btns">
      <view class="btn ghost flex" @click="pick">换图</view>
      <view class="btn flex" @click="send">下发到设备</view>
    </view>

    <view v-if="sending" class="card">
      <text class="t-body">传输中 {{ progress }}%</text>
      <progress :percent="progress" activeColor="#FFD98E" />
    </view>
    <view v-if="msg" class="card" :class="msg.includes('失败') || msg.includes('错误') ? 'warn' : 'accent'">
      <text class="t-body">{{ msg }}</text>
    </view>
  </view>
</template>

<script>
import { send, sendOnce, state, maxChunkPayload, onPacket, offPacket } from '../../utils/ble.js'
import { PKG, encode, utf8Encode, photoList } from '../../utils/protocol.js'
import { crc32 } from '../../utils/crc32.js'
import { readFileBytes, saveFile, toAbsolutePath, compressToBytes } from '../../utils/file.js'

const W = 240
function dist2(dx, dy) { return Math.sqrt(dx * dx + dy * dy) }

export default {
  data() {
    return {
      src: '',
      imgW: 0,
      imgH: 0,
      zoom: 1,
      zoomPct: 100,
      panX: 0,
      panY: 0,
      size: 0,
      sending: false,
      progress: 0,
      msg: '',
    }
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
              this.imgW = info.width
              this.imgH = info.height
              this.zoom = 1
              this.zoomPct = 100
              this.panX = 0
              this.panY = 0
              this.size = Math.max(6, Math.round((info.width * info.height) / 9000))
              this.draw()
            },
          })
        },
      })
    },

    /* 当前缩放/平移下，画布坐标里的图片尺寸 */
    drawSize() {
      const base = W / Math.min(this.imgW, this.imgH)
      return { dw: this.imgW * base * this.zoom, dh: this.imgH * base * this.zoom }
    },
    clampPan() {
      if (!this.imgW) return
      const { dw, dh } = this.drawSize()
      const mx = Math.max(0, (dw - W) / 2)
      const my = Math.max(0, (dh - W) / 2)
      this.panX = Math.max(-mx, Math.min(mx, this.panX))
      this.panY = Math.max(-my, Math.min(my, this.panY))
    },
    /* 重画到画布。
     * cb：绘制完成的回调。
     *
     * **时序很重要**：uni-app 的 ctx.draw() 是异步的（把绘制指令发给视图层执行），
     * App 端必须在 ctx.draw() 的回调里再调 canvasToTempFilePath，
     * 否则导出时画布还没画完 —— 表现就是导出失败、或者回调根本不触发，
     * 页面永远卡在「传输中 0%」。 */
    draw(cb) {
      const ctx = uni.createCanvasContext('c', this)
      ctx.clearRect(0, 0, W, W)
      if (!this.src || !this.imgW) { ctx.draw(false, cb); return }
      this.clampPan()
      const { dw, dh } = this.drawSize()
      const dx = W / 2 - dw / 2 + this.panX
      const dy = W / 2 - dh / 2 + this.panY
      ctx.drawImage(this.src, dx, dy, dw, dh)
      ctx.draw(false, cb)
    },

    /* ---- 手势：单指拖动 / 双指捏合 ---- */
    onStart(e) {
      const ts = e.touches || []
      if (ts.length >= 2) {
        this._startDist = dist2(ts[0].clientX - ts[1].clientX, ts[0].clientY - ts[1].clientY)
        this._startZoom = this.zoom
        this._startPanX = this.panX
        this._startPanY = this.panY
      } else if (ts.length === 1) {
        this._startDist = 0
        this._sx = ts[0].clientX
        this._sy = ts[0].clientY
        this._startPanX = this.panX
        this._startPanY = this.panY
      }
    },
    onMove(e) {
      const ts = e.touches || []
      if (ts.length >= 2) {
        const d = dist2(ts[0].clientX - ts[1].clientX, ts[0].clientY - ts[1].clientY)
        if (!this._startDist) {
          this._startDist = d
          this._startZoom = this.zoom
          return
        }
        this.zoom = Math.min(4, Math.max(1, this._startZoom * d / this._startDist))
        this.zoomPct = Math.round(this.zoom * 100)
        this.draw()
      } else if (ts.length === 1 && !this._startDist) {
        this.panX = this._startPanX + (ts[0].clientX - this._sx)
        this.panY = this._startPanY + (ts[0].clientY - this._sy)
        this.draw()
      }
    },
    onEnd() {
      this._startDist = 0
    },
    onSlider(e) {
      this.zoomPct = e.detail.value
      this.zoom = Math.max(1, this.zoomPct / 100)
      this.draw()
    },

    /* 导出 + 分包下发 */
    send() {
      if (!this.src) return (this.msg = '先选一张图')
      if (!state.connected) return (this.msg = '设备未连接')
      console.log('[ebadge][crop] send() 开始，src=' + (this.src ? '有' : '无'))
      this.sending = true
      this.progress = 0
      this.msg = ''
      state.imgProgress = null   /* 清掉上一张的回执，别把旧的当成这次的 */
      this._exported = false      /* 防止 canvas 回调与超时兜底各发一次 */
      this._sent = false           /* 本次下发只允许发一次（见 sendBytes） */
      this._exported2 = false
      this._compressTried = false  /* 非 JPEG 时才换 uni.compressImage 重来一次 */
      this._exportTry = 0         /* canvas 导出重试次数 */
      this._outPath = ''          /* 真正导出的（裁剪后的）文件路径 */
      this._retried = false       /* 是否已经自动重传过 */
      this._try = 0               /* 自动重试次数（最多 2 次） */
      this._bytes = null          /* 留一份字节，整张重传时用 */
      /* 兜底：某些 App 端机型上 canvasToTempFilePath 的回调**根本不触发**，
       * 表现就是永远卡在「传输中 0%」。3 秒还没结果就改走 compressImage。 */
      this._exportTimer = setTimeout(() => {
        if (this._exported) return
        console.log('[ebadge][crop] canvas 导出超时（3s 无回调），改走 compressImage')
        this.fallbackExport()
      }, 3000)
      /* 先重画一次并等绘制完成，再导出 ——
       * 用户拖动/缩放时 draw() 可能正在排队，直接导出会拿到半成品或空图。 */
      this.draw(() => {
        if (this._exported) return
        this.exportCanvas()
      })
    },
    /* 导出画布 = 用户在预览圈里看到的那张裁剪图。
     * 导出的文件 = 上传的文件 = 本地缩略图，三者必须是同一张图。 */
    exportCanvas() {
      uni.canvasToTempFilePath({
        canvasId: 'c',
        destWidth: 240,
        destHeight: 240,
        fileType: 'jpg',
        quality: 0.85,
        success: res => {
          if (this._exported) return
          this._exported = true
          clearTimeout(this._exportTimer)
          console.log('[ebadge][crop] canvasToTempFilePath 成功 ' + res.tempFilePath)
          this.readAndSend(res.tempFilePath)
        },
        fail: e => {
          if (this._exported) return
          this._exported = true
          clearTimeout(this._exportTimer)
          console.log('[ebadge][crop] canvasToTempFilePath 失败：' + ((e && (e.errMsg || e.message)) || e))
          this.fallbackExport()
        },
      }, this)
    },
    /* 回退导出：重画一次画布再导。
     * **不是**拿原图去压 —— 原图是方的，和预览圈里看到的裁剪结果不是一回事。 */
    fallbackExport() {
      if (this._exportTry >= 2) {
        this.fail('裁剪导出失败，请重试')
        return
      }
      this._exportTry++
      this._exported = false
      console.log('[ebadge][crop] 重画后再次导出（第 ' + this._exportTry + ' 次）')
      this.draw(() => this.exportCanvas())
    },
    /* 读本地图片文件 -> 发元数据 -> 分片 */
    readAndSend(path) {
      /* 记下真正上传的那个文件（裁剪后的），本地缩略图就用它 */
      this._outPath = path
      /* canvas 导出给的是相对路径（_doc/...），转成绝对路径更稳 */
      /* 总超时：任何一级静默不回调，8 秒后也要有个了断，不能永远停在 0% */
      this._readTimer = setTimeout(() => {
        console.log('[ebadge][crop] 读图超时（8s），改走 native 读裁剪后的图')
        compressToBytes(toAbsolutePath(this._outPath))
          .then(bytes => this.sendBytes(bytes))
          .catch(e2 => {
            console.log('[ebadge][crop] native 读裁剪图也失败：' + ((e2 && e2.message) || e2))
            this.fail('读取裁剪后的图片失败')
          })
      }, 8000)
      readFileBytes(toAbsolutePath(path))
        .then(bytes => {
          clearTimeout(this._readTimer)
          console.log('[ebadge][crop] readFile 成功，字节数 ' + bytes.length)
          this.sendBytes(bytes)
        })
        .catch(e => {
          clearTimeout(this._readTimer)
          console.log('[ebadge][crop] 读图/下发失败：' + ((e && (e.errMsg || e.message)) || e))
          this.fail((e && (e.message || e.errMsg)) || '下发失败')
        })
    },
    /* 字节 -> 发元数据 -> 分片 */
    async sendBytes(bytes, isRetry) {
      /* 互斥：主路径和兜底路径可能都拿到字节（比如主路径慢，兜底先到了）。
       * 只允许发一次 —— 否则设备端 photo_begin 被重置、收到两套分片，图必坏。
       * isRetry=true 是「设备没确认后自动整张重传」，允许重发。 */
      if (this._sent && !isRetry) {
        console.log('[ebadge][crop] 已经发过了，忽略这次重复下发')
        return
      }
      this._sent = true
      if (!bytes || !bytes.length) {
        this._sent = false
        this.fail('读到的图片是空的')
        return
      }
      /* 自检：设备端的解码器（TJpgDec）**只认 JPEG**。
       * 而部分平台的 canvasToTempFilePath 会忽略 fileType:'jpg'，实际输出 PNG ——
       * 那样文件在设备上存得进去（CRC 也过），但画出来是空白/解码失败。
       * 所以发之前先看文件头：FFD8 才是 JPEG。 */
      const isJpeg = bytes.length > 3 && bytes[0] === 0xFF && bytes[1] === 0xD8
      if (!isJpeg) {
        console.log('[ebadge][crop] 文件头不是 JPEG（' +
          (bytes.length > 8 ? bytes[0].toString(16) + ' ' + bytes[1].toString(16) : '太短') +
          '），改用 uni.compressImage 重新导出')
        this._sent = false
        if (this._compressTried) {
          this.fail('导出的不是 JPEG，设备解码不了')
          return
        }
        this._compressTried = true
        this.exportViaCompress(this._outPath)
        return
      }
      console.log('[ebadge][crop] 准备下发，字节数 ' + bytes.length)
      this._bytes = bytes
      const name = 'p' + Date.now().toString(36).slice(-7) + '.jpg'
      const meta = { name, size: bytes.length, crc32: crc32(bytes) }
      /* 写通道预热：官方文档说部分机型「订阅通知后立刻写」会报 10008。
       * 这里在正式下发前先发一个 PING（幂等、能重试），
       * 别让第一片去扛机型问题 —— 这是「要点好几次才传上去」的根因之一。 */
      try {
        await sendOnce(encode(PKG.PING, new Uint8Array(0)))
        console.log('[ebadge][crop] 写通道预热完成')
      } catch (e) {
        console.warn('[ebadge][crop] 写通道预热失败（不致命）：' + ((e && (e.errMsg || e.message)) || e))
      }
      sendOnce(encode(PKG.SET_IMG_META, utf8Encode(JSON.stringify(meta))))
        .then(async () => {
          console.log('[ebadge][crop] SET_IMG_META 已发出')
          /* 关键：meta 之后**必须等设备说「就绪」**再推分片。
           * 设备端 photo_begin() 里的 fopen(tmpimg.bin,"wb") 第一次要分配 FAT 簇链，
           * 几百毫秒内 flash 一直在写、CPU 处于停顿状态 —— 这段时间空口收不到包。
           * 之前我们 meta 一发完就立刻推片，正好撞进这个窗口：片被丢掉 ->
           * ATT 写超时 -> 「传输中断」-> 用户再点一次（那时簇链已分配、不再停顿）就成功了。
           * 新固件在 photo_begin() 成功后回一条 0x04（status=0, written=0）当「就绪」，
           * 收到就立刻开传；旧固件没有这条信号，就等满 1.5 秒照发（兼容）。 */
          await this.waitReady(1500)
          this.chunk(bytes, name)
        })
        .catch(e => {
          console.log('[ebadge][crop] SET_IMG_META 失败：' + ((e && (e.errMsg || e.message)) || e))
          this.fail(e.message || '下发失败')
        })
    },
    /* 兜底：uni.compressImage 把原图压成 240x240 再下发。
     * 再不行才用 native compressToBytes（它真机上各种 src 都超时，最后才试）。 */
    exportViaCompress(srcPath) {
      if (this._exported2) return
      this._exported2 = true
      /* 压的是**裁剪后**那张（画布导出可能不是 JPEG），
       * 绝不能压原图 —— 那样传上去的是方的，和预览里看到的不一样。 */
      console.log('[ebadge][crop] 兜底：uni.compressImage 压裁剪后的图')
      uni.compressImage({
        src: srcPath || this.src,
        quality: 85,
        success: r => this.readAndSend2(r.tempFilePath),
        fail: e => {
          console.log('[ebadge][crop] compressImage 也失败：' + ((e && (e.errMsg || e.message)) || e))
          /* 最后再试 native 压裁剪后的图 */
          compressToBytes(srcPath || this.src)
            .then(bytes => this.sendBytes(bytes))
            .catch(e2 => {
              console.log('[ebadge][crop] native 压原图也失败：' + ((e2 && e2.message) || e2))
              this.fail('导出图片失败')
            })
        },
      })
    },
    readAndSend2(path) {
      readFileBytes(toAbsolutePath(path))
        .then(bytes => {
          console.log('[ebadge][crop] compressImage 路径读取成功，字节数 ' + bytes.length)
          this.sendBytes(bytes)
        })
        .catch(e => {
          console.log('[ebadge][crop] compressImage 路径也失败：' + ((e && (e.errMsg || e.message)) || e))
          this.fail((e && (e.message || e.errMsg)) || '下发失败')
        })
    },
    chunk(bytes, name) {
      const CHUNK = maxChunkPayload()   /* 按协商后的 MTU 算：MTU-3(ATT)-7(包头) */
      let off = 0
      let seq = 0
      const step = () => {
        if (off >= bytes.length) {
          /* 字节发完了，但**不代表设备收对了**。
           * 等设备的 0x04 回执：status=1 才算真正存成功（CRC 已校验通过），
           * status=2 是失败。等不到回执就去问设备「图库里到底有没有这张」。 */
          this.waitConfirm(name)
          return
        }
        const end = Math.min(off + CHUNK, bytes.length)
        const slice = bytes.slice(off, end)
        /* 分片**不能重试**：设备端是追加写，重发同一片会写两遍 -> CRC 作废 */
        sendOnce(encode(PKG.IMG_CHUNK, slice, seq++))
          .then(() => {
            /* 等设备把这片**真的写进 FAT**再发下一片。
             * 固件 handle_chunk() 是「先 photo_write() 落盘，再回 0x04」，
             * 所以这条回执（written = 已收字节数）就是落盘 ACK。
             * 用它定速 = 一次只有一片在飞，队列永远不堆：
             *   之前固定 30ms 一片 -> 塞得比 FAT 写快 -> 队列堆满 -> 背压 -> 写超时 -> 整张作废
             * 现在速度由设备决定，实测 15KB 大约 1~2 秒。 */
            return this.waitAck(end, 4000)
          })
          .then(() => {
            off = end
            this.progress = Math.round((off / bytes.length) * 100)
            setTimeout(step, 10)
          })
          .catch(e => {
            console.log('[ebadge][crop] 分片失败：' + ((e && (e.errMsg || e.message)) || e))
            this.retryOrFail(e.message || '传输中断')
          })
      }
      step()
    },
    /* 等设备的落盘 ACK：0x04 回执里的 written（已收字节数）长到 target 为止。
     * 超时 = 这一片没被确认（可能回执丢了，也真没写进去）——
     * 不重发这一片（重发会写两遍、CRC 作废），交给整张重传兜底。 */
    waitAck(target, timeoutMs) {
      return new Promise((resolve, reject) => {
        let done = false
        let timer = null
        const finish = (ok) => {
          if (done) return
          done = true
          if (timer) clearTimeout(timer)
          try { offPacket(onPkt) } catch (e) { /* ignore */ }
          if (ok) resolve()
          else reject(new Error('设备没有确认这一片'))
        }
        const onPkt = (pkt) => {
          if (!pkt || pkt.type !== PKG.IMG_PROGRESS || !pkt.payload) return
          const w = pkt.payload[1] | (pkt.payload[2] << 8) | (pkt.payload[3] << 16)
          if (w >= target) finish(true)
        }
        /* 回执可能刚好在注册监听之前就到了（ble.js 里 state.imgProgress 记着最新值） */
        const cur = state.imgProgress
        if (cur && cur.written >= target) { finish(true); return }
        timer = setTimeout(() => {
          console.log('[ebadge][crop] 等落盘回执超时（' + timeoutMs + 'ms），目标 ' + target)
          finish(false)
        }, timeoutMs)
        try { onPacket(onPkt) } catch (e) { finish(false) }
      })
    },
    /* 等设备回执（0x04）：1=已存好 2=失败 */
    waitConfirm(name) {
      const deadline = Date.now() + 4000
      const tick = () => {
        const p = state.imgProgress
        if (p && p.status === 1) {
          this.finishOk(name)
          return
        }
        if (p && p.status === 2) {
          this.retryOrFail('设备校验未通过（图片没存上）')
          return
        }
        if (Date.now() > deadline) {
          /* 没收到成功回执。回执是通知，队列一满就丢（设备侧 ble.c 只打了个 warning），
           * 所以「没收到回执」不等于「没传上去」—— 去问设备图库名单，名单说了算。 */
          this.verifyByList(name)
          return
        }
        setTimeout(tick, 200)
      }
      tick()
    },
    /* 传成功了：收尾 */
    finishOk(name) {
      this.progress = 100
      this.sending = false
      this.msg = '已保存到设备'
      /* 缩略图用**裁剪后**的那张（= 设备上的那张），不是原图 */
      this.rememberLocal(name, this._outPath || this.src)
      state.imgProgress = null
    },
    /* 用设备图库名单核实这张图到底在不在：
     * 在 -> 其实传成功了（只是回执丢了）；不在 -> 才判失败。 */
    verifyByList(name) {
      let done = false
      let timer = null
      const finish = (ok) => {
        if (done) return
        done = true
        if (timer) clearTimeout(timer)
        try { offPacket(onPkt) } catch (e) { /* ignore */ }
        if (ok) {
          console.log('[ebadge][crop] 名单里找到了这张图 -> 判定为已保存')
          this.finishOk(name)
        } else {
          this.retryOrFail('设备一直没确认，可能没收到')
        }
      }
      const onPkt = (pkt) => {
        if (!pkt || pkt.type !== PKG.PHOTO_LIST || !pkt.json) return
        const names = (pkt.json.names || '').split(',').filter(x => x)
        if (names.indexOf(name) >= 0) finish(true)
      }
      timer = setTimeout(() => {
        console.log('[ebadge][crop] 名单里没有这张图 -> 判定为失败')
        finish(false)
      }, 2500)
      try { onPacket(onPkt) } catch (e) { /* ignore */ }
      send(photoList(0)).catch(e => {
        console.log('[ebadge][crop] 拉图库名单失败：' + ((e && (e.errMsg || e.message)) || e))
      })
    },
    /* 等设备的「就绪」信号：0x04 回执 status=0 且 written=0 = 文件已建好、可以发片。
     * 超时（旧固件没有这条信号）就按 timeoutMs 返回，照发。 */
    waitReady(timeoutMs) {
      return new Promise(resolve => {
        let done = false
        const finish = () => {
          if (done) return
          done = true
          clearTimeout(timer)
          try { offPacket(onPkt) } catch (e) { /* ignore */ }
          resolve()
        }
        const onPkt = (pkt) => {
          if (!pkt || pkt.type !== PKG.IMG_PROGRESS || !pkt.payload) return
          const st = pkt.payload[0]
          const w = pkt.payload[1] | (pkt.payload[2] << 8) | (pkt.payload[3] << 16)
          if (st === 0 && w === 0) {
            console.log('[ebadge][crop] 设备已就绪，开始发片')
            finish()
          }
        }
        const timer = setTimeout(() => {
          console.log('[ebadge][crop] 没等到就绪信号（' + timeoutMs + 'ms），照发')
          finish()
        }, timeoutMs)
        try { onPacket(onPkt) } catch (e) { /* ignore */ }
      })
    },
    /* 失败后自动整张重传（最多 2 次），用户不用再点。
     * 重传是安全的：设备端 photo_begin() 会 fopen(...,"wb") 重新开始写，
     * 分片从 0 重发，不会把上一遍的残留追加进去。 */
    retryOrFail(reason) {
      if (this._try < 2 && this._bytes) {
        this._try++
        this.msg = reason + '，正在自动重传（' + this._try + '/2）'
        console.log('[ebadge][crop] ' + reason + ' -> 自动整张重传第 ' + this._try + ' 次')
        this._sent = false
        this.progress = 0
        state.imgProgress = null
        setTimeout(() => this.sendBytes(this._bytes, true), 800)
        return
      }
      this.fail(reason)
    },
    /* 记下本地缩略：uni 临时文件会被系统清理，复制一份到持久目录再记路径 */
    rememberLocal(name, path) {
      /* 用 uni.saveFile 把临时文件移到持久目录（App 端支持）。
       * 原来的 copyFile 走 plus.io.copyTo，实测「目标路径不存在」会失败。 */
      saveFile(path)
        .then(p => this.saveThumb(name, p))
        .catch(e => {
          console.log('[ebadge][crop] 存本地缩略失败：' + ((e && (e.errMsg || e.message)) || e))
          this.saveThumb(name, path)
        })
    },
    saveThumb(name, path) {
      try {
        const raw = uni.getStorageSync('ebadge_local_photos') || {}
        raw[name] = path
        uni.setStorageSync('ebadge_local_photos', raw)
      } catch (e) { /* ignore */ }
    },
    fail(msg) {
      this.sending = false
      this.msg = msg
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.stage { display: flex; justify-content: center; margin: 12px 0; }
.frame { position: relative; width: 240px; height: 240px; }
.cv { display: block; width: 240px; height: 240px; }
.ring {
  position: absolute; left: 0; top: 0; width: 240px; height: 240px;
  border-radius: 50%; border: 2px solid #FFD98E; box-sizing: border-box;
  pointer-events: none;
}
.slider-row { min-height: 56px; }
.sl { flex: 1; margin: 0 12px; }
.zh { width: 48px; text-align: right; }
.btns { margin-top: 4px; }
.flex { flex: 1; text-align: center; margin: 0 4px; }
.warn { color: #C96A6A; }
</style>
