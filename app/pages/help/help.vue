<template>
  <view class="page">
    <view class="card">
      <text class="t-title">一颗按键的三个手势</text>
      <text class="t-tiny">消抖 20ms · 双击窗口 300ms · 长按 600ms</text>
      <view class="tbl">
        <view class="tr th"><text class="c1">场景</text><text class="c2">单击</text><text class="c3">双击</text><text class="c4">长按</text></view>
        <view class="tr"><text class="c1">卡片上（互动卡）</text><text class="c2">卡内动作</text><text class="c3">回菜单</text><text class="c4">熄屏/唤醒</text></view>
        <view class="tr"><text class="c1">卡片上（其他卡）</text><text class="c2">打开菜单</text><text class="c3">打开菜单</text><text class="c4">熄屏/唤醒</text></view>
        <view class="tr"><text class="c1">菜单里</text><text class="c2">下一项</text><text class="c3">上一项</text><text class="c4">确认进入</text></view>
      </view>
      <text class="t-tiny">熄屏后按任意一下只唤醒，不会误触发动作。</text>
      <text class="t-tiny">例外：倒计时卡上长按 = 换时长（不熄屏）；要熄屏请先双击回菜单再长按。</text>
    </view>

    <view class="card">
      <text class="t-title">首次使用</text>
      <text class="t-sub">1. 用 1208YD 开关开机（长按是熄屏，不是断电）。</text>
      <text class="t-sub">2. App 首页点「搜索设备」，在列表里点 E-Badge 连接（不需要输配对码，直接绑定成功）。</text>
      <text class="t-sub">3. 连上后 App 自动推时间和天气；之后每 15 分钟推一次。</text>
      <text class="t-sub">4. 也可以用手机「系统设置 → 蓝牙」里点 E-Badge 配对。如果点了没反应，把手机蓝牙关开一次再试。</text>
      <text class="t-tiny">日常使用不连手机也能跑：时间、天气、图库、所有按键操作都在设备上。</text>
    </view>

    <view class="card">
      <text class="t-title">10 张卡怎么用（按菜单顺序）</text>
      <view v-for="(c, i) in cards" :key="i" class="crow">
        <text class="cname">{{ c.name }}</text>
        <text class="cdesc">{{ c.desc }}</text>
      </view>
    </view>

    <view class="card">
      <text class="t-title">图库</text>
      <text class="t-sub">· App「图片」页：选图 → 拖动/捏合调整到黄圈里 → 下发。设备会存下来并按时轮播。</text>
      <text class="t-sub">· 轮播间隔在 App 图片页顶部滑杆调（5~300 秒）。</text>
      <text class="t-sub">· 在设备图库卡上单击 = 立刻切下一张。</text>
      <text class="t-sub">· App 图片页长按缩略图 = 删掉设备上那张图。</text>
      <text class="t-tiny">照片按 240×240 方形存，圆屏只显示中间圆，四角看不到。</text>
    </view>

    <view class="card">
      <text class="t-title">二维码</text>
      <text class="t-sub">· App「卡片」页 → 选择二维码图片并上传：合成 240×240 白底、二维码 168×168 居中，显示在设备「二维码」卡。</text>
      <text class="t-sub">· 没传过时设备显示占位提示。</text>
    </view>

    <view class="card">
      <text class="t-title">倒计时</text>
      <text class="t-sub">· 设备倒计时卡：单击 = 开始/暂停；双击 = 回菜单；长按 = 换时长（5→25→45→90 分钟循环）。</text>
      <text class="t-sub">· 到 0 自动停。</text>
    </view>

    <view class="card">
      <text class="t-title">木鱼 / 转盘 / 氛围灯</text>
      <text class="t-sub">· 木鱼：单击 +1 功德（功德数会保存，重启不丢）。</text>
      <text class="t-sub">· 转盘：单击起转，选项固定为 火锅 / 鸡腿 / 再来 / 睡觉 / 摸鱼。</text>
      <text class="t-sub">· 氛围灯：单击换效果（纯色/呼吸/跑马/渐变/彩虹/脉冲）；颜色亮度在 App「卡片」页配置。</text>
    </view>

    <view class="card">
      <text class="t-title">清除配对</text>
      <text class="t-sub">· 菜单最后一张卡：单击一次 → 显示「再点一次确认清除」→ 6 秒内再单击一次才会清除并重启。</text>
      <text class="t-sub">· 双击或超过 6 秒 = 取消。清除后设备回到未绑定状态。</text>
    </view>

    <view class="card">
      <text class="t-title">Wi-Fi 配网（可选）</text>
      <text class="t-sub">· 手机不在身边 / 蓝牙没连时，设备可以自己连 Wi-Fi 取天气和 NTP 对时。</text>
      <text class="t-sub">· App「设置」→ 扫一扫附近的 Wi-Fi（或「用手机当前网络」）→ 输密码 → 保存并下发。</text>
      <text class="t-sub">· 下发后 App 会显示设备状态：连接中 / 已连上 / 连接失败（原因）。</text>
      <text class="t-tiny">ESP32-C3 只支持 2.4GHz；扫描要求：手机 Wi-Fi 开关已打开 + 「位置信息」权限 + 系统定位开关已开。扫不到就手动填 SSID。有蓝牙时优先用蓝牙推的数据，Wi-Fi 只是兜底。</text>
    </view>

    <view class="card">
      <text class="t-title">常见问题</text>
      <text class="t-sub">· 中文显示正常吗：显示异常说明固件没刷对版本，重刷最新固件。</text>
      <text class="t-sub">· 连不上：确认手机蓝牙已开、已给「附近设备」权限；先把手机蓝牙关开一次（清掉手机侧的旧设备缓存）再试。</text>
      <text class="t-sub">· 想换手机或重新配：到设备菜单里的「清除配对」卡清除，再重新连接。</text>
      <text class="t-sub">· 充电：充电时把 1208YD 开关断开（设备关机），TP4056 才能把电池充满。</text>
      <text class="t-sub">· 屏幕颜色：固件已做反显补偿；如果整屏颜色反了或左右镜像，是屏幕批次差异，联系我调初始化参数。</text>
    </view>

    <view class="pad"></view>
  </view>
