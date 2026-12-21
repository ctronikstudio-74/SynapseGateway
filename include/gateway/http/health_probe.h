#pragma once

#include <cstdint>

namespace gateway::http {

[[nodiscard]] int probeLocalHealth(std::uint16_t port);

}  // namespace gateway::http
