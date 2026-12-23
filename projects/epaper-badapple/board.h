#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
bool board_init(void);
bool rails_on(void);
bool rails_off(void);
bool board_keys(unsigned *mask);
const char *board_fault(void);
unsigned board_status(void);
const uint8_t *card_movie(size_t *length);
