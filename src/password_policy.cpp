#include "password_policy.h"

#include <ctype.h>
#include <string.h>

static constexpr const char kAlphabet[] =
    "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnpqrstuvwxyz23456789";

static_assert(sizeof(kAlphabet) - 1 == 56, "setup password alphabet size");
static_assert(kSetupPasswordMinLen >= 8, "WPA2 passphrase minimum is 8");
static_assert(kSetupPasswordMaxLen <= 63, "WPA2 passphrase maximum is 63");
static_assert(kGeneratedPasswordLen >= kSetupPasswordMinLen, "generated password must be valid");
static_assert(kGeneratedPasswordLen <= kSetupPasswordMaxLen, "generated password must be valid");

// SHA-256 of the alphanumeric characters of the retired shared setup password.
static const uint8_t kRetiredSetupAlnumSha256[32] = {
    0x93, 0xac, 0xc2, 0xc1, 0x95, 0xec, 0x68, 0x8c, 0x3a, 0xb2, 0x86,
    0xb5, 0x23, 0xa0, 0xa3, 0xc0, 0x6b, 0x33, 0xc3, 0xf7, 0x36, 0xc3,
    0xba, 0x97, 0x47, 0xa2, 0xb1, 0xa0, 0xc0, 0x98, 0x58, 0x10,
};
static const size_t kRetiredSetupAlnumLen = 10;

static const char* kWeakParts[] = {
    "password", "passw0rd", "qwerty",  "letmein", "changeme", "welcome",
    "iloveyou", "admin",    "default", "123456",  "abcdef",   "abc123",
};

static void wipe(void* ptr, size_t len) {
  volatile uint8_t* bytes = (volatile uint8_t*)ptr;
  while (len > 0) {
    *bytes++ = 0;
    len--;
  }
}

static uint32_t rotr(uint32_t value, uint32_t bits) {
  return (value >> bits) | (value << (32 - bits));
}

struct Sha256Ctx {
  uint32_t state[8];
  uint64_t bitlen;
  uint8_t buffer[64];
  size_t buflen;
};

static void sha256Transform(Sha256Ctx* ctx, const uint8_t block[64]) {
  static const uint32_t k[64] = {
      0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u,
      0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu,
      0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu,
      0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
      0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
      0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
      0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u,
      0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
      0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u,
      0xc67178f2u,
  };

  uint32_t w[64];
  for (int i = 0; i < 16; i++) {
    w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
           ((uint32_t)block[i * 4 + 2] << 8) | ((uint32_t)block[i * 4 + 3]);
  }
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }

  uint32_t a = ctx->state[0];
  uint32_t b = ctx->state[1];
  uint32_t c = ctx->state[2];
  uint32_t d = ctx->state[3];
  uint32_t e = ctx->state[4];
  uint32_t f = ctx->state[5];
  uint32_t g = ctx->state[6];
  uint32_t h = ctx->state[7];

  for (int i = 0; i < 64; i++) {
    uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
    uint32_t ch = (e & f) ^ ((~e) & g);
    uint32_t temp1 = h + s1 + ch + k[i] + w[i];
    uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
    uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
    uint32_t temp2 = s0 + maj;
    h = g;
    g = f;
    f = e;
    e = d + temp1;
    d = c;
    c = b;
    b = a;
    a = temp1 + temp2;
  }

  ctx->state[0] += a;
  ctx->state[1] += b;
  ctx->state[2] += c;
  ctx->state[3] += d;
  ctx->state[4] += e;
  ctx->state[5] += f;
  ctx->state[6] += g;
  ctx->state[7] += h;
  wipe(w, sizeof(w));
}

static void sha256Init(Sha256Ctx* ctx) {
  ctx->state[0] = 0x6a09e667u;
  ctx->state[1] = 0xbb67ae85u;
  ctx->state[2] = 0x3c6ef372u;
  ctx->state[3] = 0xa54ff53au;
  ctx->state[4] = 0x510e527fu;
  ctx->state[5] = 0x9b05688cu;
  ctx->state[6] = 0x1f83d9abu;
  ctx->state[7] = 0x5be0cd19u;
  ctx->bitlen = 0;
  ctx->buflen = 0;
}

static void sha256Update(Sha256Ctx* ctx, const uint8_t* data, size_t len) {
  for (size_t i = 0; i < len; i++) {
    ctx->buffer[ctx->buflen++] = data[i];
    if (ctx->buflen == 64) {
      sha256Transform(ctx, ctx->buffer);
      ctx->bitlen += 512;
      ctx->buflen = 0;
    }
  }
}

