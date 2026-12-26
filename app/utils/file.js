/* 本地文件读写 —— **跨端**（App / 小程序 / H5）
 *
 * 真机验证过的结论（2026-12-20，Android + HBuilderX 调试基座）：
 *
 *   1) uni.getFileSystemManager() **只有小程序和 H5 有**，App 端未实现，
 *      调它抛 "API `getFileSystemManager` is not yet implemented"。
 *   2) App 端**逻辑层不是 webview**：没有 FileReader、没有 XMLHttpRequest、没有 DOM，
 *      只能用 HTML5+ 的 plus.* 原生 API。
 *   3) **plus.io.FileReader.readAsDataURL(FileEntry) 可用**（真机实测读到 11985 字节），
 *      且返回值是 base64 -> 用 uni.base64ToArrayBuffer 转字节（该 API App 端支持）。
 *      注意：readAsArrayBuffer 在真机上**不回调**（参数形态不对就是静默），
 *      所以它排在后面、且必须带超时。
 *   4) plus.zip.compressImage 在真机上**全部 src 形式都超时**（4s 一个），
 *      保留但排最后，别让它白等。
 *   5) **原生 API 回调可能永远不触发**（不报错、就是不来）——
 *      每一级都必须带超时，否则整条链卡死、界面永远 pending。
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

/* dataURL / base64 -> 字节 */
function dataUrlToBytes(s) {
  const str = String(s || '')
  const comma = str.indexOf(',')
  const b64 = comma >= 0 ? str.slice(comma + 1) : str
  return base64ToBytes(b64)
}

/* 把相对路径（_doc/xxx）转成绝对路径（转不了就原样返回） */
export function toAbsolutePath(path) {
  try {
    if (typeof plus !== 'undefined' && plus && plus.io && typeof plus.io.convertLocalFileSystemURL === 'function') {
      const abs = plus.io.convertLocalFileSystemURL(path)
      if (abs) return abs
    }
  } catch (e) { /* ignore */ }
  return path
}

/* 读本地文件为 Uint8Array */
export function readFileBytes(path) {
  return readByPlus(path)
    .catch(e => {
      console.log('[ebadge][file] plus 读取失败：' + ((e && e.message) || e))
      return readByUniFs(path)
    })
    .catch(e => {
      console.log('[ebadge][file] uni 文件系统失败：' + ((e && e.message) || e))
      throw e
    })
}

/* App 端：plus.io + FileReader.readAsDataURL（真机验证可用） */
function readByPlus(path) {
  const p = toAbsolutePath(path)
  return withTimeout(new Promise((resolve, reject) => {
    if (typeof plus === 'undefined' || !plus || !plus.io) {
      reject(new Error('当前不是 App 端（无 plus.io）'))
      return
    }
    try {
      plus.io.resolveLocalFileSystemURL(p, entry => {
        if (!plus.io.FileReader) {
          reject(new Error('没有 plus.io.FileReader'))
          return
        }
        try {
          const reader = new plus.io.FileReader()
          reader.onload = e => {
            const raw = (e && e.target && e.target.result) || reader.result
            const b = dataUrlToBytes(raw)
            if (b && b.length) {
              console.log('[ebadge][file] FileReader.readAsDataURL 读取成功，' + b.length + ' 字节')
              resolve(b)
            } else {
              reject(new Error('FileReader 结果转换后是空的'))
            }
          }
          reader.onerror = e => reject(new Error('FileReader 出错：' + ((e && e.message) || e)))
          /* 传 FileEntry（不是 File）—— 真机上只有这样才会回调 */
          reader.readAsDataURL(entry)
        } catch (e) {
          reject(new Error('FileReader 调用失败：' + ((e && e.message) || e)))
        }
      }, e => reject(new Error('解析路径失败：' + ((e && e.message) || e))))
    } catch (e) {
      reject(new Error('plus.io 调用失败：' + ((e && e.message) || e)))
    }
  }), 5000, 'plus.io.FileReader')
}

/* 小程序 / H5：uni 文件系统 */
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

