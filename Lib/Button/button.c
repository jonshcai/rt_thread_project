#include <rtthread.h>
#include "stm32f1xx_hal.h"
#include "multi_button.h"

#define BTN_THREAD_STACK                1024

static struct rt_thread btn_thread;
static uint8_t btn_thread_stack[BTN_THREAD_STACK];

static struct button btn;

static uint8_t button_read_pin(void)
{
    return HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_11);
}

void button_callback(void *btn, PressEvent event)
{

    switch(event)
    {
    case SINGLE_CLICK_EVENT:
        rt_kprintf("button single click\n");
    break;
    case DOUBLE_CLICK_EVENT:
        rt_kprintf("button double click\n");
    break;
    case LONG_PRESS_HOLD_EVENT:
        rt_kprintf("button long press hold\n");
    break;
    }
}

void btn_thread_entry(void* p)
{
    while(1)
    {
        /* 5ms */
        rt_thread_delay(RT_TICK_PER_SECOND/200);
        button_ticks();
    }
}

int multi_button_test(void)
{
    /* Create background ticks thread */
    rt_thread_init(&btn_thread, "btn", 
                   btn_thread_entry, RT_NULL, 
                   btn_thread_stack, BTN_THREAD_STACK,
                   10, 10);
    rt_thread_startup(&btn_thread);

    /* low level drive */
    button_init  (&btn, button_read_pin, GPIO_PIN_RESET);
    button_attach(&btn, SINGLE_CLICK_EVENT | DOUBLE_CLICK_EVENT | LONG_PRESS_HOLD_EVENT, button_callback);
    button_start (&btn);

    return RT_EOK;
}
INIT_APP_EXPORT(multi_button_test);
