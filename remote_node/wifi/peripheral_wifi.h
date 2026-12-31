/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 */
#ifndef PERIPHERAL_WIFI_H
#define PERIPHERAL_WIFI_H

#include <stdbool.h>

bool peripheral_wifi_init(void);
bool peripheral_wifi_is_ready(void);
const char *peripheral_wifi_get_ip(void);

#endif /* PERIPHERAL_WIFI_H */
