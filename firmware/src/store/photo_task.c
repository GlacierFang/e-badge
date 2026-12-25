#include "photo_task.h"
#include "photo_store.h"
#include "ble/ble.h"
#include "ble/proto.h"
#include "cards/cards.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include <string.h>

#define TAG "photo_task"

#define MSG_META  1
#define MSG_CHUNK 2
#define MSG_READ  3

#define CHUNK_MAX 512     /* 一片最大字节（BLE 单包上限 490，留点余量） */
#define READ_MAX  480     /* 一次回传的最大字节 */
#define Q_LEN     32      /* 队列深度：FAT 第一次写要分配簇链（几百毫秒），
                             * 这期间 App 可能已经推来十几片，队列要够深 */
#define Q_WAIT_MS 800     /* 队列满时最多等这么久（背压，而不是丢片） */

typedef struct {
    uint8_t type;
    int     len;
    char    name[32];
    uint32_t size;
    uint32_t crc;
    uint32_t off;
    uint8_t data[CHUNK_MAX];
} msg_t;

static QueueHandle_t s_q = NULL;

/* 进度回执（0x04）：status 0=收集中 1=已完成 2=失败，后 3 字节是已收字节数 */
static void send_progress(uint8_t status)
{
    uint8_t prog[4];
    uint32_t w = photo_written();
    prog[0] = status;
    prog[1] = (uint8_t)(w & 0xFF);
    prog[2] = (uint8_t)((w >> 8) & 0xFF);
    prog[3] = (uint8_t)((w >> 16) & 0xFF);
    ble_send(PKG_IMG_PROGRESS, prog, 4);
}

static void handle_meta(const msg_t *m)
{
    if (photo_begin(m->name, m->size, m->crc) != 0) {
        ESP_LOGW(TAG, "开始收图失败");
        send_progress(2);
        return;
    }
    /* 「就绪」信号：文件已经建好（FAT 簇链已分配），App 可以开始发片了。
     *
     * 为什么需要：photo_begin() 里 fopen(tmpimg.bin,"wb") 第一次要分配簇链，
     * 这几百毫秒里 flash 一直在写、CPU 处于停顿状态，空口收不到包。
     * App 如果 meta 一发完就推片，片正好撞在这个窗口里被丢掉 -> 传输中断 ->
     * 用户要点好几次才成功。现在用 status=0 + written=0 这一条回执当「就绪」，
     * App 等到它才开始推片，就不用靠猜时间了。
     *
     * 兼容性：旧 App 收到 status=0 一律忽略 -> 行为不变（老固件配新 App 也照跑）。 */
    send_progress(0);
}

static void handle_chunk(const msg_t *m)
{
    uint8_t status = 0;
    if (photo_write(m->data, m->len) != 0) {
        ESP_LOGW(TAG, "写图片块失败");
        photo_abort();
        status = 2;
    } else if (photo_upload_done()) {
        int rc = photo_commit();
        if (rc == 0) {
            status = 1;
            cards_invalidate();   /* 重新解码显示新照片 */
            ESP_LOGI(TAG, "图片已保存，共 %d 张", photo_count());
            ble_send_state();
        } else {
            status = 2;
            ESP_LOGW(TAG, "图片校验/保存失败 rc=%d", rc);
        }
    }
    send_progress(status);
}

/* 回传一段图片（App 的图库缩略图） */
static void handle_read(const msg_t *m)
{
    static uint8_t buf[READ_MAX];
    uint8_t out[8 + READ_MAX];
    int n = 0;
    uint32_t total = 0;
    memset(out, 0, sizeof(out));
    /* 按**协商后的 MTU** 收窄长度：MTU 没谈成时也绝不发超长包（发了会被丢）。
     * 同时回上文件总长，App 靠它判断「传完了」，不再靠「短包=结尾」猜。 */
    int max = ble_max_payload();
    if (max > READ_MAX) max = READ_MAX;
    if (m->len > 0 && m->len < max) max = m->len;
    if (photo_read_chunk(m->name, m->off, buf, max, &n, &total) != 0 || n <= 0) {
        n = 0;
        total = 0;
    }
    uint32_t off = m->off;
    /* payload: offset(4B LE) + total(4B LE) + 图片字节 */
    out[0] = (uint8_t)(off & 0xFF);
    out[1] = (uint8_t)((off >> 8) & 0xFF);
    out[2] = (uint8_t)((off >> 16) & 0xFF);
    out[3] = (uint8_t)((off >> 24) & 0xFF);
    out[4] = (uint8_t)(total & 0xFF);
    out[5] = (uint8_t)((total >> 8) & 0xFF);
    out[6] = (uint8_t)((total >> 16) & 0xFF);
    out[7] = (uint8_t)((total >> 24) & 0xFF);
    if (n > 0) memcpy(out + 8, buf, (size_t)n);
    ble_send(PKG_PHOTO_DATA, out, 8 + n);
}

static void task(void *arg)
{
    msg_t m;
    (void)arg;
    for (;;) {
        if (xQueueReceive(s_q, &m, portMAX_DELAY) != pdTRUE) continue;
        switch (m.type) {
            case MSG_META:  handle_meta(&m);  break;
            case MSG_CHUNK: handle_chunk(&m); break;
            case MSG_READ:  handle_read(&m);  break;
            default: break;
        }
    }
}

void photo_task_start(void)
{
    if (s_q) return;
    s_q = xQueueCreate(Q_LEN, sizeof(msg_t));
    if (!s_q) {
        ESP_LOGE(TAG, "队列创建失败");
        return;
    }
    if (xTaskCreate(task, "photo_task", 4096, NULL, 4, NULL) != pdPASS) {
        ESP_LOGE(TAG, "任务创建失败");
    }
}

int photo_task_push_meta(const char *name, uint32_t size, uint32_t crc)
{
    if (!s_q) return -1;
    msg_t m;
    memset(&m, 0, sizeof(m));
    m.type = MSG_META;
    if (name) {
        strncpy(m.name, name, sizeof(m.name) - 1);
        m.name[sizeof(m.name) - 1] = 0;
    }
    m.size = size;
    m.crc = crc;
    return xQueueSend(s_q, &m, 0) == pdTRUE ? 0 : -1;
}

int photo_task_push_chunk(const uint8_t *data, int len)
{
    if (!s_q || !data || len <= 0 || len > CHUNK_MAX) return -1;
    msg_t m;
    memset(&m, 0, sizeof(m));
    m.type = MSG_CHUNK;
    m.len = len;
    memcpy(m.data, data, (size_t)len);
    /* 队列满就**等**一下（背压），别把这一片丢了 ——
     * 丢一片 = 整张图 CRC 不过 = 白传一次。 */
    return xQueueSend(s_q, &m, pdMS_TO_TICKS(Q_WAIT_MS)) == pdTRUE ? 0 : -1;
}

int photo_task_push_read(const char *name, uint32_t off, uint32_t len)
{
    if (!s_q || !name || !name[0]) return -1;
    if (len > READ_MAX) len = READ_MAX;
    msg_t m;
    memset(&m, 0, sizeof(m));
    m.type = MSG_READ;
    strncpy(m.name, name, sizeof(m.name) - 1);
    m.name[sizeof(m.name) - 1] = 0;
    m.off = off;
    m.len = (int)len;
    return xQueueSend(s_q, &m, 0) == pdTRUE ? 0 : -1;
}
