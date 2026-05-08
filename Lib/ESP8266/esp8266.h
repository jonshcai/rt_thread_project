#ifndef __ESP8266_H__
#define __ESP8266_H__

#include "stm32f1xx_hal.h"
#include "rtthread.h"

typedef enum
{
    ESP8266_OK,
    ESP8266_TIMEOUT,
    ESP8266_ERROR,
} ESP8266_ERR;

typedef enum
{
    ESP8266_STA_MODE,
    ESP8266_AP_MODE,
    ESP8266_STA_AP_MODE,
} ESP8266_MODE;

typedef enum
{
    ESP8266_SINGLE_MODE,
    ESP8266_MULTI_MODE,
} ESP8266_CONNECTION_MODE;

int esp8266_init(void);
void esp8266_clean_buff(void);
int esp8266_join_ap(char *ssid, char *pwd);
int esp8266_open_tcp(char *ip, int port);
int esp8266_close_tcp(void);
int esp8266_start_transmit(void);
void esp8266_transmit(const char *url, uint8_t *resp, uint16_t *len);
void esp8266_stop_transmit(void);

#endif
