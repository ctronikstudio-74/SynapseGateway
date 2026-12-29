#include "gateway/cli.h"

#include "gateway/version.h"

#include <exception>
#include <sstream>
#include <string>
#include <string_view>

namespace gateway {
namespace {

bool isFlag(std::string_view value) {
    return !value.empty() && value.front() == '-';
}

std::filesystem::path defaultConfig() {
    return std::filesystem::path("config") / "gateway.dev.toml";
}

CliOptions fail(std::string message) {
    CliOptions options;
    options.command = CliCommand::Error;
    options.error = std::move(message);
    return options;
}

bool parsePort(std::string_view text, std::uint16_t& port) {
    try {
        const int parsed = std::stoi(std::string(text));
        if (parsed < 1 || parsed > 65535) {
            return false;
        }
        port = static_cast<std::uint16_t>(parsed);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

}  // namespace

std::string cliHelpText() {
    std::ostringstream out;
    out << kProductName << ' ' << kVersion << "\n"
        << "C++ reverse proxy that checks agent identity and collects x402 payments.\n\n"
        << "Usage:\n"
        << "  SynapseGateway [run] [config.toml]\n"
        << "  SynapseGateway check [--online] [config.toml]\n"
        << "  SynapseGateway routes [config.toml]\n"
        << "  SynapseGateway ledger [config.toml]\n"
        << "  SynapseGateway import-openapi [config.toml]\n"
        << "  SynapseGateway healthcheck [port]\n"
        << "  SynapseGateway --help\n"
        << "  SynapseGateway --version\n\n"
        << "Commands:\n"
        << "  run           Start the HTTP proxy. Default when a config path is given.\n"
        << "  check         Validate the file, print the collection wallet. --online pings RPC and backends.\n"
        << "  routes        Print the configured paths, prices, and backends.\n"
        << "  ledger        Print pending, verified, and refundable payments from data/payment-state.json.\n"
        << "  import-openapi  Print [[endpoints]] generated from openapi.backend_document.\n"
        << "  healthcheck   Probe GET /live on 127.0.0.1. Used by Docker.\n"
        << "  help          Show this text.\n"
        << "  version       Print the product version.\n\n"
        << "Options:\n"
        << "  --config PATH   Configuration file. Default: config/gateway.dev.toml\n"
        << "  -h, --help      Show this text.\n"
        << "  -v, --version   Print the product version.\n\n"
        << "First local run:\n"
        << "  python3 examples/demo_backend.py\n"
        << "  SynapseGateway check config/gateway.dev.toml\n"
        << "  SynapseGateway config/gateway.dev.toml\n"
        << "  curl -s http://127.0.0.1:8080/\n";
    return out.str();
}

std::string cliVersionText() {
    return std::string(kProductName) + ' ' + kVersion + '\n';
}

CliOptions parseCli(int argc, char** argv) {
    CliOptions options;
    options.config_path = defaultConfig();
    if (argc <= 1) {
        return options;
    }

    int index = 1;
    const std::string_view first(argv[1] ? argv[1] : "");
    if (first == "-h" || first == "--help" || first == "help") {
        options.command = CliCommand::Help;
        return options;
    }
    if (first == "-v" || first == "--version" || first == "version") {
        options.command = CliCommand::Version;
        return options;
    }
    if (first == "healthcheck") {
        options.command = CliCommand::Healthcheck;
        if (argc > 2 && !parsePort(argv[2], options.health_port)) {
            return fail("healthcheck port must be an integer from 1 to 65535");
        }
        return options;
    }

    if (first == "run" || first == "check" || first == "routes" || first == "ledger" || first == "import-openapi") {
        if (first == "check") {
            options.command = CliCommand::Check;
        } else if (first == "routes") {
            options.command = CliCommand::Routes;
        } else if (first == "ledger") {
            options.command = CliCommand::Ledger;
        } else if (first == "import-openapi") {
            options.command = CliCommand::ImportOpenApi;
        } else {
            options.command = CliCommand::Run;
        }
        index = 2;
    } else if (isFlag(first) && first != "--config" && first != "--online") {
        return fail("unknown option '" + std::string(first) + "'. Run SynapseGateway --help.");
    }

    for (; index < argc; ++index) {
        const std::string_view arg(argv[index] ? argv[index] : "");
        if (arg == "-h" || arg == "--help") {
            options.command = CliCommand::Help;
            return options;
        }
        if (arg == "-v" || arg == "--version") {
            options.command = CliCommand::Version;
            return options;
        }
        if (arg == "--config") {
            if (index + 1 >= argc) {
                return fail("--config needs a file path");
            }
            options.config_path = argv[++index];
            continue;
        }
        if (arg == "--online") {
            options.online = true;
            continue;
        }
        if (isFlag(arg)) {
            return fail("unknown option '" + std::string(arg) + "'. Run SynapseGateway --help.");
        }
        options.config_path = std::filesystem::path(std::string(arg));
    }
    return options;
}

}  // namespace gateway