/* native 压图取字节（真机上 compressImage 各种 src 都超时，排最后用） */
export function compressToBytes(path, quality) {
  const forms = []
  const abs = toAbsolutePath(path)
  if (abs) forms.push(abs)
  if (path.indexOf('file://') !== 0) forms.push('file://' + path)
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
              console.log('[ebadge][file] compressImage 读取成功，' + b.length + ' 字节')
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

/* 把字节写到 App 持久目录：_doc/ebadge_thumbs/<name>。
 * 用 plus.io.FileWriter.writeAsBinary（DCloud 官方要求的二进制写法），
 * 成功返回 '_doc/ebadge_thumbs/<name>'（可直接给 <image src>）。 */
export function writePersistent(bytes, name) {
  return new Promise((resolve, reject) => {
    if (typeof plus === 'undefined' || !plus || !plus.io || !plus.io.requestFileSystem) {
      reject(new Error('当前不是 App 端（无 plus.io）'))
      return
    }
    const u8 = toBytes(bytes)
    if (!u8.length) { reject(new Error('要写的数据是空的')); return }
    /* writeAsBinary 吃的是 **Base64 字符串**（不是 ArrayBuffer），官方文档/社区一致 */
    let b64 = ''
    try {
      if (typeof uni !== 'undefined' && typeof uni.arrayBufferToBase64 === 'function') {
        b64 = uni.arrayBufferToBase64(u8.buffer.slice(u8.byteOffset, u8.byteOffset + u8.byteLength))
      }
    } catch (e) { /* 下面统一报错 */ }
    if (!b64) { reject(new Error('转 base64 失败')); return }
    const es = (e) => {
      if (!e) return ''
      return e.message || e.errMsg || ('code=' + e.code + ' ' + (() => { try { return JSON.stringify(e) } catch (x) { return '' } })())
    }
    try {
      plus.io.requestFileSystem(plus.io.PRIVATE_DOC, fs => {
        fs.root.getDirectory('ebadge_thumbs', { create: true }, dir => {
          dir.getFile(name, { create: true }, fileEntry => {
            fileEntry.createWriter(writer => {
              writer.onwrite = () => resolve('_doc/ebadge_thumbs/' + name)
              writer.onerror = e => reject(new Error('FileWriter 出错：' + es(e)))
              try { writer.writeAsBinary(b64) } catch (e) { reject(new Error('writeAsBinary 失败：' + es(e))) }
            }, e => reject(new Error('createWriter 失败：' + es(e))))
          }, e => reject(new Error('getFile 失败：' + es(e))))
        }, e => reject(new Error('getDirectory 失败：' + es(e))))
      }, e => reject(new Error('requestFileSystem 失败：' + es(e))))
    } catch (e) { reject(new Error('plus.io 写文件异常：' + es(e))) }
  })
}

/* 删本地文件（清理缓存用，失败就当没有） */
export function removePersistent(path) {
  return new Promise(resolve => {
    if (!path || typeof plus === 'undefined' || !plus || !plus.io) return resolve(false)
    try {
      plus.io.resolveLocalFileSystemURL(toAbsolutePath(path), entry => {
        entry.remove(() => resolve(true), () => resolve(false))
      }, () => resolve(false))
    } catch (e) { resolve(false) }
  })
}

/* 把临时文件转成持久文件。
 * 用 uni.saveFile（App 端支持），它把临时文件**移动**到持久目录并返回 savedFilePath；
 * 原来的 copyFile 走 plus.io.copyTo 需要目标已存在，实测「路径不存在」会失败。 */
export function saveFile(tempPath) {
  return new Promise((resolve, reject) => {
    if (typeof uni !== 'undefined' && typeof uni.saveFile === 'function') {
      uni.saveFile({
        tempFilePath: tempPath,
        success: r => {
          if (r && r.savedFilePath) resolve(r.savedFilePath)
          else reject(new Error('saveFile 没返回 savedFilePath'))
        },
        fail: e => reject(new Error('saveFile 失败：' + ((e && (e.errMsg || e.message)) || e))),
      })
      return
    }
    reject(new Error('当前环境不支持 saveFile'))
  })
}
