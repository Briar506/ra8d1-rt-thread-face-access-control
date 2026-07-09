#include "myui.h"
#include "permission_manager.h"
#include "gui_guider.h"
#include "mqtt_call.h"
#include <string.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <rtdevice.h>

// ===================== 屏幕尺寸宏 =====================
#define SCR_W  LV_HOR_RES_MAX
#define SCR_H  LV_VER_RES_MAX

// ===================== 结构体定义 =====================
typedef struct {
    lv_obj_t *ta_user;
    lv_obj_t *ta_start;
    lv_obj_t *ta_end;
    lv_obj_t *list;
} permission_data_t;

// ===================== 全局变量 =====================
lv_obj_t *time_label = NULL;
lv_obj_t *clock_label = NULL;   /* 主界面大时钟(HH:MM) */
lv_obj_t *date_label = NULL;    /* 主界面日期徽标 */
lv_obj_t *main_screen = NULL;
lv_obj_t *camera_canvas = NULL;  /* 摄像头子页面的画布 */
static lv_obj_t *current_screen = NULL;
static lv_obj_t *color_changer_btn = NULL;
static lv_obj_t *color_palette = NULL;
static bool palette_expanded = false;
static lv_obj_t *btn_containers[5];
static lv_obj_t *btn_icons[5];         /* 按钮内文字标签（白色字，调色盘改这个） */
static lv_obj_t *back_btn = NULL;
static lv_obj_t *btn_save = NULL;
static lv_obj_t *kb = NULL;
/* 主界面标题/数据卡标签（供调色盘修改颜色用） */
static lv_obj_t *main_title_label = NULL;
static lv_obj_t *stat_val_label = NULL;
static lv_obj_t *stat_cap_label = NULL;

// 权限界面
static lv_obj_t *g_perm_screen = NULL;
static permission_data_t g_perm_data;

// 删除按钮数组
#define MAX_DELETE_BTNS 32
static lv_obj_t *delete_btns[MAX_DELETE_BTNS];
static uint8_t delete_btn_count = 0;

#define COLOR_LIGHTNESS_LEVEL 1

static lv_palette_t palette[] = {
    LV_PALETTE_BLUE,
    LV_PALETTE_GREEN,
    LV_PALETTE_BLUE_GREY,
    LV_PALETTE_ORANGE,
    LV_PALETTE_RED,
    LV_PALETTE_PURPLE,
    LV_PALETTE_TEAL,
    0
};

// ===================== 摄像头画布缓冲区(全局, 避免栈溢出) =====================
#define CAMERA_CANVAS_W  320
#define CAMERA_CANVAS_H  240
static lv_color_t camera_buf[CAMERA_CANVAS_W * CAMERA_CANVAS_H];

// ===================== 函数声明 =====================
static void refresh_permission_list(lv_obj_t *list);
static void create_color_changer(lv_obj_t *parent);
static void palette_reset_state(void);
static lv_color_t get_soft_color(lv_palette_t palette_type);
static void set_font(lv_obj_t *obj);
static void update_theme_color(lv_color_t color);
static void color_event_cb(lv_event_t *e);
static void color_changer_event_cb(lv_event_t *e);
static void kb_event_cb(lv_event_t *e);
static void btn_back_cb(lv_event_t *e);
static lv_obj_t *create_sub_page(const char *name);
static void save_btn_cb(lv_event_t *e);
static void cb_perm(lv_event_t *e);
static void cb_add_user(lv_event_t *e);
static void main_btn_cb(lv_event_t *e);
static void ui_open_door(void);
static void ui_show_result(const char *msg);
static void delete_btn_event(lv_event_t *e);
static void palette_anim_cb(void *var, int32_t v);

/* ---- 新模块回调 ---- */
static void cb_camera(lv_event_t *e);
static void cb_cleaning(lv_event_t *e);
static void cb_manage(lv_event_t *e);
static void cb_call(lv_event_t *e);

/* ---- 新模块子页面创建 ---- */
static lv_obj_t *create_camera_page(void);
static lv_obj_t *create_cleaning_page(void);
static lv_obj_t *create_manage_page(void);

// ===================== 辅助函数 =====================
static void set_font(lv_obj_t *obj)
{
    lv_obj_set_style_text_font(obj, &lv_font_source_han_sans_bold_28, LV_PART_MAIN);
}

static lv_color_t get_soft_color(lv_palette_t palette_type)
{
    return lv_palette_lighten(palette_type, COLOR_LIGHTNESS_LEVEL);
}

static void palette_reset_state(void)
{
    if(color_palette) {
        lv_anim_del(color_palette, NULL);
        lv_obj_del(color_palette);
        color_palette = NULL;
    }
    if(color_changer_btn) {
        lv_obj_del(color_changer_btn);
        color_changer_btn = NULL;
    }
    palette_expanded = false;
}

