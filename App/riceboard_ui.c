#include "riceboard_ui.h"

#include "u8g2.h"       // OLED图形库
#include "i2c.h"        // I2C硬件驱动
#include "oled_pic.h"   // OLED图片数组（wifi_pic, temp_pic等）
#include <stdio.h>      // 标准输入输出
#include <stdlib.h>     // 标准库函数
#include <rtthread.h>   // RT-Thread操作系统
#include "rtc.h"        // RTC实时时钟
#include "dht11.h"      // DHT11温湿度传感器

#include "riceboard_net.h"  // 网络模块，用于获取天气数据

/*============================ 全局变量 ============================*/
u8g2_t u8g2;  // U8g2显示对象，用于控制OLED

/**
 * @brief   GPIO和延时回调函数
 * @param   u8x8 U8x8对象
 * @param   msg 消息类型
 * @param   arg_int 整数参数
 * @param   arg_ptr 指针参数
 * @return  1表示处理成功
 * @note    U8g2库需要的底层回调函数
 */
static uint8_t u8x8_gpio_and_delay(U8X8_UNUSED u8x8_t *u8x8, U8X8_UNUSED uint8_t msg, U8X8_UNUSED uint8_t arg_int, U8X8_UNUSED void *arg_ptr)
{
    switch (msg)
    {
    case U8X8_MSG_GPIO_AND_DELAY_INIT:  // 初始化
        break;
    case U8X8_MSG_DELAY_MILLI:  // 毫秒延时
        rt_thread_delay(arg_int);  // 使用RT-Thread的延时函数
        break;
    case U8X8_MSG_GPIO_I2C_CLOCK:  // I2C时钟引脚控制（硬件I2C不需要）
        break;
    case U8X8_MSG_GPIO_I2C_DATA:   // I2C数据引脚控制（硬件I2C不需要）
        break;
    default:
        return 0;
    }
    return 1;  // 命令处理成功
}

/**
 * @brief   I2C硬件发送回调函数
 * @param   u8x8 U8x8对象
 * @param   msg 消息类型
 * @param   arg_int 整数参数
 * @param   arg_ptr 指针参数
 * @return  1表示处理成功
 * @note    使用STM32硬件I2C发送数据到OLED
 */
static uint8_t u8x8_byte_hw_i2c(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr)
{
    static uint8_t buffer[128];       // 发送缓冲区
    static uint8_t buf_idx;            // 缓冲区索引
    uint8_t *data;

    switch (msg)
    {
    case U8X8_MSG_BYTE_SEND:  // 发送数据
        data = (uint8_t *)arg_ptr;
        while (arg_int > 0)  // 将数据复制到缓冲区
        {
            buffer[buf_idx++] = *data;
            data++;
            arg_int--;
        }
        break;
        
    case U8X8_MSG_BYTE_INIT:  // 初始化
        break;
        
    case U8X8_MSG_BYTE_START_TRANSFER:  // 开始传输
        buf_idx = 0;  // 清空缓冲区索引
        break;
        
    case U8X8_MSG_BYTE_END_TRANSFER:  // 结束传输
        // 通过硬件I2C发送缓冲区数据
        HAL_I2C_Master_Transmit(&hi2c1, u8x8_GetI2CAddress(u8x8), buffer, buf_idx, 1000);
        break;
        
    default:
        return 0;
    }
    return 1;
}

/**
 * @brief   OLED初始化函数
 * @note    配置U8g2库，初始化OLED显示屏
 */
void riceboard_ui_init(void)
{
    // 设置U8g2驱动：SSD1306，128x64，I2C接口，无旋转
    u8g2_Setup_ssd1306_i2c_128x64_noname_f(&u8g2, U8G2_R0, u8x8_byte_hw_i2c, u8x8_gpio_and_delay);
    u8g2_InitDisplay(&u8g2);      // 初始化显示
    u8g2_SetPowerSave(&u8g2, 0);  // 唤醒显示屏
    u8g2_ClearBuffer(&u8g2);      // 清空缓冲区
    u8g2_ClearDisplay(&u8g2);     // 清空显示
}

