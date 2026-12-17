#include "photo_store.h"

#include "esp_vfs_fatfs.h"
#include "esp_log.h"
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static const char *TAG = "photos";
#define MOUNT_POINT "/spiflash"

static int  s_count = 0;
static FATFS *s_fatfs = NULL;
static char s_names[PHOTO_MAX][32];
static FILE *s_fp = NULL;
static char s_tmp[40];
static uint32_t s_expect_crc = 0;
static uint32_t s_crc = 0;
static uint32_t s_written = 0;
static uint32_t s_expect_size = 0;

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
        strncpy(s_names[s_count], e->d_name, 31);
        s_names[s_count][31] = 0;
        s_count++;
    }
    closedir(d);
    ESP_LOGI(TAG, "图库共 %d 张", s_count);
}

int photo_store_init(void)
{
    esp_vfs_fatfs_config_t conf = {
        .max_files = 4,
        .format_if_mount_failed = true,
        .allocation_unit_size = 16 * 1024,
    };
    esp_err_t err = esp_vfs_fatfs_register("storage", &conf, &s_fatfs,
                                           ESP_FATFS_LFN_MAX, ESP_FATFS_MAX_PAGES,
                                           MOUNT_POINT, 1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LittleFS 挂载失败: %s", esp_err_to_name(err));
        return -1;
    }
    scan_dir();
    return 0;
}

int photo_begin(const char *name, uint32_t size, uint32_t crc32)
{
    photo_abort();
    snprintf(s_tmp, sizeof(s_tmp), "%s/.tmp", MOUNT_POINT);
    (void)name;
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
    /* 改名成正式名：p_<序号>.jpg */
    char final[64];
    snprintf(final, sizeof(final), "%s/p_%03d.jpg", MOUNT_POINT, s_count);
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

int photo_count(void)
{
    return s_count;
}

const char *photo_name(int index)
{
    if (index < 0 || index >= s_count) return NULL;
    return s_names[index];
}

FILE *photo_open(const char *name)
{
    char path[80];
    snprintf(path, sizeof(path), "%s/%s", MOUNT_POINT, name);
    return fopen(path, "rb");
}
