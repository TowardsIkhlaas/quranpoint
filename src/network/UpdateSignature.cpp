#include "UpdateSignature.h"

#include <Arduino.h>
#include <Logging.h>
#include <Memory.h>
#include <wolfssl/wolfcrypt/settings.h>

#include <wolfssl/wolfcrypt/ecc.h>
#include <wolfssl/wolfcrypt/sha256.h>

#include <cstdio>

#include "UpdateKey.h"

bool update_signature::verify(const char* assetName, const uint8_t (&firmwareDigest)[DIGEST_BYTES],
                              const uint8_t* signature, const size_t signatureLen) {
  if (signatureLen == 0 || signatureLen > MAX_SIGNATURE_BYTES) return false;
  char line[2 * DIGEST_BYTES + 64];
  for (size_t i = 0; i < DIGEST_BYTES; i++) snprintf(line + 2 * i, 3, "%02x", firmwareDigest[i]);
  const size_t room = sizeof(line) - 2 * DIGEST_BYTES;
  const int tail = snprintf(line + 2 * DIGEST_BYTES, room, "  %s\n", assetName);
  if (tail <= 0 || static_cast<size_t>(tail) >= room) return false;

  uint8_t lineDigest[DIGEST_BYTES];
  if (wc_Sha256Hash(reinterpret_cast<const uint8_t*>(line), 2 * DIGEST_BYTES + tail, lineDigest) != 0) return false;

  auto key = makeUniqueNoThrow<ecc_key>();
  if (!key || wc_ecc_init(key.get()) != 0) {
    LOG_ERR("OTA", "OOM: release key");
    return false;
  }
  int valid = 0;
  int err = wc_ecc_import_x963_ex(UPDATE_PUBLIC_KEY, sizeof(UPDATE_PUBLIC_KEY), key.get(), ECC_SECP256R1);
  if (err == 0) {
    err = wc_ecc_verify_hash(signature, static_cast<word32>(signatureLen), lineDigest, sizeof(lineDigest), &valid,
                             key.get());
  }
  wc_ecc_free(key.get());
  if (err != 0) LOG_ERR("OTA", "Signature check failed: %d", err);
  return err == 0 && valid == 1;
}
