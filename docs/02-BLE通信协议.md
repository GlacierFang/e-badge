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
| 0x01 | HELLO | JSON：固件版本、协议版本、当前卡片、剩余 LittleFS 字节 |
| 0x02 | STATUS | JSON：卡片切换/交互/木鱼计数/转盘结果 |
| 0x03 | HEARTBEAT | u8 电量 + u16 剩余存储 KB + u8 卡类型 |
| 0x04 | IMG_PROGRESS | u16 已收字节 + u8 状态 |
| 0x05 | BUTTON | u8 按键事件码（单击/双击/长按） |

### 3.2 App → 设备（Write）

| 码 | 名称 | 负载 |
|---|---|---|
| 0x10 | SET_TIME | u32 unix (LE) + u16 tzOffsetMin |
| 0x11 | SET_WEATHER | JSON：温度、天气码、图标、日出日落、月相 0..1 |
| 0x12 | SET_TEXT | JSON：{card, text, scroll, expireAt} 通知/歌词 |
| 0x13 | SET_CARD | u8 卡片编号（远程直达） |
| 0x14 | SET_CARDS_MASK | u16 位掩码（9 张卡）+ 轮播间隔 u16 秒 |
| 0x15 | SET_WHEEL | JSON：转盘选项数组（≤16 项） |
| 0x16 | SET_IMG_META | JSON：{name, w, h, size, crc32, isQr} 图片元信息 |
| 0x17 | IMG_CHUNK | 图片数据分片（头片/数据片/尾片，见 §4） |
| 0x18 | SET_WIFI | JSON：SSID/密码（可选，为将来 OTA 预留） |
| 0x19 | PING | 空 |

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
- Wi-Fi 自取时，设备用配网时下发的 `weatherUrl` + `weatherKey`，解析出同样字段。

### 7.2 时钟

- App 下发（`0x10 SET_TIME`）：unix + tz 偏移分钟。
- Wi-Fi 自取：NTP（UTC）+ 同一份 tz 偏移（App 配网时下发，用户在 App 选城市时确定）。
- **时区只走 App**：设备不做 IP 定位，避免额外依赖。

### 7.3 Wi-Fi 配网（`0x18 SET_WIFI`）

负载 JSON：

{
  "ssid": "...",
  "pwd": "...",
  "tzOffsetMin": 480,
  "weatherUrl": "https://api.example.com/weather?city=xxx",
  "weatherKey": "xxxx",
  "refreshSec": 1800
}

- 设备把 `pwd` / `weatherKey` 写入 **加密 NVS**，不落明文 flash。
- `refreshSec` 是 Wi-Fi 兜底刷新的轮询间隔（默认 1800 秒）。

### 7.4 设备 → App 追加类型码

| 码 | 名称 | 负载 |
|---|---|---|
| 0x06 | NET_STATUS | u8 状态（0 空闲 1 配网中 2 已连接 3 失败）+ u8 RSSI + u8 数据来源（0 BLE 1 WiFi 2 缓存） |
| 0x07 | WIFI_CRED | 配网结果回执 |
