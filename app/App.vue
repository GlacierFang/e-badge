<script>
import { onNotify } from './utils/ble.js'

export default {
  onLaunch() {
    onNotify()
  },
  onShow() {},
  onHide() {},
}
</script>

<style>
/* 小徽章 App —— 马卡龙色系（浅底）
 *
 * 配色唯一真相源（各页照抄这几行，别再随手写别的颜色）：
 *   页面底 #FBF7F4   卡片底 #FFFFFF   卡片描边 #EFE6EC
 *   主文字 #4B4459   次文字 #6A6280   弱化 #A29AB0
 *   主色   #FFD98E（奶油黄）  —— 浅底上用它当**文字**不行，要用深色版 #B07C14
 *   成功 #A8E6CF / 警告 #FFB3B3
 */
page {
  background-color: #FBF7F4;
  color: #4B4459;
  font-family: -apple-system, "PingFang SC", "Helvetica Neue", sans-serif;
}

/* 卡片：全局统一，各页不要再自己写一遍 */
.card {
  background: #FFFFFF;
  border: 1px solid #EFE6EC;
  border-radius: 16px;
  padding: 16px;
  margin-bottom: 12px;
}

.muted { color: #8C849C; }
.accent { color: #B07C14; }
.row { display: flex; align-items: center; }
.between { justify-content: space-between; }

/* 主按钮：奶油黄底 + 深色字 */
.btn {
  background: #FFD98E;
  color: #4B4459;
  border-radius: 26px;
  height: 52px;
  line-height: 52px;
  text-align: center;
  font-weight: 600;
}
.btn.ghost {
  background: #F4EFF6;
  color: #6A6280;
}

.circle {
  border-radius: 50%;
  overflow: hidden;
  display: flex;
  align-items: center;
  justify-content: center;
}

/* 统一字号层级：全站只有这四级，不要再写零散 font-size */
.t-title { font-size: 18px; font-weight: 600; color: #4B4459; display: block; margin-bottom: 6px; }
.t-body { font-size: 15px; color: #4B4459; display: block; line-height: 23px; }
.t-sub { font-size: 13px; color: #6A6280; display: block; line-height: 21px; }
.t-tiny { font-size: 12px; color: #A29AB0; display: block; line-height: 19px; margin-top: 6px; }
.ell { flex: 1; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
</style>
