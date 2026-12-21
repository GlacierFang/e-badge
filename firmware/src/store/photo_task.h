/* 图片存储任务：所有 FAT 读写都在这个任务里做
 *
 * 为什么要单独一个任务（2026-12-22）：
 *   原来 PKG_IMG_CHUNK 是在 NimBLE 的 **host 任务**里直接 fwrite 的。
 *   第一次写 tmpimg.bin 时，FAT 要新建文件、分配簇链、擦写扇区 ——
 *   这几百毫秒会把 ATT 应答堵住，手机端那次 write 直接超时 ->
 *   App 报「传输中断」。（第二次再点就成功，因为文件已存在、簇早分配好了。）
 *
 * 现在：BLE 回调只把数据 memcpy 进队列就立刻返回（ATT 应答不再被闪存 I/O 拖住），
 *       FAT 的写 / 校验 / 改名 / 回执通知全在这个任务里做。
 */
#ifndef PHOTO_TASK_H
#define PHOTO_TASK_H

#include <stdint.h>

/* 建任务（在 photo_store_init 之后调用） */
void photo_task_start(void);

/* 以下三个由 BLE 回调调用：只入队，不碰 FAT，绝不阻塞 */
int photo_task_push_meta(const char *name, uint32_t size, uint32_t crc);
int photo_task_push_chunk(const uint8_t *data, int len);
int photo_task_push_read(const char *name, uint32_t off, uint32_t len);

#endif /* PHOTO_TASK_H */
