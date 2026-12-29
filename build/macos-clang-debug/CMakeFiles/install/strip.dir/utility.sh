set -e

cd /Users/ctronikstudio/Projects/SynapseGateway/build/macos-clang-debug
/Applications/CMake.app/Contents/bin/cmake -DCMAKE_INSTALL_DO_STRIP=1 -P cmake_install.cmake
