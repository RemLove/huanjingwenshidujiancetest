/**
  ******************************************************************************
  * @file    dht11.c
  * @brief   DHT11 单总线温湿度传感器驱动（HAL 版，带超时保护）
  *
  * 时序依据 DHT11 数据手册：
  *   起始：主机拉低 ≥18ms → 拉高 20~40us 释放总线
  *   应答：DHT 拉低 ~80us → DHT 拉高 ~80us
  *   数据：每 bit 以 ~50us 低电平开头，随后高电平 26~28us 表示 0、~70us 表示 1，
  *         共 40 bit = 湿度整 + 湿度小 + 温度整 + 温度小 + 校验和
  *   校验：前 4 字节之和的低 8 位应等于第 5 字节
  *
  * 与网上裸 while 死等的例程相比，本驱动的每个等待环节都带超时，
  * 传感器未接/接触不良时函数会带错误码返回，绝不卡死主程序。
  ******************************************************************************
  */
#include "dht11.h"

/* ============================== DWT 微秒级延时 ==============================
 * HAL_Delay 只有 1ms 粒度，而 DHT11 时序全是几十 us 级别，必须用 us 延时。
 * 选 DWT->CYCCNT（Cortex-M 内核自带的 32 位循环计数器，72MHz 下每 tick
 * 约 13.9ns），不需要额外占用定时器外设。
 * ========================================================================== */

/* 使能 DWT 循环计数器（只需调用一次） */
static void DHT11_DwtInit(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;  /* 打开调试模块的跟踪使能位，DWT 才能工作 */
    DWT->CYCCNT   = 0U;                              /* 循环计数器清零 */
    DWT->CTRL    |= DWT_CTRL_CYCCNTENA_Msk;          /* CYCCNTENA=1，开始计数 */
}

/* 微秒延时：us 为要延时的微秒数 */
static void DHT11_DelayUs(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;                              /* 记录起点 */
    uint32_t ticks = us * (SystemCoreClock / 1000000U);        /* 换算成 CPU 周期数：72MHz 时每 us 计 72 */

    while ((DWT->CYCCNT - start) < ticks)
    {
        /* 空转等待；CYCCNT 是 uint32，回绕时无符号减法天然正确 */
    }
}

/* ============================== 引脚方向切换 ==============================
 * 单总线只有一根线：主机"说话"时要切输出，主机"听话"时要切输入释放总线。
 * 每次都完整走一遍 HAL_GPIO_Init，慢几 us 无所谓（都发生在时序间隙），但最规范。
 * ======================================================================== */

/* 配置为推挽输出：只有主机主动拉低/拉高时用 */
static void DHT11_ModeOutput(void)
{
    GPIO_InitTypeDef gpio = {0};            /* 先整体清零，避免残留字段 */

    gpio.Pin   = DHT11_GPIO_PIN;            /* 目标引脚 */
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;       /* 推挽输出：能主动输出高低电平 */
    gpio.Pull  = GPIO_PULLUP;               /* 输出模式下此字段不起作用，保持习惯写法 */
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;      /* 高速：翻转沿要陡，时序才准 */
    HAL_GPIO_Init(DHT11_GPIO_PORT, &gpio);
}

/* 配置为上拉输入：释放总线，读取传感器回传的电平 */
static void DHT11_ModeInput(void)
{
    GPIO_InitTypeDef gpio = {0};

    gpio.Pin   = DHT11_GPIO_PIN;
    gpio.Mode  = GPIO_MODE_INPUT;           /* 输入模式：MCU 不再驱动总线 */
    gpio.Pull  = GPIO_PULLUP;               /* 靠内部上拉把总线"托"回高电平 */
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(DHT11_GPIO_PORT, &gpio);
}

/* ============================ 带超时的电平等待 ============================
 * 死等 GPIO 变成 level 电平；超过 timeout_us 还没等到就放弃并返回 1。
 * 返回 0 表示成功等到，返回 1 表示超时。
 * 这是整个驱动的安全网：传感器没插上时，主程序最多损失 100us 就拿到错误码。
 * ======================================================================== */
static uint8_t DHT11_WaitForLevel(GPIO_PinState level, uint32_t timeout_us)
{
    uint32_t start = DWT->CYCCNT;                        /* 起点循环数 */
    uint32_t ticks = timeout_us * (SystemCoreClock / 1000000U);  /* 超时对应的循环数 */

    while (DHT11_DQ_READ() != level)                     /* 电平还没到位就继续等 */
    {
        if ((DWT->CYCCNT - start) >= ticks)              /* 等的时间超过预算 */
        {
            return 1U;                                   /* 超时 */
        }
    }
    return 0U;                                           /* 等到了目标电平 */
}

