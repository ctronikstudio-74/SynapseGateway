set -e

cd /Users/ctronikstudio/Projects/SynapseGateway/build/macos-clang-debug
/Applications/CMake.app/Contents/bin/cmake -DCMAKE_INSTALL_LOCAL_ONLY=1 -P cmake_install.cmake
