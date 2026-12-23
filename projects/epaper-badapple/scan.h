#pragma once
#include "codec.h"
void scan_init(void);
bool panel_off(void);
typedef enum { CLEAR_BLACK, CLEAR_WHITE } ClearTarget;
bool panel_clear(ClearTarget target);
unsigned boot_black_scans(void);
bool scan_video(Motion *s);
const char *scan_fault(void);