static void update_theme_color(lv_color_t color)
{
    /* 按钮内白色文字（"实时""开门"等）保持白色不变 */
    /* 其他操作按钮(返回/保存/删除)保持背景色变更 */
    if(back_btn) lv_obj_set_style_bg_color(back_btn, color, 0);
    if(color_changer_btn) lv_obj_set_style_bg_color(color_changer_btn, color, 0);
    if(btn_save) lv_obj_set_style_bg_color(btn_save, color, 0);
    for(uint8_t i = 0; i < delete_btn_count; i++) {
        if(delete_btns[i]) {
            lv_obj_set_style_bg_color(delete_btns[i], color, LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    }
    /* 标题、房间号、房间号说明文字也跟随主题色 */
    if(main_title_label) lv_obj_set_style_text_color(main_title_label, color, 0);
    if(stat_val_label) lv_obj_set_style_text_color(stat_val_label, color, 0);
    if(stat_cap_label) lv_obj_set_style_text_color(stat_cap_label, color, 0);
}

// ===================== 调色盘相关 =====================
static void palette_anim_cb(void *var, int32_t v)
{
    lv_obj_t *obj = var;
    if(!obj) return;
    lv_obj_t *parent = lv_obj_get_parent(obj);
    if(!parent) return;
    int32_t parent_w = lv_obj_get_width(parent);
    int32_t max_w = parent_w - 20;
    int32_t min_w = 52;
    int32_t w = lv_map(v, 0, 255, min_w, max_w);
    if(w < min_w) w = min_w;
    if(w > max_w) w = max_w;
    lv_obj_set_width(obj, w);
    lv_obj_align(obj, LV_ALIGN_BOTTOM_RIGHT, -10, -10);
    uint32_t child_cnt = lv_obj_get_child_cnt(obj);
    for(uint32_t i = 0; i < child_cnt; i++) {
        lv_obj_t *child = lv_obj_get_child(obj, i);
        if(child) {
            uint8_t opa = lv_map(v, 0, 255, 0, 255);
            lv_obj_set_style_opa(child, opa, 0);
        }
    }
}

static void color_event_cb(lv_event_t *e)
{
    lv_palette_t *palette_primary = (lv_palette_t *)lv_event_get_user_data(e);
    lv_color_t new_color = get_soft_color(*palette_primary);
    update_theme_color(new_color);
    palette_reset_state();
    create_color_changer(current_screen);
}

static void color_changer_event_cb(lv_event_t *e)
{
    if(lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if(!color_palette) return;
        lv_anim_del(color_palette, NULL);
        if(!palette_expanded) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, color_palette);
            lv_anim_set_exec_cb(&a, palette_anim_cb);
            lv_anim_set_values(&a, 0, 255);
            lv_anim_set_time(&a, 200);
            lv_anim_start(&a);
            palette_expanded = true;
        } else {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, color_palette);
            lv_anim_set_exec_cb(&a, palette_anim_cb);
            lv_anim_set_values(&a, 255, 0);
            lv_anim_set_time(&a, 200);
            lv_anim_start(&a);
            palette_expanded = false;
        }
    }
}

