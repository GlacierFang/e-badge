#include "photo_store.h"

#include "esp_vfs_fat.h"
#include "esp_log.h"
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static const char *TAG = "photos";
#define MOUNT_POINT "/spiflash"

static int  s_count = 0;
static wl_handle_t s_wl = WL_INVALID_HANDLE;
static char s_names[PHOTO_MAX][32];
static FILE *s_fp = NULL;
static char s_tmp[40];
static uint32_t s_expect_crc = 0;
static uint32_t s_crc = 0;
static uint32_t s_written = 0;
static uint32_t s_expect_size = 0;
static char s_final[40];

static uint32_t crc32_update(uint32_t crc, const uint8_t *buf, int len)
{
    for (int i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1)));
        }
    }
    return crc;
}

static void scan_dir(void)
{
    s_count = 0;
    DIR *d = opendir(MOUNT_POINT);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && s_count < PHOTO_MAX) {
        size_t len = strlen(e->d_name);
        if (len < 5 || len > 31) continue;
        if (strcmp(e->d_name + len - 4, ".jpg") != 0) continue;
        if (strcmp(e->d_name, "qr.jpg") == 0) continue;   /* 二维码单独一张，不算图库照片 */
        strncpy(s_names[s_count], e->d_name, 31);
        s_names[s_count][31] = 0;
        s_count++;
    }
    closedir(d);
    ESP_LOGI(TAG, "图库共 %d 张", s_count);
}


int photo_store_init(void)
{
    esp_vfs_fat_mount_config_t conf = {
        .format_if_mount_failed = true,
        .max_files = 4,
        .allocation_unit_size = 16 * 1024,
    };
    esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(MOUNT_POINT, "storage", &conf, &s_wl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "FATFS 挂载失败: %s", esp_err_to_name(err));
        return -1;
    }
    scan_dir();
    return 0;
}

/* 把 App 传来的文件名清洗成 **8.3 安全名**：
 *   - 主名只留字母数字 _ -，长度 1..8；扩展名固定 .jpg
 *   - 名字非法/太长时退化成 p_%03d.jpg
 * 这样即便 FATFS 没开长文件名也能建出文件（双保险）。
 */
static void sanitize_name(const char *name, char *out, int cap)
{
    int n = 0;
    if (name) {
        for (const char *p = name; *p && n < 8; p++) {
            char c = *p;
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '_' || c == '-') {
                out[n++] = c;
            } else if (c == '.' && n > 0) {
                break;          /* 主名结束，后面是扩展名 */
            }
        }
    }
    out[n] = 0;
    if (n == 0) {
        snprintf(out, (size_t)cap, "p_%03d.jpg", s_count);
        return;
    }
    snprintf(out + n, (size_t)(cap - n), ".jpg");
}

