/* 应用层：BLE 协议处理与状态设置 */
#ifndef APP_H
#define APP_H

#include <stdint.h>

void app_init(void);
void app_set_card(int card_id);
void app_set_idle(int sec);
int  app_idle_sec(void);
void app_set_sleep(int sec);
int  app_sleep_sec(void);

#endif /* APP_H */
