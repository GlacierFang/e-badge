/* 电子吧唧 —— 字模生成（canvas → 16x16 1bpp 位图）
 *
 * 固件不内置全字库：文本里出现的汉字，由 App 在这里渲染成位图随包下发，
 * 固件只缓存最近 128 字。协议见 docs/02-BLE通信协议.md §7。
 */

export const GLYPH_W = 16
export const GLYPH_H = 16

/* 用离屏 canvas 画一个字，取像素转 1bpp */
export function renderGlyph(ch, font = '16px sans-serif') {
  const canvas = document.createElement('canvas')
  canvas.width = GLYPH_W
  canvas.height = GLYPH_H
  const ctx = canvas.getContext('2d')
  ctx.fillStyle = '#000'
  ctx.fillRect(0, 0, GLYPH_W, GLYPH_H)
  ctx.fillStyle = '#fff'
  ctx.font = font
  ctx.textBaseline = 'top'
  ctx.fillText(ch, 0, 0)
  const img = ctx.getImageData(0, 0, GLYPH_W, GLYPH_H).data
  const bits = new Uint8Array(32) // 16x16 = 256 bit
  for (let y = 0; y < GLYPH_H; y++) {
    for (let x = 0; x < GLYPH_W; x++) {
      const on = img[(y * GLYPH_W + x) * 4] > 127
      if (on) {
        const idx = y * GLYPH_W + x
        bits[idx >> 3] |= 1 << (7 - (idx & 7))
      }
    }
  }
  return { code: ch.codePointAt(0), w: GLYPH_W, h: GLYPH_H, bits }
}

/* 收集文本里所有汉字（去重）并生成字模表 */
export function buildGlyphs(text) {
  const set = new Set()
  for (const ch of text) {
    const cp = ch.codePointAt(0)
    if (cp > 0x2000) set.add(ch) // 只处理 CJK 与全角
  }
  return Array.from(set).map(ch => renderGlyph(ch))
}
