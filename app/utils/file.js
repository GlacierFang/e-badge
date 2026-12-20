/* 本地文件读写 —— **跨端**（App / 小程序 / H5）
 *
 * 为什么要自己写（两次真机踩坑）：
 *   1) uni.getFileSystemManager() **只有小程序和 H5 有**，App 端（app-plus）未实现，
 *      调它直接抛 "API `getFileSystemManager` is not yet implemented"。
 *   2) App 端的**逻辑层不是 webview**：没有 FileReader、没有 XMLHttpRequest、
 *      没有 document。逻辑层只能用 HTML5+ 的 plus.* 原生 API。
 *
 * 读文件在 App 端的三种可能走法，全部实现、运行时探测：
 *   A) plus.io.FileReader      —— HTML5+ 自带的 FileReader（读 ArrayBuffer）
 *   B) file.readAsDataURL      —— HTML5+ File 的读法，得到 base64，
 *                                 再用 uni.base64ToArrayBuffer 转字节（该 API App 端支持）
 *   C) uni.getFileSystemManager —— 小程序/H5
 *
 * 每次降级都打日志，出了错一眼能看出走到哪一步、为什么失败。
 */

/* 把各种返回值统一成 Uint8Array */
export function toBytes(data) {
  if (data == null) return new Uint8Array(0)
  if (data instanceof Uint8Array) return data
  if (data instanceof ArrayBuffer) return new Uint8Array(data)
  if (ArrayBuffer.isView(data)) return new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
  if (typeof data === 'string') {
    /* 正常不会给字符串；真给了就按 latin1 还原字节 */
    const out = new Uint8Array(data.length)
    for (let i = 0; i < data.length; i++) out[i] = data.charCodeAt(i) & 0xFF
    return out
  }
  return new Uint8Array(0)
}

/* base64 -> 字节（用 uni.base64ToArrayBuffer，App 端支持） */
function base64ToBytes(b64) {
  try {
    if (typeof uni !== 'undefined' && uni.base64ToArrayBuffer) {
      return toBytes(uni.base64ToArrayBuffer(b64))
    }
  } catch (e) { /* ignore */ }
  return new Uint8Array(0)
}

/* 直接把图片文件压成 base64 字节 —— **不经过文件系统读取**。
 *
 * plus.zip.compressImage 是 HTML5+ 原生 API，直接返回 base64 dataURL，
 * 再用 uni.base64ToArrayBuffer 转成字节。
 * 这是 App 端「读不到文件」时的最后一档兜底（会再压一次，质量损失可接受）。
 */
