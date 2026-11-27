#ifndef __DHT11_H
#define __DHT11_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"   /* 借道拿到 stm32f1xx_hal.h 全家桶与 SystemCoreClock */

/* ============================ 引脚配置（换引脚只改这里） ============================
 * 数据线接 PG11（与 CubeMX 工程一致）。
 * 注意：DHT11 数据线必须被上拉到 VCC。
 * PG11 是 5V 容忍(FT)引脚，下面代码用了内部上拉(GPIO_PULLUP)；
 * 如果传感器是裸件或走线较长，建议再并一个 4.7k~10k 外部上拉，更稳。
 * ================================================================================ */
#define DHT11_GPIO_CLK_ENABLE()   __HAL_RCC_GPIOG_CLK_ENABLE()   /* GPIOG 时钟使能 */
#define DHT11_GPIO_PORT           GPIOG                          /* 数据线所在端口 */
#define DHT11_GPIO_PIN            GPIO_PIN_11                    /* 数据线所在引脚 */

/* 总线读写快捷宏：以后改引脚，这三个宏不用动（它们引用上面的宏） */
#define DHT11_DQ_LOW()    HAL_GPIO_WritePin(DHT11_GPIO_PORT, DHT11_GPIO_PIN, GPIO_PIN_RESET) /* 拉低数据线 */
#define DHT11_DQ_HIGH()   HAL_GPIO_WritePin(DHT11_GPIO_PORT, DHT11_GPIO_PIN, GPIO_PIN_SET)   /* 拉高数据线 */
#define DHT11_DQ_READ()   HAL_GPIO_ReadPin(DHT11_GPIO_PORT, DHT11_GPIO_PIN)                  /* 读数据线电平 */

/* 读一次数据的返回状态 */
typedef enum
{
    DHT11_OK             = 0,   /* 读取成功，数据有效 */
    DHT11_ERR_NO_RESPONSE,      /* 主机发完起始信号，传感器没拉低应答（没接/坏件/间隔太短） */
    DHT11_ERR_TIMEOUT,          /* 读数据过程中某个电平等待超时（波形残缺） */
    DHT11_ERR_CHECKSUM          /* 40 位收完了，但校验和对不上（干扰/接触不良） */
} DHT11_Status;

/* 一次读取的温湿度结果 */
typedef struct
{
    uint8_t humi_int;   /* 湿度整数部分，单位 %RH（DHT11 量程 20~90%RH） */
    uint8_t humi_dec;   /* 湿度小数部分（DHT11 固件一般恒为 0） */
    uint8_t temp_int;   /* 温度整数部分，单位 ℃（DHT11 量程 0~50℃，无负温） */
    uint8_t temp_dec;   /* 温度小数部分（DHT11 固件一般恒为 0） */
} DHT11_Data_TypeDef;

/* 函数原型 ------------------------------------------------------------------ */
void         DHT11_Init(void);
DHT11_Status DHT11_ReadData(DHT11_Data_TypeDef *data);

#ifdef __cplusplus
}
#endif

#endif /* __DHT11_H */



