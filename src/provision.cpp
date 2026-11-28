#include "provision.h"

#include <Arduino.h>
#include <Preferences.h>
#include <string.h>
#include <strings.h>

#if __has_include(<esp_random.h>)
#include <esp_random.h>
#else
#include <esp_system.h>
#endif

#include "config.h"
#include "password_policy.h"
#include "wifi_manager.h"

static const char* kNamespace = "orion-setup";
static const char* kPassKey = "pass";
static const char* kAckKey = "ack";

static char gPassword[kSetupPasswordMaxLen + 1];
static bool gHavePassword = false;
static bool gAcked = false;
static bool gStorageOk = false;
static bool gPrintedPending = false;
static uint32_t gEpoch = 0;

static void wipe(void* ptr, size_t len) {
  volatile uint8_t* bytes = (volatile uint8_t*)ptr;
  while (len > 0) {
    *bytes++ = 0;
    len--;
  }
}

static void rememberPassword(const char* password, bool acked) {
  wipe(gPassword, sizeof(gPassword));
  size_t n = strlen(password);
  if (n > kSetupPasswordMaxLen) n = kSetupPasswordMaxLen;
  memcpy(gPassword, password, n);
  gPassword[n] = '\0';
  gHavePassword = true;
  gAcked = acked;
  gPrintedPending = acked;
  if (gEpoch < 0xffffffffu) gEpoch++;
  else gEpoch = 1;
}

static bool savePassword(const char* password, bool acked) {
  char copy[kSetupPasswordMaxLen + 1];
  wipe(copy, sizeof(copy));
  size_t n = strlen(password);
  if (n > kSetupPasswordMaxLen) n = kSetupPasswordMaxLen;
  memcpy(copy, password, n);

  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    wipe(copy, sizeof(copy));
    Serial.println("Could not open setup storage. The hotspot stays unchanged.");
    return false;
  }

  size_t wrote = prefs.putString(kPassKey, copy);
  if (wrote == 0) {
    prefs.end();
    wipe(copy, sizeof(copy));
    Serial.println("Could not save the setup password. Try again.");
    return false;
  }

  size_t wroteAck = prefs.putBool(kAckKey, acked);
  if (wroteAck == 0) {
    prefs.remove(kPassKey);
    prefs.remove(kAckKey);
    prefs.end();
    wipe(copy, sizeof(copy));
    wipe(gPassword, sizeof(gPassword));
    gHavePassword = false;
    gAcked = false;
    gPrintedPending = false;
    Serial.println("Could not save the setup password. Set it again.");
    return false;
  }

  prefs.end();
  rememberPassword(copy, acked);
  wipe(copy, sizeof(copy));
  gStorageOk = true;
  return true;
}

void loadProvisionState() {
  wipe(gPassword, sizeof(gPassword));
  gHavePassword = false;
  gAcked = false;
  gStorageOk = false;
  gPrintedPending = false;
  gEpoch = 0;

  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return;
  gStorageOk = true;

  char stored[kSetupPasswordMaxLen + 1];
  wipe(stored, sizeof(stored));
  size_t n = prefs.getString(kPassKey, stored, sizeof(stored));
  bool acked = prefs.getBool(kAckKey, false);
  stored[kSetupPasswordMaxLen] = '\0';

  if (n == 0 || stored[0] == '\0') {
    prefs.end();
    wipe(stored, sizeof(stored));
    return;
  }

  PasswordReject reason = checkSetupPassword(stored, AP_SSID, DEVICE_NAME);
  if (reason != PasswordReject::Ok) {
    prefs.remove(kPassKey);
    prefs.remove(kAckKey);
    prefs.end();
    wipe(stored, sizeof(stored));
    Serial.println("Stored setup password no longer meets the rules. Set a new one.");
    return;
  }

  prefs.end();
  size_t length = strlen(stored);
  memcpy(gPassword, stored, length);
  gPassword[length] = '\0';
  gHavePassword = true;
  gAcked = acked;
  gEpoch = 1;
  gPrintedPending = acked;
  wipe(stored, sizeof(stored));
}

SetupGate setupGate() {
  if (!gHavePassword) return SetupGate::NeedsPassword;
  if (!gAcked) return SetupGate::NeedsAck;
  return SetupGate::Ready;
}

uint32_t setupPasswordEpoch() {
  return gEpoch;
}

const char* currentSetupPassword() {
  if (!gHavePassword) return "";
  return gPassword;
}

static void printHelp() {
  Serial.println("Commands:");
  Serial.println("  SET <password>  Set this unit's setup password");
  Serial.println("  GENERATE        Create a random password and print it");
  Serial.println("  ACK             Confirm a generated password was recorded");
  Serial.println("  SHOW            Print a generated password again, before ACK");
  Serial.println("  STATUS          Show whether setup is complete");
  Serial.println("  HELP            Show this help");
  Serial.println("A password is 12 to 63 printable characters, with no spaces.");
  Serial.println("Use at least three of uppercase, lowercase, digits, and symbols.");
  Serial.println("Common passwords and the retired shared setup password are rejected.");
}

static void printPendingPassword() {
  Serial.println();
  Serial.println("=== Setup password: record it, then send ACK ===");
  Serial.print("SSID: ");
  Serial.println(AP_SSID);
  Serial.print("Password: ");
  Serial.println(gPassword);
  Serial.print("URL: http://");
  Serial.println(AP_IP);
  Serial.println("Write the password on the unit label.");
  Serial.println("The hotspot and admin UI stay off until you send ACK.");
  Serial.println("After ACK, the controller does not print this password again.");
  Serial.println("Send SHOW before ACK to print it again.");
  Serial.flush();
  gPrintedPending = true;
}

