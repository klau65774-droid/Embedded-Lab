#pragma once
#include "scheduler.h"

#define FRAME_SIZE 224
const char *command(Terminal *t, const char *line);
void telemetry(const Terminal *t, char out[FRAME_SIZE]);
