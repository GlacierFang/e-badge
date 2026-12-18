# App（小徽章）打包说明

> 给你在 HBuilderX 里打包时照着做。本机没有 HBuilderX，这一步只能你这边来。

## 1. 工程信息（已配置好）

| 项 | 值 | 位置 |
|---|---|---|
| 应用名 | 小徽章 | app/manifest.json |
| 包名 | com.glacierfang.ebadge | app/manifest.json（appid 字段需在 HBuilderX 里生成） |
| 页面 | 首页 / 图片 / 卡片 / 设置（底部 4 Tab） | app/pages.json |
| BLE 服务 | fe60 / fe61 / fe62（128 位 UUID） | app/utils/ble.js |
| 主题 | 深色底 #0E1116 + 琥珀 #FFC24B | app/uni.scss |

## 2. 权限（manifest.json 已写）

Android 12+ 需要这四个，缺了会扫不到设备：

    android.permission.BLUETOOTH_SCAN
    android.permission.BLUETOOTH_CONNECT
    android.permission.ACCESS_FINE_LOCATION      # 扫描用；Android 12+ 仍要
    android.permission.INTERNET

外加读写相册（选图）与摄像头权限。

**运行时申请**：uni-app 需要在 App.vue 的 onLaunch 里调
uni.authorize / uni.getLocation，并在设置页引导用户开"定位信息"与"附近设备"权限。

## 3. 打包步骤

1. HBuilderX 打开 app 目录
2. 菜单：发行 → 原生 App-云打包
3. Android 证书：可用测试证书（云打包默认），正式发布再换成自己的
4. 包名保持 com.glacierfang.ebadge
5. 图标：把设计好的 1024×1024 图标放 app/assets/logo.png（App 图标在 DCloud 后台或 manifest 里配）
6. 打包 → 得到 APK

## 4. 首次连机要做的

1. App 扫到 **E-Badge** → 连接
2. 设备屏幕上出现 **6 位配对码** → 在 App 首页输入 → 配对
3. 配对后 App 自动推送时间与天气（设备时钟/天气卡变真值）
4. 设置页选城市（影响设备取天气的位置）

## 5. 常见报错与对策

| 现象 | 原因 | 对策 |
|---|---|---|
| 扫不到设备 | 没授 BLUETOOTH_SCAN / 定位 | 权限弹窗要选"允许"，或去系统设置手动开 |
| 连上后立刻断 | 设备没配对就发写操作 | 设备会拒收未认证的包，这是设计如此 |
| 配对码输错 | 设备屏上码看错 | 输错会回 AUTH_RESULT=1，重输即可 |
| 上传图片卡住 | MTU 太小或设备空间不足 | 看 App 协议日志；设备剩余空间在状态快照 photos 字段 |
| 天气不变 | 没选城市 / 网络不通 | 设置页选城市；设备没连手机时需设备自己连 Wi-Fi |
| 白屏 | 页面路径与 pages.json 不符 | 核对 pages.json 的 path |

## 6. 自测清单（打完包先走一遍）

- [ ] 能扫到 E-Badge
- [ ] 连接后设备屏上出现配对码
- [ ] 输入配对码后状态条变成"已连接"
- [ ] 首页宫格显示 11 张卡（按设备上报的能力位图）
- [ ] 点宫格 → 设备切卡
- [ ] 设置页改"空闲降亮" → 设备空闲后变暗
- [ ] 图片页选一张 → 裁圆 → 下发 → 设备图库轮播显示
- [ ] 卡片页发一条通知 → 设备通知卡显示
- [ ] 卡片页选遥控器键 → 设备单击 → 手机音量变化
