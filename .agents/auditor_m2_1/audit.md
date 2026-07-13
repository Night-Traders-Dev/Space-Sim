# Forensic Audit Report

**Work Product**: Space-Sim Milestone 2 Implementation
**Profile**: General Project
**Verdict**: CLEAN

### Phase Results
- **Hardcoded Output Detection**: PASS — Verified `src/main.cpp`, `src/ParticleSystem.cpp`, and GLSL compute shaders. All particle configurations, coordinates, and statistics are dynamically computed or integrates standard inputs; no pre-baked expected results exist in the codebase.
- **Facade Detection**: PASS — All Vulkan compute pipelines (`quadtreeInitPipeline`, `quadtreeInsertPipeline`, `quadtreeSummarizePipeline`, `particleBHPipeline`) are genuinely instantiated. All corresponding compute shaders are fully implemented with active logic.
- **Vulkan Pipeline Circumvention Check**: PASS — Verified that the application runs real Vulkan queue submissions, dispatches, memory barriers (compute-to-compute and compute-to-transfer), copies GPU buffer data to staging buffers (`vkCmdCopyBuffer`), waits on fences (`vkWaitForFences`), maps device memory (`vkMapMemory`), and retrieves the data to verify particle positions and counts.
- **Pre-populated Artifact Detection**: PASS — No pre-populated log or output files were found in the repository.
- **Dependency Audit**: PASS — The external libraries used (GLFW, GLM, ImGui) are auxiliary helper libraries. The core GPU Barnes-Hut algorithm and tree construction are written fully from scratch in Vulkan host C++ and GLSL compute shaders.

### Evidence

#### 1. Host compute dispatch sequence with GPU memory barriers (`src/ParticleSystem.cpp`):
```cpp
void ParticleSystem::compute(VkCommandBuffer cmd, float dt, float gravity, float damping, uint32_t activeParticles, float mouseX, float mouseY, float mouseMass) {
    ...
    // Pass 1: Clear/Init
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, quadtreeInitPipeline);
    vkCmdDispatch(cmd, 1, 1, 1);
    
    // Barrier 1: Init -> Insert
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier1, 0, nullptr, 0, nullptr);
    
    // Pass 2: Insert
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, quadtreeInsertPipeline);
    vkCmdDispatch(cmd, (activeParticles + 255) / 256, 1, 1);
    
    // Barrier 2: Insert -> Summarize
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier2, 0, nullptr, 0, nullptr);
    
    // Pass 3: Summarize
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, quadtreeSummarizePipeline);
    vkCmdDispatch(cmd, (2000000 + 255) / 256, 1, 1);
    
    // Barrier 3: Summarize -> Physics
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier3, 0, nullptr, 0, nullptr);
    
    // Pass 4: Physics/Barnes-Hut Gravity Integration
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, particleBHPipeline);
    vkCmdDispatch(cmd, (activeParticles + 255) / 256, 1, 1);
}
```

#### 2. Headless execution staging copy and memory mapping (`src/main.cpp`):
```cpp
        // Host staging & logging
        VkBuffer stagingBuffer;
        VkDeviceMemory stagingBufferMemory;
        VkDeviceSize particleBufferSize = sizeof(Particle) * g_ParticleCount;

        g_ParticleSystem.createBuffer(
            particleBufferSize, 
            VK_BUFFER_USAGE_TRANSFER_DST_BIT, 
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
            stagingBuffer, 
            stagingBufferMemory
        );
        ...
        // Barrier to ensure compute writes are finished before transfer reads
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &computeToTransferBarrier, 0, nullptr, 0, nullptr);

        vkCmdCopyBuffer(cmd, g_ParticleSystem.getParticleBuffer(), stagingBuffer, 1, &copyRegion);
        ...
        err = vkQueueSubmit(g_Queue, 1, &copySubmit, fence);
        err = vkWaitForFences(g_Device, 1, &fence, VK_TRUE, UINT64_MAX);
        ...
        err = vkMapMemory(g_Device, stagingBufferMemory, 0, particleBufferSize, 0, &mappedData);
        ...
        Particle* particles = static_cast<Particle*>(mappedData);
```

#### 3. Lock-free GPU tree building using atomics (`src/shaders/quadtree_insert.comp`):
```glsl
        // Case 3: Occupied leaf node (val >= 0)
        if (val >= 0) {
            // Attempt to split by changing leaf to internal (-2)
            int oldVal = atomicCompSwap(nodes[curr].particleIndex, val, -2);
            if (oldVal == val) {
                // We locked the node! Allocate 4 children
                uint newBase = atomicAdd(nodeCounter, 4);
                ...
```
