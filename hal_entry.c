/*
 * Copyright (c) 2006-2024, RT-Thread Development Team
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author        Notes
 * 2023-12-10     Rbb666        first version
 * 2026-07-04     Fixed         删除OFS0 Bus fault, 加触摸初始化, 加空ra8_mipi_lcd_init
 */
#include <rtthread.h>
#include <rtdevice.h>
#include "ra/board/ra8d1_ek/board_sdram.h"
#ifdef RT_USING_DFS
    #include <unistd.h>
    #include <fcntl.h>
#endif
#ifdef BSP_USING_OPENMV
    #include <py/compile.h>
    #include <py/runtime.h>
    #include <py/repl.h>
    #include <py/gc.h>
    #include <py/mperrno.h>
    #include <py/stackctrl.h>
    #include <py/frozenmod.h>
    #include <py/mphal.h>
    #include <lib/utils/pyexec.h>
    #include <lib/mp-readline/readline.h>
    #include <framebuffer.h>
    #include <fb_alloc.h>
    #include <ff_wrapper.h>
    #include <usbdbg.h>
    #include <sensor.h>
    #include <tinyusb_debug.h>
    #include <tusb.h>
    #include <led.h>
    #include <mpy_main.h>
#endif /* BSP_USING_OPENMV */
#ifdef RT_USING_FAL
    #include "fal.h"
#endif /* RT_USING_FAL */

#include "myui.h"
#include "login_screen.h"
#include <string.h>

#define DRV_DEBUG
#define LOG_TAG             "main"
#include <drv_log.h>

/* 触摸初始化声明 */
extern void lv_port_indev_init(void);

/* 正点原子 RGB 屏不需要 MIPI 初始化命令,覆盖 drv_lcd.c 里的 rt_weak 空壳 */
void ra8_mipi_lcd_init(void)
{
    /* RGB 屏由 GLCDC 时序直接驱动,复位已在 drv_lcd.c 的 reset_lcd_panel() 完成 */
}

// ===================== 门锁功能 =====================
#define LOCK_PIN    6
static void lock_init(void)
{
    rt_pin_mode(LOCK_PIN, PIN_MODE_OUTPUT);
    rt_pin_write(LOCK_PIN, 1);
}

/* LVGL 定时器回调：1 秒后上锁 */
static void lock_close_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    rt_pin_write(LOCK_PIN, 1);
}

static void lock_open(void)
{
    /* 非阻塞开锁：拉低后用 LVGL 定时器在 1000ms 后自动拉高 */
    rt_pin_write(LOCK_PIN, 0);
    lv_timer_create(lock_close_timer_cb, 1000, NULL);
}
// ======================================================

/* MicroPython runs as a task under RT-Thread */
#define MP_TASK_STACK_SIZE      (64 * 1024)

#ifdef BSP_USING_OPENMV
static void *stack_top = RT_NULL;
static char OMV_ATTR_SECTION(OMV_ATTR_ALIGNED(gc_heap[OMV_HEAP_SIZE], 4), ".bss");

extern int mount_init(void);
extern void fmath_init(void);
extern int tusb_board_init(void);
static bool exec_boot_script(const char *path, bool interruptible);

void *__signgam_addr(void)
{
    return NULL;
}

void flash_error(int n)
{
    led_state(LED_RED, 0);
    led_state(LED_GREEN, 0);
    led_state(LED_BLUE, 0);
    for (int i = 0; i < n; i++)
    {
        led_state(LED_RED, 0);
        rt_thread_mdelay(100);
        led_state(LED_RED, 1);
        rt_thread_mdelay(100);
    }
    led_state(LED_RED, 0);
}

void NORETURN __fatal_error(const char *msg)
{
    rt_thread_mdelay(100);
    led_state(1, 1);
    led_state(2, 1);
    led_state(3, 1);
    led_state(4, 1);
    mp_hal_stdout_tx_strn("\nFATAL ERROR:\n", 14);
    mp_hal_stdout_tx_strn(msg, strlen(msg));
    for (uint i = 0;;)
    {
        led_toggle(((i++) & 3) + 1);
        rt_thread_mdelay(100);
        if (i >= 16)
        {
            __WFI();
        }
    }
}

