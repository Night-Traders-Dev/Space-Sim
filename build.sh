#!/bin/bash
set -e

# Commands:
# ./build.sh clean
# ./build.sh build
# ./build.sh debug     # Build with debug symbols, validation layers, debug logging
# ./build.sh run
# ./build.sh all (clean, build, run)

CMD=${1:-all}
BUILD_TYPE=${2:-Release}

if [ "$CMD" = "clean" ] || [ "$CMD" = "all" ]; then
    echo "Cleaning build directory..."
    rm -rf build/
fi

if [ "$CMD" = "build" ] || [ "$CMD" = "debug" ] || [ "$CMD" = "all" ]; then
    if [ "$CMD" = "debug" ]; then
        BUILD_TYPE="Debug"
        echo "=== DEBUG BUILD ==="
        echo "Building with debug symbols, Vulkan validation, debug logging"
    fi
    
    echo "Compiling shaders..."
    mkdir -p build/shaders
    GLSLC_FLAGS=""
    if [ "$BUILD_TYPE" = "Debug" ]; then
        GLSLC_FLAGS="-g -O0"
    fi
    
    glslc $GLSLC_FLAGS src/shaders/particle.comp -o build/shaders/particle.comp.spv
    glslc $GLSLC_FLAGS src/shaders/octree_reset.comp -o build/shaders/octree_reset.comp.spv
    glslc $GLSLC_FLAGS src/shaders/octree_insert.comp -o build/shaders/octree_insert.comp.spv
    glslc $GLSLC_FLAGS src/shaders/octree_summarize.comp -o build/shaders/octree_summarize.comp.spv
    glslc $GLSLC_FLAGS src/shaders/particle_bh.comp -o build/shaders/particle_bh.comp.spv
    glslc $GLSLC_FLAGS src/shaders/particle.vert -o build/shaders/particle.vert.spv
    glslc $GLSLC_FLAGS src/shaders/particle.frag -o build/shaders/particle.frag.spv
    glslc $GLSLC_FLAGS src/shaders/grid.vert -o build/shaders/grid.vert.spv
    glslc $GLSLC_FLAGS src/shaders/grid.frag -o build/shaders/grid.frag.spv
    
    echo "Configuring CMake ($BUILD_TYPE)..."
    cmake -B build -S . -DCMAKE_BUILD_TYPE=$BUILD_TYPE
    echo "Building project..."
    cmake --build build -j$(nproc)
fi

if [ "$CMD" = "run" ] || [ "$CMD" = "all" ]; then
    echo "Running Simulation..."
    ./build/SpaceSim
fi

if [ "$CMD" = "debug" ]; then
    echo "Running Debug Simulation with validation layers..."
    VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation ./build/SpaceSim
fi
