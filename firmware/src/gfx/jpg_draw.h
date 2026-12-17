/* JPG 解码到帧缓冲（流式：从 LittleFS 读，不整帧进 RAM） */
#ifndef JPG_DRAW_H
#define JPG_DRAW_H

/* 把一张 JPG 画到帧缓冲中央（1:1 240x240）；成功返回 0 */
int jpg_draw_file(const char *name);

#endif
