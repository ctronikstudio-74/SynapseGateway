#pragma once

#include <cstdint>

namespace gateway::http {

[[nodiscard]] int probeLocalHealth(std::uint16_t port);
[[nodiscard]] int probeLocalPath(std::uint16_t port, const char* path);

}  // namespace gateway::http
