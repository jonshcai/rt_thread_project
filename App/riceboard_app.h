#ifndef __RICEBOARD_APP_H__
#define __RICEBOARD_APP_H__

#include <rtthread.h>
#include <stdint.h>

#include "multi_button.h"

#define MQ_MSG_SIZE                     sizeof(msg_packet_t)
#define MQ_MSG_COUNT                    4

typedef enum {
    KEY1_INDEX = 0,
    KEY2_INDEX,
    KEY3_INDEX,
    KEY_MAX,
} KEY_INDEX;

typedef enum {
    APP_START,
    APP_MAIN_UI_START,
    APP_MAIN_UI,
    APP_MENU_UI_START,
    APP_MENU_UI,
} APP_STEP;

typedef struct
{
    KEY_INDEX index;
    PressEvent event;
}msg_packet_t;

#endif
