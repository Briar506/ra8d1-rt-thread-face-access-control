#ifndef MYUI_H
#define MYUI_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"

/* 字体声明 - 改为28px版本 */
LV_FONT_DECLARE(lv_font_source_han_sans_bold_28);
/* 补字体: 主字体缺失的汉字(统/登/请/号/密/签等)由此回退补充 */
LV_FONT_DECLARE(lv_font_source_han_sans_bold_28_ext);
/* 主页面大时钟专用数字字体(72px) */
LV_FONT_DECLARE(lv_font_clock_72);

/* 外部对象声明 */
extern lv_obj_t *time_label;
extern lv_obj_t *main_screen;
extern lv_obj_t *camera_canvas;

/* 主界面创建 */
void myui_create_main(void);

/* 时间显示 */
void update_time(lv_timer_t *timer);
void create_time_label(lv_obj_t *parent);

/* 人脸检测回调 */
void on_face_detected(void);
void on_face_lost(void);

#ifdef __cplusplus
}
#endif

#endif
