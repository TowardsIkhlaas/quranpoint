#pragma once

#include <cstddef>
#include <cstdint>

namespace update_signature {

constexpr size_t DIGEST_BYTES = 32;
constexpr size_t MAX_SIGNATURE_BYTES = 80;

bool verify(const char* assetName, const uint8_t (&firmwareDigest)[DIGEST_BYTES], const uint8_t* signature,
            size_t signatureLen);

}  // namespace update_signature
