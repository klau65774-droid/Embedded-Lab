#ifndef SIM_REG_H
#define SIM_REG_H
#include <stdint.h>
typedef struct { volatile uint32_t KR, PR, RLR, SR; } Registers;
extern Registers registers;
#define IWDG (&registers)
#endif