export function compressToBytes(path, quality) {
  return new Promise((resolve, reject) => {
    if (typeof plus === 'undefined' || !plus || !plus.zip || !plus.zip.compressImage) {
      reject(new Error('当前不是 App 端（无 plus.zip.compressImage）'))
      return
    }
    try {
      plus.zip.compressImage({
        src: path,
        quality: quality || 85,
        success: e => {
          const s = String((e && e.target) || '')
          const comma = s.indexOf(',')
          const b64 = comma >= 0 ? s.slice(comma + 1) : s
          const b = base64ToBytes(b64)
          if (b && b.length) {
            console.log('[ebadge][file] 用 plus.zip.compressImage 读取成功，' + b.length + ' 字节')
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
  })
}

/* 读本地文件为 Uint8Array */
export function readFileBytes(path) {
  /* 先用原路径（_doc/xxx 形式，plus.io 认这个），
   * 失败再用绝对路径（convertLocalFileSystemURL 转出来的，compressImage 认这个）。 */
  return readByPlus(path)
    .catch(e => {
      const abs = toAbsolutePath(path)
      if (abs && abs !== path) {
        console.log('[ebadge][file] 原路径读不了，换绝对路径：' + abs)
        return readByPlus(abs)
      }
      throw e
    })
    .catch(e => {
      console.log('[ebadge][file] plus 读取失败，改用 uni 文件系统：' + ((e && e.message) || e))
      return compressToBytes(path).catch(e2 => {
        console.log('[ebadge][file] compressImage 兜底也失败，改用 uni 文件系统：' + ((e2 && e2.message) || e2))
        return readByUniFs(path)
      })
    })
    .catch(e => {
      console.log('[ebadge][file] uni 文件系统读取失败：' + ((e && e.message) || e))
      throw e
    })
}

/* App 端：plus.io + 三种读法依次尝试 */
function readByPlus(path) {
  return new Promise((resolve, reject) => {
    if (typeof plus === 'undefined' || !plus || !plus.io) {
      reject(new Error('当前不是 App 端（无 plus.io）'))
      return
    }
    try {
      plus.io.resolveLocalFileSystemURL(path, entry => {
        try {
          entry.file(file => {
            /* A) plus.io.FileReader（HTML5+ 自带） */
            if (plus.io.FileReader) {
              try {
                const reader = new plus.io.FileReader()
                reader.onload = e => {
                  const b = toBytes(e && e.target ? e.target.result : null)
                  if (b && b.length) { console.log('[ebadge][file] 用 plus.io.FileReader 读取成功，' + b.length + ' 字节'); resolve(b) }
                  else tryReadAsDataUrl(file, resolve, reject)
                }
                reader.onerror = e => {
                  console.log('[ebadge][file] plus.io.FileReader 出错，改用 readAsDataURL：' + ((e && e.message) || e))
                  tryReadAsDataUrl(file, resolve, reject)
                }
                reader.readAsArrayBuffer(file)
                return
              } catch (e) {
                console.log('[ebadge][file] plus.io.FileReader 不可用，改用 readAsDataURL：' + ((e && e.message) || e))
              }
            } else {
              console.log('[ebadge][file] 没有 plus.io.FileReader，改用 readAsDataURL')
            }
            tryReadAsDataUrl(file, resolve, reject)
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

/* B) HTML5+ File.readAsDataURL -> base64 -> 字节 */
function tryReadAsDataUrl(file, resolve, reject) {
  try {
    if (!file || typeof file.readAsDataURL !== 'function') {
      reject(new Error('File 没有 readAsDataURL 方法'))
      return
    }
    file.readAsDataURL(
      dataUrl => {
        /* dataUrl 形如 data:image/jpeg;base64,XXXX */
        const s = String(dataUrl || '')
        const comma = s.indexOf(',')
        const b64 = comma >= 0 ? s.slice(comma + 1) : s
        const b = base64ToBytes(b64)
        if (b && b.length) {
          console.log('[ebadge][file] 用 readAsDataURL 读取成功，' + b.length + ' 字节')
          resolve(b)
        } else {
          reject(new Error('base64 转换后是空的'))
        }
      },
      e => reject(new Error('readAsDataURL 失败：' + ((e && e.message) || e)))
    )
  } catch (e) {
    reject(new Error('readAsDataURL 调用失败：' + ((e && e.message) || e)))
  }
}

/* 把相对路径（如 _doc/uniapp_temp_xxx/canvas/x.jpg）转成绝对路径。
 * plus.io 能解析 _doc/ 前缀，但 plus.zip.compressImage 通常要绝对路径，
 * 统一先转一遍更稳。转不了就原样返回。 */
export function toAbsolutePath(path) {
  try {
    if (typeof plus !== 'undefined' && plus && plus.io && typeof plus.io.convertLocalFileSystemURL === 'function') {
      const abs = plus.io.convertLocalFileSystemURL(path)
      if (abs) return abs
    }
  } catch (e) { /* 忽略，用原路径 */ }
  return path
}

/* C) 小程序 / H5：uni 文件系统 */
function readByUniFs(path) {
  return new Promise((resolve, reject) => {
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
  })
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
  return new Promise((resolve, reject) => {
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
  })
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
