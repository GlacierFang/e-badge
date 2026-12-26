<template>
  <view class="page">
    <view class="card">
      <text class="t-title">一颗按键怎么按</text>
      <text class="t-tiny">消抖 20ms · 双击窗口 280ms · 长按 600ms</text>
      <view class="tbl">
        <view class="tr th"><text class="c1">场景</text><text class="c2">单击</text><text class="c3">双击</text><text class="c4">长按</text></view>
        <view class="tr"><text class="c1">图库/木鱼/氛围灯/重置</text><text class="c2">卡内动作</text><text class="c3">无</text><text class="c4">退出回菜单</text></view>
        <view class="tr"><text class="c1">时钟/天气/日历</text><text class="c2">打开菜单</text><text class="c3">无</text><text class="c4">回菜单</text></view>
        <view class="tr"><text class="c1">倒计时卡</text><text class="c2">开始/暂停</text><text class="c3">退出回菜单</text><text class="c4">换时长</text></view>
        <view class="tr"><text class="c1">菜单里</text><text class="c2">下一项</text><text class="c3">无</text><text class="c4">确认进入</text></view>
      </view>
      <text class="t-tiny">单击松手立刻生效，不用等；双击只在倒计时卡上表示「退出回菜单」（会把刚才那下开始/暂停撤回），其余地方快速点两下就是两下。</text>
      <text class="t-tiny">要换卡：卡片上长按回菜单 → 单击选卡 → 长按进入（菜单只能单向循环，多点几下就到）。</text>
      <text class="t-tiny">没有长按熄屏：息屏时长在 App「设置 → 空闲息屏」里调（可设长亮）；App「设置 → 唤醒设备」也能把屏点亮（连接、切卡、改灯效、传图时也会自动亮）。息屏后按任意一下只唤醒，不会误触发动作。</text>
    </view>

    <view class="card">
      <text class="t-title">首次使用</text>
      <text class="t-sub">1. 用 1208YD 开关开机（那个开关是断电，不是熄屏）。</text>
      <text class="t-sub">2. App 首页点「搜索设备」，在列表里点 E-Badge，连上就能用（没有配对码，也没有绑定）。</text>
      <text class="t-sub">3. 连上后 App 自动推时间和天气；之后每 15 分钟推一次。</text>
      <text class="t-tiny">App 关闭后设备照常能用：时间、天气、图库、所有按键操作都在设备上。</text>
    </view>

    <view class="card">
      <text class="t-title">8 张卡怎么用（按菜单顺序）</text>
      <view v-for="(c, i) in cards" :key="i" class="crow">
        <text class="cname">{{ c.name }}</text>
        <text class="cdesc">{{ c.desc }}</text>
      </view>
    </view>

    <view class="card">
      <text class="t-title">图库</text>
      <text class="t-sub">· App「图片」页：选图 → 拖动/捏合调整到黄圈里 → 下发。设备会存下来并按时轮播。</text>
      <text class="t-sub">· 轮播间隔在 App 图片页的「轮播间隔」里选或填（5~3600 秒）。</text>
      <text class="t-sub">· 在设备图库卡上单击 = 立刻切下一张。</text>
      <text class="t-sub">· App 图片页长按缩略图 = 删掉设备上那张图。</text>
      <text class="t-tiny">照片按 240×240 方形存，圆屏只显示中间圆，四角看不到。</text>
    </view>

    <view class="card">
      <text class="t-title">倒计时</text>
      <text class="t-sub">· 设备倒计时卡：单击 = 开始/暂停；长按 = 换时长（5→25→45→90 分钟循环）；双击 = 退出回菜单（撤回刚才那下切换）。</text>
      <text class="t-sub">· 到 0 自动停。</text>
    </view>

    <view class="card">
      <text class="t-title">木鱼 / 氛围灯</text>
      <text class="t-sub">· 木鱼：单击 +1 功德（功德数会保存，重启不丢）；长按回菜单。</text>
      <text class="t-sub">· 氛围灯：单击换效果（纯色/呼吸/跑马/渐变/彩虹/脉冲）；长按回菜单；颜色亮度在 App「灯效」页配置。</text>
    </view>

    <view class="card">
      <text class="t-title">常见问题</text>
      <text class="t-sub">· 中文显示正常吗：显示异常说明固件没刷对版本，重刷最新固件。</text>
      <text class="t-sub">· 连不上：确认手机蓝牙已开、已给「附近设备」权限；把手机蓝牙关开一次再试。</text>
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
        { name: '图库', desc: '照片轮播；单击切下一张；长按回菜单' },
        { name: '时钟', desc: '数字时钟 + 日期 + 星期；单击打开菜单' },
        { name: '天气', desc: '温度 + 天气图标 + 文案；单击打开菜单' },
        { name: '木鱼', desc: '单击敲一下 +1 功德（已保存）；长按回菜单' },
        { name: '氛围灯', desc: '单击换效果；长按回菜单' },
        { name: '倒计时', desc: '单击开始/暂停；双击回菜单（撤上一下）；长按换时长' },
        { name: '日历', desc: '公历 + 农历 + 节气 + 星期；单击打开菜单' },
        { name: '重置设备', desc: '单击 → 6 秒内再点一次确认；长按回菜单；清空配置并重启（图库保留）' },
      ],
    }
  },
}
</script>

<style scoped>
.page { padding: 16px; }
.tbl { margin: 10px 0 4px; }
.tr { display: flex; padding: 7px 0; border-bottom: 1px solid #F1ECF3; }
.th text { color: #A29AB0; font-size: 12px; }
.tr text { color: #6A6280; font-size: 12px; }
.c1 { flex: 1.6; }
.c2 { flex: 1; }
.c3 { flex: 1; }
.c4 { flex: 1.1; }
.crow { display: flex; padding: 6px 0; }
.cname { width: 66px; color: #B07C14; font-size: 13px; }
.cdesc { flex: 1; min-width: 0; font-size: 13px; color: #6A6280; }
.pad { height: 20px; }
</style>
