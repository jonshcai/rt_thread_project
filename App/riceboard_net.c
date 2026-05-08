#include "riceboard_net.h"

#include "esp8266.h"   // ESP8266 WiFi模块驱动
#include "jsmn.h"       // JSON解析器
#include "jsmn_util.h"  // JSON解析工具函数
#include <time.h>       // 时间处理函数

#include "usart.h"      // 串口通信

#include <stdlib.h>     // 标准库函数（atoi等）

/*============================ 全局变量 ============================*/
static net_weather_t weather_save;  // 保存最近一次获取的天气数据

/*============================ 宏定义 ============================*/
#define RESP_SIZE               512  // 响应缓冲区大小
#define TIME_ZOOM               (8 * 60 * 60)  // 时间偏移量（东八区，+8小时）

// 网络时间API请求（心知天气）
// "GET http://api.k780.com:88/?app=life.time&appkey=APPKEY&sign=SIGN&format=json&HTTP/1.1"
#define TIMER_URL   "GET http://api.k780.com:88/?app=life.time&appkey=74556&sign=045471e5ebb81c16529e66948a1a9435&format=json\r\n"

// 天气API请求（心知天气）
// "GET https://api.seniverse.com/v3/weather/now.weather_resp?key=??&location=??&language=zh-Hans&unit=c"
#define WEATHER_URL "GET https://api.seniverse.com/v3/weather/now.json?key=Su8JVG-9EdA3H2Q-q&location=shenzhen&language=zh-Hans&unit=c\r\n"

/*============================ JSON解析相关 ============================*/
static jsmn_parser parser;      // JSON解析器
static int num_token = 256;     // Token数量
static jsmntok_t token[256];    // Token数组

static char resp[RESP_SIZE];    // HTTP响应缓冲区

/**
 * @brief   网络初始化函数
 * @return  RT_EOK成功
 * @note    初始化ESP8266并连接WiFi
 */
rt_err_t riceboard_net_init(void)
{
    esp8266_init();  // 初始化ESP8266模块

    // 循环尝试连接WiFi，直到成功
    while(esp8266_join_ap(WIFI_SSID, WIFI_PWD) != ESP8266_OK) {
        rt_thread_delay(200);  // 延时200ms后重试
    }
    rt_kprintf("Connect ap ok\r\n");  // 打印连接成功信息

    return RT_EOK;  // 返回成功
}

/**
 * @brief   获取网络时间
 * @param   timer 输出参数，存储获取到的时间
 * @return  RT_EOK成功，RT_ERROR失败
 * @note    通过HTTP请求获取网络时间戳，转换为本地时间
 */
rt_err_t time_get(net_timer_t *timer)
{
    rt_err_t err = RT_EOK;      // 返回值，默认为成功
    struct tm *tm;               // 时间结构体
    uint16_t resp_len = RESP_SIZE;  // 响应长度

    // 1. 打开TCP连接
    while(esp8266_open_tcp("api.k780.com", 80) != ESP8266_OK) {
        rt_thread_delay(200);  // 连接失败则重试
    }

    // 2. 开始传输
    while(esp8266_start_transmit() != ESP8266_OK) {
        rt_thread_delay(200);  // 启动失败则重试
    }

    // 3. 初始化JSON解析器
    jsmn_init(&parser);

    // 4. 清理缓冲区并发送HTTP请求
    esp8266_clean_buff();  // 清理接收缓冲区
    esp8266_transmit(TIMER_URL, (uint8_t *)resp, &resp_len);  // 发送请求并接收响应

    // 5. 解析JSON响应
    int tokens_len = jsmn_parse(&parser, (const char *)(resp + 1), (resp_len - 1), token, num_token);
    if(tokens_len <= 0) {  // 解析失败
        rt_kprintf("jsmn_parse failed\r\n");
        err = RT_ERROR;
        goto __EXIT;  // 跳转到退出处理
    }

    // 6. 获取根对象
    jsmn_item_t root;
    JSMN_ItemInit(&root, token, 0, tokens_len);

    // 7. 获取result对象
    jsmn_item_t result_item;
    if (JSMN_GetObjectItem((resp + 1), &root, "result", &result_item) != 0) {
        rt_kprintf("Get result object failed\r\n");
        err = RT_ERROR;
        goto __EXIT;
    }

    // 8. 获取timestamp对象
    jsmn_item_t timestamp_item;
    if (JSMN_GetObjectItem((resp + 1), &result_item, "timestamp", &timestamp_item) != 0) {
        rt_kprintf("Get timestamp object failed\r\n");
        err = RT_ERROR;
        goto __EXIT;
    }
    
    // 9. 提取时间戳字符串
    char timestamp_str[16];
    JSMN_GetValueStringBuffered((resp + 1), &timestamp_item, timestamp_str, 16);

    // 10. 将时间戳转换为整数并加上时区偏移
    uint32_t timestamp_val = atoi(timestamp_str) + TIME_ZOOM;

    // 11. 转换为本地时间
    tm = localtime(&timestamp_val);
    
    // 12. 填充输出参数
    timer->year = tm->tm_year - 100;   // 年份（从1900年开始，减去100得到2000年后的年份）
    timer->month = tm->tm_mon + 1;     // 月份（0-11，需要+1）
    timer->day = tm->tm_mday;           // 日
    timer->hour = tm->tm_hour;          // 时
    timer->min = tm->tm_min;            // 分
    timer->sec = tm->tm_sec;            // 秒

__EXIT:  // 退出处理标签

    // 13. 停止传输
    esp8266_stop_transmit();

    // 14. 关闭TCP连接
    while(esp8266_close_tcp() != ESP8266_OK) {
        rt_thread_delay(200);  // 关闭失败则重试
    }

    return err;  // 返回结果
}

