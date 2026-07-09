#include "permission_manager.h"
#include <string.h>

static permission_list_t g_permission_list = {.count = 0};

void permission_manager_init(void)
{
    g_permission_list.count = 0;
    memset(g_permission_list.entries, 0, sizeof(g_permission_list.entries));
}

bool permission_manager_add(const char* username, const char* start_time, const char* end_time)
{
    if (g_permission_list.count >= MAX_PERMISSIONS) {
        return false;
    }

    if (!username || !start_time || !end_time) {
        return false;
    }

    // 检查是否已存在相同用户名的权限
    for (uint8_t i = 0; i < g_permission_list.count; i++) {
        if (strcmp(g_permission_list.entries[i].username, username) == 0) {
            // 更新现有用户的权限
            strncpy(g_permission_list.entries[i].start_time, start_time, MAX_TIME_LEN - 1);
            strncpy(g_permission_list.entries[i].end_time, end_time, MAX_TIME_LEN - 1);
            g_permission_list.entries[i].start_time[MAX_TIME_LEN - 1] = '\0';
            g_permission_list.entries[i].end_time[MAX_TIME_LEN - 1] = '\0';
            return true;
        }
    }

    // 添加新用户
    permission_entry_t* entry = &g_permission_list.entries[g_permission_list.count];
    strncpy(entry->username, username, MAX_USERNAME_LEN - 1);
    strncpy(entry->start_time, start_time, MAX_TIME_LEN - 1);
    strncpy(entry->end_time, end_time, MAX_TIME_LEN - 1);

    entry->username[MAX_USERNAME_LEN - 1] = '\0';
    entry->start_time[MAX_TIME_LEN - 1] = '\0';
    entry->end_time[MAX_TIME_LEN - 1] = '\0';

    g_permission_list.count++;

    return true;
}

bool permission_manager_delete(uint8_t index)
{
    if (index >= g_permission_list.count) {
        return false;
    }

    // 将后面的元素前移
    for (uint8_t i = index; i < g_permission_list.count - 1; i++) {
        g_permission_list.entries[i] = g_permission_list.entries[i + 1];
    }

    g_permission_list.count--;

    return true;
}

permission_list_t* permission_manager_get_list(void)
{
    return &g_permission_list;
}

void permission_manager_clear(void)
{
    g_permission_list.count = 0;
}
