#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

// Host check for the setup password policy.
// g++ -std=c++17 -Wall -Wextra -Werror -Isrc -o /tmp/check_password_policy tools/check_password_policy.cpp src/password_policy.cpp
// /tmp/check_password_policy .
// When RETIRED_SETUP_CHECK is set, that value must be rejected and absent from the work tree.
// The scan skips .git.

#include "password_policy.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char* kSsid = "Orion-HVAC-Setup";
static const char* kDevice = "orion-standalone-hvac";

static int gFailures = 0;

static void expect(bool cond, const char* message) {
  if (!cond) {
    fprintf(stderr, "FAIL: %s\n", message);
    gFailures++;
  }
}

static bool hexEqual(const uint8_t digest[32], const char* hex) {
  if (strlen(hex) != 64) return false;
  for (int i = 0; i < 32; i++) {
    unsigned int byte = 0;
    if (sscanf(hex + (i * 2), "%2x", &byte) != 1) return false;
    if (digest[i] != (uint8_t)byte) return false;
  }
  return true;
}

static void checkSha256() {
  uint8_t digest[32];
  sha256Bytes(nullptr, 0, digest);
  expect(hexEqual(digest, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"),
         "sha256 empty");

  const uint8_t abc[] = {'a', 'b', 'c'};
  sha256Bytes(abc, 3, digest);
  expect(hexEqual(digest, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"),
         "sha256 abc");

  const char* longVector = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  sha256Bytes((const uint8_t*)longVector, 56, digest);
  expect(hexEqual(digest, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"),
         "sha256 56-byte vector");

  uint8_t block[100];
  memset(block, 'a', sizeof(block));
  sha256Bytes(block, 60, digest);
  expect(hexEqual(digest, "11ee391211c6256460b6ed375957fadd8061cafbb31daf967db875aebd5aaad4"),
         "sha256 60 bytes");
  sha256Bytes(block, 63, digest);
  expect(hexEqual(digest, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"),
         "sha256 63 bytes");
  sha256Bytes(block, 64, digest);
  expect(hexEqual(digest, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"),
         "sha256 64 bytes");
  sha256Bytes(block, 100, digest);
  expect(hexEqual(digest, "2816597888e4a0d3a36b82b83316ab32680eb8f00f8cd3b904d681246d285a0e"),
         "sha256 100 bytes");
}

static void checkRules() {
  expect(kSetupPasswordMinLen == 12, "minimum length stays 12");
  expect(kSetupPasswordMaxLen == 63, "maximum length stays 63");
  expect(strstr(passwordRejectMessage(PasswordReject::TooShort), "12") != nullptr, "short message");
  expect(strstr(passwordRejectMessage(PasswordReject::TooLong), "63") != nullptr, "long message");
  expect(passwordRejectMessage(PasswordReject::Ok) != nullptr, "ok message");

  char good[64];
  const char* cycle = "Ab3!";
  for (int i = 0; i < 12; i++) good[i] = cycle[i % 4];
  good[12] = '\0';
  expect(checkSetupPassword(good, kSsid, kDevice) == PasswordReject::Ok, "12-char mixed password");

  char longPw[80];
  for (int i = 0; i < 63; i++) longPw[i] = cycle[i % 4];
  longPw[63] = '\0';
  expect(checkSetupPassword(longPw, kSsid, kDevice) == PasswordReject::Ok, "63-char mixed password");
  longPw[63] = '!';
  longPw[64] = '\0';
  expect(checkSetupPassword(longPw, kSsid, kDevice) == PasswordReject::TooLong, "64-char password");

  expect(checkSetupPassword("", kSsid, kDevice) == PasswordReject::TooShort, "empty");
  expect(checkSetupPassword("Ab3!shortxx", kSsid, kDevice) == PasswordReject::TooShort, "11 chars");
  expect(checkSetupPassword("Ab3! has space", kSsid, kDevice) == PasswordReject::NotPrintable,
         "spaces");
  expect(checkSetupPassword("alllowercase1", kSsid, kDevice) == PasswordReject::TooSimple,
         "two classes");

  char repeated[] = "Ab3!aaaaBBBB1";
  expect(checkSetupPassword(repeated, kSsid, kDevice) == PasswordReject::RepeatedCharacter,
         "repeated run");
  expect(checkSetupPassword("Password1234", kSsid, kDevice) == PasswordReject::TooCommon,
         "common word");
  expect(checkSetupPassword("AdminAdminAdmin1", kSsid, kDevice) == PasswordReject::TooCommon,
         "admin substring");
  expect(checkSetupPassword("Orion-Standalone-Hvac1", kSsid, kDevice) == PasswordReject::MatchesDevice,
         "device name");
  expect(checkSetupPassword("Orion-HVAC-Setup-9", kSsid, kDevice) == PasswordReject::MatchesDevice,
         "network name");
  expect(checkSetupPassword(kSsid, kSsid, kDevice) == PasswordReject::MatchesDevice, "ssid equal");
}

static uint32_t gRng = 1;

static uint8_t testRandomByte() {
  gRng = gRng * 1664525u + 1013904223u;
  return (uint8_t)(gRng >> 16);
}

static void checkGenerator() {
  const char* alphabet = generatedPasswordAlphabet();
  expect(strlen(alphabet) == 56, "alphabet length");
  const char* excluded = "0Oo1Il";
  for (const char* p = excluded; *p; p++) {
    expect(strchr(alphabet, *p) == nullptr, "ambiguous character excluded");
  }
  bool seen[128] = {};
  for (const char* p = alphabet; *p; p++) {
    expect((unsigned char)*p < 128 && !seen[(unsigned char)*p], "alphabet has unique chars");
    seen[(unsigned char)*p] = true;
  }

  char seenPw[100][kGeneratedPasswordLen + 1];
  int produced = 0;
  for (int sample = 0; sample < 100; sample++) {
    gRng = 1000u + (uint32_t)sample * 17u;
    char password[kGeneratedPasswordLen + 1];
    bool ok = false;
    for (int attempt = 0; attempt < 32; attempt++) {
      memset(password, 0, sizeof(password));
      if (generateSetupPassword(password, sizeof(password), kSsid, kDevice, testRandomByte)) {
        ok = true;
        break;
      }
    }
    expect(ok, "generator produced a password");
    if (!ok) continue;
    expect(strlen(password) == kGeneratedPasswordLen, "generated length");
    expect(checkSetupPassword(password, kSsid, kDevice) == PasswordReject::Ok, "generated accepts");
    for (const char* p = password; *p; p++) {
      expect(strchr(alphabet, *p) != nullptr, "generated char in alphabet");
    }
    for (int prev = 0; prev < produced; prev++) {
      expect(strcmp(seenPw[prev], password) != 0, "generated passwords differ");
    }
    memcpy(seenPw[produced], password, sizeof(password));
    produced++;
  }
  expect(produced == 100, "one hundred generated passwords");
}

static void checkWindowHash() {
  const char* token = "abcdefghij";
  uint8_t hash[32];
  sha256Bytes((const uint8_t*)token, strlen(token), hash);
  expect(containsNormalizedWindowHash("zzAbcdefghij-99", hash, 10), "window finds mixed-case token");
  expect(!containsNormalizedWindowHash("zzAbcdefghi-99", hash, 10), "window rejects a shorter token");
  expect(containsNormalizedWindowHash("xx-ABCDEF-GHIJ-yy", hash, 10), "window ignores punctuation");
}

static bool fileContains(const char* path, const char* needle) {
  FILE* file = fopen(path, "rb");
  if (file == nullptr) return false;
  if (fseek(file, 0, SEEK_END) != 0) {
    fclose(file);
    return false;
  }
  long size = ftell(file);
  if (size < 0 || size > 2000000L) {
    fclose(file);
    return false;
  }
  if (fseek(file, 0, SEEK_SET) != 0) {
    fclose(file);
    return false;
  }
  size_t needleLen = strlen(needle);
  char* data = (char*)malloc((size_t)size + 1);
  if (data == nullptr) {
    fclose(file);
    return false;
  }
  size_t got = fread(data, 1, (size_t)size, file);
  fclose(file);
  data[got] = '\0';
  bool found = needleLen > 0 && memmem(data, got, needle, needleLen) != nullptr;
  memset(data, 0, got);
  free(data);
  return found;
}

static bool walk(const char* path, const char* needle, char* found, size_t foundCap) {
  DIR* dir = opendir(path);
  if (dir == nullptr) return false;
  struct dirent* ent;
  while ((ent = readdir(dir)) != nullptr) {
    if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
    if (strcmp(ent->d_name, ".git") == 0) continue;
    char child[768];
    int wrote = snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
    if (wrote < 0 || (size_t)wrote >= sizeof(child)) continue;
    struct stat st;
    if (stat(child, &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) {
      if (walk(child, needle, found, foundCap)) {
        closedir(dir);
        return true;
      }
    } else if (S_ISREG(st.st_mode) && fileContains(child, needle)) {
      snprintf(found, foundCap, "%s", child);
      closedir(dir);
      return true;
    }
  }
  closedir(dir);
  return false;
}

static void checkTreeHasNoCompiledPassword(const char* root) {
  char token[] = {'A', 'P', '_', 'P', 'A', 'S', 'S', 'W', 'O', 'R', 'D', '\0'};
  char found[768];
  if (walk(root, token, found, sizeof(found))) {
    fprintf(stderr, "FAIL: compiled setup password symbol still present in %s\n", found);
    gFailures++;
  }
  memset(token, 0, sizeof(token));
}

static void checkRetired(const char* root) {
  const char* retired = getenv("RETIRED_SETUP_CHECK");
  if (retired == nullptr || retired[0] == '\0') {
    printf("retired plaintext check: skipped\n");
    return;
  }

  expect(checkSetupPassword(retired, kSsid, kDevice) == PasswordReject::RetiredDefault,
         "retired password rejected");

  char variant[160];
  size_t n = strlen(retired);
  size_t mid = n / 2;
  size_t j = 0;
  if (n > 0 && n < 80) {
    for (size_t i = 0; i < n && j + 4 < sizeof(variant); i++) {
      if (i == mid) variant[j++] = '-';
      char c = retired[i];
      if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
      variant[j++] = c;
    }
    variant[j++] = '!';
    variant[j++] = '!';
    variant[j] = '\0';
    expect(checkSetupPassword(variant, kSsid, kDevice) == PasswordReject::RetiredDefault,
           "padded retired password rejected");
  }
  memset(variant, 0, sizeof(variant));

  char found[768];
  if (walk(root, retired, found, sizeof(found))) {
    fprintf(stderr, "FAIL: retired setup password is still present in %s\n", found);
    gFailures++;
  } else {
    printf("retired plaintext check: passed\n");
  }
}

int main(int argc, char** argv) {
  const char* root = argc > 1 ? argv[1] : ".";
  checkSha256();
  checkRules();
  checkGenerator();
  checkWindowHash();
  checkTreeHasNoCompiledPassword(root);
  checkRetired(root);
  if (gFailures != 0) {
    fprintf(stderr, "%d check(s) failed\n", gFailures);
    return 1;
  }
  printf("password policy checks passed\n");
  return 0;
}
