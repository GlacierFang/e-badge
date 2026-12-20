/* 本地文件读写 —— **跨端**（App / 小程序 / H5）
 *
 * 三次真机踩坑换来的：
 *   1) uni.getFileSystemManager() **只有小程序和 H5 有**，App 端未实现，
 *      调它抛 "API `getFileSystemManager` is not yet implemented"。
 *   2) App 端**逻辑层不是 webview**：没有 FileReader、没有 XMLHttpRequest、没有 DOM，
 *      只能用 HTML5+ 的 plus.* 原生 API。
 *   3) **回调可能永远不触发**（plus.io.FileReader 存在，但 onload/onerror 都不来），
 *      Promise 永不 settle，页面就永远卡在「传输中 0%」。
 *      所以每一级都必须带**超时**，否则整条链跟着静默挂死。
 *
 * 读文件的顺序（越靠前越可靠）：
 *   A) plus.zip.compressImage —— **native 层**读文件，直接给 base64，
 *      完全绕开 JS 层的文件系统限制，也不依赖任何回调型 API（它会回调）。
 *   B) file.readAsDataURL      —— HTML5+ File 读法，base64 -> uni.base64ToArrayBuffer
 *   C) plus.io.FileReader       —— HTML5+ 自带 FileReader（读 ArrayBuffer）
 *   D) uni.getFileSystemManager —— 小程序 / H5
 *
 * 每一级都：失败就降级、静默不回调就超时降级、打日志说明走到哪一步。
 */

/* 单级超时包装：防止某一级静默挂死 */
function withTimeout(promise, ms, label) {
  return Promise.race([
    promise,
    new Promise((_, rej) => setTimeout(() => rej(new Error(label + '超时（' + ms + 'ms）')), ms)),
  ])
}

/* 把各种返回值统一成 Uint8Array */
export function toBytes(data) {
  if (data == null) return new Uint8Array(0)
  if (data instanceof Uint8Array) return data
  if (data instanceof ArrayBuffer) return new Uint8Array(data)
  if (ArrayBuffer.isView(data)) return new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
  if (typeof data === 'string') {
    const out = new Uint8Array(data.length)
    for (let i = 0; i < data.length; i++) out[i] = data.charCodeAt(i) & 0xFF
    return out
  }
  return new Uint8Array(0)
}

/* base64 -> 字节（uni.base64ToArrayBuffer，官方确认 App 端支持） */
function base64ToBytes(b64) {
  try {
    if (typeof uni !== 'undefined' && uni.base64ToArrayBuffer) {
      return toBytes(uni.base64ToArrayBuffer(b64))
    }
  } catch (e) { /* ignore */ }
  return new Uint8Array(0)
}

/* dataURL/base64 -> 字节 */
function dataUrlToBytes(s) {
  const str = String(s || '')
  const comma = str.indexOf(',')
  const b64 = comma >= 0 ? str.slice(comma + 1) : str
  return base64ToBytes(b64)
}

/* 把相对路径（_doc/uniapp_temp_xxx/canvas/x.jpg）转成绝对路径。
 * plus.io 认 _doc/ 相对路径，plus.zip.compressImage 认绝对路径 —— 两个都给。 */
export function toAbsolutePath(path) {
  try {
    if (typeof plus !== 'undefined' && plus && plus.io && typeof plus.io.convertLocalFileSystemURL === 'function') {
      const abs = plus.io.convertLocalFileSystemURL(path)
      if (abs) return abs
    }
  } catch (e) { /* 忽略 */ }
  return path
}

/* 读本地文件为 Uint8Array */
export function readFileBytes(path) {
  const abs = toAbsolutePath(path)
  return compressToBytes(abs)
    .catch(e => {
      console.log('[ebadge][file] A compressImage(绝对路径) 失败：' + ((e && e.message) || e))
      if (abs !== path) {
        /* compressImage 可能只认相对路径（_doc/...），再试一次 */
        return compressToBytes(path).catch(e2 => {
          console.log('[ebadge][file] A compressImage(相对路径) 也失败：' + ((e2 && e2.message) || e2))
          throw e2
        })
      }
      throw e
    })
    .catch(e => {
      console.log('[ebadge][file] A compressImage 整体失败：' + ((e && e.message) || e))
      return readByPlus(path, abs)
    })
    .catch(e => {
      console.log('[ebadge][file] B/C plus 读取失败：' + ((e && e.message) || e))
      return readByUniFs(path)
    })
    .catch(e => {
      console.log('[ebadge][file] D uni 文件系统失败：' + ((e && e.message) || e))
      throw e
    })
}

