#ifndef PERMISSION_MANAGER_H
#define PERMISSION_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_PERMISSIONS 50
#define MAX_USERNAME_LEN 32
#define MAX_TIME_LEN 6  // HH:MM格式需要5字符+结束符

typedef struct {
    char username[MAX_USERNAME_LEN];
    char start_time[MAX_TIME_LEN];
    char end_time[MAX_TIME_LEN];
} permission_entry_t;

typedef struct {
    permission_entry_t entries[MAX_PERMISSIONS];
    uint8_t count;
} permission_list_t;

// 初始化权限管理器
void permission_manager_init(void);

// 添加权限（如果用户名已存在则更新）
bool permission_manager_add(const char* username, const char* start_time, const char* end_time);

// 删除权限（通过索引）
bool permission_manager_delete(uint8_t index);

// 获取所有权限列表
permission_list_t* permission_manager_get_list(void);

// 清空所有权限
void permission_manager_clear(void);

#ifdef __cplusplus
}
#endif

#endif
