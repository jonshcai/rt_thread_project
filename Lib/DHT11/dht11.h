#ifndef __DHT11_H__
#define __DHT11_H__

#include "stm32f1xx_hal.h"
#include "rtthread.h"

#define DHT11_GPIO_CLK()          __HAL_RCC_GPIOA_CLK_ENABLE()
#define DHT11_GPIO_PORT           GPIOA
#define DHT11_GPIO_PIN            GPIO_PIN_8

#define DHT11_GPIO_READ_PIN()     HAL_GPIO_ReadPin(DHT11_GPIO_PORT, DHT11_GPIO_PIN)
#define DHT11_GPIO_WRITE_HIGH()   HAL_GPIO_WritePin(DHT11_GPIO_PORT, DHT11_GPIO_PIN, GPIO_PIN_SET)
#define DHT11_GPIO_WRITE_LOW()    HAL_GPIO_WritePin(DHT11_GPIO_PORT, DHT11_GPIO_PIN, GPIO_PIN_RESET)

typedef struct
{
    rt_uint8_t humi_int;
    rt_uint8_t humi_deci;
    rt_uint8_t temp_int;
    rt_uint8_t temp_deci;
    rt_uint8_t check_sum;     
}dht11_data_t;                           

dht11_data_t *dht11_read_data(void);

#endif
