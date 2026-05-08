#ifndef __RICEBOARD_UI_H__
#define __RICEBOARD_UI_H__

#include <stdint.h>

typedef enum {
    MENU_START,
    MENU_OK,
    MENU_PREV,
    MENU_NEXT,
    MENU_RET,
    MENU_KEEP,
} MENU_STATUS;

typedef enum {
    MENU_TEMP,
    MENU_TEMP_UI,
    MENU_WEATHER,
    MENU_WEATHER_UI,
    MENU_LIGHT,
    MENU_LIGHT_UI,
    MENU_RET_UI,
} MENU;

void riceboard_ui_init(void);

void riceboard_ui_process(uint8_t value);

void riceboard_ui_main(void);

MENU riceboard_ui_menu(MENU_STATUS status);

#endif
