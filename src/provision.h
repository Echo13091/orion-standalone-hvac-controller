#pragma once

#include <stdint.h>

enum class SetupGate {
  NeedsPassword,
  NeedsAck,
  Ready,
};

void loadProvisionState();
void printSetupStatus();
void pollProvisionConsole();
void revealPendingSetupPassword();

SetupGate setupGate();
uint32_t setupPasswordEpoch();

// Hotspot passphrase for this unit. Do not print it or put it in an API response.
const char* currentSetupPassword();
