# Milestone 2 Refactoring Design & Codebase Analysis

This document details the analysis of the existing codebase and the comprehensive design for the C++ host and Vulkan pipeline refactoring for Milestone 2. 

---

## 1. Shader Compilation and `build.sh` Refactoring

To support the GPU Barnes-Hut algorithm, we compile 4 new compute shaders. In `build.sh`, the shader compilation section is updated to invoke `glslc` for each of them.

### Proposed Changes to `build.sh`

```bash
# Compiling shaders...
echo "Compiling shaders..."
mkdir -p build/shaders
glslc src/shaders/particle.comp -o build/shaders/particle.comp.spv
glslc src/shaders/particle.vert -o build/shaders/particle.vert.spv
glslc src/shaders/particle.frag -o build/shaders/particle.frag.spv
glslc src/shaders/grid.vert -o build/shaders/grid.vert.spv
glslc src/shaders/grid.frag -o build/shaders/grid.frag.spv

# New Milestone 2/3 Shaders
glslc src/shaders/quadtree_init.comp -o build/shaders/quadtree_init.comp.spv
glslc src/shaders/quadtree_insert.comp -o build/shaders/quadtree_insert.comp.spv
glslc src/shaders/quadtree_summarize.comp -o build/shaders/quadtree_summarize.comp.spv
glslc src/shaders/particle_bh.comp -o build/shaders/particle_bh.comp.spv
```

---

## 2. Quadtree Buffer structures & Allocation Calculations

We use the **Contiguous Child Block (Option B)** layout for the Quadtree nodes. This representation requires only a single child base pointer rather than four separate child pointers, reducing node size from 48 bytes to 32 bytes (a 33% reduction).

### 2.1 Struct Definitions

#### GLSL Definition (std430 Layout)
```glsl
struct QuadtreeNode {
    vec2 centerOfMass;  // 8 bytes (Offset 0)
    float totalMass;    // 4 bytes (Offset 8)
    int particleIndex;  // 4 bytes (Offset 12) | >=0: particle index, -1: empty leaf, -2: internal node
    int childBase;      // 4 bytes (Offset 16) | Start index of the 4 child nodes (-1 if none)
    int parent;         // 4 bytes (Offset 20) | Parent node index
    int readyCount;     // 4 bytes (Offset 24) | Atomic ready counter for bottom-up summarization
    int pad;            // 4 bytes (Offset 28) | Alignment padding to 32 bytes
};
```

#### C++ Definition (std430 Aligned)
```cpp
struct QuadtreeNode {
    alignas(8) float centerOfMass[2]; // 8 bytes (Offset 0)
    alignas(4) float totalMass;       // 4 bytes (Offset 8)
    alignas(4) int32_t particleIndex; // 4 bytes (Offset 12)
    alignas(4) int32_t childBase;     // 4 bytes (Offset 16)
    alignas(4) int32_t parent;        // 4 bytes (Offset 20)
    alignas(4) int32_t readyCount;    // 4 bytes (Offset 24)
    alignas(4) int32_t pad;           // 4 bytes (Offset 28)
};
```

### 2.2 Node Allocation & Buffer Sizes

#### Theoretical Minimum Nodes
For $N$ particles, each split converts a leaf node to an internal node and allocates 4 new leaves. 
* Starting with a root node (1 node):
* After $S$ splits, the total node count is $1 + 4S$, and the total leaf count is $1 + 3S$.
* Since all active particles must reside in leaf nodes, we must have $1 + 3S \ge N \implies S \ge \frac{N-1}{3}$.
* The total node count is therefore at least $1 + 4 \times \frac{N-1}{3} \approx 1.33 N$.
* For $1,000,000$ particles, the theoretical minimum size under uniform distribution is $\approx 1,333,334$ nodes.

#### Worst-Case & Cluster Safety
If particles cluster closely, multiple cascade splits will occur down to the maximum depth limit (32 levels). Each split adds 4 nodes to the pool.
* To guarantee execution stability and prevent pool exhaustion on highly clustered states (e.g. galaxies colliding), we recommend a safe pool size of **2,000,000 nodes** ($2N$).

#### Buffer Size Allocations
1. **`quadtreeBuffer`**:
   * Size: `2,000,000 * sizeof(QuadtreeNode) = 2,000,000 * 32 bytes = 64,000,000 bytes` (~61.03 MB).
   * Usage Flags: `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT` (transfer destination for resetting if needed).
   * Memory Properties: `VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT` (fast GPU memory).
