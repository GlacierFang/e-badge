/* 素材索引 —— 自动生成，勿手改。
 * 生成器: firmware/tools/gen_assets.py
 * 用法: res_image("weather_clear") 取图；查不到返回 NULL。
 */
#ifndef RES_IMAGES_H
#define RES_IMAGES_H
#include <stdint.h>

#include "res_assets/icons/weather.h"
#include "res_assets/icons/card.h"
#include "res_assets/icons/key.h"
#include "res_assets/icons/ui.h"
#include "res_assets/bitmaps.h"

typedef struct {
    const char *name;
    const uint8_t *px;   /* RGB565 高, RGB565 低, alpha */
    uint16_t w;
    uint16_t h;
} res_img_t;

static const res_img_t res_images[] = {
};

#define RES_IMAGE_COUNT (int)(sizeof(res_images) / sizeof(res_images[0]))

static const res_img_t *res_image(const char *name)
{
    for (int i = 0; i < RES_IMAGE_COUNT; i++) {
        const char *a = res_images[i].name;
        const char *b = name;
        while (*a && *b && *a == *b) { a++; b++; }
        if (*a == 0 && *b == 0) return &res_images[i];
    }
    return 0;
}

#endif
