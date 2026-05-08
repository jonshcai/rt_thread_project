#include <rtthread.h>
#include "stm32f1xx_hal.h"
#include "riceboard_app.h"
#include "riceboard_ui.h"
#include "riceboard_net.h"
#include "rtc.h"

/*============================ 宏定义 ============================*/
#define BTN_THREAD_STACK                512   // 按键扫描线程栈大小
#define RICEBOARD_APP_THREAD_STACK      1024  // 主应用线程栈大小

/*============================ 全局变量 ============================*/
APP_STEP step = APP_START;  // 应用状态机当前步骤，初始为启动状态

/*============================ 线程控制块 ============================*/
static struct rt_thread btn_thread;                 // 按键扫描线程控制块
static uint8_t btn_thread_stack[BTN_THREAD_STACK];  // 按键扫描线程栈空间

static struct rt_thread riceboard_app_thread;                    // 主应用线程控制块
static uint8_t riceboard_app_stack[RICEBOARD_APP_THREAD_STACK];  // 主应用线程栈空间

/*============================ 消息队列 ============================*/
static rt_uint8_t msg_pool[MQ_MSG_SIZE * MQ_MSG_COUNT];  // 消息队列缓冲区
static struct rt_messagequeue mq;                         // 消息队列对象

/*============================ 按键对象 ============================*/
static struct button key_btn[3];  // 3个按键对象（KEY1, KEY2, KEY3）

/*============================ 定时器 ============================*/
static struct rt_timer main_ui_timer;  // 主界面刷新定时器

/**
 * @brief   读取按键引脚状态
 * @param   handle 按键句柄
 * @return  引脚电平（0或1）
 * @note    根据按键索引读取对应GPIO引脚
 */
static uint8_t button_read_pin(button_t handle)
{
    KEY_INDEX index = (KEY_INDEX)handle->pin_index;  // 获取按键索引
    
    switch(index)
    {
    case KEY1_INDEX:
        return HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_5);   // 读取KEY1引脚（PB5）
    case KEY2_INDEX:
        return HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_11);  // 读取KEY2引脚（PA11）
	case KEY3_INDEX:
        return HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_3);   // 读取KEY3引脚（PB3）
	}
    return 0;  // 默认返回0
}

/**
 * @brief   按键事件回调函数
 * @param   handle 按键句柄
 * @param   event 按键事件类型（单击/双击/长按等）
 * @note    当按键库检测到有效事件时调用此函数
 */
void button_callback(button_t handle, PressEvent event)
{
	msg_packet_t packet;           // 创建消息包
    KEY_INDEX index = (KEY_INDEX)handle->pin_index;  // 获取按键索引
	
	packet.index = index;          // 填充按键索引
    packet.event = event;          // 填充按键事件

    rt_mq_send(&mq, &packet, sizeof(msg_packet_t));  // 将按键事件发送到消息队列
}

/**
 * @brief   按键扫描线程入口函数
 * @param   p 线程参数（未使用）
 * @note    每5ms调用一次button_ticks()进行按键扫描
 */
void btn_thread_entry(void* p)
{
	while(1)
    {
        /* 5ms定时扫描 */
        rt_thread_delay(RT_TICK_PER_SECOND/200);  // RT_TICK_PER_SECOND通常为1000，所以delay=5ms
        button_ticks();  // 调用按键库的扫描函数，检测按键状态变化
    }
}

/**
 * @brief   应用启动函数
 * @return  RT_EOK成功，其他失败
 * @note    初始化UI、网络，获取时间天气，显示启动进度
 */
rt_err_t riceboard_app_start(void)
{
	net_timer_t timer;      // 网络时间结构体
	net_weather_t weather;  // 天气数据结构体
	
    RTC_DateTypeDef rtc_data;  // RTC日期结构体
    RTC_TimeTypeDef rtc_time;  // RTC时间结构体
	
	riceboard_ui_init();        // 初始化OLED显示屏
	riceboard_ui_process(10);   // 显示启动进度10%
	riceboard_net_init();       // 初始化ESP8266网络模块，连接WiFi
	riceboard_ui_process(20);   // 显示启动进度20%
	
	while(1) {
		riceboard_ui_process(50);        // 显示启动进度50%
        if(time_get(&timer) != RT_EOK) { // 从网络获取时间
           continue;  // 获取失败则重试
        }
		
		// 将获取到的时间设置到RTC硬件
		rtc_data.Year = timer.year; 
        rtc_data.Month = timer.month;
        rtc_data.Date = timer.day;
        rtc_time.Hours = timer.hour;
        rtc_time.Minutes = timer.min;
        rtc_time.Seconds = timer.sec;

        HAL_RTC_SetTime(&hrtc, &rtc_time, RTC_FORMAT_BIN);  // 设置RTC时间
        HAL_RTC_SetDate(&hrtc, &rtc_data, RTC_FORMAT_BIN);  // 设置RTC日期
		
		rt_thread_delay(300);  // 延时300ms，等待网络稳定
		
		riceboard_ui_process(80);            // 显示启动进度80%
		if(weather_get(&weather) != RT_EOK) { // 从网络获取天气
           continue;  // 获取失败则重试
        }
		riceboard_ui_process(100);  // 显示启动进度100%
		return RT_EOK;  // 启动成功
	}  
}

/**
 * @brief   主界面定时器回调函数
 * @param   param 定时器参数（未使用）
 * @note    定时器到期时调用此函数，刷新主界面显示
 */
static void main_ui_time_entry(void* param)
{
	riceboard_ui_main();  // 刷新主界面（显示时间）
}