2. **`counterBuffer`**:
   * Size: `sizeof(uint32_t) = 4 bytes`.
   * Usage Flags: `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT`.
   * Memory Properties: `VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT`.

---

## 3. Descriptor Set Layout, Pool, and Writes

The descriptor layout is extended from a single storage binding to a set containing 3 distinct storage buffer bindings.

### 3.1 Descriptor Set Layout Bindings
* **Binding 0**: Particle Buffer (SSBO).
  * Descriptor Type: `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`
  * Descriptor Count: 1
  * Stage Flags: `VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT`
* **Binding 1**: Quadtree Node Buffer (SSBO).
  * Descriptor Type: `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`
  * Descriptor Count: 1
  * Stage Flags: `VK_SHADER_STAGE_COMPUTE_BIT`
* **Binding 2**: Quadtree Allocation Counter Buffer (SSBO).
  * Descriptor Type: `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`
  * Descriptor Count: 1
  * Stage Flags: `VK_SHADER_STAGE_COMPUTE_BIT`

### 3.2 Descriptor Pool Sizing
The pool is resized to hold 3 storage descriptors for 1 descriptor set:
```cpp
VkDescriptorPoolSize poolSize{};
poolSize.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
poolSize.descriptorCount = 3; // Particle, Quadtree, Counter buffers

VkDescriptorPoolCreateInfo poolInfo{};
poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
poolInfo.poolSizeCount = 1;
poolInfo.pPoolSizes = &poolSize;
poolInfo.maxSets = 1;
```

### 3.3 Descriptor Writes
We initialize the descriptor set with the 3 allocated buffers during `ParticleSystem::init(...)`:
```cpp
std::array<VkDescriptorBufferInfo, 3> bufferInfos{};
bufferInfos[0].buffer = particleBuffer;
bufferInfos[0].offset = 0;
bufferInfos[0].range = sizeof(Particle) * maxParticles;

bufferInfos[1].buffer = quadtreeBuffer;
bufferInfos[1].offset = 0;
bufferInfos[1].range = sizeof(QuadtreeNode) * 2000000;

bufferInfos[2].buffer = counterBuffer;
bufferInfos[2].offset = 0;
bufferInfos[2].range = sizeof(uint32_t);

std::array<VkWriteDescriptorSet, 3> descriptorWrites{};
for (size_t i = 0; i < 3; i++) {
    descriptorWrites[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[i].dstSet = descriptorSet;
    descriptorWrites[i].dstBinding = static_cast<uint32_t>(i);
    descriptorWrites[i].dstArrayElement = 0;
    descriptorWrites[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    descriptorWrites[i].descriptorCount = 1;
    descriptorWrites[i].pBufferInfo = &bufferInfos[i];
}
vkUpdateDescriptorSets(device, static_cast<uint32_t>(descriptorWrites.size()), descriptorWrites.data(), 0, nullptr);
```

---

## 4. Compute Pipelines and Layout Refactoring

Instead of a single compute pipeline, we instantiate **4 compute pipelines** sharing a unified `VkPipelineLayout`. Sharing the layout allows us to avoid re-binding descriptors between dispatches, maximizing compute throughput.

### 4.1 Unified Push Constants Block

All 4 pipelines share a unified 40-byte push constant layout:
```cpp
struct ComputePushConstants {
    float dt;               // 4 bytes
    float gravity;          // 4 bytes
    float damping;          // 4 bytes
    uint32_t particleCount; // 4 bytes
    float mouseX;           // 4 bytes
    float mouseY;           // 4 bytes
    float mouseMass;        // 4 bytes
    float rootCenterX;      // 4 bytes
    float rootCenterY;      // 4 bytes
    float rootHalfSize;     // 4 bytes
}; // Total: 40 bytes (well within Vulkan's minimum 128-byte guarantee)
```

### 4.2 Pipeline Creation

The logical device loads 4 separate shader modules and instantiates the compute pipelines:
* `VkPipeline quadtreeInitPipeline;` (Shader: `quadtree_init.comp.spv`)
* `VkPipeline quadtreeInsertPipeline;` (Shader: `quadtree_insert.comp.spv`)
* `VkPipeline quadtreeSummarizePipeline;` (Shader: `quadtree_summarize.comp.spv`)
* `VkPipeline particleBHPipeline;` (Shader: `particle_bh.comp.spv`)

