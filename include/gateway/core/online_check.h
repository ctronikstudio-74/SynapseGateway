#pragma once

#include "gateway/core/Configuration.h"

#include <string>

namespace gateway::core {

[[nodiscard]] std::string onlineCheckReport(const Configuration& config, bool& ok);

}  // namespace gateway::core
