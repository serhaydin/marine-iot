#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

extern "C" {
#include "crypto_aead.h"
}

namespace {
using Bytes = std::vector<unsigned char>;
constexpr std::size_t tagSize = 16;
constexpr unsigned expectedCount = 1089;

void require(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

std::string trim(const std::string& s) {
  const auto first = s.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return "";
  return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

unsigned nibble(char c) {
  if (c >= '0' && c <= '9') return unsigned(c - '0');
  if (c >= 'A' && c <= 'F') return unsigned(c - 'A' + 10);
  if (c >= 'a' && c <= 'f') return unsigned(c - 'a' + 10);
  throw std::runtime_error("Invalid hex digit");
}

Bytes hex(const std::string& s) {
  require(s.size() % 2 == 0, "Odd hex length");
  Bytes b;
  for (std::size_t i = 0; i < s.size(); i += 2)
    b.push_back(static_cast<unsigned char>((nibble(s[i]) << 4) | nibble(s[i + 1])));
  return b;
}

const unsigned char* input(const Bytes& b) {
  static const unsigned char empty = 0;
  return b.empty() ? &empty : b.data();
}

struct Vector {
  unsigned count = 0;
  Bytes key, nonce, pt, ad, ct;
};

std::string readField(std::istream& in, const std::string& field) {
  std::string line;
  require(bool(std::getline(in, line)), "Missing field: " + field);
  const auto eq = line.find('=');
  require(eq != std::string::npos && trim(line.substr(0, eq)) == field,
          "Expected field: " + field);
  return trim(line.substr(eq + 1));
}

bool readVector(std::istream& in, Vector& v) {
  std::string line;
  while (std::getline(in, line)) {
    if (trim(line).empty()) continue;
    const auto eq = line.find('=');
    require(eq != std::string::npos && trim(line.substr(0, eq)) == "Count",
            "Expected Count");
    const auto count = trim(line.substr(eq + 1));
    std::size_t parsed = 0;
    const auto number = std::stoul(count, &parsed);
    require(parsed == count.size() && number > 0 && number <= expectedCount,
            "Invalid Count");
    v.count = static_cast<unsigned>(number);
    v.key = hex(readField(in, "Key"));
    v.nonce = hex(readField(in, "Nonce"));
    v.pt = hex(readField(in, "PT"));
    v.ad = hex(readField(in, "AD"));
    v.ct = hex(readField(in, "CT"));
    return true;
  }
  require(in.eof() && !in.bad(), "Vector file read error");
  return false;
}

// Raw upstream decrypt may write plaintext before authenticating it.
// This scratch buffer is never consumed unless the return code is zero.
int decrypt(const Bytes& ct, const Bytes& ad, const Bytes& nonce,
            const Bytes& key, Bytes& scratch, unsigned long long& length) {
  return crypto_aead_decrypt(scratch.data(), &length, nullptr,
      input(ct), ct.size(), input(ad), ad.size(), input(nonce), input(key));
}

void reject(const Bytes& ct, const Bytes& ad, const Bytes& nonce,
            const Bytes& key, const std::string& label) {
  Bytes scratch(std::max<std::size_t>(1, ct.size()), 0);
  unsigned long long length = 0;
  require(decrypt(ct, ad, nonce, key, scratch, length) != 0, label);
}

unsigned testVector(const Vector& v) {
  require(v.key.size() == 16 && v.nonce.size() == 16, "Key/nonce length");
  require(v.pt.size() <= 32 && v.ad.size() <= 32 &&
          v.ct.size() == v.pt.size() + tagSize, "Vector length mismatch");
  Bytes encrypted(v.ct.size(), 0);
  unsigned long long length = 0;
  require(crypto_aead_encrypt(encrypted.data(), &length, input(v.pt), v.pt.size(),
      input(v.ad), v.ad.size(), nullptr, input(v.nonce), input(v.key)) == 0,
      "Encryption failed");
  require(length == v.ct.size() && encrypted == v.ct, "Ciphertext/tag mismatch");

  Bytes scratch(std::max<std::size_t>(1, v.pt.size()), 0);
  length = 0;
  require(decrypt(v.ct, v.ad, v.nonce, v.key, scratch, length) == 0,
      "Valid ciphertext rejected");
  require(length == v.pt.size() && std::equal(v.pt.begin(), v.pt.end(), scratch.begin()),
      "Plaintext mismatch");

  unsigned negative = 0;
  // Flip one bit in every tag byte.
  for (std::size_t i = v.pt.size(); i < v.ct.size(); ++i) {
    auto bad = v.ct;
    bad[i] ^= 1;
    reject(bad, v.ad, v.nonce, v.key, "Modified tag accepted");
    ++negative;
  }
  if (!v.pt.empty()) {
    auto bad = v.ct;
    bad[0] ^= 1;
    reject(bad, v.ad, v.nonce, v.key, "Modified ciphertext accepted");
    ++negative;
  }
  auto badKey = v.key;
  badKey[0] ^= 1;
  reject(v.ct, v.ad, v.nonce, badKey, "Wrong key accepted");
  auto badNonce = v.nonce;
  badNonce[0] ^= 1;
  reject(v.ct, v.ad, badNonce, v.key, "Wrong nonce accepted");
  auto badAd = v.ad;
  if (badAd.empty()) badAd.push_back(1); else badAd[0] ^= 1;
  reject(v.ct, badAd, v.nonce, v.key, "Modified AAD accepted");
  auto truncated = v.ct;
  truncated.pop_back();
  reject(truncated, v.ad, v.nonce, v.key, "Truncated ciphertext accepted");
  negative += 4;
  return negative;
}
}

int main(int argc, char** argv) {
  unsigned count = 0, negative = 0;
  try {
    require(argc == 2, "Usage: ascon_kat_test <vector file>");
    std::ifstream in(argv[1]);
    require(bool(in), "Cannot open vector file");
    std::array<std::array<bool, 33>, 33> seen = {};
    Vector v;
    while (readVector(in, v)) {
      require(v.count == count + 1, "Missing or duplicate Count");
      require(v.pt.size() <= 32 && v.ad.size() <= 32, "Unexpected vector size");
      require(!seen[v.pt.size()][v.ad.size()], "Duplicate length combination");
      negative += testVector(v);
      seen[v.pt.size()][v.ad.size()] = true;
      ++count;
    }
    require(count == expectedCount, "Incomplete vector file");
    require(negative == 22836, "Unexpected negative test count");
    std::cout << "Ascon-AEAD128 KAT: PASS (" << count << " vectors, "
              << negative << " negative tests)\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "Ascon-AEAD128 KAT: FAIL after " << count << " vectors: "
              << e.what() << '\n';
    return 1;
  }
}