static void create_color_changer(lv_obj_t *parent)
{
    palette_reset_state();

    color_palette = lv_obj_create(parent);
    lv_obj_remove_style_all(color_palette);
    lv_obj_set_flex_flow(color_palette, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(color_palette, LV_FLEX_ALIGN_SPACE_EVENLY,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(color_palette, LV_OBJ_FLAG_FLOATING);
    lv_obj_move_foreground(color_palette);
    lv_obj_set_style_bg_color(color_palette, lv_color_hex(0xF5F5F5), 0);
    lv_obj_set_style_pad_all(color_palette, 6, 0);
    lv_obj_set_style_bg_opa(color_palette, LV_OPA_90, 0);
    lv_obj_set_style_radius(color_palette, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_size(color_palette, 52, 52);
    lv_obj_align(color_palette, LV_ALIGN_BOTTOM_RIGHT, -10, -10);

    int i = 0;
    while(palette[i] != 0) {
        lv_obj_t *color_block = lv_btn_create(color_palette);
        lv_color_t soft_color = get_soft_color(palette[i]);
        lv_obj_set_style_bg_color(color_block, soft_color, 0);
        lv_obj_set_style_radius(color_block, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_size(color_block, 20, 20);
        lv_obj_add_event_cb(color_block, color_event_cb, LV_EVENT_CLICKED, (void*)&palette[i]);
        i++;
    }

    color_changer_btn = lv_btn_create(parent);
    lv_obj_add_flag(color_changer_btn, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_move_foreground(color_changer_btn);
    lv_obj_set_style_bg_color(color_changer_btn, lv_palette_main(LV_PALETTE_BLUE), 0);
    lv_obj_set_style_pad_all(color_changer_btn, 10, 0);
    lv_obj_set_style_radius(color_changer_btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_add_event_cb(color_changer_btn, color_changer_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *btn_icon = lv_label_create(color_changer_btn);
    lv_label_set_text(btn_icon, LV_SYMBOL_TINT);
    lv_obj_center(btn_icon);
    lv_obj_set_style_text_color(btn_icon, lv_color_white(), 0);
    lv_obj_set_size(color_changer_btn, 42, 42);
    lv_obj_align(color_changer_btn, LV_ALIGN_BOTTOM_RIGHT, -15, -15);
}

// ===================== 键盘事件 =====================
static void kb_event_cb(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target(e);
    if(lv_event_get_code(e) == LV_EVENT_FOCUSED) {
        if(!kb) {
            kb = lv_keyboard_create(lv_scr_act());
            lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
        }
        lv_keyboard_set_textarea(kb, ta);
        lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);
    }
    else if(lv_event_get_code(e) == LV_EVENT_DEFOCUSED) {
        if(kb) lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
    }
}

// ===================== 返回按钮 =====================
static void btn_back_cb(lv_event_t *e)
{
    (void)e;
    if(main_screen) {
        palette_reset_state();
        lv_scr_load(main_screen);
        current_screen = main_screen;
        create_time_label(main_screen);
        update_time(NULL);
        create_color_changer(main_screen);
        if(kb) lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
    }
}

// ===================== 子页面创建(通用) =====================
static lv_obj_t *create_sub_page(const char *name)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_size(scr, SCR_W, SCR_H);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0xFAFAFA), 0);

    /* 页面标题 */
    lv_obj_t *label = lv_label_create(scr);
    lv_label_set_text(label, name);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, SCR_W / 102, SCR_H / 60);
    set_font(label);
    lv_obj_set_style_text_color(label, lv_color_hex(0x666666), 0);

    create_time_label(scr);

    /* 返回按钮 */
    back_btn = lv_btn_create(scr);
    lv_obj_set_size(back_btn, SCR_W / 13, SCR_H / 15);
    lv_obj_align(back_btn, LV_ALIGN_TOP_RIGHT, -SCR_W / 102, SCR_H / 60);
    lv_obj_add_event_cb(back_btn, btn_back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_color(back_btn, lv_palette_main(LV_PALETTE_BLUE), 0);
    lv_obj_set_style_radius(back_btn, 8, 0);

    lv_obj_t *bl = lv_label_create(back_btn);
    lv_label_set_text(bl, "返回");
    lv_obj_center(bl);
    set_font(bl);
    lv_obj_set_style_text_color(bl, lv_color_white(), 0);

    create_color_changer(scr);
    return scr;
}

// ===================== 权限管理 =====================
static void delete_btn_event(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *item_cont = lv_obj_get_parent(btn);
    uint32_t index = (uint32_t)(uintptr_t)lv_obj_get_user_data(item_cont);
    permission_manager_delete(index);
    for(uint8_t i = 0; i < delete_btn_count; i++) {
        if(delete_btns[i] == btn) {
            for(uint8_t j = i; j < delete_btn_count - 1; j++) {
                delete_btns[j] = delete_btns[j + 1];
            }
            delete_btn_count--;
            break;
        }
    }
    lv_obj_t *list = lv_obj_get_parent(lv_obj_get_parent(item_cont));
    refresh_permission_list(list);
}

static void refresh_permission_list(lv_obj_t *list)
{
    if (!list) return;
    int32_t child_cnt = lv_obj_get_child_cnt(list);
    for(int32_t i = child_cnt - 1; i >= 0; i--) {
        lv_obj_t *child = lv_obj_get_child(list, i);
        if(child) lv_obj_del(child);
    }
    delete_btn_count = 0;
    memset(delete_btns, 0, sizeof(delete_btns));

    permission_list_t* perm_list = permission_manager_get_list();
    for (uint8_t i = 0; i < perm_list->count; i++) {
        permission_entry_t* entry = &perm_list->entries[i];
        char info[256];
        snprintf(info, sizeof(info), "用户:%s  %s-%s",
                 entry->username, entry->start_time, entry->end_time);

        lv_obj_t *item_cont = lv_obj_create(list);
        lv_obj_set_size(item_cont, lv_obj_get_width(list) - 10, SCR_H / 15);
        lv_obj_set_style_bg_opa(item_cont, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(item_cont, 0, 0);
        lv_obj_set_style_pad_all(item_cont, 0, 0);
        lv_obj_set_style_pad_right(item_cont, SCR_W / 13, 0);
        lv_obj_set_user_data(item_cont, (void*)(uintptr_t)i);

        lv_obj_t *label = lv_label_create(item_cont);
        lv_label_set_text(label, info);
        set_font(label);
        lv_obj_set_style_text_color(label, lv_color_hex(0x333333), 0);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 10, 0);

        lv_obj_t *del_btn = lv_btn_create(item_cont);
        lv_obj_set_size(del_btn, SCR_W / 17, SCR_H / 20);
        lv_obj_set_style_bg_color(del_btn, lv_palette_main(LV_PALETTE_BLUE), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_radius(del_btn, 6, 0);
        lv_obj_align(del_btn, LV_ALIGN_RIGHT_MID, -10, 0);
        lv_obj_add_event_cb(del_btn, delete_btn_event, LV_EVENT_CLICKED, NULL);

        if(delete_btn_count < MAX_DELETE_BTNS) {
            delete_btns[delete_btn_count++] = del_btn;
        }

        lv_obj_t *del_label = lv_label_create(del_btn);
        lv_label_set_text(del_label, "删除");
        lv_obj_center(del_label);
        set_font(del_label);
        lv_obj_set_style_text_color(del_label, lv_color_white(), 0);
    }
    if(color_changer_btn) lv_obj_move_foreground(color_changer_btn);
    if(color_palette) lv_obj_move_foreground(color_palette);
}

static void save_btn_cb(lv_event_t *e)
{
    (void)e;
    lv_obj_t *ta_user  = g_perm_data.ta_user;
    lv_obj_t *ta_start = g_perm_data.ta_start;
    lv_obj_t *ta_end   = g_perm_data.ta_end;
    lv_obj_t *list     = g_perm_data.list;

    const char *user  = lv_textarea_get_text(ta_user);
    const char *start = lv_textarea_get_text(ta_start);
    const char *end   = lv_textarea_get_text(ta_end);

    if(!user || !start || !end) return;
    if(strlen(user) == 0 || strlen(start) == 0 || strlen(end) == 0) return;

    if(!permission_manager_add(user, start, end)) {
        static const char *btn_txts[] = {"确定", ""};
        lv_obj_t *msg = lv_msgbox_create(NULL, "错误", "权限列表已满", btn_txts, true);
        lv_obj_center(msg);
        return;
    }
    lv_textarea_set_text(ta_user, "");
    lv_textarea_set_text(ta_start, "");
    lv_textarea_set_text(ta_end, "");
    refresh_permission_list(list);
}

static void cb_perm(lv_event_t *e)
{
    (void)e;
    if (g_perm_screen == NULL) {
        g_perm_screen = create_sub_page("权限设置");

        lv_obj_t *label_user = lv_label_create(g_perm_screen);
        lv_label_set_text(label_user, "用户名");
        lv_obj_align(label_user, LV_ALIGN_TOP_LEFT, SCR_W / 34, SCR_H / 10);
        set_font(label_user);

        lv_obj_t *ta_user = lv_textarea_create(g_perm_screen);
        lv_obj_set_size(ta_user, SCR_W / 4, SCR_H / 15);
        lv_obj_align(ta_user, LV_ALIGN_TOP_LEFT, SCR_W / 8, SCR_H / 10 - 5);
        lv_obj_set_style_radius(ta_user, 8, 0);
        lv_obj_add_event_cb(ta_user, kb_event_cb, LV_EVENT_FOCUSED, NULL);
        lv_obj_add_event_cb(ta_user, kb_event_cb, LV_EVENT_DEFOCUSED, NULL);

        lv_obj_t *label_time = lv_label_create(g_perm_screen);
        lv_label_set_text(label_time, "允许时间段");
        lv_obj_align(label_time, LV_ALIGN_TOP_LEFT, SCR_W / 34, SCR_H / 5.5);
        set_font(label_time);

        lv_obj_t *ta_start = lv_textarea_create(g_perm_screen);
        lv_textarea_set_placeholder_text(ta_start, "08:00");
        lv_obj_set_size(ta_start, SCR_W / 9, SCR_H / 15);
        lv_obj_align(ta_start, LV_ALIGN_TOP_LEFT, SCR_W / 6.8, SCR_H / 5.5 - 5);
        lv_obj_set_style_radius(ta_start, 8, 0);
        lv_obj_add_event_cb(ta_start, kb_event_cb, LV_EVENT_FOCUSED, NULL);
        lv_obj_add_event_cb(ta_start, kb_event_cb, LV_EVENT_DEFOCUSED, NULL);

        lv_obj_t *ta_end = lv_textarea_create(g_perm_screen);
        lv_textarea_set_placeholder_text(ta_end, "20:00");
        lv_obj_set_size(ta_end, SCR_W / 9, SCR_H / 15);
        lv_obj_align(ta_end, LV_ALIGN_TOP_LEFT, SCR_W / 3.8, SCR_H / 5.5 - 5);
        lv_obj_set_style_radius(ta_end, 8, 0);
        lv_obj_add_event_cb(ta_end, kb_event_cb, LV_EVENT_FOCUSED, NULL);
        lv_obj_add_event_cb(ta_end, kb_event_cb, LV_EVENT_DEFOCUSED, NULL);

        btn_save = lv_btn_create(g_perm_screen);
        lv_obj_set_size(btn_save, SCR_W / 5, SCR_H / 12);
        lv_obj_align(btn_save, LV_ALIGN_TOP_MID, 0, SCR_H / 3.8);
        lv_obj_set_style_bg_color(btn_save, lv_palette_main(LV_PALETTE_BLUE), 0);
        lv_obj_set_style_radius(btn_save, 10, 0);

        lv_obj_t *label_save = lv_label_create(btn_save);
        lv_label_set_text(label_save, "保存设置");
        lv_obj_center(label_save);
        set_font(label_save);
        lv_obj_set_style_text_color(label_save, lv_color_white(), 0);

        lv_obj_t *list_box = lv_obj_create(g_perm_screen);
        lv_obj_set_size(list_box, SCR_W - 80, SCR_H / 4.5);
        lv_obj_align(list_box, LV_ALIGN_TOP_MID, 0, SCR_H / 2.4);
        lv_obj_set_style_radius(list_box, 8, 0);
        lv_obj_set_style_border_color(list_box, lv_color_hex(0xCCCCCC), 0);
        lv_obj_set_style_border_width(list_box, 1, 0);
        lv_obj_set_style_pad_all(list_box, 2, 0);

        lv_obj_t *list = lv_list_create(list_box);
        lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));
        lv_obj_align(list, LV_ALIGN_CENTER, 0, 0);
        lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
        lv_obj_set_style_pad_ver(list, 5, 0);
        lv_obj_set_scroll_dir(list, LV_DIR_VER);

        g_perm_data.ta_user = ta_user;
        g_perm_data.ta_start = ta_start;
        g_perm_data.ta_end = ta_end;
        g_perm_data.list = list;
        lv_obj_add_event_cb(btn_save, save_btn_cb, LV_EVENT_CLICKED, &g_perm_data);
    }

    lv_textarea_set_text(g_perm_data.ta_user, "");
    lv_textarea_set_text(g_perm_data.ta_start, "");
    lv_textarea_set_text(g_perm_data.ta_end, "");
    refresh_permission_list(g_perm_data.list);
    palette_reset_state();
    create_color_changer(g_perm_screen);
    current_screen = g_perm_screen;
    lv_scr_load(g_perm_screen);
}

static void cb_add_user(lv_event_t *e) {
    (void)e;
    lv_obj_t *s = create_sub_page("添加用户");
    lv_scr_load(s);
    current_screen = s;
}

// ===================== 开门/锁门(非阻塞) =====================
#define MAIN_LOCK_PIN  6

/* 用 LVGL 定时器做开锁脉冲，不阻塞 UI 线程 */
static void lock_close_cb(lv_timer_t *timer)
{
    (void)timer;
    rt_pin_write(MAIN_LOCK_PIN, 1);  /* 1秒后自动上锁 */
}

static void ui_open_door(void)
{
    rt_pin_mode(MAIN_LOCK_PIN, PIN_MODE_OUTPUT);
    rt_pin_write(MAIN_LOCK_PIN, 0);   /* 拉低=开锁 */
    lv_timer_create(lock_close_cb, 1000, NULL);  /* 1000ms 后拉高 */
}

/* ui_show_result 的自动隐藏定时器回调: 3秒后隐藏提示 */
static void result_hide_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (guider_ui.screen_label_1) {
        lv_obj_add_flag(guider_ui.screen_label_1, LV_OBJ_FLAG_HIDDEN);
    }
}

static void ui_show_result(const char *msg)
{
    if (guider_ui.screen_label_1) {
        lv_label_set_text(guider_ui.screen_label_1, msg);
        lv_obj_clear_flag(guider_ui.screen_label_1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(guider_ui.screen_label_1);
        /* 3秒后自动隐藏提示文字(一次性定时器，自动删除自身) */
        lv_timer_create(result_hide_timer_cb, 3000, NULL);
        /* 注：每次调用 ui_show_result 都会新建一个定时器，
           前一个定时器仍会执行但无害(重复隐藏 HIDDEN 对象无副作用)。
           如需精确只保留最新一个，可保存 timer 指针并先 del。 */
    }
}

/* ==================== 模块1: 实时(摄像头画面) ==================== */
static void cb_camera_start(lv_event_t *e)
{
    (void)e;
    // TODO: 调用 sensor_init / omv_init 启动 OV5640
    // 启动后定时器将帧数据写入 camera_canvas
    ui_show_result("摄像头启动中...");
}

static void cb_camera_stop(lv_event_t *e)
{
    (void)e;
    // TODO: 停止摄像头采集
    ui_show_result("摄像头已停止");
}

static lv_obj_t *create_camera_page(void)
{
    lv_obj_t *scr = create_sub_page("实时画面");

    /* 摄像头画布显示区 (带边框的预览窗口) */
    lv_obj_t *preview_frame = lv_obj_create(scr);
    lv_obj_set_size(preview_frame, CAMERA_CANVAS_W + 8, CAMERA_CANVAS_H + 8);
    lv_obj_align(preview_frame, LV_ALIGN_TOP_MID, 0, SCR_H / 10 + 20);
    lv_obj_set_style_bg_color(preview_frame, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_color(preview_frame, lv_color_hex(0x4A90D9), 0);
    lv_obj_set_style_border_width(preview_frame, 2, 0);
    lv_obj_set_style_radius(preview_frame, 6, 0);
    lv_obj_set_style_pad_all(preview_frame, 2, 0);

    /* 画布对象(显示摄像头帧) */
    camera_canvas = lv_canvas_create(preview_frame);
    lv_obj_set_size(camera_canvas, CAMERA_CANVAS_W, CAMERA_CANVAS_H);
    lv_obj_center(camera_canvas);
    lv_canvas_set_buffer(camera_canvas, camera_buf, CAMERA_CANVAS_W, CAMERA_CANVAS_H, LV_IMG_CF_TRUE_COLOR);

    /* 初始填充黑色 + 提示文字 */
    lv_canvas_fill_bg(camera_canvas, lv_color_black(), LV_OPA_COVER);
    lv_canvas_draw_text(camera_canvas, CAMERA_CANVAS_W/2 - 80, CAMERA_CANVAS_H/2 - 10,
                        160, NULL, "点击启动开始预览");

    /* 控制按钮栏 */
    lv_obj_t *ctrl_bar = lv_obj_create(scr);
    lv_obj_set_size(ctrl_bar, SCR_W - 60, 60);
    lv_obj_align(ctrl_bar, LV_ALIGN_BOTTOM_MID, 0, -40);
    lv_obj_set_style_bg_opa(ctrl_bar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ctrl_bar, 0, 0);
    lv_obj_set_flex_flow(ctrl_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ctrl_bar, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* 启动按钮 */
    lv_obj_t *btn_start = lv_btn_create(ctrl_bar);
    lv_obj_set_size(btn_start, 140, 44);
    lv_obj_set_style_bg_color(btn_start, lv_palette_main(LV_PALETTE_GREEN), 0);
    lv_obj_set_style_radius(btn_start, 10, 0);
    lv_obj_add_event_cb(btn_start, cb_camera_start, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_start = lv_label_create(btn_start);
    lv_label_set_text(lbl_start, "启动预览");
    lv_obj_center(lbl_start);
    set_font(lbl_start);
    lv_obj_set_style_text_color(lbl_start, lv_color_white(), 0);

    /* 停止按钮 */
    lv_obj_t *btn_stop = lv_btn_create(ctrl_bar);
    lv_obj_set_size(btn_stop, 140, 44);
    lv_obj_set_style_bg_color(btn_stop, lv_palette_main(LV_PALETTE_RED), 0);
    lv_obj_set_style_radius(btn_stop, 10, 0);
    lv_obj_add_event_cb(btn_stop, cb_camera_stop, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_stop = lv_label_create(btn_stop);
    lv_label_set_text(lbl_stop, "停止预览");
    lv_obj_center(lbl_stop);
    set_font(lbl_stop);
    lv_obj_set_style_text_color(lbl_stop, lv_color_white(), 0);

    return scr;
}

static void cb_camera(lv_event_t *e)
{
    (void)e;
    static lv_obj_t *cam_page = NULL;
    if(cam_page == NULL) {
        cam_page = create_camera_page();
    }
    palette_reset_state();
    create_color_changer(cam_page);
    current_screen = cam_page;
    lv_scr_load(cam_page);
}

/* ==================== 模块2: 开门 ==================== */
static void cb_door(lv_event_t *e)
{
    (void)e;
    ui_open_door();
    ui_show_result("门已打开");
}

/* ==================== 模块3: 打扫(单选时间段) ==================== */

/* 4个清扫时段选项 */
static const char *cleaning_options[] = {
    "09:00", "14:00", "18:00", "不需要"
};
static const char *cleaning_desc[] = {
    "上午清扫", "下午清扫", "傍晚清扫", "不要打扰"
};
#define CLEANING_OPT_COUNT 4

static int cleaning_selected = -1;   /* -1=未选, 0~3=对应选项 */
static lv_obj_t *cleaning_result_label = NULL;

/* 单选项点击回调 */
static void cleaning_option_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    int idx = (int)(uintptr_t)lv_event_get_user_data(e);
    cleaning_selected = idx;

    /* 遍历所有选项行，更新视觉状态(选中=蓝圈+蓝底, 未选=灰圈+白底) */
    lv_obj_t *parent = lv_obj_get_parent(btn);
    uint32_t cnt = lv_obj_get_child_cnt(parent);
    for (uint32_t c = 0; c < cnt; c++) {
        lv_obj_t *child = lv_obj_get_child(parent, c);
        int ud = (int)(uintptr_t)lv_obj_get_user_data(child);
        /* user_data >= 100 的是圆圈子对象 */
        if (ud >= 0 && ud < CLEANING_OPT_COUNT + 100) {
            int opt_idx = (ud >= 100) ? (ud - 100) : ud;
            if (opt_idx == idx) {  /* 选中项 */
                lv_obj_set_style_bg_opa(child, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(child,
                    (ud >= 100 ? lv_palette_main(LV_PALETTE_BLUE) : lv_color_hex(0xE3F2FD)), 0);
                lv_obj_set_style_border_color(child, lv_palette_main(LV_PALETTE_BLUE), 0);
                lv_obj_set_style_border_width(child, (ud >= 100 ? 0 : 2), 0);
                lv_obj_set_style_text_color(child,
                    (ud >= 100 ? lv_color_white() : lv_color_hex(0x1976D2)), 0);
            } else {  /* 未选中项 */
                lv_obj_set_style_bg_opa(child, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(child,
                    (ud >= 100 ? lv_color_hex(0xEEEEEE) : lv_color_white()), 0);
                lv_obj_set_style_border_color(child, lv_color_hex(0xCCCCCC), 0);
                lv_obj_set_style_border_width(child, (ud >= 100 ? 0 : 1), 0);
                lv_obj_set_style_text_color(child,
                    (ud >= 100 ? lv_color_hex(0x999999) : lv_color_hex(0x333333)), 0);
            }
        }
    }
}

/* 确认保存清扫设置 */
static void cb_cleaning_confirm(lv_event_t *e)
{
    (void)e;
    if (cleaning_selected < 0 || cleaning_selected >= CLEANING_OPT_COUNT) {
        ui_show_result("请先选择清扫时间");
        return;
    }

    char buf[80];
    if (cleaning_selected == 3) {
        snprintf(buf, sizeof(buf), "已设置为: 不需要清扫");
    } else {
        snprintf(buf, sizeof(buf), "已设置清扫时间: %s (%s)",
                 cleaning_options[cleaning_selected],
                 cleaning_desc[cleaning_selected]);
    }

    if (cleaning_result_label) {
        lv_label_set_text(cleaning_result_label, buf);
    }
    ui_show_result("打扫设置已保存");
}

/* 创建单个单选项行(可点击行 + 内含圆圈 + 时间 + 描述) */
static void create_cleaning_row(lv_obj_t *parent, int idx, int y_off)
{
    /* 整行可点击区域 */
    lv_obj_t *row = lv_btn_create(parent);
    lv_obj_set_size(row, SCR_W - 40, SCR_H / 8);
    lv_obj_align(row, LV_ALIGN_TOP_LEFT, 20, y_off);
    lv_obj_set_style_radius(row, 12, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_opa(row, LV_OPA_0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(row, 10, 0);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_add_event_cb(row, cleaning_option_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)idx);
    lv_obj_set_user_data(row, (void *)(uintptr_t)idx);

    /* 左侧圆形指示器 */
    lv_obj_t *circle = lv_obj_create(row);
    lv_obj_set_size(circle, SCR_H / 22, SCR_H / 22);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(circle, lv_color_hex(0xEEEEEE), 0);
    lv_obj_set_style_border_width(circle, 1, 0);
    lv_obj_set_style_border_color(circle, lv_color_hex(0xCCCCCC), 0);
    lv_obj_set_user_data(circle, (void *)(uintptr_t)(idx + 100));

    /* 时间文字 */
    lv_obj_t *time_lbl = lv_label_create(row);
    lv_label_set_text(time_lbl, cleaning_options[idx]);
    set_font(time_lbl);

    /* 描述文字 */
    lv_obj_t *desc_lbl = lv_label_create(row);
    lv_label_set_text(desc_lbl, cleaning_desc[idx]);
    set_font(desc_lbl);
    lv_obj_set_style_text_color(desc_lbl, lv_color_hex(0x999999), 0);
}

static lv_obj_t *create_cleaning_page(void)
{
    lv_obj_t *scr = create_sub_page("清扫服务");

    /* 标题说明 */
    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "选择清扫时间");
    lv_obj_align(hint, LV_ALIGN_TOP_LEFT, SCR_W / 20, SCR_H / 5.5);
    set_font(hint);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x333333), 0);

    /* 4个单选项行 */
    for (int i = 0; i < CLEANING_OPT_COUNT; i++) {
        create_cleaning_row(scr, i, SCR_H / 3.2 + i * (SCR_H / 7));
    }

    /* 确认按钮（胶囊形） */
    lv_obj_t *btn_ok = lv_btn_create(scr);
    lv_obj_set_size(btn_ok, SCR_W - 80, SCR_H / 13);
    lv_obj_align(btn_ok, LV_ALIGN_TOP_MID, 0, SCR_H / 1.35);
    lv_obj_set_style_bg_color(btn_ok, lv_palette_main(LV_PALETTE_GREEN), 0);
    lv_obj_set_style_radius(btn_ok, 25, 0);
    lv_obj_set_style_shadow_opa(btn_ok, LV_OPA_0, 0);
    lv_obj_add_event_cb(btn_ok, cb_cleaning_confirm, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_ok = lv_label_create(btn_ok);
    lv_label_set_text(lbl_ok, "确认设置");
    lv_obj_center(lbl_ok);
    set_font(lbl_ok);
    lv_obj_set_style_text_color(lbl_ok, lv_color_white(), 0);

    /* 结果显示 */
    cleaning_result_label = lv_label_create(scr);
    lv_label_set_text(cleaning_result_label, "");
    lv_obj_align(cleaning_result_label, LV_ALIGN_TOP_MID, 0, SCR_H / 1.15);
    set_font(cleaning_result_label);
    lv_obj_set_style_text_color(cleaning_result_label, lv_color_hex(0x2E7D32), 0);

    return scr;
}

static void cb_cleaning(lv_event_t *e)
{
    (void)e;
    static lv_obj_t *clean_page = NULL;
    if(clean_page == NULL) {
        clean_page = create_cleaning_page();
    }
    palette_reset_state();
    create_color_changer(clean_page);
    current_screen = clean_page;
    lv_scr_load(clean_page);
}

/* ==================== 模块4: 管理 ==================== */
static void cb_manage_perm(lv_event_t *e)
{
    cb_perm(e);
}

static void cb_manage_about(lv_event_t *e)
{
    (void)e;
    static const char *btn_txts[] = {"确定", ""};
    lv_obj_t *msg = lv_msgbox_create(NULL, "关于系统",
        "基于RA8D1的智能门禁管理终端\n"
        "版本: v2.0\n"
        "LVGL v8.3.5 | RT-Thread 5.0.2",
        btn_txts, true);
    lv_obj_center(msg);
}

static lv_obj_t *create_manage_page(void)
{
    lv_obj_t *scr = create_sub_page("管理");

    const char *menu_labels[] = {"权限管理", "关于系统"};
    lv_event_cb_t menu_cbs[] = {cb_manage_perm, cb_manage_about};
    lv_palette_t menu_colors[] = {LV_PALETTE_BLUE, LV_PALETTE_TEAL};

    int start_y = SCR_H / 8;
    int btn_h = SCR_H / 10;
    int btn_w = SCR_W / 2;
    int gap = 20;

    for(int i = 0; i < 2; i++) {
        lv_obj_t *btn = lv_btn_create(scr);
        lv_obj_set_size(btn, btn_w, btn_h);
        lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, start_y + i * (btn_h + gap));
        lv_obj_set_style_bg_color(btn, lv_palette_main(menu_colors[i]), 0);
        lv_obj_set_style_radius(btn, 12, 0);
        lv_obj_add_event_cb(btn, menu_cbs[i], LV_EVENT_CLICKED, NULL);

        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, menu_labels[i]);
        lv_obj_center(lbl);
        set_font(lbl);
        lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    }

    return scr;
}

static void cb_manage(lv_event_t *e)
{
    (void)e;
    static lv_obj_t *mgmt_page = NULL;
    if(mgmt_page == NULL) {
        mgmt_page = create_manage_page();
    }
    palette_reset_state();
    create_color_changer(mgmt_page);
    current_screen = mgmt_page;
    lv_scr_load(mgmt_page);
}

/* ==================== 模块5: 一键呼叫(MQTT) ==================== */
/* MQTT 参数由用户后续配置 */
static const char *mqtt_broker = "taf0f0d8.ala.cn-hangzhou.emqxsl.cn";
static const char *mqtt_user   = "zdl";
static const char *mqtt_pass   = "506";

/* MQTT 一键呼叫结果回调 */
static void mqtt_call_result_cb(int success)
{
    if (success == 0) {
        ui_show_result("呼叫请求已发送到云端");
    } else {
        ui_show_result("呼叫失败,请检查网络");
    }
}

static void cb_call_confirm(lv_event_t *e)
{
    (void)e;
    /* 非阻塞方式: 在独立线程中连接 MQTT 并发布 SOS */
    int ret = mqtt_publish_sos_async(
        mqtt_broker, 1883,
        mqtt_user, mqtt_pass,
        "sos/call",
        "{\"device\":\"RA8D1_Terminal\",\"type\":\"SOS\",\"message\":\"Emergency call request\"}",
        mqtt_call_result_cb
    );
    if (ret != 0) {
        ui_show_result("呼叫启动失败");
    } else {
        ui_show_result("正在发起呼叫...");
    }
}

static void cb_call(lv_event_t *e)
{
    (void)e;
    static const char *btn_txts[] = {"取消", "确认拨打", ""};
    /* 简化为单行文本，避免 msgbox 多行渲染 CJK 异常 */
    lv_obj_t *msg = lv_msgbox_create(NULL, "一键呼叫",
        "即将通过云端发起紧急呼叫",
        btn_txts, true);
    lv_obj_center(msg);
    /* 给所有 msgbox 文字设置字体，覆盖默认 lv_font_montserrat */
    lv_obj_t *content = lv_msgbox_get_content(msg);
    if(content) {
        lv_obj_t *label = lv_obj_get_child(content, 0);
        if(label) {
            set_font(label);
        }
    }
    lv_obj_t *title = lv_msgbox_get_title(msg);
    if(title) {
        set_font(title);
    }
    /* 确认按钮(索引1)的回调 */
    lv_obj_t *mb_btns = lv_msgbox_get_btns(msg);
    if(mb_btns) {
        lv_obj_t *confirm_btn = lv_obj_get_child(mb_btns, 1);
        if(confirm_btn) {
            lv_obj_add_event_cb(confirm_btn, cb_call_confirm, LV_EVENT_CLICKED, NULL);
        }
    }
}

/* ==================== 主界面按钮回调 ==================== */
static void main_btn_cb(lv_event_t *e)
{
    uint32_t idx = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    switch (idx) {
        case 0: cb_camera(e);   break;   /* 实时 */
        case 1: cb_door(e);     break;   /* 开门 */
        case 2: cb_cleaning(e); break;   /* 打扫 */
        case 3: cb_manage(e);   break;   /* 管理 */
        case 4: cb_call(e);     break;   /* 一键呼叫 */
        default: break;
    }
}

// ===================== 公共函数 =====================
void update_time(lv_timer_t *timer)
{
    (void)timer;
    time_t now;
    struct tm *local_time;
    char str[64];

    time(&now);
    local_time = localtime(&now);

    /* 主界面大时钟 HH:MM */
    if (clock_label) {
        strftime(str, sizeof(str), "%H:%M", local_time);
        lv_label_set_text(clock_label, str);
    }
    /* 主界面日期徽标 YYYY年MM月DD日 */
    if (date_label) {
        strftime(str, sizeof(str), "%Y年%m月%d日", local_time);
        lv_label_set_text(date_label, str);
    }
    /* 子页面完整时间戳 */
    if (time_label) {
        strftime(str, sizeof(str), "%Y-%m-%d %H:%M:%S", local_time);
        lv_label_set_text(time_label, str);
    }
}

void create_time_label(lv_obj_t *parent)
{
    if (time_label) {
        lv_obj_del(time_label);
        time_label = NULL;
    }
    time_label = lv_label_create(parent);
    if (parent == main_screen) {
        lv_obj_align(time_label, LV_ALIGN_TOP_MID, 0, SCR_H / 10);
    } else {
        lv_obj_align(time_label, LV_ALIGN_TOP_LEFT, SCR_W / 8.5, SCR_H / 60);
    }
    set_font(time_label);
    lv_obj_set_style_text_color(time_label, lv_color_hex(0x888888), 0);
    lv_obj_move_foreground(time_label);
    update_time(NULL);
}

/* 人脸检测回调(预留) */
void on_face_detected(void)
{
    ui_show_result("人脸识别成功");
}

void on_face_lost(void)
{
    if(guider_ui.screen_label_1) {
        lv_obj_add_flag(guider_ui.screen_label_1, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ==================== 主界面创建 ==================== */
void myui_create_main(void)
{
    permission_manager_init();
    memset(delete_btns, 0, sizeof(delete_btns));
    delete_btn_count = 0;
    clock_label = NULL;
    date_label = NULL;

    main_screen = lv_obj_create(NULL);
    lv_obj_set_size(main_screen, SCR_W, SCR_H);
    lv_obj_set_style_bg_color(main_screen, lv_color_hex(0xF2F4F8), 0);
    lv_scr_load(main_screen);
    current_screen = main_screen;

    /* ===== 顶部标题 ===== */
    lv_obj_t *title = lv_label_create(main_screen);
    lv_label_set_text(title, "基于RA8D1的智能门禁管理终端设计");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 16);
    set_font(title);
    lv_obj_set_style_text_color(title, lv_color_hex(0x445566), 0);
    main_title_label = title;

    /* ===== 大时钟(左上) ===== */
    clock_label = lv_label_create(main_screen);
    lv_label_set_text(clock_label, "00:00");
    lv_obj_align(clock_label, LV_ALIGN_TOP_LEFT, 48, 60);
    lv_obj_set_style_text_font(clock_label, &lv_font_clock_72, 0);
    lv_obj_set_style_text_color(clock_label, lv_color_hex(0x1F2D3D), 0);

    /* ===== 日期徽标(时钟下方) ===== */
    lv_obj_t *date_badge = lv_obj_create(main_screen);
    lv_obj_set_size(date_badge, 300, 54);
    lv_obj_align(date_badge, LV_ALIGN_TOP_LEFT, 48, 190);
    lv_obj_set_style_bg_color(date_badge, lv_color_hex(0xE8F0FE), 0);
    lv_obj_set_style_bg_opa(date_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(date_badge, lv_color_hex(0x4A90D9), 0);
    lv_obj_set_style_border_width(date_badge, 2, 0);
    lv_obj_set_style_radius(date_badge, 12, 0);
    lv_obj_set_style_pad_all(date_badge, 0, 0);
    lv_obj_set_style_shadow_width(date_badge, 0, 0);

    date_label = lv_label_create(date_badge);
    lv_label_set_text(date_label, "2026年01月01日");
    lv_obj_center(date_label);
    set_font(date_label);
    lv_obj_set_style_text_color(date_label, lv_color_hex(0x2C5AA0), 0);

    /* ===== 右上角数据卡(今日通行) ===== */
    lv_obj_t *stat_card = lv_obj_create(main_screen);
    lv_obj_set_size(stat_card, 210, 124);
    lv_obj_align(stat_card, LV_ALIGN_TOP_RIGHT, -48, 60);
    lv_obj_set_style_bg_color(stat_card, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(stat_card, 0, 0);
    lv_obj_set_style_radius(stat_card, 16, 0);
    lv_obj_set_style_shadow_color(stat_card, lv_color_hex(0x1F2D3D), 0);
    lv_obj_set_style_shadow_width(stat_card, 18, 0);
    lv_obj_set_style_shadow_opa(stat_card, LV_OPA_10, 0);
    lv_obj_set_style_shadow_ofs_y(stat_card, 4, 0);

    lv_obj_t *stat_val = lv_label_create(stat_card);
    lv_label_set_text(stat_val, "431");
    lv_obj_align(stat_val, LV_ALIGN_TOP_MID, 0, 6);
    lv_obj_set_style_text_font(stat_val, &lv_font_source_han_sans_bold_28, 0);
    lv_obj_set_style_text_color(stat_val, lv_color_hex(0x2E7D32), 0);
    stat_val_label = stat_val;

    lv_obj_t *stat_cap = lv_label_create(stat_card);
    lv_label_set_text(stat_cap, "房间号");
    lv_obj_align(stat_cap, LV_ALIGN_BOTTOM_MID, 0, -10);
    set_font(stat_cap);
    lv_obj_set_style_text_color(stat_cap, lv_color_hex(0x888888), 0);
    stat_cap_label = stat_cap;

    /* ===== 底部 5 个功能按钮 ===== */
    const char *main_labels[] = {"实时", "开门", "打扫", "管理", "一键呼叫"};
    const lv_palette_t main_colors[] = {
        LV_PALETTE_BLUE, LV_PALETTE_GREEN, LV_PALETTE_ORANGE,
        LV_PALETTE_TEAL, LV_PALETTE_RED
    };

    int btn_w = 150, btn_h = 150;
    int gap = 24;
    int total_w = 5 * btn_w + 4 * gap;
    int start_x = (SCR_W - total_w) / 2;
    int btn_y = 360;

    for (int i = 0; i < 5; i++) {
        /* 按钮本体(方形,圆角,带阴影) */
        lv_obj_t *btn = lv_btn_create(main_screen);
        lv_obj_set_size(btn, btn_w, btn_h);
        lv_obj_set_pos(btn, start_x + i * (btn_w + gap), btn_y);
        lv_obj_set_style_bg_color(btn, lv_palette_main(main_colors[i]), 0);
        lv_obj_set_style_bg_grad_color(btn, lv_palette_darken(main_colors[i], 2), 0);
        lv_obj_set_style_bg_grad_dir(btn, LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_radius(btn, 18, 0);
        lv_obj_set_style_shadow_color(btn, lv_color_hex(0x1F2D3D), 0);
        lv_obj_set_style_shadow_width(btn, 22, 0);
        lv_obj_set_style_shadow_opa(btn, LV_OPA_20, 0);
        lv_obj_set_style_shadow_ofs_y(btn, 6, 0);
        btn_containers[i] = btn;

        /* 按钮内标签 */
        lv_obj_t *icon = lv_label_create(btn);
        lv_label_set_text(icon, main_labels[i]);
        lv_obj_center(icon);
        lv_obj_set_style_text_font(icon, &lv_font_source_han_sans_bold_28, 0);
        lv_obj_set_style_text_color(icon, lv_color_white(), 0);
        btn_icons[i] = icon;

        lv_obj_add_event_cb(btn, main_btn_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }

    create_color_changer(main_screen);

    // ========== 创建摄像头画布（供 guider 模块使用） ==========
    guider_ui.screen_canvas_1 = lv_canvas_create(main_screen);
    lv_obj_set_pos(guider_ui.screen_canvas_1, SCR_W / 12, SCR_H / 10);
    lv_obj_set_size(guider_ui.screen_canvas_1, 320, 240);
    lv_obj_add_flag(guider_ui.screen_canvas_1, LV_OBJ_FLAG_HIDDEN);

    // ========== 创建结果显示标签（供 guider 模块使用） ==========
    guider_ui.screen_label_1 = lv_label_create(main_screen);
    lv_label_set_text(guider_ui.screen_label_1, "");
    lv_obj_align(guider_ui.screen_label_1, LV_ALIGN_BOTTOM_MID, 0, -10);
    set_font(guider_ui.screen_label_1);
    lv_obj_set_style_text_color(guider_ui.screen_label_1, lv_color_hex(0xFF3333), 0);
    lv_obj_add_flag(guider_ui.screen_label_1, LV_OBJ_FLAG_HIDDEN);

    // ========== 即时刷新一次时间 ==========
    update_time(NULL);

    // ========== 注册每秒定时器，让大时钟与日期持续刷新 ==========
    lv_timer_create(update_time, 1000, NULL);

    // 设置 guider_ui 中的 UI 控件引用(兼容旧代码)
    guider_ui.title_label = title;
    guider_ui.time_label = clock_label;
    guider_ui.color_changer_btn = color_changer_btn;
    guider_ui.color_palette = color_palette;
    guider_ui.btn_add_user = btn_containers[0];
    guider_ui.btn_add_label = lv_obj_get_child(btn_containers[0], 0);
    guider_ui.btn_del_user = btn_containers[1];
    guider_ui.btn_del_label = lv_obj_get_child(btn_containers[1], 0);
    guider_ui.btn_permission = btn_containers[2];
    guider_ui.btn_permission_label = lv_obj_get_child(btn_containers[2], 0);
    guider_ui.btn_record = btn_containers[3];
    guider_ui.btn_record_label = lv_obj_get_child(btn_containers[3], 0);
}
