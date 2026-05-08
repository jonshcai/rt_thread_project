#ifndef __MULTI_BUTTON_H_
#define __MULTI_BUTTON_H_

#include <stdint.h>
#include <string.h>

//According to your need to modify the constants.
#define TICKS_INTERVAL    5 //ms
#define DEBOUNCE_TICKS    3 //MAX 7 (0 ~ 7)
#define SHORT_TICKS       (300  / TICKS_INTERVAL)
#define LONG_TICKS        (1000 / TICKS_INTERVAL)
#define LONG_HOLD_CYC     (500 / TICKS_INTERVAL)

typedef enum {
    PRESS_DOWN_EVENT        = (0x01 << 0),
    PRESS_UP_EVENT          = (0x01 << 1),
    PRESS_REPEAT_EVENT      = (0x01 << 2),
    SINGLE_CLICK_EVENT      = (0x01 << 3),
    DOUBLE_CLICK_EVENT      = (0x01 << 4),
    LONG_PRESS_START_EVENT  = (0x01 << 5),
    LONG_PRESS_HOLD_EVENT   = (0x01 << 6),
    NONE_PRESS_EVENT        = (0x01 << 7),
}PressEvent;

typedef struct button *button_t;

typedef void (*BtnCallback)(button_t btn, PressEvent event);

struct button {
    uint16_t ticks;
    uint16_t short_ticks;
    uint16_t long_ticks;
    uint8_t  lis_event;
    uint8_t  event;
    uint8_t  pin_index;
    uint8_t  repeat       : 4;
    uint8_t  state        : 4;
    uint8_t  debounce_cnt : 6;
    uint8_t  active_level : 1;
    uint8_t  button_level : 1;
    uint8_t  (*hal_button_Level)(button_t handle);
    BtnCallback  cb;
    button_t next;
};

#ifdef __cplusplus
extern "C" {
#endif

void button_init(button_t handle, uint8_t pin_index, uint8_t(*pin_level)(button_t handle), uint8_t active_level);
void button_attach(button_t handle, uint8_t event, BtnCallback cb);
PressEvent get_button_event(button_t handle);
int  button_start(button_t handle);
void button_stop(button_t handle);
void button_ticks(void);
void button_set_short_ticks(button_t handle, uint16_t ticks);
void button_set_long_ticks(button_t handle, uint16_t ticks);

#ifdef __cplusplus
}
#endif

#endif
