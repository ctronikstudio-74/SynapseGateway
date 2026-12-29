#include "gateway/cli.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace {

gateway::CliOptions parse(std::initializer_list<const char*> args) {
    std::vector<std::string> storage;
    storage.emplace_back("SynapseGateway");
    for (const char* arg : args) {
        storage.emplace_back(arg);
    }
    std::vector<char*> argv;
    argv.reserve(storage.size());
    for (std::string& value : storage) {
        argv.push_back(value.data());
    }
    return gateway::parseCli(static_cast<int>(argv.size()), argv.data());
}

}  // namespace

TEST(CliTest, DefaultRunUsesTheDevelopmentConfig) {
    const auto options = parse({});
    EXPECT_EQ(options.command, gateway::CliCommand::Run);
    EXPECT_EQ(options.config_path, std::filesystem::path("config/gateway.dev.toml"));
}

TEST(CliTest, HelpVersionAndUnknownFlags) {
    EXPECT_EQ(parse({"--help"}).command, gateway::CliCommand::Help);
    EXPECT_EQ(parse({"-h"}).command, gateway::CliCommand::Help);
    EXPECT_EQ(parse({"--version"}).command, gateway::CliCommand::Version);
    const auto unknown = parse({"--nope"});
    EXPECT_EQ(unknown.command, gateway::CliCommand::Error);
    EXPECT_NE(unknown.error.find("--help"), std::string::npos);
}

TEST(CliTest, CheckRoutesAndExplicitConfig) {
    const auto check = parse({"check", "config/gateway.example.toml"});
    EXPECT_EQ(check.command, gateway::CliCommand::Check);
    EXPECT_EQ(check.config_path, std::filesystem::path("config/gateway.example.toml"));

    const auto routes = parse({"routes", "--config", "config/gateway.dev.toml"});
    EXPECT_EQ(routes.command, gateway::CliCommand::Routes);
    EXPECT_EQ(routes.config_path, std::filesystem::path("config/gateway.dev.toml"));

    const auto run = parse({"config/gateway.prod.toml"});
    EXPECT_EQ(run.command, gateway::CliCommand::Run);
    EXPECT_EQ(run.config_path, std::filesystem::path("config/gateway.prod.toml"));
}

TEST(CliTest, HealthcheckPort) {
    const auto probe = parse({"healthcheck", "9090"});
    EXPECT_EQ(probe.command, gateway::CliCommand::Healthcheck);
    EXPECT_EQ(probe.health_port, 9090);
    EXPECT_EQ(parse({"healthcheck", "0"}).command, gateway::CliCommand::Error);
}

TEST(CliTest, HelpTextNamesThePublicCommands) {
    const std::string help = gateway::cliHelpText();
    EXPECT_NE(help.find("check"), std::string::npos);
    EXPECT_NE(help.find("routes"), std::string::npos);
    EXPECT_NE(help.find("ledger"), std::string::npos);
    EXPECT_NE(help.find("examples/demo_backend.py"), std::string::npos);

    const auto online = parse({"check", "--online", "config/gateway.dev.toml"});
    EXPECT_EQ(online.command, gateway::CliCommand::Check);
    EXPECT_TRUE(online.online);
    EXPECT_EQ(parse({"ledger"}).command, gateway::CliCommand::Ledger);
    EXPECT_EQ(parse({"import-openapi"}).command, gateway::CliCommand::ImportOpenApi);
}