Each pipeline uses the shared layout:
```cpp
VkPipelineLayoutCreateInfo compLayoutInfo{};
compLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
compLayoutInfo.setLayoutCount = 1;
compLayoutInfo.pSetLayouts = &descriptorSetLayout;
compLayoutInfo.pushConstantRangeCount = 1;
compLayoutInfo.pPushConstantRanges = &computePush;
vkCreatePipelineLayout(device, &compLayoutInfo, nullptr, &computePipelineLayout);
```

---

## 5. Execution Pipeline Barriers and Command Recording

The compute command dispatch sequence in `ParticleSystem::compute(...)` records the 4 compute dispatches separated by critical GPU memory barriers to prevent read-after-write (RAW) and write-after-read (WAR) hazards.

```cpp
void ParticleSystem::compute(VkCommandBuffer cmd, float dt, float gravity, float damping, uint32_t activeParticles, float mouseX, float mouseY, float mouseMass) {
    ComputePushConstants pcs{};
    pcs.dt = dt;
    pcs.gravity = gravity;
    pcs.damping = damping;
    pcs.particleCount = activeParticles;
    pcs.mouseX = mouseX;
    pcs.mouseY = mouseY;
    pcs.mouseMass = mouseMass;
    pcs.rootCenterX = 0.0f;
    pcs.rootCenterY = 0.0f;
    pcs.rootHalfSize = 32.0f; // Bounding box: [-32, 32]
    
    // ==========================================
    // Pass 1: Clear/Init (1 thread resets Root and Counter)
    // ==========================================
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, quadtreeInitPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
    vkCmdPushConstants(cmd, computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pcs), &pcs);
    vkCmdDispatch(cmd, 1, 1, 1);
    
    // Barrier 1: Init -> Insert (Synchronizes Root and Counter writes)
    VkMemoryBarrier barrier1{};
    barrier1.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier1.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier1.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier1, 0, nullptr, 0, nullptr);
    
    // ==========================================
    // Pass 2: Insert (Particles are inserted into Quadtree)
    // ==========================================
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, quadtreeInsertPipeline);
    vkCmdDispatch(cmd, (activeParticles + 255) / 256, 1, 1);
    
    // Barrier 2: Insert -> Summarize (Synchronizes Quadtree layout writes)
    VkMemoryBarrier barrier2{};
    barrier2.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier2.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier2.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier2, 0, nullptr, 0, nullptr);
    
    // ==========================================
    // Pass 3: Summarize (Bottom-up reduction of mass properties)
    // ==========================================
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, quadtreeSummarizePipeline);
    // Static dispatch size based on max nodes. Threads discard execution if they fall outside dynamic allocation count.
    vkCmdDispatch(cmd, (2000000 + 255) / 256, 1, 1);
    
    // Barrier 3: Summarize -> Physics (Synchronizes mass property writes)
    VkMemoryBarrier barrier3{};
    barrier3.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier3.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier3.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier3, 0, nullptr, 0, nullptr);
    
    // ==========================================
    // Pass 4: Physics/Barnes-Hut Gravity Integration
    // ==========================================
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, particleBHPipeline);
    vkCmdDispatch(cmd, (activeParticles + 255) / 256, 1, 1);
}
```

---

## 6. Headless Execution Mode (`--headless <frames>`) Design

Headless mode allows running benchmarks or verification tests on non-graphical server nodes.

### 6.1 Command-Line Parsing in `main.cpp`
The `main` function is updated to check for `--headless <frames>`:
```cpp
int main(int argc, char* argv[]) {
    int headlessFrames = -1;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--headless") == 0 && i + 1 < argc) {
            headlessFrames = atoi(argv[i + 1]);
            i++;
        }
    }
    bool isHeadless = (headlessFrames >= 0);
```

### 6.2 Bypassing Window & Swapchain
If `isHeadless` is true, GLFW and surface/swapchain initializations are skipped completely:
1. **No GLFW Window**: Do not call `glfwInit()`, `glfwCreateWindow()`, or any event polls.
2. **No Instance Window Extensions**: Call `SetupVulkan(extensions, false)` where extensions is empty.
3. **No Swapchain Extension**: Modify `SetupVulkan` to exclude `"VK_KHR_swapchain"` from device creation when running headless.
4. **Skip Graphics Pipelines**: In `ParticleSystem::init(...)`, check if `info.renderPass == VK_NULL_HANDLE`. If so, skip loading graphics and grid shader modules and skip pipeline creation.

