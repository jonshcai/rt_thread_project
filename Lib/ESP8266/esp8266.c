#include "esp8266.h"
#include "string.h"
#include "usart.h"
#include "rtthread.h"


// 定义ESP8266串口接收缓冲区的最大长度，2048字节
#define ESP8266_RX_LEN_MAX			2048

// 静态变量：初始化标志，RT_FALSE=0，RT_TRUE=1，表示是否已完成串口接收中断的启动
static rt_bool_t init_ok = RT_FALSE;
// 静态变量：存储串口接收到的单个字节数据，用于中断回调中暂存
static uint8_t esp8266_rx_ch = 0;
// 静态变量：接收缓冲区数组，用于存储从ESP8266收到的完整响应数据
static uint8_t esp8266_rx_buff[ESP8266_RX_LEN_MAX] = {0};
// 静态变量：当前接收缓冲区中有效数据的长度（字节数）
static uint16_t esp8266_rx_len = 0;

// 期望的响应字符串指针，指向常量字符串"OK"
char *resp = "OK";

/**
 * @brief UART接收完成回调函数（HAL库中断处理）
 * 当USART3每收到1个字节时，硬件自动调用此函数
 * @param huart 指向UART_HandleTypeDef结构体的指针，包含串口句柄信息
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    // 判断中断来源是否是USART3（ESP8266连接的串口）
    if (huart->Instance == USART3) {
        // 将接收到的字节存入缓冲区，并更新长度计数器（先存后加）
        esp8266_rx_buff[esp8266_rx_len++] = esp8266_rx_ch;
        // 重新启动下一次中断接收，继续等待下一个字节（循环接收模式）
        HAL_UART_Receive_IT(&huart3, (uint8_t *)&esp8266_rx_ch, 1);
    }
}

/**
 * @brief 清空接收缓冲区
 * 将缓冲区全部清零，并重置有效数据长度为0
 */
void esp8266_clean_buff(void)
{
    memset(esp8266_rx_buff, 0, ESP8266_RX_LEN_MAX);  // 填充0
    esp8266_rx_len = 0;                               // 长度归零
}

/**
 * @brief 在接收缓冲区中查找指定的响应字符串
 * @param resp 要查找的字符串（如"OK"、"CONNECT"等）
 * @return 返回找到的子串指针，若未找到则返回NULL
 */
static char *esp8266_ack_check(char *resp)
{
    char *ack = NULL;
    // 标准C库函数，在rx_buff中查找resp子串
    ack = strstr((const char *)esp8266_rx_buff, (const char *)resp);
    return ack;
}

/**
 * @brief 向ESP8266发送AT命令，并等待指定响应
 * @param cmd 要发送的命令字符串（需包含\r\n）
 * @param resp 期望收到的响应字符串，若为NULL则不等待响应
 * @param wait_time 等待时间，单位是系统tick（每tick约10ms？实际取决于rt_thread_delay的参数）
 *                   循环次数，每次等待2 tick
 * @return ESP8266_OK(0) 成功，ESP8266_ERROR(-1) 失败
 */
int esp8266_send_command(char *cmd, char *resp, int wait_time)
{
    ESP8266_ERR ret = ESP8266_OK;
    // 发送命令字符串，超时时间100ms
    HAL_UART_Transmit(&huart3, (const uint8_t *)cmd, (uint16_t)strlen(cmd), 100);
    
    // 如果期望有响应且等待时间大于0，则进入检查循环
    if(resp && wait_time) {
        while(--wait_time) {              // 递减直到0
            rt_thread_delay(2);           // 延时2个系统tick，让出CPU给中断接收数据
            if(esp8266_ack_check(resp)) { // 检查缓冲区是否包含期望响应
                break;                    // 找到响应，跳出循环
            }
        }
        if(wait_time == 0) {              // 循环结束还未找到响应
            ret = ESP8266_ERROR;          // 超时错误
        }
    }
    // 无论成功或失败，都清空缓冲区，为下一条命令做准备
    esp8266_clean_buff();
    return ret;
}

/**
 * @brief 设置ESP8266工作模式（WiFi模式）
 * @param mode 模式枚举：STA模式(1)，AP模式(2)，STA+AP模式(3)
 * @return 命令执行结果
 */
int esp8266_set_mode(ESP8266_MODE mode)
{
    switch(mode)
    {
        case ESP8266_STA_MODE:      // 终端模式（连接外部路由器）
            return esp8266_send_command("AT+CWMODE=1\r\n", "OK", 10);
        case ESP8266_AP_MODE:       // 热点模式（其他设备连接它）
            return esp8266_send_command("AT+CWMODE=2\r\n", "OK", 10);
        case ESP8266_STA_AP_MODE:   // 混合模式（同时作为终端和热点）
            return esp8266_send_command("AT+CWMODE=3\r\n", "OK", 10);
        default:
            return ESP8266_ERROR;
    }
}

/**
 * @brief 设置连接模式（单连接/多连接）
 * @param mode 单连接(0)或多连接(1)
 * @return 命令执行结果
 */
int esp8266_set_connect_mode(ESP8266_CONNECTION_MODE mode)
{
    switch(mode)
    {
        case ESP8266_SINGLE_MODE:   // 单连接模式，只能建立一个TCP/UDP连接
            return esp8266_send_command("AT+CIPMUX=0\r\n", "OK", 10);
        case ESP8266_MULTI_MODE:    // 多连接模式，最多4个连接
            return esp8266_send_command("AT+CIPMUX=1\r\n", "OK", 10);
        default:
            return ESP8266_ERROR;
    }
}

