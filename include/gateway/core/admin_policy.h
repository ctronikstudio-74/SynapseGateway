#pragma once

#include "gateway/core/Configuration.h"

#include <filesystem>
#include <string>

namespace gateway::core {

void loadAdminOverlay(Configuration& config, const std::filesystem::path& path);
void saveAdminOverlay(const Configuration& config, const std::filesystem::path& path);
[[nodiscard]] bool addDenylistWallet(Configuration& config, const std::string& wallet);
[[nodiscard]] bool removeDenylistWallet(Configuration& config, const std::string& wallet);
[[nodiscard]] bool addAllowlistWallet(Configuration& config, const std::string& path_pattern, const std::string& wallet);

}  // namespace gateway::core