static void sha256Final(Sha256Ctx* ctx, uint8_t out[32]) {
  uint8_t block[64];
  size_t len = ctx->buflen;
  memcpy(block, ctx->buffer, len);
  block[len] = 0x80;

  if (len >= 56) {
    for (size_t i = len + 1; i < 64; i++) block[i] = 0;
    sha256Transform(ctx, block);
    memset(block, 0, 56);
  } else {
    for (size_t i = len + 1; i < 56; i++) block[i] = 0;
  }

  uint64_t bits = ctx->bitlen + (uint64_t)len * 8ull;
  for (int i = 0; i < 8; i++) {
    block[63 - i] = (uint8_t)(bits & 0xffu);
    bits >>= 8;
  }
  sha256Transform(ctx, block);

  for (int i = 0; i < 8; i++) {
    out[i * 4] = (uint8_t)(ctx->state[i] >> 24);
    out[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
    out[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
    out[i * 4 + 3] = (uint8_t)(ctx->state[i]);
  }
  wipe(block, sizeof(block));
}

void sha256Bytes(const uint8_t* data, size_t len, uint8_t out[32]) {
  Sha256Ctx ctx;
  sha256Init(&ctx);
  if (data != nullptr && len > 0) sha256Update(&ctx, data, len);
  sha256Final(&ctx, out);
  wipe(&ctx, sizeof(ctx));
}

static bool hashEqual(const uint8_t* left, const uint8_t* right, size_t len) {
  uint8_t diff = 0;
  for (size_t i = 0; i < len; i++) diff |= (uint8_t)(left[i] ^ right[i]);
  return diff == 0;
}

bool containsNormalizedWindowHash(const char* password, const uint8_t hash[32], size_t windowLen) {
  if (password == nullptr || hash == nullptr || windowLen == 0 || windowLen > 64) return false;

  char window[64];
  size_t filled = 0;
  size_t scanned = 0;
  bool matched = false;

  for (const char* p = password; *p && scanned < 512; p++, scanned++) {
    unsigned char c = (unsigned char)*p;
    char normalized = 0;
    if (c >= 'A' && c <= 'Z') normalized = (char)(c - 'A' + 'a');
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) normalized = (char)c;
    else continue;

    if (filled < windowLen) {
      window[filled++] = normalized;
    } else {
      memmove(window, window + 1, windowLen - 1);
      window[windowLen - 1] = normalized;
    }

    if (filled == windowLen) {
      uint8_t digest[32];
      sha256Bytes((const uint8_t*)window, windowLen, digest);
      matched = hashEqual(digest, hash, 32);
      wipe(digest, sizeof(digest));
      if (matched) break;
    }
  }

  wipe(window, sizeof(window));
  return matched;
}

const char* passwordRejectMessage(PasswordReject reason) {
  switch (reason) {
    case PasswordReject::Ok:
      return "Password accepted.";
    case PasswordReject::TooShort:
    case PasswordReject::TooLong:
      return "Use 12 to 63 characters.";
    case PasswordReject::NotPrintable:
      return "Use only printable characters, with no spaces.";
    case PasswordReject::TooSimple:
      return "Use at least three of uppercase, lowercase, digits, and symbols.";
    case PasswordReject::RepeatedCharacter:
      return "Do not repeat the same character four times in a row.";
    case PasswordReject::TooCommon:
      return "That password is too common.";
    case PasswordReject::MatchesDevice:
      return "That password matches the device name or network name.";
    case PasswordReject::RetiredDefault:
      return "That password matches a retired default and cannot be used.";
  }
  return "That password cannot be used.";
}

static bool printableAscii(const char* password, size_t length) {
  for (size_t i = 0; i < length; i++) {
    unsigned char c = (unsigned char)password[i];
    if (c < 0x21 || c > 0x7e) return false;
  }
  return true;
}

static int characterClasses(const char* password, size_t length) {
  bool upper = false;
  bool lower = false;
  bool digit = false;
  bool symbol = false;
  for (size_t i = 0; i < length; i++) {
    unsigned char c = (unsigned char)password[i];
    if (c >= 'A' && c <= 'Z') upper = true;
    else if (c >= 'a' && c <= 'z') lower = true;
    else if (c >= '0' && c <= '9') digit = true;
    else symbol = true;
  }
  return (int)upper + (int)lower + (int)digit + (int)symbol;
}

static bool hasRepeatedRun(const char* password, size_t length) {
  size_t run = 1;
  for (size_t i = 1; i < length; i++) {
    if (password[i] == password[i - 1]) {
      run++;
      if (run >= 4) return true;
    } else {
      run = 1;
    }
  }
  return false;
}

static bool containsWeakPart(const char* password, size_t length) {
  char lower[kSetupPasswordMaxLen + 1];
  for (size_t i = 0; i < length; i++) {
    lower[i] = (char)tolower((unsigned char)password[i]);
  }
  lower[length] = '\0';

  bool found = false;
  for (size_t i = 0; i < sizeof(kWeakParts) / sizeof(kWeakParts[0]); i++) {
    if (strstr(lower, kWeakParts[i]) != nullptr) {
      found = true;
      break;
    }
  }
  wipe(lower, sizeof(lower));
  return found;
}

static bool equalInsensitive(const char* left, const char* right) {
  if (left == nullptr || right == nullptr) return false;
  while (*left && *right) {
    unsigned char a = (unsigned char)tolower((unsigned char)*left);
    unsigned char b = (unsigned char)tolower((unsigned char)*right);
    if (a != b) return false;
    left++;
    right++;
  }
  return *left == '\0' && *right == '\0';
}

static bool normalizeAlnum(char* dest, size_t destCap, const char* text) {
  if (destCap == 0) return false;
  size_t n = 0;
  if (text != nullptr) {
    for (const char* p = text; *p && n + 1 < destCap; p++) {
      unsigned char c = (unsigned char)*p;
      if (c >= 'A' && c <= 'Z') dest[n++] = (char)(c - 'A' + 'a');
      else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) dest[n++] = (char)c;
    }
  }
  dest[n] = '\0';
  return n > 0;
}

