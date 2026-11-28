#pragma once

#include <stddef.h>
#include <stdint.h>

// Setup passwords are WPA2 passphrases: 8 to 63 characters.
// This firmware requires a stricter minimum.
static constexpr size_t kSetupPasswordMinLen = 12;
static constexpr size_t kSetupPasswordMaxLen = 63;
static constexpr size_t kGeneratedPasswordLen = 20;

enum class PasswordReject {
  Ok = 0,
  TooShort,
  TooLong,
  NotPrintable,
  TooSimple,
  RepeatedCharacter,
  TooCommon,
  MatchesDevice,
  RetiredDefault,
};

PasswordReject checkSetupPassword(const char* password, const char* ssid, const char* deviceName);
const char* passwordRejectMessage(PasswordReject reason);

// Alphabet used by generated setup passwords. Label-friendly: no 0, O, o, 1, I, or l.
const char* generatedPasswordAlphabet();

// out must hold at least kGeneratedPasswordLen + 1 bytes.
// Returns false when the draw fails the password rules. Caller retries.
bool generateSetupPassword(char* out, size_t cap, const char* ssid, const char* deviceName,
                           uint8_t (*nextByte)());

void sha256Bytes(const uint8_t* data, size_t len, uint8_t out[32]);

// True when any run of windowLen alphanumeric characters hashes to `hash`.
// Letters are compared in lowercase. Other characters are ignored.
bool containsNormalizedWindowHash(const char* password, const uint8_t hash[32], size_t windowLen);
