#ifndef __RICEBOARD_NET_H__
#define __RICEBOARD_NET_H__

#include <rtthread.h>
#include <stdint.h>

#define WIFI_SSID           "RiceChen"
#define WIFI_PWD            "12345678..."

typedef struct {
	uint16_t year;
	uint8_t month;
	uint8_t day;
	uint8_t hour;
	uint8_t min;
	uint8_t sec;
} net_timer_t;

typedef struct {
	char city[8];
	char weather[8];
	char temp[8];
} net_weather_t;

rt_err_t riceboard_net_init(void);
rt_err_t time_get(net_timer_t *timer);
rt_err_t weather_get(net_weather_t *weather);
net_weather_t *weather_save_get(void);

#endif
