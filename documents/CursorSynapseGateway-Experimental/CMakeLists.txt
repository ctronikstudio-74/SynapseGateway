cmake_minimum_required(VERSION 3.20)
project(AgentGW VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

include(FetchContent)

FetchContent_Declare(
  nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.11.3
)
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(
  cpp_httplib
  GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
  GIT_TAG v0.18.3
)
FetchContent_MakeAvailable(cpp_httplib)

add_library(agentgw_core
  src/base64.cpp
  src/config.cpp
  src/erc8004/agent_card.cpp
  src/x402/protocol.cpp
  src/gateway.cpp
)
target_include_directories(agentgw_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${cpp_httplib_SOURCE_DIR}
)
target_link_libraries(agentgw_core PUBLIC nlohmann_json::nlohmann_json)

if(WIN32)
  target_link_libraries(agentgw_core PUBLIC ws2_32)
endif()

add_executable(agentgw src/main.cpp)
target_link_libraries(agentgw PRIVATE agentgw_core)

add_executable(agentgw_tests
  tests/test_agent_card.cpp
  tests/test_x402.cpp
)
target_link_libraries(agentgw_tests PRIVATE agentgw_core)

enable_testing()
add_test(NAME agentgw_unit COMMAND agentgw_tests)