/**
 * @brief   启动进度显示函数
 * @param   value 进度值（0-100）
 * @note    显示启动界面和进度条
 */
void riceboard_ui_process(uint8_t value)
{
    char buff[8];
    u8g2_ClearBuffer(&u8g2);  // 清空缓冲区
            
    // 显示标题
    u8g2_SetFont(&u8g2, u8g2_font_ncenB12_tf);  // 设置字体
    u8g2_DrawStr(&u8g2, 16, 25, "RiceBoard");   // 绘制字符串

    // 显示进度百分比
    sprintf(buff,"%d%%", value);  // 格式化百分比字符串
    u8g2_SetFont(&u8g2, u8g2_font_ncenB08_tf);  // 设置小字体
    u8g2_DrawStr(&u8g2, 100, 49, buff);  // 显示百分比
    
    // 绘制进度条
    u8g2_DrawRBox(&u8g2, 6, 40, (int)(80 / 100.0 * value + 10), 10, 4);  // 填充进度
    u8g2_DrawRFrame(&u8g2, 6, 40, 90, 10, 4);  // 绘制边框
    
    u8g2_SendBuffer(&u8g2);  // 发送缓冲区到显示
}

/**
 * @brief   主界面显示函数
 * @note    显示时间、日期和菜单提示
 */
void riceboard_ui_main(void)
{
    RTC_DateTypeDef rtc_data;  // RTC日期
    RTC_TimeTypeDef rtc_time;  // RTC时间
    char temp[16] = {0};       // 临时字符串缓冲区

    // 获取RTC时间
    HAL_RTC_GetTime(&hrtc, &rtc_time, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc, &rtc_data, RTC_FORMAT_BIN);
    
    u8g2_ClearBuffer(&u8g2);  // 清空缓冲区

    // 显示WiFi图标
    u8g2_DrawXBMP(&u8g2, 0, 0, 10, 10, wifi_pic);
    
    // 显示时间（大字体）
    u8g2_SetFont(&u8g2, u8g2_font_ncenB18_tr);
    rt_memset(temp, 0, 16);
    rt_sprintf(temp, "%02d:%02d:%02d", rtc_time.Hours, rtc_time.Minutes, rtc_time.Seconds);
    u8g2_DrawStr(&u8g2, 12, 32, temp);

    // 绘制分割线
    u8g2_DrawLine(&u8g2, 16, 37, 102, 37);

    // 显示日期
    u8g2_SetFont(&u8g2, u8g2_font_ncenB08_tf);
    rt_memset(temp, 0, 16);
    rt_sprintf(temp, "%02d/%02d/%02d",2000 + rtc_data.Year, rtc_data.Month, rtc_data.Date);
    u8g2_DrawStr(&u8g2, 32, 49, temp);

    // 显示菜单提示
    u8g2_SetFont(&u8g2, u8g2_font_ncenB08_tf);
    u8g2_DrawStr(&u8g2, 0, 60, "menu");

    u8g2_SendBuffer(&u8g2);  // 更新显示
}

/**
 * @brief   温度菜单界面显示
 * @note    显示温度菜单预览（带温度图标）
 */
