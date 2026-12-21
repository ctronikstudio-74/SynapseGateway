#pragma once

#include "gateway/core/Configuration.h"

#include <nlohmann/json.hpp>

#include <string>

namespace gateway::core {

[[nodiscard]] nlohmann::json buildAgentCard(const Configuration& config, const std::string& payment_wallet);

}  // namespace gateway::core
