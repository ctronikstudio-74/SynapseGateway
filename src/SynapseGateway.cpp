#include "gateway/SynapseGateway.h"

#include "gateway/blockchain/BlockchainConnector.h"
#include "gateway/blockchain/lab_chain.h"
#include "gateway/blockchain/network_monitor.h"
#include "gateway/blockchain/rpc_client.h"
#include "gateway/cli.h"
#include "gateway/core/ConfigurationManager.h"
#include "gateway/core/GatewayRouter.h"
#include "gateway/core/IdentityVerifier.h"
#include "gateway/core/PaymentProcessor.h"
#include "gateway/core/ReputationChecker.h"
#include "gateway/core/admin_policy.h"
#include "gateway/core/backend_client.h"
#include "gateway/core/online_check.h"
#include "gateway/core/openapi_catalog.h"
#include "gateway/core/payment_state.h"
#include "gateway/core/payment_subscriber.h"
#include "gateway/core/webhook.h"
#include "gateway/http/HttpServer.h"
#include "gateway/http/health_probe.h"
#include "gateway/monitoring/MetricsCollector.h"
#include "gateway/monitoring/otlp_span.h"
#include "gateway/platform/resource_monitor.h"
#include "gateway/version.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>

namespace {

std::filesystem::path statePath() {
    return std::filesystem::path("data") / "payment-state.json";
}

std::filesystem::path adminPath() {
    return std::filesystem::path("data") / "admin-policy.json";
}

int loadValidated(const std::filesystem::path& config_path, gateway::core::Configuration& configuration) {
    auto loaded = gateway::core::ConfigurationManager::loadFromFile(config_path);
    if (!loaded) {
        std::cerr << loaded.error() << "\nRun SynapseGateway --help for usage.\n";
        return 1;
    }
    gateway::core::ConfigurationManager::applyRuntimeEnvironment(loaded.value());
    gateway::core::loadAdminOverlay(loaded.value(), adminPath());
    if (!loaded.value().openapi.backend_document.empty()) {
        auto backend = std::make_shared<gateway::core::BackendConnectionPool>();
        const auto catalog =
            gateway::core::loadOpenApiCatalog(loaded.value().openapi.backend_document, backend.get());
        if (catalog.error.empty()) {
            gateway::core::mergeImportedEndpoints(
                loaded.value(),
                gateway::core::endpointsFromCatalog(catalog, loaded.value().openapi, loaded.value().default_endpoint));
        }
    }
    const auto errors = gateway::core::ConfigurationManager::validate(loaded.value());
    if (!errors.empty()) {
        for (const auto& error : errors) {
            std::cerr << error << '\n';
        }
        return 1;
    }
    configuration = loaded.value();
    return 0;
}

int printRoutes(const std::filesystem::path& config_path) {
    gateway::core::Configuration configuration;
    if (loadValidated(config_path, configuration) != 0) {
        return 1;
    }
    std::cout << gateway::kProductName << ' ' << gateway::kVersion << " routes from " << config_path.string() << "\n\n";
    std::cout << std::left << std::setw(28) << "PATH" << std::setw(12) << "PRICE" << std::setw(10) << "TRUST"
              << "BACKEND\n";
    auto print_row = [](const gateway::core::EndpointConfig& endpoint, std::string_view label) {
        std::ostringstream price;
        price << std::fixed << std::setprecision(4) << endpoint.price_usdc;
        std::ostringstream trust;
        trust << std::fixed << std::setprecision(2) << endpoint.trust_threshold;
        std::cout << std::left << std::setw(28) << std::string(label) << std::setw(12) << price.str() << std::setw(10)
                  << trust.str() << endpoint.backend_url << '\n';
    };
    for (const auto& endpoint : configuration.endpoints) {
        print_row(endpoint, endpoint.path_pattern);
    }
    print_row(configuration.default_endpoint, "(default)");
    std::cout << "\nPublic URLs after start: /  /health  /live  /ready  /v1/status  /v1/quote?path=/  /v1/ledger  /openapi.json  /mcp\n";
    return 0;
}

int printLedger() {
    std::ifstream input(statePath());
    if (!input) {
        std::cout << "no ledger at " << statePath().string() << '\n';
        return 0;
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    const auto state = gateway::core::parseGatewayState(buffer.str());
    std::cout << "pending " << state.pending.size() << "  verified " << state.verified_until.size() << "  refunds "
              << state.refunds.size() << '\n';
    for (const auto& item : state.pending) {
        std::cout << "pending  " << item.tx_hash << "  " << item.wallet_address << "  " << item.status << '\n';
    }
    for (const auto& item : state.verified_until) {
        std::cout << "verified " << item.tx_hash << "  " << item.wallet_address << "  " << item.endpoint_path << '\n';
    }
    for (const auto& item : state.refunds) {
        std::cout << "refund   " << item.tx_hash << "  " << item.wallet_address << "  " << item.reason << '\n';
    }
    return 0;
}

int importOpenApi(const std::filesystem::path& config_path) {
    gateway::core::Configuration configuration;
    if (loadValidated(config_path, configuration) != 0) {
        return 1;
    }
    if (configuration.openapi.backend_document.empty()) {
        std::cerr << "openapi.backend_document is empty\n";
        return 1;
    }
    auto backend = std::make_shared<gateway::core::BackendConnectionPool>();
    const auto catalog = gateway::core::loadOpenApiCatalog(configuration.openapi.backend_document, backend.get());
    if (!catalog.error.empty()) {
        std::cerr << catalog.error << '\n';
        return 1;
    }
    const auto endpoints =
        gateway::core::endpointsFromCatalog(catalog, configuration.openapi, configuration.default_endpoint);
    std::cout << gateway::core::catalogToToml(endpoints);
    return 0;
}

void printStartup(const gateway::core::Configuration& configuration, const std::string& wallet,
                  const std::filesystem::path& config_path) {
    const std::string host = configuration.server.listen_address == "0.0.0.0" ? "127.0.0.1"
                                                                              : configuration.server.listen_address;
    const char* scheme = configuration.server.tls_cert.empty() ? "http" : "https";
    std::cout << gateway::kProductName << ' ' << gateway::kVersion << " listening\n"
              << "  publisher  CTronik Studio software production\n"
              << "  author     Ivan Rovano · ctronikstudio@gmail.com\n"
              << "  license    GPL-3.0-only\n"
              << "  config     " << config_path.string() << '\n'
              << "  proxy      " << scheme << "://" << host << ':' << configuration.server.listen_port << '\n'
              << "  landing    " << scheme << "://" << host << ':' << configuration.server.listen_port << "/\n"
              << "  live       " << scheme << "://" << host << ':' << configuration.server.listen_port << "/live\n"
              << "  health     " << scheme << "://" << host << ':' << configuration.server.listen_port << "/health\n"
              << "  status     " << scheme << "://" << host << ':' << configuration.server.listen_port << "/v1/status\n"
              << "  wallet     " << wallet << '\n';
    if (configuration.lab.enabled) {
        std::cout << "  lab        identity, reputation, and payment hashes settle locally\n";
    }
    if (configuration.monitoring.prometheus_enabled && configuration.server.monitoring_port != 0) {
        std::cout << "  metrics    http://" << host << ':' << configuration.server.monitoring_port << "/metrics\n";
    }
    std::cout << "  stop       Ctrl+C\n"
              << "Protected paths need X-Agent-Signature and X-Agent-Wallet. Open the landing page for the route list.\n";
}

}  // namespace

int gateway::SynapseGateway::run(int argc, char** argv) {
    const CliOptions cli = parseCli(argc, argv);
    if (cli.command == CliCommand::Help) {
        std::cout << cliHelpText();
        return 0;
    }
    if (cli.command == CliCommand::Version) {
        std::cout << cliVersionText();
        return 0;
    }
    if (cli.command == CliCommand::Error) {
        std::cerr << cli.error << '\n';
        return 1;
    }
    if (cli.command == CliCommand::Healthcheck) {
        return gateway::http::probeLocalHealth(cli.health_port);
    }
    if (cli.command == CliCommand::Check) {
        bool valid = false;
        const std::string report = gateway::core::ConfigurationManager::checkFile(cli.config_path, valid);
        if (!valid) {
            std::cerr << report << std::endl;
            return 1;
        }
        std::cout << report;
        if (!cli.online) {
            return 0;
        }
        gateway::core::Configuration configuration;
        if (loadValidated(cli.config_path, configuration) != 0) {
            return 1;
        }
        bool online_ok = false;
        const std::string online = gateway::core::onlineCheckReport(configuration, online_ok);
        std::cout << online;
        return online_ok ? 0 : 1;
    }
    if (cli.command == CliCommand::Routes) {
        return printRoutes(cli.config_path);
    }
    if (cli.command == CliCommand::Ledger) {
        return printLedger();
    }
    if (cli.command == CliCommand::ImportOpenApi) {
        return importOpenApi(cli.config_path);
    }

    gateway::core::Configuration loaded;
    if (loadValidated(cli.config_path, loaded) != 0) {
        return 1;
    }

    auto configuration = std::make_shared<gateway::core::Configuration>(loaded);
    gateway::monitoring::Logger::initialize(configuration->monitoring.log_level);

    auto rpc = std::make_shared<gateway::blockchain::HttpRpcClient>();
    auto connector = std::make_shared<gateway::blockchain::BlockchainConnector>(
        configuration->networks, configuration->payment_wallet_seed, rpc, configuration->treasury_private_key,
        configuration->erc8004_abi);
    connector->setPaymentWalletOverride(configuration->payment_wallet_override);
    connector->initialize();
    gateway::blockchain::NetworkMonitor monitor(connector, std::chrono::seconds{10}, std::chrono::seconds{60});

    std::shared_ptr<gateway::blockchain::BlockchainQuery> chain = connector;
    std::shared_ptr<gateway::blockchain::LabChain> lab;
    if (configuration->lab.enabled) {
        lab = std::make_shared<gateway::blockchain::LabChain>(connector, configuration);
        chain = lab;
    }
    auto caching = std::make_shared<gateway::core::CachingChain>(chain);
    chain = caching;

    auto payment = std::make_shared<gateway::core::PaymentProcessor>(chain, configuration, statePath());
    auto identity = std::make_shared<gateway::core::IdentityVerifier>(chain);
    auto reputation = std::make_shared<gateway::core::ReputationChecker>(chain, configuration);
    auto metrics = std::make_shared<gateway::monitoring::MetricsCollector>();
    if (configuration->monitoring.prometheus_enabled && configuration->server.monitoring_port != 0) {
        metrics->initialize(configuration->server.monitoring_port);
    }
    auto backend = std::make_shared<gateway::core::BackendConnectionPool>();
    gateway::core::GatewayRouter router(configuration, payment, identity, reputation, chain, backend, metrics);
    auto webhook = std::make_shared<gateway::core::WebhookDispatcher>(backend, configuration);
    router.setWebhook(webhook);
    router.setAdminStore(adminPath());
    if (configuration->monitoring.opentelemetry_enabled && !configuration->monitoring.otlp_endpoint.empty()) {
        router.setSpanExporter(std::make_shared<gateway::monitoring::OtlpHttpExporter>(backend, configuration->monitoring.otlp_endpoint));
    } else if (configuration->monitoring.opentelemetry_enabled) {
        gateway::monitoring::Logger::warn("opentelemetry_enabled is set and otlp_endpoint is empty; spans stay local");
    }

    gateway::core::PaymentSubscriber subscriber(caching, payment, configuration, rpc);
    subscriber.start();

    gateway::http::HttpServer server(router, configuration->server);
    std::atomic<bool> watch_resources{configuration->monitoring.resource_warnings};
    std::thread resources;
    if (watch_resources.load()) {
        resources = std::thread([&] {
            while (watch_resources.load()) {
                const auto sample = gateway::platform::sampleResources();
                if (sample.available && (sample.cpu_percent >= 80.0 || sample.memory_percent >= 80.0)) {
                    gateway::monitoring::Logger::warn("resource usage cpu=" + std::to_string(sample.cpu_percent) +
                                                      "% memory=" + std::to_string(sample.memory_percent) + "%");
                }
                std::this_thread::sleep_for(std::chrono::seconds{10});
            }
        });
    }

    auto watcher = gateway::core::ConfigurationManager::watchForChanges(
        cli.config_path, [&](gateway::core::Configuration updated) {
            gateway::core::ConfigurationManager::applyRuntimeEnvironment(updated);
            gateway::core::loadAdminOverlay(updated, adminPath());
            auto next = std::make_shared<gateway::core::Configuration>(std::move(updated));
            const auto previous_port = configuration->server.listen_port;
            configuration = next;
            router.applyConfiguration(next);
            subscriber.updateConfiguration(next);
            if (lab) {
                lab->updateConfiguration(next);
            }
            if (next->server.listen_port != previous_port) {
                server.reloadListen(next->server);
                gateway::monitoring::Logger::info("listen port reload added the new port; restart to drop the old one");
            }
        });

    printStartup(*configuration, connector->paymentWallet(), cli.config_path);
    gateway::monitoring::Logger::info("SynapseGateway listening, payment wallet " + connector->paymentWallet());
    server.run();
    subscriber.stop();
    watch_resources.store(false);
    if (resources.joinable()) {
        resources.join();
    }
    return 0;
}

int main(int argc, char** argv) {
    return gateway::SynapseGateway::run(argc, argv);
}
