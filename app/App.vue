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
/* 小徽章 —— 深色主题 + 琥珀强调色；一切预览都是圆的 */
page {
  background-color: #0F1012;
  color: #F2F3F5;
  font-family: -apple-system, "PingFang SC", "Helvetica Neue", sans-serif;
}
.card {
  background: #18191C;
  border: 1px solid #2A2C33;
  border-radius: 16px;
  padding: 16px;
}
.muted { color: #8E919B; }
.accent { color: #FFC24B; }
.row { display: flex; align-items: center; }
.between { justify-content: space-between; }
.btn {
  background: #FFC24B;
  color: #1A1206;
  border-radius: 26px;
  height: 52px;
  line-height: 52px;
  text-align: center;
  font-weight: 600;
}
.btn.ghost {
  background: #232936;
  color: #F2F3F5;
}
.circle {
  border-radius: 50%;
  overflow: hidden;
  display: flex;
  align-items: center;
  justify-content: center;
}

/* 统一字号层级（各页都用这几个类，别再随手写 font-size） */
.t-title { font-size: 18px; font-weight: 600; color: #F2F3F5; display: block; margin-bottom: 6px; }
.t-body { font-size: 15px; color: #F2F3F5; display: block; line-height: 23px; }
.t-sub { font-size: 13px; color: #C8CFDA; display: block; line-height: 21px; }
.t-tiny { font-size: 12px; color: #8E919B; display: block; line-height: 19px; margin-top: 6px; }
.ell { flex: 1; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
</style>
