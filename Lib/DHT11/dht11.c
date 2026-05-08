#include "dht11.h"
#include "rtthread.h"

static dht11_data_t dht11_data;							// ??

static void dht11_set_input(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    DHT11_GPIO_CLK();

    GPIO_InitStruct.Pin = DHT11_GPIO_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStruct);
}

static void dht11_set_output(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    DHT11_GPIO_CLK();

    GPIO_InitStruct.Pin = DHT11_GPIO_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStruct);
}

static void dht11_us_delay(rt_uint32_t us)
{
    rt_uint32_t delta;

    us = us * (SysTick->LOAD / (1000000 / RT_TICK_PER_SECOND));
    delta = SysTick->VAL;

    while (delta - SysTick->VAL < us) continue;
}

static void dht11_reset(void)
{
    dht11_set_output();
    DHT11_GPIO_WRITE_LOW();
    rt_thread_mdelay(20);
    DHT11_GPIO_WRITE_HIGH();
    dht11_us_delay(30);
}

static rt_err_t dht11_check(void)
{
    uint8_t retry = 0;
    dht11_set_input();

    while(DHT11_GPIO_READ_PIN() && retry < 100)
    {
        retry++;
        dht11_us_delay(1);
    }
    if(retry >= 100)
    {
        return RT_ERROR;
    }

    retry = 0;
    while(!DHT11_GPIO_READ_PIN() && retry < 100)
    {
        retry++;
        dht11_us_delay(1);
    }
    if(retry >= 100)
    {
        return RT_ERROR;
    }
    return RT_EOK;
}

static uint8_t dht11_read_bit(void)
{
    uint8_t retry = 0;
    while (DHT11_GPIO_READ_PIN() && retry < 100)
    {
        retry++;
        dht11_us_delay(1);
    }

    retry = 0;
    while (!DHT11_GPIO_READ_PIN() && retry < 100)
    {
        retry++;
        dht11_us_delay(1);
    }

    dht11_us_delay(40);
    if(DHT11_GPIO_READ_PIN())
        return 1;
    return 0;
}

static uint8_t dht11_read_byte(void)
{
    uint8_t i, dat = 0;

    for (i = 1; i <= 8; i++)
    {
        dat <<= 1;
        dat |= dht11_read_bit();
    }

    return dat;
}

dht11_data_t *dht11_read_data(void)
{
    static dht11_data_t now_data;
    dht11_reset();

    if(dht11_check() == RT_EOK)
    {
        now_data.humi_int	= dht11_read_byte();
        now_data.humi_deci	= dht11_read_byte();
        now_data.temp_int	= dht11_read_byte();
        now_data.temp_deci	= dht11_read_byte();
        now_data.check_sum	= dht11_read_byte();

        if(dht11_data.check_sum == (dht11_data.humi_int + dht11_data.humi_deci + dht11_data.temp_int+ dht11_data.temp_deci))
        {
            if(now_data.humi_int < 5 || now_data.humi_int > 100
              || now_data.temp_int < 5 || now_data.temp_int > 100)
            {
                return &dht11_data;
            }
            return &now_data;
        }
    }

    return RT_NULL;	
}
