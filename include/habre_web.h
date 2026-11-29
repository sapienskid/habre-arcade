#pragma once

#include <Arduino.h>

void habreWebInit();
void habreWebBroadcastFrame(const uint8_t* buffer1024);
bool habreWebHasClients();
