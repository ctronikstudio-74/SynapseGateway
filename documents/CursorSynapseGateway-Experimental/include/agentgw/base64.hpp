#pragma once

#include <string>
#include <string_view>

namespace agentgw {

[[nodiscard]] std::string base64_encode(std::string_view data);
[[nodiscard]] std::string base64_decode(std::string_view encoded);

}  // namespace agentgw