/**
 * @brief   获取天气信息
 * @param   weather 输出参数，存储获取到的天气数据
 * @return  RT_EOK成功，RT_ERROR失败
 * @note    通过HTTP请求获取天气信息（城市、天气状况、温度）
 */
rt_err_t weather_get(net_weather_t *weather)
{
    rt_err_t err = RT_EOK;      // 返回值，默认为成功
    uint16_t resp_len = RESP_SIZE;  // 响应长度

    // 1. 打开TCP连接
    while(esp8266_open_tcp("api.seniverse.com", 80) != ESP8266_OK) {
        rt_thread_delay(200);  // 连接失败则重试
    }

    // 2. 开始传输
    while(esp8266_start_transmit() != ESP8266_OK) {
        rt_thread_delay(200);  // 启动失败则重试
    }

    // 3. 初始化JSON解析器
    jsmn_init(&parser);

    // 4. 清理缓冲区并发送HTTP请求
    esp8266_clean_buff();  // 清理接收缓冲区
    esp8266_transmit(WEATHER_URL, (uint8_t *)resp, &resp_len);  // 发送请求并接收响应
    
    // 5. 解析JSON响应
    int tokens_len = jsmn_parse(&parser, (const char *)(resp + 1), resp_len - 1, token, num_token);
    if(tokens_len <= 0) {  // 解析失败
        rt_kprintf("jsmn_parse failed\r\n");
        err = RT_ERROR;
        goto __EXIT;  // 跳转到退出处理
    }

    // 6. 获取根对象
    jsmn_item_t root;
    JSMN_ItemInit(&root, token, 0, tokens_len);

    // 7. 获取results数组
    jsmn_item_t results_item;
    if (JSMN_GetObjectItem((resp + 1), &root, "results", &results_item) != 0) {
        rt_kprintf("Get results object failed\r\n");
        err = RT_ERROR;
        goto __EXIT;
    }

    // 8. 获取数组大小
    int results_array_size = JSMN_GetArraySize(&results_item);
    if (results_array_size < 0) {
        rt_kprintf("Get results array size failed\r\n");
        err = RT_ERROR;
        goto __EXIT;
    }

    // 9. 遍历数组（通常只有一个元素）
    for (int i = 0; i < results_array_size; i++) {
        jsmn_item_t root_results_item;
        if(JSMN_GetArrayItem(&results_item, i, &root_results_item) != 0) {
            rt_kprintf("Get root results item failed\r\n");
            err = RT_ERROR;
            goto __EXIT;
        }

        // 10. 获取location对象
        jsmn_item_t loaction_item;
        if (JSMN_GetObjectItem((resp + 1), &root_results_item, "location", &loaction_item) != 0) {
            rt_kprintf("Get location object failed\r\n");
            err = RT_ERROR;
            goto __EXIT;
        }

        // 11. 获取城市名称
        jsmn_item_t name_item;
        if (JSMN_GetObjectItem((resp + 1), &loaction_item, "name", &name_item) != 0) {
            rt_kprintf("Get location object failed\r\n");
            err = RT_ERROR;
            goto __EXIT;
        }

        JSMN_GetValueStringBuffered((resp + 1), &name_item, weather->city, 8);  // 提取城市名

        // 12. 获取now对象（当前天气）
        jsmn_item_t now_item;
        if (JSMN_GetObjectItem((resp + 1), &root_results_item, "now", &now_item) != 0) {
            rt_kprintf("Get now object failed\r\n");
            err = RT_ERROR;
            goto __EXIT;
        }

        // 13. 获取天气状况
        jsmn_item_t text_item;
        if (JSMN_GetObjectItem((resp + 1), &now_item, "text", &text_item) != 0) {
            rt_kprintf("Get location object failed\r\n");
            err = RT_ERROR;
            goto __EXIT;
        }

        JSMN_GetValueStringBuffered((resp + 1), &text_item, weather->weather, 8);  // 提取天气描述

        // 14. 获取温度
        jsmn_item_t temperature_item;
        if (JSMN_GetObjectItem((resp + 1), &now_item, "temperature", &temperature_item) != 0) {
            rt_kprintf("Get location object failed\r\n");
            err = RT_ERROR;
            goto __EXIT;
        }

        JSMN_GetValueStringBuffered((resp + 1), &temperature_item, weather->temp, 8);  // 提取温度
    }

    // 15. 保存天气数据到静态变量
    rt_memcpy(&weather_save, weather, sizeof(net_weather_t));
    
__EXIT:  // 退出处理标签

    // 16. 停止传输
    esp8266_stop_transmit();

    // 17. 关闭TCP连接
    while(esp8266_close_tcp() != ESP8266_OK) {
        rt_thread_delay(200);  // 关闭失败则重试
    }

    return err;  // 返回结果
}

/**
 * @brief   获取保存的天气数据
 * @return  指向保存的天气数据的指针
 * @note    用于UI模块获取最近一次获取的天气信息
 */
net_weather_t *weather_save_get(void)
{
    return &weather_save;  // 返回静态变量的地址
}
