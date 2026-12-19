#include "app.h"
#include "stm32f407xx.h"

enum { PRESCALER = 5, RELOAD = 1023 };

uint32_t iwdg_ms(uint32_t hz)
{
    return hz ? (1000u * (4u << PRESCALER) * (RELOAD + 1u)) / hz : 0;
}

bool iwdg_start(void)
{
    IWDG->KR = 0xCCCCu;
    IWDG->KR = 0x5555u;
    IWDG->PR = PRESCALER;
    IWDG->RLR = RELOAD;
    for (unsigned i = 0; i < 1000000u; ++i) {
        if ((IWDG->SR & 3u) == 0) {
            IWDG->KR = 0xAAAAu; /* initial load after PVU/RVU */
            return true;
        }
    }
    return false;
}

void iwdg_feed(void)
{
    IWDG->KR = 0xAAAAu;
}
