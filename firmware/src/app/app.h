/* 应用层：BLE 协议处理与状态设置 */
#ifndef APP_H
#define APP_H

#include <stdint.h>

void app_init(void);
void app_set_card(int card_id);
void app_set_idle(int sec);
void app_set_enabled_mask(uint16_t mask);
int  app_enabled_mask(void);
int  app_idle_sec(void);

#endif /* APP_H */
