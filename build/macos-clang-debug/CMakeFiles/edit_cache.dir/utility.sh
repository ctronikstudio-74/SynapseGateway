set -e

cd /Users/ctronikstudio/Projects/SynapseGateway/build/macos-clang-debug
/Applications/CMake.app/Contents/bin/ccmake -S$(CMAKE_SOURCE_DIR) -B$(CMAKE_BINARY_DIR)
