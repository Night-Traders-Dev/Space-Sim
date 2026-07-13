#!/bin/bash
set -e

# Commands:
# ./build.sh clean
# ./build.sh build
# ./build.sh run
# ./build.sh all (clean, build, run)

CMD=${1:-all}

if [ "$CMD" = "clean" ] || [ "$CMD" = "all" ]; then
    echo "Cleaning build directory..."
    rm -rf build/
fi

if [ "$CMD" = "build" ] || [ "$CMD" = "all" ]; then
    echo "Compiling shaders..."
    mkdir -p build/shaders
    glslc src/shaders/particle.comp -o build/shaders/particle.comp.spv
    glslc src/shaders/octree_reset.comp -o build/shaders/octree_reset.comp.spv
    glslc src/shaders/octree_insert.comp -o build/shaders/octree_insert.comp.spv
    glslc src/shaders/octree_summarize.comp -o build/shaders/octree_summarize.comp.spv
    glslc src/shaders/particle_bh.comp -o build/shaders/particle_bh.comp.spv
    glslc src/shaders/particle.vert -o build/shaders/particle.vert.spv
    glslc src/shaders/particle.frag -o build/shaders/particle.frag.spv
    glslc src/shaders/grid.vert -o build/shaders/grid.vert.spv
    glslc src/shaders/grid.frag -o build/shaders/grid.frag.spv
    
    echo "Configuring CMake..."
    cmake -B build -S .
    echo "Building project..."
    cmake --build build -j$(nproc)
fi

if [ "$CMD" = "run" ] || [ "$CMD" = "all" ]; then
    echo "Running Simulation..."
    ./build/SpaceSim
fi
