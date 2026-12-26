# BLE 通信协议（草案 v0.1）

> 固件与 uni-app 之间的唯一通道。定稿前可改，但**一旦 App 与固件同时开工就要锁死**。

## 1. GATT 结构

| 项 | 值 |
|---|---|
| Service UUID | 自定义 `0000fe60-0000-1000-8000-00805f9b34fb` |
| Write 特征 | `0000fe61-...`（WRITE / WRITE_NO_RESPONSE） |
| Notify 特征 | `0000fe62-...`（NOTIFY） |
| 设备名 | `E-Badge`（名字带电量前缀：`E-Badge-87`） |

- App → 设备：Write 特征写指令包（JSON 或二进制）。
- 设备 → App：Notify 特征上报状态、心跳、图片接收进度。
- MTU：连接后协商，目标 247（Android 侧通常能给 247~517）。

## 2. 数据包格式（通用）

    [0]      类型码  (u8)
    [1]      负载长度 (u16 LE)
    [2..3]   序号    (u16 LE)
    [4..5]   负载 CRC16 (CCITT)
    [6..]    负载

- 分片上限：单包 ≤ 200 字节（留 ATT 余量）。
- CRC16 用于尽早发现传输损坏；图片另加整图 CRC32。

## 3. 类型码

### 3.1 设备 → App（Notify）

| 码 | 名称 | 负载 |
|---|---|---|
| 0x01 | HELLO | JSON：固件版本、协议版本、当前卡片、剩余 LittleFS 字节、**supportedMask**（已实现的卡位图）、**enabledMask**（已启用的卡位图）、卡 ID 顺序表 |
| 0x02 | STATUS | JSON：卡片切换/交互/木鱼计数/转盘结果 |
| 0x03 | HEARTBEAT | u8 电量 + u16 剩余存储 KB + u8 卡类型 |
| 0x04 | IMG_PROGRESS | u16 已收字节 + u8 状态 |
| 0x05 | BUTTON | u8 按键事件码（单击/双击/长按） |
| 0x22 | PHOTO_DATA | **设备回传图片**（2026-12-22 新增）：u32 offset (LE) + **u32 文件总长 (LE)** + 图片字节（长度按协商后的 MTU 收窄，≤480）。App 靠「总长」判断读完，不靠短包猜 |

### 3.2 App → 设备（Write）

| 码 | 名称 | 负载 |
|---|---|---|
| 0x10 | SET_TIME | u32 unix (LE) + u16 tzOffsetMin |
| 0x11 | SET_WEATHER | JSON：温度、天气码、图标、日出日落、月相 0..1 |
| 0x12 | SET_TEXT | JSON：{card, text, scroll, expireAt} 通知/歌词 |
| 0x13 | SET_CARD | u8 卡片编号（远程直达） |
| 0x14 | SET_CARDS_MASK | u16 位掩码（**已启用的卡**，卡 ID 见《08-交互与卡片菜单.md》§6）—— **不再有轮播间隔字段**（卡片轮播已取消） |
| 0x15 | SET_WHEEL | JSON：转盘选项数组（≤16 项） |
| 0x16 | SET_IMG_META | JSON：{name, w, h, size, crc32, isQr} 图片元信息 |
| 0x17 | IMG_CHUNK | 图片数据分片（头片/数据片/尾片，见 §4） |
| 0x18 | SET_WIFI | JSON：SSID/密码（可选，为将来 OTA 预留） |
| 0x19 | PING | 空 |
| 0x20 | PHOTO_LIST | u8 页号（每页 12 个文件名） |
| 0x21 | PHOTO_REQ | **请求读回图片的一段**（2026-12-22 新增）：JSON {name, off, len} |
| 0x1C | SET_IDLE | u16 空闲降亮秒 + u16 空闲息屏秒（2026-12-26 扩展，可选，0=长亮；老 App 只发前 2 字节也兼容） |

## 4. 图片传输（最容易出问题的环节）

1. App 先发 `SET_IMG_META`：文件名、宽高、总字节数、整图 CRC32、是否二维码。
2. 设备回 `IMG_PROGRESS` 表示已开文件、剩余空间足够（不足则拒收并报错）。
3. App 按 ≤180 字节切块发 `IMG_CHUNK`：
   - 头片：magic `0xEB1F` + 宽 + 高 + 总长（图片总长已在 meta 里，chunk 内只带序号）
   - 数据片：`u16 seq` + 数据
   - 尾片：`u16 seq` + `0xFFFF` 标记 + 整图 CRC32
4. 设备边收边写入 LittleFS 临时文件 `.tmp`，全部收齐并校验 CRC32 通过后改名为正式名。
5. 失败/断链：App 记已收字节数，重连后发 `SET_IMG_META` + 从断点续传。
6. 设备回 `IMG_PROGRESS(done)` 后 App 再通知 UI 刷新图库列表。

## 5. 安全与健壮性

- 所有包有 CRC；超长/乱序/超时包直接丢弃并回错误码。
- LittleFS 写入前检查剩余空间（不足 200KB 直接拒收，别写到一半炸掉分区）。
- 断链重连后设备自动回到上次卡片（配置存 LittleFS）。
- 固件不保存 Wi-Fi 密码明文（若将来启用 OTA，用 NVS 加密存）。

## 6. 待定

- 是否启用配对绑定（PIN）—— 单人自用可先不启用。
- 时间同步来源：App 推 vs BLE HID 之外的标准时间服务（后者更省事，但依赖手机 GATT 权限）。