void riceboard_ui_menu_temp(void)
{
    RTC_DateTypeDef rtc_data;
    char temp[16] = {0};

    u8g2_ClearBuffer(&u8g2);
    u8g2_SetFont(&u8g2,u8g2_font_ncenB08_tf);
    
    // 显示日期
    HAL_RTC_GetDate(&hrtc, &rtc_data, RTC_FORMAT_BIN);
    rt_memset(temp, 0, 16);
    rt_sprintf(temp, "%02d/%02d/%02d",2000 + rtc_data.Year, rtc_data.Month, rtc_data.Date);
    u8g2_DrawStr(&u8g2, 70, 8, temp); 

    // 显示图标
    u8g2_DrawXBMP(&u8g2, 0, 0, 10, 10, wifi_pic);           // WiFi图标
    u8g2_DrawXBMP(&u8g2, 79 + 5, 27, 10, 10, right_pic);    // 右箭头
    u8g2_DrawXBMP(&u8g2, 49, 17, 30, 30, temp_pic);         // 温度图标
    u8g2_DrawXBMP(&u8g2, 49 + 49 + 10, 17, 30, 30, weather_pic);  // 天气图标

    // 显示菜单名称
    u8g2_DrawBox(&u8g2, 0, 63 - 8, 20, 8);  // 黑色背景框
    u8g2_SetFont(&u8g2,u8g2_font_ncenB08_tf);
    u8g2_DrawStr(&u8g2, 25, 63, "Temperature");  // 白色文字

    u8g2_SendBuffer(&u8g2);
}

/**
 * @brief   温度详情界面显示
 * @note    显示温湿度传感器数据
 */
void riceboard_ui_temp(void)
{
    RTC_DateTypeDef rtc_data;
    char temp[16] = {0};
    dht11_data_t *data = RT_NULL;  // 温湿度数据指针

    u8g2_ClearBuffer(&u8g2);
    u8g2_SetFont(&u8g2,u8g2_font_ncenB08_tf);
    
    // 显示日期
    HAL_RTC_GetDate(&hrtc, &rtc_data, RTC_FORMAT_BIN);
    rt_memset(temp, 0, 16);
    rt_sprintf(temp, "%02d/%02d/%02d",2000 + rtc_data.Year, rtc_data.Month, rtc_data.Date);
    u8g2_DrawStr(&u8g2, 70, 8, temp);

    // 显示WiFi图标
    u8g2_DrawXBMP(&u8g2, 0, 0, 10, 10, wifi_pic);

    // 读取温湿度数据并显示
    u8g2_SetFont(&u8g2, u8g2_font_ncenB10_tr);
    data = dht11_read_data();  // 读取DHT11传感器
    
    rt_memset(temp, 0, 16);
    rt_sprintf(temp, "Humi: %d.%d", data->humi_int, data->humi_deci);  // 湿度
    u8g2_DrawStr(&u8g2, 20, 30, temp);

    rt_memset(temp, 0, 16);
    rt_sprintf(temp, "Temp: %d.%d", data->temp_int, data->temp_deci);  // 温度
    u8g2_DrawStr(&u8g2, 20, 50, temp);

    u8g2_SendBuffer(&u8g2);
}

/**
 * @brief   天气菜单界面显示
 * @note    显示天气菜单预览（带天气图标）
 */
void riceboard_ui_menu_weather(void)
{
    RTC_DateTypeDef rtc_data;
    char temp[16] = {0};

    u8g2_ClearBuffer(&u8g2);
    u8g2_SetFont(&u8g2,u8g2_font_ncenB08_tf);
    
    // 显示日期
    HAL_RTC_GetDate(&hrtc, &rtc_data, RTC_FORMAT_BIN);
    rt_memset(temp, 0, 16);
    rt_sprintf(temp, "%02d/%02d/%02d",2000 + rtc_data.Year, rtc_data.Month, rtc_data.Date);
    u8g2_DrawStr(&u8g2, 70, 8, temp); 

    // 显示图标
    u8g2_DrawXBMP(&u8g2, 0, 0, 10, 10, wifi_pic);           // WiFi图标
    u8g2_DrawXBMP(&u8g2, 39 - 5, 27, 10, 10, left_pic);     // 左箭头
    u8g2_DrawXBMP(&u8g2, 79 + 5, 27, 10, 10, right_pic);    // 右箭头
    u8g2_DrawXBMP(&u8g2, 49 - 49 - 10, 17, 30, 30, temp_pic);      // 温度图标
    u8g2_DrawXBMP(&u8g2, 49, 17, 30, 30, weather_pic);              // 天气图标
    u8g2_DrawXBMP(&u8g2, 49 + 49 + 10, 17, 30, 30, light_pic);      // 灯光图标

    // 显示菜单名称
    u8g2_DrawBox(&u8g2, 0, 63 - 8, 20, 8);  // 黑色背景框
    u8g2_SetFont(&u8g2,u8g2_font_ncenB08_tf);
    u8g2_DrawStr(&u8g2, 25, 63, "Weather");  // 白色文字

    u8g2_SendBuffer(&u8g2);
}

