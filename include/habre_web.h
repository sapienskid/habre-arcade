#pragma once

#include <Arduino.h>

void habreWebInit();
void habreWebSetEnabled(bool enabled);
void habreWebBroadcastFrame(const uint8_t* buffer1024);
bool habreWebHasClients();
