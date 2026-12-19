<template>
  <view class="page">

    <view class="card">
      <text class="h">一颗按键的三个手势</text>
      <text class="muted">消抖 20ms · 双击窗口 300ms · 长按 600ms</text>
      <view class="tbl">
        <view class="tr th"><text class="c1">场景</text><text class="c2">单击</text><text class="c3">双击</text><text class="c4">长按</text></view>
        <view class="tr"><text class="c1">卡片上（互动卡）</text><text class="c2">卡内动作</text><text class="c3">回菜单</text><text class="c4">熄屏/唤醒</text></view>
        <view class="tr"><text class="c1">卡片上（其他卡）</text><text class="c2">打开菜单</text><text class="c3">打开菜单</text><text class="c4">熄屏/唤醒</text></view>
        <view class="tr"><text class="c1">菜单里</text><text class="c2">下一项</text><text class="c3">上一项</text><text class="c4">确认进入</text></view>
      </view>
      <text class="muted">熄屏后按任意一下只唤醒，不会误触发动作。长按不松手从熄屏里醒来也一样。</text>
      <text class="muted">例外：倒计时卡上长按 = 换时长（不熄屏）；要熄屏请先双击回菜单再长按。</text>
    </view>

    <view class="card">
      <text class="h">首次使用</text>
      <text>1. 用 1208YD 开关开机（长按是熄屏，不是断电）。</text>
      <text>2. App 首页点「连接设备」，扫到 E-Badge 后连接。</text>
      <text>3. 设备屏幕会显示 6 位蓝牙配对码，手机系统会弹配对框，输入这个码即可（App 里不需要输码）。</text>
      <text>4. 配对成功后 App 自动推时间和天气；之后每 15 分钟推一次。</text>
      <text class="muted">日常使用不连手机也能跑：时间、天气、图库、所有按键操作都在设备上。</text>
    </view>

    <view class="card">
      <text class="h">11 张卡怎么用（按菜单顺序）</text>
      <view v-for="(c, i) in cards" :key="i" class="crow">
        <text class="cname">{{ c.name }}</text>
        <text class="cdesc">{{ c.desc }}</text>
      </view>
    </view>

    <view class="card">
      <text class="h">图库</text>
      <text>· App「图片」页：选图 → 拖动/捏合调整到黄圈里 → 下发。设备会存下来并按时轮播。</text>
      <text>· 轮播间隔在 App 图片页顶部滑杆调（5~300 秒）。</text>
      <text>· 在设备图库卡上单击 = 立刻切下一张。</text>
      <text>· App 图片页长按缩略图 = 删掉设备上那张图。</text>
      <text class="muted">照片按 240×240 方形存，圆屏只显示中间圆，四角看不到。</text>
    </view>

    <view class="card">
      <text class="h">遥控器卡（蓝牙快门）</text>
      <text>· 遥控器就是一枚「蓝牙相机快门」：手机不掏出来，捏一下徽章 = 拍照。</text>
      <text>· 设备停在遥控器卡上，单击 = 把相机快门键发给手机（手机需蓝牙连接）。</text>
      <text>· 双击 = 回到卡片菜单。</text>
      <text class="muted">手机要把它识别成输入设备（HID）；首次连接时系统可能会弹出配对/键盘提示；部分机型相机键可能不响应。</text>
    </view>

    <view class="card">
      <text class="h">倒计时</text>
      <text>· 设备倒计时卡：单击 = 开始/暂停；双击 = 回菜单；长按 = 换时长（5→25→45→90 分钟循环）。</text>
      <text>· 到 0 自动停。</text>
    </view>

    <view class="card">
      <text class="h">木鱼 / 转盘 / 氛围灯 / 通知</text>
      <text>· 木鱼：单击 +1 功德；转盘：单击起转；氛围灯：单击换效果（纯色/呼吸/跑马/渐变/彩虹/脉冲）。</text>
      <text>· 转盘选项固定为：火锅 / 鸡腿 / 再来 / 睡觉 / 摸鱼。</text>
<text>· 氛围灯颜色亮度、通知文本在 App「卡片」页配置，设备立即生效。</text>
      <text>· 通知文本显示在通知卡中轴滚动带里。</text>
    </view>

    <view class="card">
      <text class="h">Wi-Fi 配网（可选）</text>
      <text>· 手机不在身边 / 蓝牙没连时，设备可以自己连 Wi-Fi 取天气和 NTP 对时。</text>
      <text>· App「设置」→ 扫一扫附近的 Wi-Fi（或「用手机当前网络」）→ 输密码 → 下发。</text>
      <text>· ESP32-C3 只支持 2.4GHz；扫描要求：手机 Wi-Fi 开关已打开 + 「位置信息」权限 + 系统定位开关已开。扫不到就手动填 SSID。</text>
      <text class="muted">有蓝牙时优先用蓝牙推的数据，Wi-Fi 只是兜底。</text>
    </view>

    <view class="card">
      <text class="h">常见问题</text>
      <text>· 中文显示正常吗：显示异常说明固件没刷对版本，重刷最新固件。</text>
      <text>· 连不上：确认手机蓝牙已开、已给「附近设备」权限；设备未连接时先用按键切到任意卡。</text>
      <text>· 配对码输错：在手机系统配对框里重新输即可（配对码固定，不会变）。</text>
      <text>· 充电：充电时把 1208YD 开关断开（设备关机），TP4056 才能把电池充满。</text>
      <text>· 屏幕颜色：固件已做反显补偿；如果整屏颜色反了或左右镜像，是屏幕批次差异，联系我调初始化参数。</text>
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
        { name: '二维码', desc: '微信二维码；单击打开菜单' },
        { name: '木鱼', desc: '单击敲一下 +1 功德；双击回菜单' },
        { name: '转盘', desc: '单击起转；双击回菜单' },
        { name: '氛围灯', desc: '单击换效果；双击回菜单' },
        { name: '遥控器', desc: '单击=相机快门发给手机；双击回菜单' },
        { name: '通知', desc: '显示 App 发来的短文本；单击打开菜单' },
        { name: '倒计时', desc: '单击开始/暂停；双击回菜单；长按换时长' },
        { name: '日历', desc: '公历 + 农历 + 节气 + 星期；单击打开菜单' },
      ],
    }
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.card { margin-bottom: 14px; }
.card text { display: block; font-size: 13px; line-height: 22px; color: #C8CFDA; }
.h { font-size: 15px !important; font-weight: 600; color: #F2F3F5 !important; margin-bottom: 6px; }
.muted { color: #8E919B !important; font-size: 12px !important; }
.tbl { margin: 8px 0; }
.tr { display: flex; padding: 6px 0; border-bottom: 1px solid #22242A; }
.th text { color: #8E919B !important; font-size: 12px !important; }
.tr text { font-size: 12px !important; }
.c1 { flex: 1.6; }
.c2 { flex: 1; }
.c3 { flex: 1; }
.c4 { flex: 1.1; }
.crow { display: flex; padding: 5px 0; }
.crow text { display: block; }
.cname { width: 56px; color: #FFC24B !important; }
.cdesc { flex: 1; }
.pad { height: 20px; }
</style>