/**
 * @brief   天气详情界面显示
 * @note    显示网络获取的天气数据
 */
void riceboard_ui_weather(void)
{
    RTC_DateTypeDef rtc_data;
    char temp[16] = {0};
    net_weather_t *weather = weather_save_get();  // 获取保存的天气数据

    u8g2_ClearBuffer(&u8g2);
    u8g2_SetFont(&u8g2,u8g2_font_ncenB08_tf);
    
    // 显示日期
    HAL_RTC_GetDate(&hrtc, &rtc_data, RTC_FORMAT_BIN);
    rt_memset(temp, 0, 16);
    rt_sprintf(temp, "%02d/%02d/%02d",2000 + rtc_data.Year, rtc_data.Month, rtc_data.Date);
    u8g2_DrawStr(&u8g2, 70, 8, temp); 

    // 显示WiFi图标
    u8g2_DrawXBMP(&u8g2, 0, 0, 10, 10, wifi_pic);

    // 根据天气状况显示对应的图标
    if(rt_strcmp(weather->weather, "多云") == 0) {
        u8g2_DrawXBMP(&u8g2, 10, 20, 30, 30, duoyun_pic);  // 多云图标
    }
    else if(rt_strcmp(weather->weather, "下雨") == 0) {
        u8g2_DrawXBMP(&u8g2, 10, 20, 30, 30, xaiyu_pic);   // 下雨图标
    }
    else {
        u8g2_DrawXBMP(&u8g2, 10, 20, 30, 30, qing_pic);    // 晴天图标（默认）
    }
    
    // 显示城市和温度
    u8g2_SetFont(&u8g2, u8g2_font_ncenB10_tr);
    u8g2_DrawStr(&u8g2, 50, 30, "ShenZhen");  // 显示城市

    rt_sprintf(temp, "T: %s", weather->temp);  // 格式化温度
    u8g2_DrawStr(&u8g2, 50, 50, temp);         // 显示温度

    u8g2_SendBuffer(&u8g2);
}

/**
 * @brief   灯光菜单界面显示
 * @note    显示灯光菜单预览（带灯光图标）
 */
void riceboard_ui_menu_light(void)
{
    RTC_DateTypeDef rtc_data;
    char temp[16] = {0};

    u8g2_ClearBuffer(&u8g2);
    u8g2_SetFont(&u8g2,u8g2_font_ncenB08_tf);
    
    // 显示日期
    HAL_RTC_GetDate(&hrtc, &rtc_data, RTC_FORMAT_BIN);
    rt_memset(temp, 0, 16);
    rt_sprintf(temp, "%02d/%02d/%02d",2000 + rtc_data.Year, rtc_data.Month, rtc_data.Date);
    u8g2_DrawStr(&u8g2, 70, 8, temp); 

    // 显示图标
    u8g2_DrawXBMP(&u8g2, 0, 0, 10, 10, wifi_pic);           // WiFi图标
    u8g2_DrawXBMP(&u8g2, 39 - 5, 27, 10, 10, left_pic);     // 左箭头
    u8g2_DrawXBMP(&u8g2, 49 - 49 - 10, 17, 30, 30, weather_pic);  // 天气图标
    u8g2_DrawXBMP(&u8g2, 49, 17, 30, 30, light_pic);               // 灯光图标

    // 显示菜单名称
    u8g2_DrawBox(&u8g2, 0, 63 - 8, 20, 8);  // 黑色背景框
    u8g2_SetFont(&u8g2,u8g2_font_ncenB08_tf);
    u8g2_DrawStr(&u8g2, 25, 63, "Light");   // 白色文字

    u8g2_SendBuffer(&u8g2);
}