static void omv_entry(void *parameter)
{
    (void) parameter;
    int stack_dummy;
    stack_top = (void *)&stack_dummy;

    bool first_soft_reset = true;

#ifdef __DCACHE_PRESENT
    SCB_CleanDCache();
#endif
    tusb_board_init();
#ifdef RT_USING_FAL
    fal_init();
#endif
#ifdef BSP_USING_FS
    extern struct rt_semaphore sem_mnt_lock;;
    rt_sem_take(&sem_mnt_lock, 400);
    struct dfs_fdtable *fd_table_bak = NULL;
#endif
    fmath_init();
#if MICROPY_PY_THREAD
    mp_thread_init(rt_thread_self()->stack_addr, MP_TASK_STACK_SIZE / sizeof(uintptr_t));
#endif
soft_reset:
#ifdef BSP_USING_FS
    mp_sys_resource_bak(&fd_table_bak);
#endif
    led_state(LED_RED, 1);
    led_state(LED_GREEN, 1);
    led_state(LED_BLUE, 1);

    fb_alloc_init0();
    framebuffer_init0();

    mp_stack_set_top(stack_top);
    mp_stack_set_limit(MP_TASK_STACK_SIZE - 1024);

    gc_init(&gc_heap[0], &gc_heap[MP_ARRAY_SIZE(gc_heap)]);

    mp_init();

    readline_init0();
    imlib_init_all();

    usb_cdc_init();
    usbdbg_init();
    file_buffer_init0();
    sensor_init0();

#if MICROPY_PY_SENSOR
    if (sensor_init() != 0 && first_soft_reset)
    {
        LOG_E("sensor init failed!");
    }
#endif

    bool interrupted = exec_boot_script("boot.py", false);

    led_state(LED_RED, 0);
    led_state(LED_GREEN, 0);
    led_state(LED_BLUE, 0);

    if (first_soft_reset && !interrupted)
    {
        exec_boot_script("main.py", true);
        goto soft_reset_exit;
    }

    while (!usbdbg_script_ready())
    {
        nlr_buf_t nlr;
        if (nlr_push(&nlr) == 0)
        {
            usbdbg_set_irq_enabled(true);
            if (pyexec_mode_kind == PYEXEC_MODE_RAW_REPL)
            {
                if (pyexec_raw_repl() != 0)
                {
                    break;
                }
            }
            else
            {
                if (pyexec_friendly_repl() != 0)
                {
                    break;
                }
            }
            nlr_pop();
        }
    }

soft_reset_exit:
    mp_printf(&mp_plat_print, "MPY: soft reboot\n");

    gc_sweep_all();
    mp_deinit();
#if MICROPY_PY_THREAD
    mp_thread_deinit();
#endif
#ifdef BSP_USING_FS
    mp_sys_resource_gc(fd_table_bak);
#endif
    first_soft_reset = false;
    goto soft_reset;
}

static bool exec_boot_script(const char *path, bool interruptible)
{
    nlr_buf_t nlr;
    bool interrupted = false;
    if (nlr_push(&nlr) == 0)
    {
        if (interruptible)
        {
            usbdbg_set_irq_enabled(true);
            usbdbg_set_script_running(true);
        }

        pyexec_file_if_exists(path);
        nlr_pop();
    }
    else
    {
        interrupted = true;
    }

    usbdbg_set_irq_enabled(false);
    usbdbg_set_script_running(false);

    if (interrupted)
    {
        mp_obj_print_exception(&mp_plat_print, (mp_obj_t)nlr.ret_val);
    }

    return interrupted;
}

static void omv_init_func(void)
{
    lock_init();

    rt_thread_t tid;

    tid = rt_thread_create("omv", omv_entry, RT_NULL,
                           MP_TASK_STACK_SIZE / sizeof(uint32_t), 22, 20);
    if (tid == RT_NULL) {
        return;
    }

    rt_thread_startup(tid);
}
#endif

/* ========== LVGL UI ========== */
#include "gui_guider.h"
#include "custom.h"
lv_ui guider_ui;
static lv_timer_t *return_timer = NULL;

