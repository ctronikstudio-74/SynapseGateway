#include "agentgw/base64.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>

namespace agentgw {
namespace {

constexpr std::array<char, 64> kEncode{
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P',
    'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 'a', 'b', 'c', 'd', 'e', 'f',
    'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v',
    'w', 'x', 'y', 'z', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '+', '/'};

int decode_value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  if (c == '=') return -1;
  throw std::invalid_argument("invalid base64 character");
}

}  // namespace

std::string base64_encode(std::string_view data) {
  std::string out;
  out.reserve(((data.size() + 2) / 3) * 4);
  std::uint32_t acc = 0;
  int bits = 0;
  for (unsigned char byte : data) {
    acc = (acc << 8) | byte;
    bits += 8;
    while (bits >= 6) {
      bits -= 6;
      out.push_back(kEncode[(acc >> bits) & 0x3F]);
    }
  }
  if (bits > 0) {
    acc <<= (6 - bits);
    out.push_back(kEncode[acc & 0x3F]);
  }
  while (out.size() % 4 != 0) {
    out.push_back('=');
  }
  return out;
}

std::string base64_decode(std::string_view encoded) {
  std::string out;
  out.reserve(encoded.size() * 3 / 4);
  std::uint32_t acc = 0;
  int bits = 0;
  for (char c : encoded) {
    if (c == '\n' || c == '\r' || c == ' ') {
      continue;
    }
    const int v = decode_value(c);
    if (v < 0) {
      break;
    }
    acc = (acc << 6) | static_cast<std::uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<char>((acc >> bits) & 0xFF));
    }
  }
  return out;
}

}  // namespace agentgw