/* A) plus.zip.compressImage —— native 层读文件，直接给 base64 */
export function compressToBytes(path, quality) {
  /* src 形式穷举：绝对路径 / file:// 前缀 / 原始路径。
   * 之前只用一种形式时它会**静默不回调**（超时），所以每种都单独试并带超时。 */
  const forms = []
  const abs = toAbsolutePath(path)
  if (abs) forms.push(abs)
  if (path.indexOf('file://') !== 0) forms.push('file://' + path)
  if (abs && abs.indexOf('file://') !== 0) forms.push('file://' + abs)
  if (forms.indexOf(path) < 0) forms.push(path)

  const tryForm = (i) => {
    if (i >= forms.length) {
      return Promise.reject(new Error('compressImage 所有 src 形式都失败'))
    }
    const src = forms[i]
    console.log('[ebadge][file] compressImage 尝试 src=' + src)
    return withTimeout(new Promise((resolve, reject) => {
      if (typeof plus === 'undefined' || !plus || !plus.zip || !plus.zip.compressImage) {
        reject(new Error('当前不是 App 端（无 plus.zip.compressImage）'))
        return
      }
      try {
        plus.zip.compressImage({
          src: src,
          quality: quality || 85,
          success: e => {
            const b = dataUrlToBytes((e && e.target) || '')
            if (b && b.length) {
              console.log('[ebadge][file] A compressImage 读取成功，' + b.length + ' 字节')
              resolve(b)
            } else {
              reject(new Error('compressImage 结果转换后是空的'))
            }
          },
          fail: e => reject(new Error('compressImage 失败：' + ((e && e.message) || e))),
        })
      } catch (e) {
        reject(new Error('plus.zip 调用失败：' + ((e && e.message) || e)))
      }
    }), 4000, 'compressImage(' + src + ')').catch(e => {
      console.log('[ebadge][file] compressImage src=' + src + ' 失败：' + ((e && e.message) || e))
      return tryForm(i + 1)
    })
  }
  return tryForm(0)
}

/* B/C) plus.io：先 readAsDataURL，再 plus.io.FileReader */
function readByPlus(path, absPath) {
  const p = absPath || path
  return withTimeout(readByPlusIo(p), 5000, 'plus.io')
    .catch(e => {
      if (absPath && absPath !== path) {
        console.log('[ebadge][file] plus 用绝对路径读不了，换相对路径试：' + ((e && e.message) || e))
        return withTimeout(readByPlusIo(path), 5000, 'plus.io(相对)')
      }
      throw e
    })
}

function readByPlusIo(path) {
  return new Promise((resolve, reject) => {
    if (typeof plus === 'undefined' || !plus || !plus.io) {
      reject(new Error('当前不是 App 端（无 plus.io）'))
      return
    }
    try {
      plus.io.resolveLocalFileSystemURL(path, entry => {
        try {
          entry.file(file => {
            /* 穷举各种组合：
             *   读的对象：FileEntry(entry) 或 File(file)
             *   读的方法：readAsArrayBuffer 或 readAsDataURL
             * 事实：File 上**没有** readAsDataURL；
             *       plus.io.FileReader 的 readAsArrayBuffer 传 **FileEntry** 才有效，
             *       传 File 会**静默不回调**（不报错，就是不来）——
             *       所以每种组合都必须带超时，否则链子卡死。 */
            const combos = []
            if (entry) {
              combos.push({ obj: entry, objName: 'FileEntry', m: 'readAsArrayBuffer', as: 'bytes' })
              combos.push({ obj: entry, objName: 'FileEntry', m: 'readAsDataURL', as: 'b64' })
            }
            if (file) {
              combos.push({ obj: file, objName: 'File', m: 'readAsArrayBuffer', as: 'bytes' })
              combos.push({ obj: file, objName: 'File', m: 'readAsDataURL', as: 'b64' })
            }
            tryCombos(combos, 0, resolve, reject)
          }, e => reject(new Error('打开文件失败：' + ((e && e.message) || e))))
        } catch (e) {
          reject(new Error('entry.file 失败：' + ((e && e.message) || e)))
        }
      }, e => reject(new Error('解析路径失败：' + ((e && e.message) || e))))
    } catch (e) {
      reject(new Error('plus.io 调用失败：' + ((e && e.message) || e)))
    }
  })
}

