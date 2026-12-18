/* LittleFS 图片库：App 分包直写 + 列表 + 流式读取
 *
 * 分区表里 littlefs 约 2.7MB，放 70~100 张 15~30KB 的 JPG。
 * 写入过程：SET_IMG_META -> 临时文件 .tmp -> 分包写 -> CRC32 通过后改名成正式名。
 */
#ifndef PHOTO_STORE_H
#define PHOTO_STORE_H

#include <stdint.h>
#include <stdio.h>

#define PHOTO_MAX 128

int  photo_store_init(void);

/* 开始一张：返回 0 成功 */
int  photo_begin(const char *name, uint32_t size, uint32_t crc32);
/* 写一段数据 */
int  photo_write(const uint8_t *data, int len);
/* 收齐并校验 */
int  photo_commit(void);
/* 已收字节数是否到达 meta 里声明的 size */
int  photo_upload_done(void);
uint32_t photo_written(void);
/* 放弃（出错时清理临时文件） */
void photo_abort(void);

/* 图片总数与第 n 张的文件名（n 从 0 开始） */
int  photo_count(void);
const char *photo_name(int index);

/* 删除某张图（App 端删图） */
int  photo_delete(const char *name);

/* 把图片名拼成逗号分隔串（最多 12 个），供状态快照上报 */
int  photo_names_csv(char *out, int cap);

/* 打开某张图（供解码器流式读取） */
FILE *photo_open(const char *name);

#endif /* PHOTO_STORE_H */
