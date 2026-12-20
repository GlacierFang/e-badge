/* 本地文件读写 —— **跨端**（App / 小程序 / H5）
 *
 * 为什么要自己写：
 *    uni.getFileSystemManager() **只有小程序和 H5 有**，App 端（app-plus）未实现，
 *    调它会直接抛 "API `getFileSystemManager` is not yet implemented"。
 *    而 App 端读本地文件要走 HTML5+ 的 plus.io + FileReader。
 *
 * 现场症状（2026-12-20）：传图永远「传输中 0%」——
 *    canvas 导出成功（拿到了临时文件路径），紧接着 readFile 抛 TypeError，
 *    异常没人接，sending 永远为 true。
 */

/* 把 readFile 的返回值统一成 Uint8Array（不同端返回 ArrayBuffer / 字符串 / Uint8Array） */
export function toBytes(data) {
  if (data == null) return new Uint8Array(0)
  if (data instanceof Uint8Array) return data
  if (data instanceof ArrayBuffer) return new Uint8Array(data)
  if (ArrayBuffer.isView(data)) return new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
  if (typeof data === 'string') {
    /* readFile 不指定 encoding 时正常不会给字符串；真给了就按 latin1 还原字节 */
    const out = new Uint8Array(data.length)
    for (let i = 0; i < data.length; i++) out[i] = data.charCodeAt(i) & 0xFF
    return out
  }
  return new Uint8Array(0)
}

/* 读本地文件为 Uint8Array */
export function readFileBytes(path) {
  /* 逐级降级：App 端 -> uni 文件系统 -> XHR。
   * 每一级失败都往下走，全失败才 reject —— 不能在第一级就 return，
   * 否则 plus.io 解析不了相对路径时就再也轮不到后面的兜底。 */
  return readByPlusIo(path)
    .catch(e => {
      console.log('[ebadge][file] plus.io 读取失败，改用 uni 文件系统：' + ((e && e.message) || e))
      return readByUniFs(path)
    })
    .catch(e => {
      console.log('[ebadge][file] uni 文件系统读取失败，改用 XHR：' + ((e && e.message) || e))
      return readByXhr(path)
    })
}

/* 1) App 端：HTML5+ plus.io */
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
            try {
              const reader = new FileReader()
              reader.onload = () => {
                const b = toBytes(reader.result)
                if (b && b.length) resolve(b)
                else reject(new Error('读到的内容是空的'))
              }
              reader.onerror = () => reject(new Error('FileReader 出错'))
              reader.readAsArrayBuffer(file)
            } catch (e) {
              reject(new Error('读文件失败：' + ((e && e.message) || e)))
            }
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

/* 2) 小程序 / H5：uni 文件系统 */
function readByUniFs(path) {
  return new Promise((resolve, reject) => {
    let fs = null
    try { fs = uni.getFileSystemManager && uni.getFileSystemManager() } catch (e) { /* ignore */ }
    if (!fs || typeof fs.readFile !== 'function') {
      reject(new Error('当前环境没有 uni 文件系统'))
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

/* 3) 兜底：webview 里用 XHR 读本地文件 */
function readByXhr(path) {
  return new Promise((resolve, reject) => {
    try {
      const xhr = new XMLHttpRequest()
      xhr.open('GET', path, true)
      xhr.responseType = 'arraybuffer'
      xhr.onload = () => {
        const b = toBytes(xhr.response)
        if (b && b.length) resolve(b)
        else reject(new Error('XHR 读到的内容是空的 status=' + xhr.status))
      }
      xhr.onerror = () => reject(new Error('XHR 读取出错'))
      xhr.send()
    } catch (e) {
      reject(new Error('XHR 读取失败：' + ((e && e.message) || e)))
    }
  })
}

/* 复制文件（用于把临时缩略图存成持久文件） */
export function copyFile(src, dest) {
  return copyByPlusIo(src, dest)
    .catch(e => {
      console.log('[ebadge][file] plus.io 复制失败，改用 uni 文件系统：' + ((e && e.message) || e))
      return copyByUniFs(src, dest)
    })
}

/* App 端：plus.io */
function copyByPlusIo(src, dest) {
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
