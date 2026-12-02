// =============================================================================
//  Logs no Monitor Serial (115200 baud), no formato "[ms] mensagem".
//  Uso igual ao printf: LOG("Conectou em %s", ip);
//  Desligue com config::LOGS_ATIVOS = false.
// =============================================================================
#pragma once

#include <Arduino.h>
#include "Config.h"

#define LOG(formato, ...)                                                    \
  do {                                                                       \
    if (config::LOGS_ATIVOS)                                                 \
      Serial.printf("[%lu] " formato "\n", (unsigned long)millis(), ##__VA_ARGS__); \
  } while (0)