/* 依次尝试各组合，每种 2.5 秒超时（静默不回调也要能往下走） */
function tryCombos(combos, idx, resolve, reject) {
  if (idx >= combos.length) {
    reject(new Error('所有 plus 读法组合都失败'))
    return
  }
  const c = combos[idx]
  const label = c.objName + '.' + c.m
  if (!plus.io || !plus.io.FileReader) {
    reject(new Error('没有 plus.io.FileReader'))
    return
  }
  let done = false
  const finish = (fn, v) => { if (!done) { done = true; fn(v) } }
  const timer = setTimeout(() => {
    if (done) return
    done = true
    console.log('[ebadge][file] 组合 ' + label + ' 超时（2.5s 无回调），试下一个')
    tryCombos(combos, idx + 1, resolve, reject)
  }, 2500)
  try {
    const reader = new plus.io.FileReader()
    reader.onload = e => {
      if (done) return
      done = true
      clearTimeout(timer)
      const raw = e && e.target ? e.target.result : null
      const b = c.as === 'b64' ? dataUrlToBytes(raw) : toBytes(raw)
      if (b && b.length) {
        console.log('[ebadge][file] 组合 ' + label + ' 读取成功，' + b.length + ' 字节')
        resolve(b)
      } else {
        console.log('[ebadge][file] 组合 ' + label + ' 结果是空的，试下一个')
        tryCombos(combos, idx + 1, resolve, reject)
      }
    }
    reader.onerror = e => {
      if (done) return
      done = true
      clearTimeout(timer)
      console.log('[ebadge][file] 组合 ' + label + ' 出错：' + ((e && e.message) || e) + '，试下一个')
      tryCombos(combos, idx + 1, resolve, reject)
    }
    reader.onloadend = () => {
      /* 有些实现只在 onloadend 给结果；若 onload 没来过，这里兜一下 */
      if (done) return
      const raw = reader.result
      const b = c.as === 'b64' ? dataUrlToBytes(raw) : toBytes(raw)
      if (b && b.length) {
        done = true
        clearTimeout(timer)
        console.log('[ebadge][file] 组合 ' + label + '（onloadend）读取成功，' + b.length + ' 字节')
        resolve(b)
      }
    }
    reader[c.m](c.obj)
  } catch (e) {
    if (done) return
    done = true
    clearTimeout(timer)
    console.log('[ebadge][file] 组合 ' + label + ' 调用失败：' + ((e && e.message) || e) + '，试下一个')
    tryCombos(combos, idx + 1, resolve, reject)
  }
}

/* D) 小程序 / H5：uni 文件系统 */
function readByUniFs(path) {
  return withTimeout(new Promise((resolve, reject) => {
    let fs = null
    try { fs = uni.getFileSystemManager && uni.getFileSystemManager() } catch (e) { /* ignore */ }
    if (!fs || typeof fs.readFile !== 'function') {
      reject(new Error('当前环境没有 uni 文件系统（App 端不支持）'))
      return
    }
    fs.readFile({
      filePath: path,
      success: r => {
        const b = toBytes(r.data)
        if (b && b.length) resolve(b)
        else reject(new Error('读到的内容是空的'))
      },
      fail: e => reject(new Error('读取文件失败：' + ((e && (e.errMsg || e.message)) || e))),
    })
  }), 5000, 'uni 文件系统')
}

/* 复制文件（临时缩略图转持久） */
export function copyFile(src, dest) {
  return copyByPlus(src, dest)
    .catch(e => {
      console.log('[ebadge][file] plus 复制失败，改用 uni 文件系统：' + ((e && e.message) || e))
      return copyByUniFs(src, dest)
    })
}

/* App 端：plus.io */
function copyByPlus(src, dest) {
  return withTimeout(new Promise((resolve, reject) => {
    if (typeof plus === 'undefined' || !plus || !plus.io) {
      reject(new Error('当前不是 App 端（无 plus.io）'))
      return
    }
    try {
      plus.io.resolveLocalFileSystemURL(src, entry => {
        plus.io.resolveLocalFileSystemURL(dest, destEntry => {
          destEntry.copyTo(entry, dest,
            e => reject(new Error('复制失败：' + ((e && e.message) || e))))
        }, e => reject(new Error('目标路径无效：' + ((e && e.message) || e))))
      }, e => reject(new Error('源路径无效：' + ((e && e.message) || e))))
    } catch (e) {
      reject(new Error('plus.io 调用失败：' + ((e && e.message) || e)))
    }
  }), 5000, 'plus.io 复制')
}

/* 小程序 / H5：uni 文件系统 */
function copyByUniFs(src, dest) {
  return new Promise((resolve, reject) => {
    let fs = null
    try { fs = uni.getFileSystemManager && uni.getFileSystemManager() } catch (e) { /* ignore */ }
    if (!fs || typeof fs.copyFile !== 'function') {
      reject(new Error('当前环境没有 uni 文件系统'))
      return
    }
    fs.copyFile({
      src, dest,
      success: () => resolve(dest),
      fail: e => reject(new Error('复制失败：' + ((e && (e.errMsg || e.message)) || e))),
    })
  })
}