/* 删除/打开前的名字校验：只允许 base 名 + .jpg，绝不接受路径分隔符或 .. */
static int name_is_safe(const char *name)
{
    if (!name || !name[0]) return 0;
    size_t len = strlen(name);
    if (len < 5 || len > 31) return 0;
    if (strchr(name, '/') || strchr(name, '\\')) return 0;
    if (strstr(name, "..")) return 0;
    if (name[0] == '.') return 0;
    for (size_t i = 0; i < len - 4; i++) {
        char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return strcmp(name + len - 4, ".jpg") == 0;
}

int photo_begin(const char *name, uint32_t size, uint32_t crc32)
{
    photo_abort();
    snprintf(s_tmp, sizeof(s_tmp), "%s/tmpimg.bin", MOUNT_POINT);
    sanitize_name(name, s_final, sizeof(s_final));
    s_fp = fopen(s_tmp, "wb");
    if (!s_fp) return -1;
    s_expect_size = size;
    s_expect_crc = crc32;
    s_crc = 0xFFFFFFFFu;
    s_written = 0;
    return 0;
}

int photo_write(const uint8_t *data, int len)
{
    if (!s_fp || len <= 0) return -1;
    if (s_written + (uint32_t)len > s_expect_size) return -1;
    if (fwrite(data, 1, (size_t)len, s_fp) != (size_t)len) return -1;
    s_crc = crc32_update(s_crc, data, len);
    s_written += (uint32_t)len;
    return 0;
}

/* 收图是否已收满（收满后由调用方 commit） */
int photo_upload_done(void)
{
    return s_fp != NULL && s_expect_size > 0 && s_written >= s_expect_size;
}

uint32_t photo_written(void)
{
    return s_written;
}
int photo_commit(void)
{
    if (!s_fp) return -1;
    fclose(s_fp);
    s_fp = NULL;
    if (s_written != s_expect_size) {
        photo_abort();
        return -2;
    }
    uint32_t crc = s_crc ^ 0xFFFFFFFFu;
    if (crc != s_expect_crc) {
        photo_abort();
        return -3;
    }
    /* 校验文件头：设备端解码器（TJpgDec）只认 JPEG。
     * App 端若把 PNG 存成 .jpg，CRC 会过、文件也会进图库，但画出来是空白 ——
     * 这里明确判掉，别让设备显示「还没有照片」误导人。 */
    {
        FILE *chk = fopen(s_tmp, "rb");
        if (chk) {
            unsigned char magic[2] = { 0, 0 };
            size_t got = fread(magic, 1, 2, chk);
            fclose(chk);
            if (got < 2 || magic[0] != 0xFF || magic[1] != 0xD8) {
                ESP_LOGE(TAG, "收到的不是 JPEG（文件头 %02X %02X），设备解码不了", magic[0], magic[1]);
                photo_abort();
                return -5;
            }
        } else {
            photo_abort();
            return -6;
        }
    }
    /* 改名成正式名（App 给的 p_<时间戳>.jpg，清洗后） */
    char final[64];
    snprintf(final, sizeof(final), "%s/%s", MOUNT_POINT, s_final);
    remove(final);
    if (rename(s_tmp, final) != 0) {
        photo_abort();
        return -4;
    }
    scan_dir();
    return 0;
}

void photo_abort(void)
{
    if (s_fp) {
        fclose(s_fp);
        s_fp = NULL;
    }
    remove(s_tmp);
    s_written = 0;
}

/* 还能再存几张：storage 分区挂的是 FAT，簇 16KB（allocation_unit_size）。
 * esp_vfs_fat_info 给出剩余字节 = 空闲簇数 × 簇大小，所以除 16384 就是空闲簇数。
 * 每张 ≤16KB 的图占 1 簇；更大的图占 2 簇，实际张数会少一些。 */
int photo_free_slots(void)
{
    uint64_t total = 0, freeb = 0;
    if (esp_vfs_fat_info(MOUNT_POINT, &total, &freeb) != ESP_OK) return 0;
    return (int)(freeb / (16 * 1024));
}

int photo_count(void)
{
    return s_count;
}

const char *photo_name(int index)
{
    if (index < 0 || index >= s_count) return NULL;
    return s_names[index];
}

int photo_delete(const char *name)
{
    if (!name_is_safe(name)) return -1;
    char path[96];
    snprintf(path, sizeof(path), "%s/%s", MOUNT_POINT, name);
    if (remove(path) != 0) return -1;
    scan_dir();
    return 0;
}

int photo_names_page(char *out, int cap, int start, int max)
{
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (start < 0) start = 0;
    if (max <= 0) max = 20;
    int n = 0;
    for (int i = start; i < s_count && i < start + max; i++) {
        /* snprintf 返回的是「本应写入的长度」，可能被截断。
         * 必须按实际写入量推进 n，否则 n 会超出 cap -> 越界写。 */
        int room = cap - n;
        if (room <= 1) break;
        int len = snprintf(out + n, (size_t)room, "%s%s", n ? "," : "", s_names[i]);
        if (len < 0) break;
        if (len >= room) break;            /* 被截断了，后面的名字不写了 */
        n += len;
    }
    return n;
}

int photo_names_csv(char *out, int cap)
{
    return photo_names_page(out, cap, 0, 30);
}

FILE *photo_open(const char *name)
{
    if (!name_is_safe(name)) return NULL;
    char path[80];
    snprintf(path, sizeof(path), "%s/%s", MOUNT_POINT, name);
    return fopen(path, "rb");
}

/* 读回一段图片（App 的图库缩略图）
 * 设备以前只能收图、不能发图 —— App 端列表里的缩略图只能靠本机存的那份副本，
 * 别的手机传的照片就全是空白。现在设备能按名把字节读回去。 */
int photo_read_chunk(const char *name, uint32_t off, uint8_t *buf, int max, int *out_len,
                      uint32_t *out_total)
{
    if (!name || !buf || max <= 0) return -1;
    FILE *fp = photo_open(name);
    if (!fp) return -1;
    if (out_total) {
        long cur = ftell(fp);
        if (fseek(fp, 0, SEEK_END) == 0) *out_total = (uint32_t)ftell(fp);
        if (cur >= 0) fseek(fp, cur, SEEK_SET);
    }
    if (off > 0 && fseek(fp, (long)off, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }
    int n = (int)fread(buf, 1, (size_t)max, fp);
    fclose(fp);
    if (out_len) *out_len = n;
    return 0;
}
