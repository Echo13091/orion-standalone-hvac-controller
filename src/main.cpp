#include <Arduino.h>

#include "config.h"
#include "globals.h"
#include "wifi_manager.h"
#include "api_server.h"
#include "provision.h"
#include "relay_control.h"
#include "safety.h"

static bool relayOk = false;
static bool httpStarted = false;
static uint32_t startedEpoch = 0;
static bool startFailedForEpoch = false;

static void updateRunMode() {
  if (!relayOk) {
    lastMode = "fault";
  } else if (setupGate() == SetupGate::Ready && wifiApRunning()) {
    lastMode = "setup_ap";
  } else {
    lastMode = "awaiting_setup";
  }
}

static void syncHotspot() {
  if (setupGate() != SetupGate::Ready) {
    startFailedForEpoch = false;
    if (wifiApRunning()) stopWifiAp();
    return;
  }

  uint32_t epoch = setupPasswordEpoch();
  if (wifiApRunning() && startedEpoch == epoch) return;
  if (startFailedForEpoch && startedEpoch == epoch) return;

  if (wifiApRunning()) stopWifiAp();
  setupWifiAp(currentSetupPassword());
  startedEpoch = epoch;
  startFailedForEpoch = !wifiApRunning();
  if (wifiApRunning() && !httpStarted) {
    setupRoutes();
    server.begin();
    httpStarted = true;
  }
}

void setup() {
  Serial.begin(115200);

  bootMillis = millis();
  lastMode = "booting";

  pinMode(STATUS_LED_PIN, OUTPUT);
  digitalWrite(STATUS_LED_PIN, LOW);

  // Force the relays off before waiting on the console.
  setupSafety();
  relayOk = setupRelays();

  unsigned long serialWait = millis();
  while (!Serial && (millis() - serialWait) < 2000) {
    delay(10);
  }

  Serial.println();
  Serial.println("Orion Standalone HVAC Controller");
  Serial.print("Firmware: ");
  Serial.println(FIRMWARE_VERSION);

  loadProvisionState();
  printSetupStatus();

  syncHotspot();
  updateRunMode();
}

void loop() {
  pollProvisionConsole();
  syncHotspot();
  revealPendingSetupPassword();
  updateRunMode();

  if (wifiApRunning()) {
    handleWifi();
    server.handleClient();
  }
  updateSafety();

  static unsigned long lastBlink = 0;
  static bool led = false;
  unsigned long interval = setupGate() == SetupGate::Ready ? 1000 : 200;

  if (millis() - lastBlink > interval) {
    lastBlink = millis();
    led = !led;
    digitalWrite(STATUS_LED_PIN, led ? HIGH : LOW);
  }
}