void printSetupStatus() {
  if (!gStorageOk) {
    Serial.println("Setup storage is unavailable. The hotspot and admin UI stay off.");
    return;
  }
  if (!gHavePassword) {
    Serial.println("First-time setup: this unit has no setup password.");
    Serial.println("The hotspot and admin UI stay off until a password is set here.");
    printHelp();
    return;
  }
  if (!gAcked) {
    Serial.println("A setup password is stored and is still waiting for ACK.");
    printPendingPassword();
    return;
  }
  Serial.println("Setup password is provisioned on this unit and will not be shown.");
  Serial.println("Send HELP for serial commands.");
}

void revealPendingSetupPassword() {
  if (!gHavePassword || gAcked || gPrintedPending) return;
  printPendingPassword();
}

static void printStatus() {
  Serial.print("Storage: ");
  Serial.println(gStorageOk ? "ok" : "unavailable");
  Serial.print("Setup: ");
  if (!gHavePassword) Serial.println("needs a password");
  else if (!gAcked) Serial.println("waiting for ACK");
  else Serial.println("ready");
  Serial.print("Hotspot: ");
  if (setupGate() == SetupGate::Ready && !wifiApRunning()) Serial.println("starting");
  else Serial.println(wifiApRunning() ? "up" : "down");
}

static void handleSet(const char* password) {
  PasswordReject reason = checkSetupPassword(password, AP_SSID, DEVICE_NAME);
  if (reason != PasswordReject::Ok) {
    Serial.print("Password rejected: ");
    Serial.println(passwordRejectMessage(reason));
    Serial.println("The hotspot was not changed.");
    return;
  }
  if (!savePassword(password, true)) return;
  Serial.println("Password accepted. Starting the setup hotspot.");
  Serial.println("The password will not be shown again.");
}

static uint8_t deviceRandomByte() {
  return (uint8_t)esp_random();
}

static void handleGenerate() {
  char generated[kSetupPasswordMaxLen + 1];
  bool ok = false;
  for (int attempt = 0; attempt < 32; attempt++) {
    wipe(generated, sizeof(generated));
    if (generateSetupPassword(generated, sizeof(generated), AP_SSID, DEVICE_NAME, deviceRandomByte)) {
      ok = true;
      break;
    }
  }
  if (!ok) {
    wipe(generated, sizeof(generated));
    Serial.println("Could not generate a password. Send GENERATE again.");
    return;
  }
  if (!savePassword(generated, false)) {
    wipe(generated, sizeof(generated));
    return;
  }
  wipe(generated, sizeof(generated));
  // Printed after the hotspot is taken down, so the password stays on screen.
  gPrintedPending = false;
}

static void handleAck() {
  if (!gHavePassword) {
    Serial.println("Set a password with SET or GENERATE before ACK.");
    return;
  }
  if (gAcked) {
    Serial.println("The setup password is already recorded. It will not be shown.");
    return;
  }
  if (!savePassword(gPassword, true)) return;
  Serial.println("Acknowledgement recorded. The setup password will not be shown again.");
  Serial.println("Starting the setup hotspot.");
}

static void handleShow() {
  if (!gHavePassword) {
    Serial.println("No setup password yet. Send SET or GENERATE.");
    return;
  }
  if (gAcked) {
    Serial.println("The setup password will not be shown.");
    return;
  }
  printPendingPassword();
}

static void trimInPlace(char* text) {
  size_t length = strlen(text);
  while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == '\t')) {
    text[--length] = '\0';
  }
  size_t start = 0;
  while (text[start] == ' ' || text[start] == '\t') start++;
  if (start > 0) memmove(text, text + start, strlen(text + start) + 1);
}

static void handleLine(char* line) {
  trimInPlace(line);
  if (line[0] == '\0') return;
  if (strcasecmp(line, "HELP") == 0) {
    printHelp();
    return;
  }
  if (strcasecmp(line, "STATUS") == 0) {
    printStatus();
    return;
  }
  if (strcasecmp(line, "ACK") == 0) {
    handleAck();
    return;
  }
  if (strcasecmp(line, "SHOW") == 0) {
    handleShow();
    return;
  }
  if (strcasecmp(line, "GENERATE") == 0) {
    handleGenerate();
    return;
  }
  if (strncasecmp(line, "SET", 3) == 0) {
    if (line[3] == '\0') {
      Serial.println("Usage: SET <password>");
      return;
    }
    if (line[3] != ' ' && line[3] != '\t') {
      Serial.println("Unknown command. Send HELP.");
      return;
    }
    const char* password = line + 4;
    while (*password == ' ' || *password == '\t') password++;
    if (*password == '\0') {
      Serial.println("Usage: SET <password>");
      return;
    }
    handleSet(password);
    return;
  }
  Serial.println("Unknown command. Send HELP.");
}

void pollProvisionConsole() {
  static char line[96];
  static size_t length = 0;
  static bool overflow = false;

  while (Serial.available() > 0) {
    int raw = Serial.read();
    if (raw < 0) break;
    char c = (char)raw;
    if (c == '\r') continue;
    if (c == '\n') {
      if (overflow) {
        Serial.println("Command too long. Send HELP.");
      } else {
        line[length] = '\0';
        handleLine(line);
      }
      wipe(line, sizeof(line));
      length = 0;
      overflow = false;
      continue;
    }
    if (c == '\b' || c == 0x7f) {
      if (!overflow && length > 0) {
        length--;
        line[length] = '\0';
      }
      continue;
    }
    if (overflow || length + 1 >= sizeof(line)) {
      overflow = true;
      wipe(line, sizeof(line));
      length = 0;
      continue;
    }
    line[length++] = c;
  }
}
