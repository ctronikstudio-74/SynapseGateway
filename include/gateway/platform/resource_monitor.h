#pragma once

namespace gateway::platform {

struct ResourceSample {
    double cpu_percent = 0.0;
    double memory_percent = 0.0;
    bool available = false;
};

/**
 * @brief Sample process CPU and host memory usage.
 *
 * The implementation lives in a platform file. Domain headers do not include
 * operating-system APIs.
 */
[[nodiscard]] ResourceSample sampleResources();

}  // namespace gateway::platform