## 7. 数据来源与 TTL（BLE 优先 / Wi-Fi 兜底）

> 2026-12-17 拍板：BLE 为主通道，Wi-Fi 只在「手机不在 / 蓝牙没连上」时兜底取天气与对时。

### 7.1 天气

- App 下发（`0x11 SET_WEATHER`）：负载含 `ts`(u32 unix)、`temp`(i8)、`feels`(i8)、`code`(u8 天气码)、`icon`(u8 可选)、
  `sunrise`(u16 分钟)、`sunset`(u16 分钟)、`moonPhase`(u8 0..100)、`stale`(u8)。
- App 下发的数据带时间戳，**TTL 默认 30 分钟**；超时后设备标记为「陈旧」，
  若 Wi-Fi 可用则自己刷新（见 `docs/03-产品与界面设计.md` §5.2 切换规则）。
- Wi-Fi 自取时，设备用**内置的 Open-Meteo 固定 URL** + NVS 里的经纬度请求，
  解析出同样字段（**免 Key，不需要下发任何 API key**）。
- 字段口径统一成 Open-Meteo：**`weatherCode` 为 WMO 码**（固件查表出图标与中文）、
  `isDay` 决定昼夜图标、`moonPhase` 直接用接口给的 0..1、`sunrise`/`sunset` 是本地 HH:MM。

### 7.2 时钟

- App 下发（`0x10 SET_TIME`）：unix + tz 偏移分钟。
- Wi-Fi 自取：NTP（UTC）+ 同一份 tz 偏移（App 配网时下发，用户在 App 选城市时确定）。
- **时区固定 Asia/Shanghai**：本项目只服务国内，设备不做 IP 定位、不做时区推断；
  App 下发时间时带 utcOffsetMin（默认 480）。

### 7.3 Wi-Fi 配网（`0x18 SET_WIFI`）

负载 JSON（**免 Key**，不涉及任何 API key）：

{
  "ssid": "...",
  "pwd": "...",
  "lat": 399042,        // 定点整数，×10000
  "lon": 1164074,
  "refreshSec": 1800
}

- 设备把 `pwd` 存**加密 NVS**（不落明文 flash）；经纬度存 NVS 明文即可。
- 天气接口**由固件内置固定 URL**（Open-Meteo，见《06-外部接口与配对.md》§1），
  不再由 App 下发 URL —— 免 Key。
- `refreshSec` 是 Wi-Fi 兜底刷新的轮询间隔（默认 1800 秒）。

### 7.4 认证（PIN 配对，默认开）

| 码 | 方向 | 名称 | 负载 |
|---|---|---|---|
| 0x1A | App → 设备 | AUTH | JSON：{pin 或 token} |
| 0x08 | 设备 → App | AUTH_RESULT | u8 结果（0 成功 1 PIN 错 2 已认证） |

- **未认证时只允许**：`PING`(0x19)、`AUTH`(0x1A)、读设备基本信息；
  其余写操作一律丢弃并回 AUTH_RESULT。
- 设备侧流程：配对等待期在屏上显示 6 位 PIN；App 输入后链路加密，
  再发 AUTH 包校验；通过后本连接内视为已认证。
- 6 位 PIN 首次上电随机生成，存加密 NVS；恢复出厂重新生成。

## 2026-12-19 深夜 定稿改动（对照代码）
- 卡片 10 张，顺序：0 图库 · 1 时钟 · 2 天气月相 · 3 二维码 · 4 木鱼 · 5 转盘 · 6 氛围灯 · 7 倒计时 · 8 日历 · 9 清除配对。
  「遥控器卡」「通知歌词卡」已删除。
- 木鱼功德默认 0，存 NVS（ebadge/merit），重启不丢。
- 二维码卡 = 传图：App「卡片」页上传 → 合成 240×240 白底 + 二维码 168×168 居中 → 存 /spiflash/qr.jpg（不进图库扫描）。
- 菜单打开时整屏覆盖、不渲染卡片、卡片 tick 冻结（修氛围灯在菜单下狂闪/上下残留）。
- 删掉各卡底部英文调试字（BREATH/CLICK SPIN/MARQUEE/SCROLL BAND/JPG 240x240）。
- 空图库占位页 + 无照片时开机默认落时钟卡。
- 配对改 Just Works（io_cap=NO_INPUT_OUTPUT, mitm=0）：无配对码、系统/App 发起绑定即直接成功；
  删掉配对码页、PASSKEY_ACTION 处理、失败自动降级分支。
- 新增「清除配对」卡（图标 ui_check，2 次单击确认，6 秒内有效，双击取消）→ ble_store_clear() + 清 NVS paired → 重启。
- 清掉临时调试：ev/s/x/r 屏上行、GAP event 计数日志、NimBLE debug、sdkconfig DEBUG 项。
- Wi-Fi 下发状态回执：PKG_NET_STATUS(0x06) {state:0 连接中/1 已连上/2 失败, ssid, reason}。
- 删 PKG_SET_TEXT；DTO g_state.text 移除。
- App：删通知入口；卡片页加二维码上传；自动连接前先申请权限（BLUETOOTH_CONNECT）并显示失败原因；
  WiFi 下发失败不再出空弹层，显示设备回执；设置页删掉「设备名/固件版本」死卡；help 文案同步；统一 .t-title/.t-sub/.t-tiny 字号类；裁剪页滑块与说明不再重叠。
- 文档补记：见 docs/02（协议）与 docs/08（卡片菜单）。
