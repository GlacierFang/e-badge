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
  background-color: #0E1116;
  color: #E8ECF2;
  font-family: -apple-system, "PingFang SC", "Helvetica Neue", sans-serif;
}
.card {
  background: #171B22;
  border-radius: 20px;
  padding: 16px;
}
.muted { color: #8A94A6; }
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
  color: #E8ECF2;
}
.circle {
  border-radius: 50%;
  overflow: hidden;
  display: flex;
  align-items: center;
  justify-content: center;
}
</style>
