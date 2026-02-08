#!/bin/bash
# Build script for MIMXRT1060-EVK BSP

set -e

BUILD_TYPE=${1:-flexspi_nor_debug}
BUILD_DIR="build/${BUILD_TYPE}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

echo "=== MIMXRT1060-EVK BSP Build ==="
echo "Build type: ${BUILD_TYPE}"
echo ""

# Create build directory
mkdir -p ${BUILD_DIR}
cd ${BUILD_DIR}

# Configure with ARM toolchain
cmake ../.. \
    -DCMAKE_TOOLCHAIN_FILE=${SCRIPT_DIR}/armgcc/toolchain.cmake \
    -DCMAKE_BUILD_TYPE=${BUILD_TYPE}

# Build
make -j$(nproc)

echo ""
echo "=== Build Complete ==="
echo "Output: ${BUILD_DIR}/mimxrt1060-evk-demo.elf"