static bool matchesDeviceOrNetwork(const char* password, const char* ssid, const char* deviceName) {
  if (equalInsensitive(password, ssid) || equalInsensitive(password, deviceName)) return true;

  char hay[kSetupPasswordMaxLen + 1];
  char needle[96];
  if (!normalizeAlnum(hay, sizeof(hay), password)) {
    wipe(hay, sizeof(hay));
    return false;
  }

  bool matched = false;
  const char* labels[2] = {ssid, deviceName};
  for (int i = 0; i < 2; i++) {
    if (!normalizeAlnum(needle, sizeof(needle), labels[i])) continue;
    if (strlen(needle) >= 8 && strstr(hay, needle) != nullptr) {
      matched = true;
      break;
    }
  }
  wipe(hay, sizeof(hay));
  wipe(needle, sizeof(needle));
  return matched;
}

PasswordReject checkSetupPassword(const char* password, const char* ssid, const char* deviceName) {
  if (password == nullptr || password[0] == '\0') return PasswordReject::TooShort;

  if (containsNormalizedWindowHash(password, kRetiredSetupAlnumSha256, kRetiredSetupAlnumLen)) {
    return PasswordReject::RetiredDefault;
  }

  size_t length = 0;
  while (password[length] != '\0' && length <= kSetupPasswordMaxLen) length++;
  if (length > kSetupPasswordMaxLen) return PasswordReject::TooLong;
  if (length < kSetupPasswordMinLen) return PasswordReject::TooShort;
  if (!printableAscii(password, length)) return PasswordReject::NotPrintable;
  if (characterClasses(password, length) < 3) return PasswordReject::TooSimple;
  if (hasRepeatedRun(password, length)) return PasswordReject::RepeatedCharacter;
  if (containsWeakPart(password, length)) return PasswordReject::TooCommon;
  if (matchesDeviceOrNetwork(password, ssid, deviceName)) return PasswordReject::MatchesDevice;
  return PasswordReject::Ok;
}

const char* generatedPasswordAlphabet() {
  return kAlphabet;
}

static uint8_t uniform(uint8_t bound, uint8_t (*nextByte)()) {
  if (bound <= 1) return 0;
  if ((256u % bound) == 0) return (uint8_t)(nextByte() % bound);

  uint8_t limit = (uint8_t)(256u - (256u % bound));
  uint8_t value = 0;
  do {
    value = nextByte();
  } while (value >= limit);
  return (uint8_t)(value % bound);
}

static char pickWhere(bool (*pred)(char), uint8_t (*nextByte)()) {
  char options[sizeof(kAlphabet)];
  size_t count = 0;
  for (size_t i = 0; kAlphabet[i] != '\0'; i++) {
    if (pred(kAlphabet[i])) options[count++] = kAlphabet[i];
  }
  if (count == 0) return 'A';
  return options[uniform((uint8_t)count, nextByte)];
}

static bool isUpper(char c) {
  return c >= 'A' && c <= 'Z';
}
static bool isLower(char c) {
  return c >= 'a' && c <= 'z';
}
static bool isDigit(char c) {
  return c >= '0' && c <= '9';
}

bool generateSetupPassword(char* out, size_t cap, const char* ssid, const char* deviceName,
                           uint8_t (*nextByte)()) {
  if (out == nullptr || nextByte == nullptr || cap < kGeneratedPasswordLen + 1) return false;

  out[0] = pickWhere(isUpper, nextByte);
  out[1] = pickWhere(isLower, nextByte);
  out[2] = pickWhere(isDigit, nextByte);
  for (size_t i = 3; i < kGeneratedPasswordLen; i++) {
    out[i] = kAlphabet[uniform((uint8_t)(sizeof(kAlphabet) - 1), nextByte)];
  }
  out[kGeneratedPasswordLen] = '\0';

  for (size_t i = kGeneratedPasswordLen - 1; i > 0; i--) {
    size_t j = uniform((uint8_t)(i + 1), nextByte);
    char tmp = out[i];
    out[i] = out[j];
    out[j] = tmp;
  }

  if (checkSetupPassword(out, ssid, deviceName) != PasswordReject::Ok) {
    wipe(out, cap);
    return false;
  }
  return true;
}
