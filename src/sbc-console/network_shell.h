#pragma once
#include <Arduino.h>

bool openNetworkShell(bool wired = false);
bool networkShellOpen();
void closeNetworkShell();
Stream &networkShell();