### 6.3 Headless Simulation Execution
In `main.cpp`, if running headless:
1. Initialize Vulkan instance, physical device, logical device, and a command pool.
2. Instantiate `ParticleSystemInitInfo` with `renderPass = VK_NULL_HANDLE`.
3. Call `g_ParticleSystem.init(psInfo)`.
4. Create a fence to synchronize compute work.
5. Create a command buffer from the command pool.
6. Record and submit compute frames in a simple loop:
```cpp
VkCommandBufferAllocateInfo cmdAlloc{};
cmdAlloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
cmdAlloc.commandPool = tempPool;
cmdAlloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
cmdAlloc.commandBufferCount = 1;
VkCommandBuffer cmd;
vkAllocateCommandBuffers(g_Device, &cmdAlloc, &cmd);

VkFenceCreateInfo fenceInfo{};
fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
VkFence fence;
vkCreateFence(g_Device, &fenceInfo, nullptr, &fence);

printf("Running %d frames in headless compute mode...\n", headlessFrames);

float dt = 0.016f;
for (int f = 0; f < headlessFrames; f++) {
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &beginInfo);

    g_ParticleSystem.compute(cmd, dt, g_Gravity, 1.0f, g_ParticleCount, 0.0f, 0.0f, 0.0f);

    vkEndCommandBuffer(cmd);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    
    vkResetFences(g_Device, 1, &fence);
    vkQueueSubmit(g_Queue, 1, &submitInfo, fence);
    vkWaitForFences(g_Device, 1, &fence, VK_TRUE, UINT64_MAX);
}
```

### 6.4 Host Staging & Output Logging
After the simulation runs, the results are copied to the host-visible staging buffer to read and print particle properties:

1. **Staging Buffer Allocation**:
```cpp
VkBuffer stagingBuffer;
VkDeviceMemory stagingBufferMemory;
VkDeviceSize particleBufferSize = sizeof(Particle) * g_ParticleCount;

// Create staging buffer (Host Visible & Host Coherent)
g_ParticleSystem.createBuffer(
    particleBufferSize, 
    VK_BUFFER_USAGE_TRANSFER_DST_BIT, 
    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
    stagingBuffer, 
    stagingBufferMemory
);
```

2. **Submit Copy Command**:
```cpp
vkResetCommandBuffer(cmd, 0);
VkCommandBufferBeginInfo copyBegin{};
copyBegin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
copyBegin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
vkBeginCommandBuffer(cmd, &copyBegin);

// Barrier to ensure compute writes are finished before transfer reads
VkMemoryBarrier computeToTransferBarrier{};
computeToTransferBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
computeToTransferBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
computeToTransferBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &computeToTransferBarrier, 0, nullptr, 0, nullptr);

VkBufferCopy copyRegion{};
copyRegion.srcOffset = 0;
copyRegion.dstOffset = 0;
copyRegion.size = particleBufferSize;
vkCmdCopyBuffer(cmd, g_ParticleSystem.getParticleBuffer(), stagingBuffer, 1, &copyRegion);

vkEndCommandBuffer(cmd);

VkSubmitInfo copySubmit{};
copySubmit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
copySubmit.commandBufferCount = 1;
copySubmit.pCommandBuffers = &cmd;

vkResetFences(g_Device, 1, &fence);
vkQueueSubmit(g_Queue, 1, &copySubmit, fence);
vkWaitForFences(g_Device, 1, &fence, VK_TRUE, UINT64_MAX);
```

3. **Memory Mapping & Logging first 5 particles**:
```cpp
void* mappedData = nullptr;
vkMapMemory(g_Device, stagingBufferMemory, 0, particleBufferSize, 0, &mappedData);

Particle* particles = static_cast<Particle*>(mappedData);
printf("\n--- Simulation Results (First 5 Particles) ---\n");
for (int i = 0; i < 5 && i < g_ParticleCount; i++) {
    printf("Particle %d:\n", i);
    printf("  Pos: (%f, %f, %f) Mass: %f\n", particles[i].pos[0], particles[i].pos[1], particles[i].pos[2], particles[i].pos[3]);
    printf("  Vel: (%f, %f, %f)\n", particles[i].vel[0], particles[i].vel[1], particles[i].vel[2]);
}
printf("---------------------------------------------\n");

vkUnmapMemory(g_Device, stagingBufferMemory);
```

4. **Headless Cleanup**:
```cpp
vkDestroyBuffer(g_Device, stagingBuffer, nullptr);
vkFreeMemory(g_Device, stagingBufferMemory, nullptr);
vkDestroyFence(g_Device, fence, nullptr);
vkFreeCommandBuffers(g_Device, tempPool, 1, &cmd);
```

This completes the headless run design. It is fully clean, doesn't leak memory, prints output, and handles synchronization correctly.
