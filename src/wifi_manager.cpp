#include <Arduino.h>
#include <WiFi.h>
#include <string.h>

#include "config.h"
#include "globals.h"

static bool apRunning = false;

bool wifiApRunning() {
  return apRunning;
}

void setupWifiAp(const char* password) {
  // ESP32 starts an open network when the passphrase is missing or shorter than 8.
  size_t length = password == nullptr ? 0 : strlen(password);
  if (length < 8 || length > 63) {
    Serial.println("Refusing to start the hotspot without a valid password.");
    apRunning = false;
    return;
  }

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(AP_IP, AP_GATEWAY, AP_SUBNET);

  bool ok = WiFi.softAP(AP_SSID, password);
  apRunning = ok;
  if (ok) dnsServer.start(DNS_PORT, "*", AP_IP);

  Serial.println();
  Serial.println("=== Wi-Fi AP ===");
  Serial.print("AP start: ");
  Serial.println(ok ? "OK" : "FAILED");
  Serial.print("SSID: ");
  Serial.println(AP_SSID);
  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());
  Serial.println("The setup password is stored on this unit and is not shown here.");
  if (!ok) Serial.println("Hotspot failed to start. It stays off until the next setup change.");
}

void stopWifiAp() {
  if (!apRunning) return;
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  apRunning = false;
  Serial.println("Setup hotspot is off.");
}

void handleWifi() {
  dnsServer.processNextRequest();
}