/**
 * @brief   菜单UI按键处理函数
 * @param   index 按键索引
 * @param   event 按键事件
 * @return  菜单状态
 * @note    根据按键事件调用对应的菜单处理函数
 */
static MENU menu_ui_entry(KEY_INDEX index, PressEvent event)
{
	MENU menu = MENU_RET_UI;  // 默认返回主界面
	
	// KEY1单击：确认操作
	if(index == KEY1_INDEX && event == SINGLE_CLICK_EVENT)
	{
		menu = riceboard_ui_menu(MENU_OK);
	}
	// KEY2单击：上一个
	else if(index == KEY2_INDEX && event == SINGLE_CLICK_EVENT)
	{
		menu = riceboard_ui_menu(MENU_PREV);
	}
	// KEY3单击：下一个
	else if(index == KEY3_INDEX && event == SINGLE_CLICK_EVENT)
	{
		menu = riceboard_ui_menu(MENU_NEXT);
	}
	// KEY1双击：返回
	else if(index == KEY1_INDEX && event == DOUBLE_CLICK_EVENT)
	{
		menu = riceboard_ui_menu(MENU_RET);
	}
	else  // 无有效按键事件
	{
		menu = riceboard_ui_menu(MENU_KEEP);
	}
	
	return menu;  // 返回菜单状态
}

/**
 * @brief   主应用线程入口函数
 * @param   p 线程参数（未使用）
 * @note    应用主状态机，处理按键事件和界面切换
 */
void riceboard_app_entry(void* p)
{
	msg_packet_t packet;  // 消息包变量
	
	while(1)
	{
		rt_memset(&packet, 0, sizeof(msg_packet_t));  // 清空消息包
		rt_mq_recv(&mq, &packet, sizeof(msg_packet_t), 10);  // 从消息队列接收消息，超时10ms
		
		// 根据当前应用状态处理按键事件
		switch(step)
		{
			case APP_START:  // 启动状态
				if(riceboard_app_start() == RT_EOK)  // 执行启动流程
				{
					step = APP_MAIN_UI_START;  // 启动成功，切换到主界面准备状态
				}
				break;
				
            case APP_MAIN_UI_START:  // 主界面准备状态
				rt_timer_start(&main_ui_timer);  // 启动主界面定时器（每950ms刷新一次）
			    step = APP_MAIN_UI;  // 切换到主界面显示状态
				break;
				
            case APP_MAIN_UI:  // 主界面显示状态
				if(packet.index == KEY1_INDEX && packet.event == SINGLE_CLICK_EVENT) {
						rt_timer_stop(&main_ui_timer);  // 停止主界面定时器
					    step = APP_MENU_UI_START;  // 切换到菜单准备状态
				}
				break;
				
            case APP_MENU_UI_START:  // 菜单准备状态
			    riceboard_ui_menu(MENU_START);  // 初始化菜单
			    step = APP_MENU_UI;  // 切换到菜单显示状态
				break;
				
            case APP_MENU_UI:  // 菜单显示状态
				if(menu_ui_entry(packet.index, packet.event) == MENU_RET_UI)  // 处理菜单按键
				{
					step = APP_MAIN_UI_START;  // 如果需要返回主界面，切换到主界面准备状态
				}
				break;
		}
		
	}
}

/**
 * @brief   应用初始化函数
 * @return  RT_EOK成功
 * @note    初始化消息队列、定时器、按键扫描线程、按键对象、主应用线程
 */
int riceboard_app_init(void)
{
	// 1. 初始化消息队列
	rt_mq_init(&mq, "mqt",               // 消息队列名称
               msg_pool, MQ_MSG_SIZE, // 缓冲区地址，消息大小
               (MQ_MSG_SIZE * MQ_MSG_COUNT), RT_IPC_FLAG_PRIO);  // 缓冲区总大小，优先级模式
	
	// 2. 初始化主界面定时器
	rt_timer_init(&main_ui_timer, "main_t",  // 定时器名称
                  main_ui_time_entry,        // 定时器回调函数
                  RT_NULL,                    // 回调函数参数
                  950,                        // 定时时间950ms
                  RT_TIMER_FLAG_PERIODIC);    // 周期性定时器
	
	// 3. 初始化按键扫描线程
	rt_thread_init(&btn_thread, "btn",        // 线程控制块，线程名称
                   btn_thread_entry, RT_NULL,  // 线程入口函数，参数
                   btn_thread_stack, BTN_THREAD_STACK,  // 线程栈，栈大小
                   10, 10);                    // 线程优先级，时间片
    rt_thread_startup(&btn_thread);  // 启动按键扫描线程
	
	// 4. 初始化3个按键对象
	for(int index = 0; index < KEY_MAX; index++) {
        button_init(&key_btn[index], index, button_read_pin, GPIO_PIN_RESET);  // 初始化按键
        button_attach(&key_btn[index], SINGLE_CLICK_EVENT | DOUBLE_CLICK_EVENT, button_callback);  // 注册回调
        button_start(&key_btn[index]);  // 启动按键检测
    }
	
	// 5. 初始化主应用线程
	rt_thread_init(&riceboard_app_thread, "app",  // 线程控制块，线程名称
                   riceboard_app_entry, RT_NULL,   // 线程入口函数，参数
                   riceboard_app_stack, RICEBOARD_APP_THREAD_STACK,  // 线程栈，栈大小
                   16, 10);                         // 线程优先级，时间片
    rt_thread_startup(&riceboard_app_thread);  // 启动主应用线程
		
    return RT_EOK;  // 初始化成功
}

// 将应用初始化函数导出为自动初始化（应用级）
INIT_APP_EXPORT(riceboard_app_init);
