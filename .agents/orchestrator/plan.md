# Project Plan: GPU Barnes-Hut Refactoring

We are tasked with refactoring the Space-Sim N-body sandbox engine to use a dynamic GPU Barnes-Hut quadtree algorithm in Vulkan for O(N log N) performance, allowing up to 1,000,000 particles at 60 FPS.

## Design Strategy

1. **Vulkan Dynamic Quadtree Build on GPU**:
   - Since Barnes-Hut requires a tree structure, we will build a quadtree entirely on the GPU.
   - We will allocate two key buffers:
     - **Node Buffer**: Represents the nodes of the quadtree. Each node will contain:
       - `vec4 centerOfMass`: x, y of the center of mass, and z = total mass, w = padding/mass.
       - `int children[4]`: Indices of the child nodes in the Node Buffer. Index -1 indicates no child.
       - `int particleIndex`: Index of the particle if it's a leaf node. Index -1 if it's internal or empty.
     - **Counter/Global Buffer**: An atomic counter to allocate nodes dynamically, and to keep track of tree building parameters (e.g. tree depth, node count).
   - In each frame, before gravity is computed:
     - Clear the quadtree buffers (reset node count to 1, reset root node).
     - Each particle is inserted into the quadtree by a thread. The thread traverses down from the root, finds the leaf cell, and inserts the particle. If the cell is already occupied by another particle, we dynamically allocate 4 children and reinsert both particles.
     - Bottom-Up Reduction: Compute the center of mass and total mass of each internal node.
2. **Force Calculation & Traversal**:
   - The force computation shader `particle.comp` will traverse the quadtree.
   - We will use the Multipole Acceptance Criterion (MAC) with a configurable `theta` parameter (e.g. 0.5) to decide when to approximate a node as a single point mass.
   - Collision detection will also be done during tree traversal.

## Milestones

1. **Milestone 1: Exploration and Design**:
   - Investigate existing Vulkan setup, shader compilation, and performance bottlenecks.
   - Design the GPU Barnes-Hut quadtree buffer layout and tree construction algorithms.
   - Produce a detailed design document.
2. **Milestone 2: C++ Host and Vulkan Pipeline Refactoring**:
   - Modify `ParticleSystem.hpp` and `ParticleSystem.cpp` to create and manage the Quadtree buffers (Node Buffer, Allocation Counter).
   - Set up the compute pipelines for tree clear, tree build, and tree reduction.
   - Update descriptor sets to bind these new buffers.
3. **Milestone 3: GPU Quadtree Construction & Reduction Shaders**:
   - Implement compute shaders for clearing the tree.
   - Implement the tree-building shader using atomic operations.
   - Implement the bottom-up or parallel reduction shader to calculate node masses and centers of mass.
4. **Milestone 4: Gravity & Physics Shader Refactoring**:
   - Refactor `particle.comp` to traverse the quadtree instead of doing the O(N^2) double-loop.
   - Implement the MAC approximation.
   - Integrate collision detection during tree traversal.
5. **Milestone 5: Verification & Optimization**:
   - Validate using Vulkan validation layers.
   - Measure frame rate at 1,000,000 particles to verify 60 FPS target.
   - Run adversarial testing and ensure correctness of the simulation.

## Future Realism Features Backlog
Once the GPU Barnes-Hut quadtree core architecture is fully stabilized and working, we will proceed with:
1. **Roche Limits & Ring Systems**: Particle fragmentation of particles getting too close to massive bodies.
2. **SPH (Smoothed-Particle Hydrodynamics)**: Fluid physics simulation for gas and nebulas.
3. **Doppler Shift Rendering**: Color particles (Redshift/Blueshift) based on relative velocities.
4. **Star Life Cycles & Supernovas**: Enable massive particles to form stars, age, and collapse in supernovas.
5. **General Relativity**: Simulation of Space-Time Curvature and Gravitational Lensing.