/**
 * @brief 连接WiFi热点（AP）
 * @param ssid WiFi名称
 * @param pwd WiFi密码
 * @return 命令执行结果，响应等待"WIFI GOT IP"代表成功获取IP
 */
int esp8266_join_ap(char *ssid, char *pwd)
{
    char cmd[32];
    // 格式化AT命令字符串，例如：AT+CWJAP="TP-LINK","12345678"\r\n
    rt_sprintf(cmd, "AT+CWJAP=\"%s\",\"%s\"\r\n", ssid, pwd);
    // 等待3000次循环（时间较长，因为连接WiFi需要几秒）
    return esp8266_send_command(cmd, "WIFI GOT IP", 3000);
}

/**
 * @brief 建立TCP连接
 * @param ip 目标服务器IP地址（字符串格式）
 * @param port 目标端口号
 * @return 命令执行结果，等待"CONNECT"响应
 */
int esp8266_open_tcp(char *ip, int port)
{
    char cmd[128];
    // 例如：AT+CIPSTART="TCP","192.168.1.100",8080\r\n
    rt_sprintf(cmd, "AT+CIPSTART=\"TCP\",\"%s\",%d\r\n", ip, port);
    return esp8266_send_command(cmd, "CONNECT", 1000);
}

/**
 * @brief 关闭TCP连接
 * @return 命令执行结果
 */
int esp8266_close_tcp(void)
{
    return esp8266_send_command("AT+CIPCLOSE\r\n", "OK", 10);
}

/**
 * @brief 启动透传模式（透明传输）
 * 先设置CIPMODE=1（透传模式），然后发送CIPSEND进入数据传输状态
 * @return 命令执行结果
 */
int esp8266_start_transmit(void)
{
    esp8266_send_command("AT+CIPMODE=1\r\n", "OK", 100);
    return esp8266_send_command("AT+CIPSEND\r\n", "OK", 100);
}

/**
 * @brief 在透传模式下发送数据并接收响应
 * @param url 要发送的数据（可以是HTTP请求等）
 * @param resp 用于存储接收响应的缓冲区
 * @param len 输入：缓冲区最大长度；输出：实际接收到的数据长度
 */
void esp8266_transmit(const char *url, uint8_t *resp, uint16_t *len)
{
    // 发送数据（透传模式发什么就传什么）
    HAL_UART_Transmit(&huart3, (const uint8_t *)url, (uint16_t)strlen(url), 100);
    rt_thread_delay(500);  // 等待ESP8266发送数据到网络并接收服务器响应
    
    // 限制拷贝长度不超过用户缓冲区大小
    if(esp8266_rx_len < *len)
    {
        *len = esp8266_rx_len;   // 实际长度取两者较小值
    }
    memcpy(resp, esp8266_rx_buff, *len);  // 拷贝响应数据到用户缓冲区
}

/**
 * @brief 退出透传模式
 * 发送"+++"（三个加号），ESP8266会从透传模式退回到AT命令模式
 * 需要前后延时以确保正确退出
 */
void esp8266_stop_transmit(void)
{
    rt_thread_delay(50);                        // 保证上一个数据发送完成
    HAL_UART_Transmit(&huart3, "+++", 3, 100); // 发送退出透传的特殊序列
    rt_thread_delay(50);                        // 等待模块响应
}

/**
 * @brief ESP8266模块初始化函数
 * 依次执行：退出透传 -> 启动串口中断接收 -> 复位模块 -> 测试AT -> 设置STA模式 -> 设置单连接
 * @return 0-成功
 */
int esp8266_init(void)
{
    esp8266_stop_transmit();        // 确保模块处于AT命令模式而非透传模式
    
    if(init_ok == RT_FALSE){        // 如果尚未启动中断接收
        // 启动UART中断接收：每次接收1字节，存放到esp8266_rx_ch，完成后触发回调
        HAL_UART_Receive_IT(&huart3, (uint8_t *)&esp8266_rx_ch, 1);
        init_ok = RT_TRUE;           // 标记中断已启动
    }
    esp8266_clean_buff();           // 清空缓冲区，消除旧数据干扰
    
    // 发送复位命令，直到收到"OK"（最多重试，每次等待50循环）
    while(esp8266_send_command("AT+RST\r\n", "OK", 50) != ESP8266_OK) {
        rt_thread_delay(200);        // 失败后延时200 tick再重试
    }
    rt_kprintf("AT rst cmd send ok\r\n");
    
    // 发送AT测试命令，验证AT指令系统是否正常
    while(esp8266_send_command("AT\r\n", "OK", 20) != ESP8266_OK) {
        rt_thread_delay(200);
    }
    rt_kprintf("AT cmd send ok\r\n");
    
    // 设置为STA模式（连接外部WiFi）
    while(esp8266_set_mode(ESP8266_STA_MODE) != ESP8266_OK) {
        rt_thread_delay(200);
    }
    rt_kprintf("Set sta mode ok\r\n");
    
    // 设置为单连接模式（简化后续TCP操作）
    while(esp8266_set_connect_mode(ESP8266_SINGLE_MODE) != ESP8266_OK) {
        rt_thread_delay(200);
    }
    rt_kprintf("Set connect mode ok\r\n");
    
    return 0;
}

// 在RT-Thread的MSH命令行中导出esp8266_init函数，可通过命令行输入"esp8266_init"执行
MSH_CMD_EXPORT(esp8266_init, esp8266 init);