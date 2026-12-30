// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "lint.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <stdexcept>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/evp.h>
#endif

namespace kl {
std::string sha256(std::string_view data) {
    std::array<unsigned char, 32> bytes{};
#ifdef __APPLE__
    CC_SHA256_CTX ctx;
    CC_SHA256_Init(&ctx);
    while (!data.empty()) {
        auto n = static_cast<CC_LONG>(std::min<size_t>(data.size(), UINT32_MAX));
        CC_SHA256_Update(&ctx, data.data(), n);
        data.remove_prefix(n);
    }
    CC_SHA256_Final(bytes.data(), &ctx);
#else
    if (EVP_Digest(data.data(), data.size(), bytes.data(), nullptr, EVP_sha256(), nullptr) != 1)
        throw std::runtime_error("SHA-256 unavailable");
#endif
    constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (auto b : bytes) {
        out += hex[b >> 4];
        out += hex[b & 15];
    }
    return out;
}

std::string workspacePath(const std::filesystem::path &input) {
    auto value = input;
    if (value.is_absolute())
        value = value.lexically_proximate(std::filesystem::current_path());
    return value.lexically_normal().generic_string();
}
} // namespace kl
