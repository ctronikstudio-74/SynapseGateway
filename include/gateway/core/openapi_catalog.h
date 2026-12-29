#pragma once

#include "gateway/core/Configuration.h"
#include "gateway/core/backend_client.h"

#include <nlohmann/json.hpp>

#include <memory>
#include <string>
#include <vector>

namespace gateway::core {

struct OpenApiOperation {
    std::string method;
    std::string path;
    std::string operation_id;
    std::string summary;
};

struct OpenApiCatalog {
    std::vector<OpenApiOperation> operations;
    std::string source;
    std::string error;
};

[[nodiscard]] OpenApiCatalog loadOpenApiCatalog(const std::string& document,
                                                BackendClient* backend = nullptr);
[[nodiscard]] std::vector<EndpointConfig> endpointsFromCatalog(const OpenApiCatalog& catalog,
                                                               const OpenApiConfig& defaults,
                                                               const EndpointConfig& template_endpoint);
void mergeImportedEndpoints(Configuration& config, const std::vector<EndpointConfig>& imported);
[[nodiscard]] nlohmann::json catalogTools(const OpenApiCatalog& catalog, const Configuration& config, const std::string& wallet);
[[nodiscard]] std::string catalogToToml(const std::vector<EndpointConfig>& endpoints);

}  // namespace gateway::core
