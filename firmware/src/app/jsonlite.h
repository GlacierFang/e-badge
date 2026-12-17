/* 极简 JSON 取值（只取顶层 key 的数字/字符串，够协议用） */
#ifndef JSONLITE_H
#define JSONLITE_H

#include <stdint.h>

int json_int(const char *json, const char *key, int *out);
int json_str(const char *json, const char *key, char *out, int cap);

#endif /* JSONLITE_H */
