/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Gary Burton */
/* The Grimoire of OXO-48K: two witches play noughts and crosses and Connect Four; their games write
 * a 16-step pattern for a 1-bit beeper (docs/PORT.md). The app's half of the contract with the
 * platform (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "OXO-48K"
#define APP_SPLASH_RGB RGB(232, 214, 168)    /* the page's parchment */
#define APP_BLOCK 256u                       /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_TOUCH                            /* the keys' presses through touch.c */
#define APP_CANVAS_PX (240u * 240u)          /* the whole page is one 240 x 240 canvas */

/* the store: the app's settings, the panel calibration */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}

/* the objects a computer may keep as files (fm1.toml companion = true) */
#define APP_FILE_OBJS {{OBJ_SETTINGS, PLAT_FK_SETTINGS, PLAT_FF_READ | PLAT_FF_WRITE, "settings"}}
int app_file_busy(void);
void app_file_changed(uint32_t obj);

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* the host simulator's checks (host/plat_host.c "expect") and its own commands */
#define APP_HOST_EXPECT
#define APP_HOST_CMD
int app_expect(const char *what, int *got);
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
