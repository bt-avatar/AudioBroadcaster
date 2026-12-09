#ifndef __AURACAST_INIT_H
#define __AURACAST_INIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t auracast_init(void);
void auracast_set_stream_active(bool active);
bool auracast_is_ready(void);
void auracast_push_pcm_stereo16(const uint8_t *pcm, size_t bytes);

#endif