static void return_to_ui_cb(lv_timer_t *timer)
{
    (void)timer;
    lv_obj_add_flag(guider_ui.screen_canvas_1, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(guider_ui.screen_label_1, LV_OBJ_FLAG_HIDDEN);

    lv_obj_clear_flag(guider_ui.title_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(guider_ui.color_changer_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(guider_ui.btn_add_user, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(guider_ui.btn_del_user, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(guider_ui.btn_permission, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(guider_ui.btn_record, LV_OBJ_FLAG_HIDDEN);
}

void lv_user_gui_init(void)
{
#ifdef RT_USING_FAL
    /* 本工程 FAL 未自动初始化(仅被注释掉的 omv 路径调用过),
       这里手动初始化一次,使 24h 免登录的 Flash 持久化生效 */
    fal_init();
#endif

    lv_port_indev_init();

    /* 显示登录界面（24h 免登录自动跳过，内部会创建主界面） */
    login_screen_show();
}

/* ========== MicroPython 接口 ========== */
STATIC mp_obj_t lv_print(void)
{
    return mp_const_none;
}
MP_DEFINE_CONST_FUN_OBJ_0(lv_print_obj, lv_print);

#include "py_image.h"

STATIC mp_obj_t lv_canvas_show(size_t n_args, const mp_obj_t *args)
{
    static uint16_t img_buffer[240 * 320];
    image_t *arg_img = py_image_cobj(args[0]);
    rt_memcpy(img_buffer, arg_img->pixels, (arg_img->w * arg_img->h) << 1);

    lv_obj_set_size(guider_ui.screen_canvas_1, arg_img->w, arg_img->h);
    lv_canvas_set_buffer(guider_ui.screen_canvas_1, img_buffer, arg_img->w, arg_img->h, LV_IMG_CF_TRUE_COLOR);

    lv_obj_add_flag(guider_ui.title_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(guider_ui.color_changer_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(guider_ui.btn_add_user, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(guider_ui.btn_del_user, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(guider_ui.btn_permission, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(guider_ui.btn_record, LV_OBJ_FLAG_HIDDEN);

    lv_obj_clear_flag(guider_ui.screen_canvas_1, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(guider_ui.screen_label_1, LV_OBJ_FLAG_HIDDEN);

    if (return_timer) lv_timer_del(return_timer);
    return_timer = lv_timer_create(return_to_ui_cb, 6000, NULL);

    return mp_const_none;
}
MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(lv_canvas_show_obj, 1, 1, lv_canvas_show);

STATIC mp_obj_t lv_result_show(mp_obj_t arg)
{
    const char *str = mp_obj_str_get_str(arg);
    lv_label_set_text(guider_ui.screen_label_1, str);

    if (strcmp(str, "DOOR OPENING!") == 0) {
        lock_open();
    }

    return mp_const_none;
}
MP_DEFINE_CONST_FUN_OBJ_1(lv_result_show_obj, lv_result_show);

STATIC const mp_rom_map_elem_t mp_module_guider_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_guider) },
    { MP_ROM_QSTR(MP_QSTR_lv_print), MP_ROM_PTR(&lv_print_obj) },
    { MP_ROM_QSTR(MP_QSTR_lv_canvas_show), MP_ROM_PTR(&lv_canvas_show_obj) },
    { MP_ROM_QSTR(MP_QSTR_lv_result_show), MP_ROM_PTR(&lv_result_show_obj) },
};

STATIC MP_DEFINE_CONST_DICT(mp_module_guider_globals, mp_module_guider_globals_table);

const mp_obj_module_t mp_module_guider = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t*)&mp_module_guider_globals,
};

/* ========== 系统入口 ========== */
void hal_entry(void)
{
    /* 注意:已删除直接写 OFS0 寄存器的代码
       那段代码会导致 Bus fault (OFS0 在运行模式下只读)
       如需使能 SWD 调试,请在 FSP → BSP → Debug Mode 里设置 */

#ifdef BSP_USING_OPENMV
    omv_init_func();
#endif
}
