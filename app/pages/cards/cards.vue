<template>
  <view class="page">
    <!-- 氛围灯 / 应援灯 -->
    <view class="card">
      <text class="t-title">氛围灯 / 应援灯</text>
      <view class="row effects">
        <text v-for="(e, i) in effects" :key="i" class="chip"
              :class="{ on: effect === i }" @click="pickEffect(i)">{{ e.name }}</text>
      </view>
      <view class="row swatches">
        <view v-for="c in colors" :key="c" class="sw" :style="{ background: c }" @click="pickColor(c)"></view>
      </view>
      <view class="row between">
        <text class="t-sub">亮度</text>
        <slider :value="brightness" :min="10" :max="100" class="sl" @change="onBrightness" />
        <text class="accent num">{{ brightness }}</text>
      </view>
      <text class="t-tiny">在设备氛围灯卡上单击切换效果；倒计时档位在设备上长按切换。</text>
    </view>

    <!-- 二维码（传图） -->
    <view class="card">
      <text class="t-title">二维码</text>
      <text class="t-sub">上传一张二维码图片：合成 240×240 白底、二维码 168×168 居中，显示在设备的「二维码」卡。</text>
      <view class="btn" @click="pickQr">{{ qrBusy ? '上传中…' : '选择二维码图片并上传' }}</view>
      <text v-if="qrMsg" class="t-tiny">{{ qrMsg }}</text>
      <canvas canvas-id="qrc" id="qrc" class="qrcv"></canvas>
    </view>
  </view>
</template>

<script>
import { setLamp, PKG, encode, utf8Encode } from '../../utils/protocol.js'
import { send, maxChunkPayload, state } from '../../utils/ble.js'
import { crc32 } from '../../utils/crc32.js'

export default {
  data() {
    return {
      effect: 1,
      color: '#FFC24B',
      brightness: 80,
      qrBusy: false,
      qrMsg: '',
      effects: [
        { name: '纯色', v: 0 }, { name: '呼吸', v: 1 }, { name: '跑马', v: 2 },
        { name: '渐变', v: 3 }, { name: '彩虹', v: 4 }, { name: '脉冲', v: 5 },
      ],
      colors: ['#FFC24B', '#4ADE80', '#60A5FA', '#F472B6', '#FFFFFF', '#FF6B6B'],
    }
  },
  methods: {
    pickEffect(i) {
      this.effect = i
      this.pushLamp()
    },
    pickColor(c) {
      this.color = c
      this.pushLamp()
    },
    onBrightness(e) {
      this.brightness = e.detail.value
      this.pushLamp()
    },
    pushLamp() {
      const rgb = parseInt(this.color.slice(1), 16)
      send(setLamp(this.effect, rgb, this.brightness)).catch(() => {})
    },

    /* ---- 二维码：选图 -> 合成 240x240 白底(二维码 168 居中) -> 以 qr.jpg 上传 ---- */
    pickQr() {
      if (this.qrBusy) return
      if (!state.connected) return (this.qrMsg = '设备未连接')
      uni.chooseImage({
        count: 1,
        success: res => this.composeQr(res.tempFilePaths[0]),
      })
    },
    composeQr(src) {
      this.qrBusy = true
      this.qrMsg = '合成中…'
      const ctx = uni.createCanvasContext('qrc', this)
      ctx.setFillStyle('#FFFFFF')
      ctx.fillRect(0, 0, 240, 240)
      ctx.drawImage(src, 36, 36, 168, 168)
      ctx.draw(false, () => {
        uni.canvasToTempFilePath({
          canvasId: 'qrc',
          destWidth: 240,
          destHeight: 240,
          fileType: 'jpg',
          quality: 0.92,
          success: r => this.uploadQr(r.tempFilePath),
          fail: () => this.qrDone('合成二维码图片失败'),
        }, this)
      })
    },
    uploadQr(path) {
      uni.getFileSystemManager().readFile({
        filePath: path,
        success: file => {
          const bytes = new Uint8Array(file.data)
          const meta = { name: 'qr.jpg', size: bytes.length, crc32: crc32(bytes) }
          send(encode(PKG.SET_IMG_META, utf8Encode(JSON.stringify(meta))))
            .then(() => this.qrChunk(bytes))
            .catch(e => this.qrDone('发送失败：' + ((e && (e.errMsg || e.message)) || '未知')))
        },
        fail: () => this.qrDone('读取文件失败'),
      })
    },
    qrChunk(bytes) {
      const CHUNK = maxChunkPayload()
      let off = 0
      let seq = 0
      const step = () => {
        if (off >= bytes.length) return this.qrDone('二维码已上传')
        const end = Math.min(off + CHUNK, bytes.length)
        send(encode(PKG.IMG_CHUNK, bytes.slice(off, end), seq++))
          .then(() => { off = end; setTimeout(step, 30) })
          .catch(e => this.qrDone('传输中断：' + ((e && (e.errMsg || e.message)) || '未知')))
      }
      step()
    },
    qrDone(msg) {
      this.qrBusy = false
      this.qrMsg = msg
      uni.showToast({ title: msg, icon: 'none' })
    },
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.card { margin-bottom: 12px; }
.effects { margin-top: 12px; flex-wrap: wrap; }
.chip {
  padding: 6px 12px; margin: 0 8px 8px 0; border-radius: 14px;
  background: #22242A; color: #8E919B; font-size: 13px;
}
.chip.on { background: #FFC24B; color: #1A1206; }
.swatches { margin-top: 12px; }
.sw { width: 36px; height: 36px; border-radius: 18px; margin-right: 12px; }
.sl { flex: 1; margin: 0 12px; }
.num { width: 40px; text-align: right; }
.qrcv { position: fixed; left: -2000px; top: 0; width: 240px; height: 240px; }
</style>
