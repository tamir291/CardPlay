#pragma once
#include <Arduino.h>

bool openNetworkShell();
bool networkShellOpen();
void closeNetworkShell();
Stream &networkShell();
