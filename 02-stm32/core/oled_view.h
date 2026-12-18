#pragma once
#include "scheduler.h"

typedef struct { char line[8][22]; } Screen;
void oled_render(const Terminal *t, Screen *screen);
