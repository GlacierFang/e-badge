/* JPG 解码到帧缓冲（流式：从 LittleFS 读，不整帧进 RAM）
 *
 * 用 TJpgDec（ChaN, BSD-3-Clause，vendor 在 gfx/tjdec/）：
 *   jd_prepare  解析头 + 申请工作区
 *   jd_decomp   逐 MCU 解码，输出回调把 RGB565 直接写进帧缓冲
 */
#include "jpg_draw.h"
#include "gfx.h"
#include "store/photo_store.h"
#include "tjdec/tjpgd.h"

#include "esp_log.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "jpg";

/* 解码工作区：输入缓冲 512 + MCU 工作区（RGB888 16x16 = 768）+ 表 ≈ 4KB 够 */
static uint8_t s_pool[4096];

/* 输入回调：从 LittleFS 的 FILE* 流式读 */
static unsigned int jpg_in_func(JDEC *jd, uint8_t *buff, unsigned int nbyte)
{
    FILE *f = (FILE *)jd->device;
    if (!f) return 0;
    if (!buff) {
        /* 跳过 nbyte 字节 */
        if (fseek(f, (long)nbyte, SEEK_CUR) != 0) return 0;
        return nbyte;
    }
    return (unsigned int)fread(buff, 1, (size_t)nbyte, f);
}

/* 输出回调：把一行 RGB565 画进帧缓冲（原生小端，直接可用） */
static int jpg_out_func(JDEC *jd, void *bitmap, JRECT *rect)
{
    (void)jd;
    const uint16_t *src = (const uint16_t *)bitmap;
    int w = rect->right - rect->left + 1;
    for (int y = rect->top; y <= rect->bottom; y++) {
        for (int x = 0; x < w; x++) {
            /* 屏开 0x21 反显：帧缓冲存的值要取反补偿，与 gfx_color 一致 */
            gfx_pixel(rect->left + x, y, (uint16_t)(0xFFFF - src[(y - rect->top) * w + x]));
        }
    }
    /* 注意：这个版本的 TJpgDec 是「**非 0 才算继续**」——
     * tjpgd.c 里写的是：return outfunc(...) ? JDR_OK : JDR_INTR;
     * 之前这里 return 0，于是第一块 MCU 输出完就被判成 JDR_INTR(1) 中断，
     * 每张图都「JPG 解码失败 rc=1」—— 图存进去了但永远画不出来。 */
    return 1;   /* 非 0 = 继续解码 */
}

int jpg_draw_file(const char *name)
{
    FILE *f = photo_open(name);
    if (!f) {
        ESP_LOGW(TAG, "打不开 %s", name);
        return -1;
    }
    JDEC dec;
    memset(&dec, 0, sizeof(dec));
    if (jd_prepare(&dec, jpg_in_func, s_pool, sizeof(s_pool), f) != JDR_OK) {
        fclose(f);
        ESP_LOGW(TAG, "JPG 头解析失败 %s", name);
        return -2;
    }
    JRESULT rc = jd_decomp(&dec, jpg_out_func, 0);
    fclose(f);
    if (rc != JDR_OK) {
        ESP_LOGW(TAG, "JPG 解码失败 %s rc=%d", name, rc);
        return -3;
    }
    ESP_LOGI(TAG, "JPG 已绘制 %s", name);
    return 0;
}