</template>

<script>
export default {
  data() {
    return {
      cards: [
        { name: '图库', desc: '照片轮播；单击切下一张；双击回菜单' },
        { name: '时钟', desc: '数字时钟 + 日期 + 星期；单击打开菜单' },
        { name: '天气', desc: '温度 + 天气图标 + 文案；单击打开菜单' },
        { name: '二维码', desc: '显示 App 上传的二维码图片；没传过显示占位' },
        { name: '木鱼', desc: '单击敲一下 +1 功德（已保存）；双击回菜单' },
        { name: '转盘', desc: '单击起转；双击回菜单' },
        { name: '氛围灯', desc: '单击换效果；双击回菜单' },
        { name: '倒计时', desc: '单击开始/暂停；双击回菜单；长按换时长' },
        { name: '日历', desc: '公历 + 农历 + 节气 + 星期；单击打开菜单' },
        { name: '清除配对', desc: '单击 → 再点一次确认；6 秒内有效；双击取消' },
      ],
    }
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.card { margin-bottom: 12px; }
.card text { display: block; }
.tbl { margin: 8px 0; }
.tr { display: flex; padding: 6px 0; border-bottom: 1px solid #22242A; }
.th text { color: #8E919B; font-size: 12px; }
.tr text { font-size: 12px; color: #C8CFDA; }
.c1 { flex: 1.6; }
.c2 { flex: 1; }
.c3 { flex: 1; }
.c4 { flex: 1.1; }
.crow { display: flex; padding: 5px 0; }
.cname { width: 64px; color: #FFC24B; font-size: 13px; }
.cdesc { flex: 1; min-width: 0; font-size: 13px; color: #C8CFDA; }
.pad { height: 20px; }
</style>
