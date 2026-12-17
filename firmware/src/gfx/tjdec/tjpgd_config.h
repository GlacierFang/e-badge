/* TJpgDec（ChaN，BSD-3-Clause）在本项目的编译配置
 *
 * 原始版本来自 RT-Thread-packages/TJpgDec（把 <rtthread.h> 换成这个头文件）。
 *
 * 关键取舍：
 *   - 输出 **RGB565**（JD_FORMAT=1）：解码器内部按 RGB888 算，再压成 565，
 *     且写入 uint16_t 数组时是**原生小端** → 可以直接 memcpy 进我们的帧缓冲，
 *     **不需要换字节序**。
 *   - 输入缓冲 512B：流式从 LittleFS 读，不把整张图（15~30KB）塞进 RAM。
 *   - 不开缩放（1:1 输出 240x240）。
 */
#ifndef TJPGD_CONFIG_H
#define TJPGD_CONFIG_H

#include <stdint.h>
#include <stdlib.h>

/* RT-Thread 版用了 rt_inline 宏（原本在 rtthread.h）—— 这里补上 */
#define rt_inline static inline

#define TJPGD_USING_FORMAT_RGB565
#define TJPGD_INPUT_BUFFER_SIZE   512
/* TJPGD_USING_SCALE 不定义 -> 1:1 输出 */
/* TJPGD_USING_TBLCLIP 不定义 -> 省 1KB code */

#endif /* TJPGD_CONFIG_H */
