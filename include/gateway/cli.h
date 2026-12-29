#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace gateway {

enum class CliCommand { Run, Check, Routes, Healthcheck, Ledger, ImportOpenApi, Help, Version, Error };

struct CliOptions {
    CliCommand command = CliCommand::Run;
    std::filesystem::path config_path{"config/gateway.dev.toml"};
    std::uint16_t health_port = 8080;
    bool online = false;
    std::string error;
};

/**
 * @brief Parse process arguments into a command.
 *
 * Accepts both the historical form `SynapseGateway config.toml` and the
 * explicit commands `run`, `check`, `routes`, `healthcheck`, `help`, and
 * `version`. Unknown flags become `CliCommand::Error`.
 */
[[nodiscard]] CliOptions parseCli(int argc, char** argv);

[[nodiscard]] std::string cliHelpText();
[[nodiscard]] std::string cliVersionText();

}  // namespace gateway