/* ================================ 对外接口 ================================ */

/* 初始化：使能时钟 + 启动 DWT + 把总线置成空闲态（输出高） */
void DHT11_Init(void)
{
    DHT11_GPIO_CLK_ENABLE();     /* 打开 GPIOG 时钟（CubeMX 的 MX_GPIO_Init 里已开，这里保证单独用驱动时也成立） */
    DHT11_DwtInit();             /* 启动微秒计时 */
    DHT11_ModeOutput();          /* 初始为输出态 */
    DHT11_DQ_HIGH();             /* 总线空闲电平为高，传感器才不会误动作 */
}

/* 读一次温湿度。两次调用之间至少间隔 1 秒（手册标称采样率 1Hz，建议隔 2 秒） */
DHT11_Status DHT11_ReadData(DHT11_Data_TypeDef *data)
{
    uint8_t buf[5] = {0};        /* 收到的 5 个字节：湿度整、湿度小、温度整、温度小、校验和 */
    uint8_t i;                   /* 字节下标 0~4 */
    uint8_t j;                   /* 位下标 0~7，先收 MSB */
    uint8_t sum;                 /* 校验和暂存 */

    /* ---- 1. 主机发起始信号：切输出，拉低 ≥18ms ---- */
    DHT11_ModeOutput();
    DHT11_DQ_LOW();
    HAL_Delay(20U);              /* 20ms > 18ms，留足余量（HAL_Delay 1ms 粒度够用） */

    /* ---- 2. 拉高 30us（落在手册要求的 20~40us 窗口内），随后释放总线 ---- */
    DHT11_DQ_HIGH();
    DHT11_DelayUs(30U);
    DHT11_ModeInput();           /* 切输入即"释放"，总线被上拉托回高电平 */

    /* ---- 3. 等传感器拉低应答（最长等 100us）。等不到 = 没接或坏件 ---- */
    if (DHT11_WaitForLevel(GPIO_PIN_RESET, 100U) != 0U)
    {
        return DHT11_ERR_NO_RESPONSE;
    }

    /* ---- 4. 应答的低电平约 80us，等它结束（变高） ---- */
    if (DHT11_WaitForLevel(GPIO_PIN_SET, 100U) != 0U)
    {
        return DHT11_ERR_TIMEOUT;
    }

    /* ---- 5. 应答的高电平约 80us，等它结束（变低）。此后 40 个数据位依次到来 ---- */
    if (DHT11_WaitForLevel(GPIO_PIN_RESET, 100U) != 0U)
    {
        return DHT11_ERR_TIMEOUT;
    }

    /* ---- 6. 连读 40 位：外层 5 字节，内层每字节 8 位，高位在前 ---- */
    for (i = 0U; i < 5U; i++)
    {
        for (j = 0U; j < 8U; j++)
        {
            /* 每 bit 以 ~50us 低电平开头，等它变高即"位开始" */
            if (DHT11_WaitForLevel(GPIO_PIN_SET, 100U) != 0U)
            {
                return DHT11_ERR_TIMEOUT;
            }

            /* 高电平开始后延时 40us 再采样，落在判 0/判 1 的分界点：
             *   0 位：高电平仅 26~28us，此时已回低 → 读到 0
             *   1 位：高电平约 70us，此时仍是高   → 读到 1 */
            DHT11_DelayUs(40U);
            buf[i] <<= 1U;                       /* 先左移腾出最低位（高位先收） */
            if (DHT11_DQ_READ() == GPIO_PIN_SET)
            {
                buf[i] |= 0x01U;                 /* 40us 后仍是高 → 本位是 1 */

                /* 1 的高电平还剩约 30us，等它结束再进入下一 bit，节奏才对齐 */
                if (DHT11_WaitForLevel(GPIO_PIN_RESET, 100U) != 0U)
                {
                    return DHT11_ERR_TIMEOUT;
                }
            }
            /* 0 分支不用等：高电平早已自己结束，下一轮循环头部的
             * WaitForLevel(SET) 会自然等到下一个 bit 的起始 */
        }
    }

    /* ---- 7. 校验和：前 4 字节之和的低 8 位必须等于第 5 字节 ---- */
    sum = (uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]);  /* 整数提升后强转，只留低 8 位 */
    if (sum != buf[4])
    {
        return DHT11_ERR_CHECKSUM;
    }

    /* ---- 8. 校验通过，搬运结果 ---- */
    data->humi_int = buf[0];
    data->humi_dec = buf[1];
    data->temp_int = buf[2];
    data->temp_dec = buf[3];

    return DHT11_OK;
}


