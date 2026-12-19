/* Android 运行时权限小工具（只做 Android）
 *
 * 思路：
 *  - 先用 Activity.checkSelfPermission 过滤掉已授予的，只对「还没给」的调
 *    plus.android.requestPermissions —— 该弹窗的系统弹窗会正常弹；
 *  - 返回 res.granted / deniedPresent（这次拒了）/ deniedAlways（永久拒绝，只能去设置）；
 *  - 不做 iOS 分支，也不依赖 uni.authorize 那套（它盖不住蓝牙/附近设备）。
 */

/* Android 大版本号（10/11/12/13/14...）—— 用 plus.os.version 的字符串，比 importClass('android.os.Build$VERSION').SDK_INT 可靠 */
export function androidRelease() {
  // #ifdef APP-PLUS
  try {
    const v = parseFloat(plus.os.version)
    if (v > 0) return Math.floor(v)
  } catch (e) { /* fallthrough */ }
  // #endif
  return 0
}

export function isGranted(name) {
  // #ifdef APP-PLUS
  try {
    const main = plus.android.runtimeMainActivity()
    const PM = plus.android.importClass('android.content.pm.PackageManager')
    return main.checkSelfPermission(name) === PM.PERMISSION_GRANTED
  } catch (e) { return false }
  // #endif
  // #ifndef APP-PLUS
  return false
  // #endif
}

/* 蓝牙权限：Android 12+ 用 BLUETOOTH_SCAN/CONNECT；11 及以下用旧蓝牙权限 + 定位 */
export function blePermissions() {
  const rel = androidRelease()
  if (rel >= 12) {
    return ['android.permission.BLUETOOTH_SCAN', 'android.permission.BLUETOOTH_CONNECT']
  }
  return [
    'android.permission.BLUETOOTH',
    'android.permission.BLUETOOTH_ADMIN',
    'android.permission.ACCESS_FINE_LOCATION',
  ]
}

/* Wi-Fi 扫描权限：13+ 要 NEARBY_WIFI_DEVICES；各版本都要定位（精确+粗略） */
export function wifiPermissions() {
  const rel = androidRelease()
  const list = ['android.permission.ACCESS_FINE_LOCATION', 'android.permission.ACCESS_COARSE_LOCATION']
  if (rel >= 13) list.unshift('android.permission.NEARBY_WIFI_DEVICES')
  return list
}

/* 请求一批权限（只对没授予的弹窗）。
 * resolve: { granted: [], deniedPresent: [], deniedAlways: [] }
 */
export function requestPermissions(names) {
  const need = (names || []).filter(n => !isGranted(n))
  if (!need.length) {
    return Promise.resolve({ granted: names.slice(), deniedPresent: [], deniedAlways: [] })
  }
  // #ifdef APP-PLUS
  return new Promise(resolve => {
    try {
      plus.android.requestPermissions(
        need.slice(),
        res => {
          resolve({
            granted: (res && res.granted) || [],
            deniedPresent: (res && res.deniedPresent) || [],
            deniedAlways: (res && res.deniedAlways) || [],
          })
        },
        err => resolve({
          granted: [],
          deniedPresent: [],
          deniedAlways: need.slice(),
          error: err,
        })
      )
    } catch (e) {
      resolve({ granted: [], deniedPresent: [], deniedAlways: need.slice(), error: e })
    }
  })
  // #endif
  // #ifndef APP-PLUS
  return Promise.resolve({ granted: [], deniedPresent: [], deniedAlways: need.slice() })
  // #endif
}

/* 跳到本应用的系统设置页（让用户手动授权） */
export function openAppSettings() {
  // #ifdef APP-PLUS
  try {
    const main = plus.android.runtimeMainActivity()
    const Intent = plus.android.importClass('android.content.Intent')
    const Settings = plus.android.importClass('android.provider.Settings')
    const Uri = plus.android.importClass('android.net.Uri')
    const intent = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS)
    intent.setData(Uri.fromParts('package', main.getPackageName(), null))
    main.startActivity(intent)
  } catch (e) { /* 打不开设置页就算了，文案里已经告诉用户路径 */ }
  // #endif
}

/* 打开系统蓝牙设置页（用于「忘记旧设备」） */
export function openBluetoothSettings() {
  // #ifdef APP-PLUS
  try {
    const main = plus.android.runtimeMainActivity()
    const Intent = plus.android.importClass('android.content.Intent')
    const Settings = plus.android.importClass('android.provider.Settings')
    const intent = new Intent(Settings.ACTION_BLUETOOTH_SETTINGS)
    intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
    main.startActivity(intent)
  } catch (e) { /* 打不开就靠文案提示 */ }
  // #endif
}