/**
 * @brief   灯光控制界面显示
 * @note    全屏填充（可扩展为灯光控制功能）
 */
void riceboard_ui_light(void)
{
    u8g2_ClearBuffer(&u8g2);

    u8g2_DrawBox(&u8g2, 0, 0, 127, 63);  // 全屏填充黑色

    u8g2_SendBuffer(&u8g2);
}

/*============================ 菜单状态机 ============================*/
MENU menu = MENU_WEATHER;  // 当前菜单项，默认选中天气

/**
 * @brief   菜单处理函数
 * @param   status 菜单状态（START/OK/PREV/NEXT/RET/KEEP）
 * @return  当前菜单项
 * @note    根据按键事件更新菜单状态并刷新对应界面
 */
MENU riceboard_ui_menu(MENU_STATUS status)
{
    // 1. 根据按键事件更新菜单状态
    if(status == MENU_START) {  // 菜单初始化
        menu = MENU_WEATHER;  // 默认选中天气
    }
    else if(status == MENU_KEEP)  // 保持当前菜单
    {
        menu = menu;
    }
    else if(menu == MENU_TEMP)  // 当前在温度菜单
    {
        if (status == MENU_NEXT) {
            menu = MENU_WEATHER;  // 下一个：切换到天气
        }
        else if(status == MENU_OK) {
            menu = MENU_TEMP_UI;  // 确认：进入温度详情
        }
        else if(status == MENU_RET) {
            menu = MENU_RET_UI;   // 返回：回到主界面
        }
    }
    else if(menu == MENU_WEATHER) {  // 当前在天气菜单
        if(status == MENU_PREV) {
            menu = MENU_TEMP;        // 上一个：切换到温度
        }
        else if(status == MENU_NEXT) {
            menu = MENU_LIGHT;       // 下一个：切换到灯光
        }
        else if(status == MENU_OK) {
            menu = MENU_WEATHER_UI;  // 确认：进入天气详情
        }
        else if(status == MENU_RET) {
            menu = MENU_RET_UI;      // 返回：回到主界面
        }
    }
    else if(menu == MENU_LIGHT)  // 当前在灯光菜单
    {
        if (status == MENU_PREV) {
            menu = MENU_WEATHER;     // 上一个：切换到天气
        }
        else if(status == MENU_OK) {
            menu = MENU_LIGHT_UI;    // 确认：进入灯光控制
        }
        else if(status == MENU_RET) {
            menu = MENU_RET_UI;      // 返回：回到主界面
        }
    }
    else if(menu == MENU_TEMP_UI) {  // 当前在温度详情界面
        if(status == MENU_RET) {
            menu = MENU_TEMP;        // 返回：回到温度菜单
        }
    }
    else if(menu == MENU_WEATHER_UI) {  // 当前在天气详情界面
        if(status == MENU_RET) {
            menu = MENU_WEATHER;        // 返回：回到天气菜单
        }
    }
    else if(menu == MENU_LIGHT_UI) {  // 当前在灯光控制界面
        if(status == MENU_RET) {
            menu = MENU_LIGHT;         // 返回：回到灯光菜单
        }
    }

    // 2. 根据更新后的菜单状态刷新显示
    switch(menu) {
    case MENU_TEMP:
        riceboard_ui_menu_temp();    // 显示温度菜单
        break;
    case MENU_TEMP_UI:
        riceboard_ui_temp();         // 显示温度详情
        break;
    case MENU_WEATHER:
        riceboard_ui_menu_weather(); // 显示天气菜单
        break;
    case MENU_WEATHER_UI:
        riceboard_ui_weather();      // 显示天气详情
        break;
    case MENU_LIGHT:
        riceboard_ui_menu_light();   // 显示灯光菜单
        break;
    case MENU_LIGHT_UI:
        riceboard_ui_light();        // 显示灯光控制
        break;
    }

    return menu;  // 返回当前菜单项
}