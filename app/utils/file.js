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
  return withTimeout(new Promise((resolve, reject) => {
    if (typeof plus === 'undefined' || !plus || !plus.zip || !plus.zip.compressImage) {
      reject(new Error('当前不是 App 端（无 plus.zip.compressImage）'))
      return
    }
    try {
      plus.zip.compressImage({
        src: path,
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
  }), 5000, 'compressImage')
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
            /* B) readAsDataURL —— HTML5+ File 的读法 */
            if (file && typeof file.readAsDataURL === 'function') {
              try {
                file.readAsDataURL(
                  dataUrl => {
                    const b = dataUrlToBytes(dataUrl)
                    if (b && b.length) {
                      console.log('[ebadge][file] B readAsDataURL 读取成功，' + b.length + ' 字节')
                      resolve(b)
                    } else {
                      tryReader(file, resolve, reject)
                    }
                  },
                  e => {
                    console.log('[ebadge][file] B readAsDataURL 失败，改用 C：' + ((e && e.message) || e))
                    tryReader(file, resolve, reject)
                  }
                )
                return
              } catch (e) {
                console.log('[ebadge][file] B readAsDataURL 调用失败，改用 C：' + ((e && e.message) || e))
              }
            } else {
              console.log('[ebadge][file] B 不可用（File 没有 readAsDataURL），改用 C')
            }
            tryReader(file, resolve, reject)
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

/* C) plus.io.FileReader */
function tryReader(file, resolve, reject) {
  if (!plus.io || !plus.io.FileReader) {
    reject(new Error('没有 plus.io.FileReader'))
    return
  }
  try {
    const reader = new plus.io.FileReader()
    reader.onload = e => {
      const b = toBytes(e && e.target ? e.target.result : null)
      if (b && b.length) {
        console.log('[ebadge][file] C plus.io.FileReader 读取成功，' + b.length + ' 字节')
        resolve(b)
      } else {
        reject(new Error('FileReader 结果是空的'))
      }
    }
    reader.onerror = e => reject(new Error('FileReader 出错：' + ((e && e.message) || e)))
    reader.readAsArrayBuffer(file)
  } catch (e) {
    reject(new Error('plus.io.FileReader 调用失败：' + ((e && e.message) || e)))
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
