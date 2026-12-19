/* 素材索引 —— 自动生成，勿手改。
 * 生成器: firmware/tools/gen_assets.py
 * 用法: res_image("weather_clear") 取图；查不到返回 NULL。
 */
#ifndef RES_IMAGES_H
#define RES_IMAGES_H
#include <stdint.h>

#include "res_weather.h"
#include "res_card.h"
#include "res_key.h"
#include "res_ui.h"
#include "res_bitmap.h"

typedef struct {
    const char *name;
    const uint8_t *px;   /* RGB565 高, RGB565 低, alpha */
    uint16_t w;
    uint16_t h;
} res_img_t;

static const res_img_t res_images[] = {
    { "weather_clear", res_weather_clear, 32, 32 },  /* 晴（白天）—— WMO 0,1 */
    { "weather_clear_night", res_weather_clear_night, 32, 32 },  /* 晴（夜间，月牙）—— WMO 0,1 且 is_day=0 */
    { "weather_partly", res_weather_partly, 32, 32 },  /* 局部多云 —— WMO 2 */
    { "weather_overcast", res_weather_overcast, 32, 32 },  /* 阴 —— WMO 3（**先出这张定笔法，其余照它派生**） */
    { "weather_fog", res_weather_fog, 32, 32 },  /* 雾 —— WMO 45,48 */
    { "weather_drizzle", res_weather_drizzle, 32, 32 },  /* 毛毛雨 —— WMO 51,53,55,56,57 */
    { "weather_rain_light", res_weather_rain_light, 32, 32 },  /* 小雨 —— WMO 61 */
    { "weather_rain_mid", res_weather_rain_mid, 32, 32 },  /* 中雨 —— WMO 63 */
    { "weather_rain_heavy", res_weather_rain_heavy, 32, 32 },  /* 大雨 —— WMO 65 */
    { "weather_freezing", res_weather_freezing, 32, 32 },  /* 冻雨 —— WMO 66,67 */
    { "weather_snow_light", res_weather_snow_light, 32, 32 },  /* 小雪 —— WMO 71,77 */
    { "weather_snow_mid", res_weather_snow_mid, 32, 32 },  /* 中雪 —— WMO 73 */
    { "weather_snow_heavy", res_weather_snow_heavy, 32, 32 },  /* 大雪 —— WMO 75,86 */
    { "weather_showers", res_weather_showers, 32, 32 },  /* 阵雨 —— WMO 80,81,82 */
    { "weather_snow_showers", res_weather_snow_showers, 32, 32 },  /* 阵雪 —— WMO 85 */
    { "weather_thunder", res_weather_thunder, 32, 32 },  /* 雷暴 —— WMO 95,96,99 */
    { "card_gallery", res_card_card_gallery, 48, 48 },  /* 图库（相框/山与太阳）—— 卡 ID 0 */
    { "card_clock", res_card_card_clock, 48, 48 },  /* 圆形时钟 —— 卡 ID 1 */
    { "card_weather", res_card_card_weather, 48, 48 },  /* 天气与日昼月相 —— 卡 ID 2 */
    { "card_qr", res_card_card_qr, 48, 48 },  /* 微信二维码名片 —— 卡 ID 3 */
    { "card_woodfish", res_card_card_woodfish, 48, 48 },  /* 电子木鱼 —— 卡 ID 4 */
    { "card_wheel", res_card_card_wheel, 48, 48 },  /* 动态转盘 —— 卡 ID 5 */
    { "card_lamp", res_card_card_lamp, 48, 48 },  /* 氛围灯/应援灯牌 —— 卡 ID 6 */
    { "card_remote", res_card_card_remote, 48, 48 },  /* BLE HID 遥控器 —— 卡 ID 7 */
    { "card_notify", res_card_card_notify, 48, 48 },  /* 通知/歌词副屏 —— 卡 ID 8 */
    { "card_timer", res_card_card_timer, 48, 48 },  /* 倒计时/番茄钟 —— 卡 ID 9（P1） */
    { "card_calendar", res_card_card_calendar, 48, 48 },  /* 日历/农历/节气 —— 卡 ID 10（P1） */
    { "key_camera", res_key_key_camera, 24, 24 },  /* 相机快门 —— 遥控器卡：拍照 */
    { "key_page", res_key_key_page, 24, 24 },  /* 翻页 —— 遥控器卡：上一张/下一张 */
    { "key_vol_up", res_key_key_vol_up, 24, 24 },  /* 喇叭+加号 —— 遥控器卡：音量+ */
    { "key_vol_down", res_key_key_vol_down, 24, 24 },  /* 喇叭+减号 —— 遥控器卡：音量- */
    { "ui_cursor", res_ui_ui_cursor, 24, 24 },  /* 向下三角 —— 菜单当前项光标 */
    { "ui_arrow_left", res_ui_ui_arrow_left, 24, 24 },  /* 左箭头 —— 菜单横向滚动提示 */
    { "ui_arrow_right", res_ui_ui_arrow_right, 24, 24 },  /* 右箭头 —— 菜单横向滚动提示 */
    { "ui_check", res_ui_ui_check, 24, 24 },  /* 对勾 —— 倒计时已完成 */
    { "ui_bluetooth", res_ui_ui_bluetooth, 24, 24 },  /* 蓝牙图标 —— 等待配对页（Lucide ISC） */
    { "bitmap_woodfish", res_bitmap_woodfish, 96, 96 },  /* 木鱼图形（剪影）—— 木鱼卡中央；敲击回弹由固件程序缩放，只要这一张 */
    { "bitmap_app_icon", res_bitmap_app_icon, 128, 128 },  /* 开机动画图标 —— 由 assets/app/app_icon.png 缩到 128（勿手改） */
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
