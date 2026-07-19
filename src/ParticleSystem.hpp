#pragma once

#include <vulkan/vulkan.h>
#include <vector>
#include <string>

struct ParticleSystemInitInfo {
    VkDevice device;
    VkPhysicalDevice physicalDevice;
    VkRenderPass renderPass;
    VkQueue queue;
    VkCommandPool commandPool;
    uint32_t maxParticles;
};

struct ParticleData {
    float pos[4];
    float vel[4];
    float dat[4];
};

class ParticleSystem {
public:
    void init(const ParticleSystemInitInfo& info);
    void cleanup();
    
    void compute(VkCommandBuffer cmd, float dt, float gravity, float damping, uint32_t activeParticles, float mouseX, float mouseY, float mouseZ, float mouseMass, uint32_t stopFlag = 0, uint32_t relativisticFlag = 0);
    
    void render(VkCommandBuffer cmd, uint32_t activeParticles, const float* viewProj);
    void renderWithPipeline(VkCommandBuffer cmd, uint32_t activeParticles, const float* viewProj, VkPipeline pipeline, VkPipelineLayout layout);
    void renderGrid(VkCommandBuffer cmd, const float* viewProj, float gridSize, float strength, float time, uint32_t flags, float camX, float camY, float camZ, float camZoom);
    void setGridVertexCount(uint32_t n) { gridVertexCount = n; }
    void spawnParticle(VkCommandBuffer cmd, uint32_t index, float x, float y, float z, float mass, float vx, float vy, float vz);

    void resetGalaxy();

    // Readback for selection
    void readParticles(VkCommandBuffer cmd, uint32_t count);
    void copyParticleToStaging(VkCommandBuffer cmd, uint32_t index);
    ParticleData getParticle(uint32_t index) const;
    VkBuffer getStagingBuffer() const { return stagingBuffer; }
    uint32_t getMaxParticles() const { return maxParticles; }

    VkDescriptorSetLayout getDescriptorSetLayout() const { return descriptorSetLayout; }

    // Pipeline creation helper
    VkPipeline createGraphicsPipeline(VkRenderPass renderPass, VkPipelineLayout pipelineLayout);

private:
    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties);
    void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory);
    VkShaderModule createShaderModule(const std::vector<char>& code);
    
    VkDevice device = VK_NULL_HANDLE;
    uint32_t maxParticles = 0;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;

    VkBuffer particleBuffer;
    VkDeviceMemory particleBufferMemory;
    VkBuffer nodeBuffer;
    VkDeviceMemory nodeBufferMemory;
    VkBuffer counterBuffer;
    VkDeviceMemory counterBufferMemory;
    VkBuffer stagingBuffer;      // for CPU readback
    VkDeviceMemory stagingBufferMemory;

    VkDescriptorSetLayout descriptorSetLayout;
    VkDescriptorPool descriptorPool;
    VkDescriptorSet descriptorSet;

    VkPipelineLayout computePipelineLayout;
    VkPipeline computePipeline;
    VkPipeline computePipelineReset;
    VkPipeline computePipelineInsert;
    VkPipeline computePipelineSummarize;
    VkPipeline computePipelineBH;

    VkPipelineLayout graphicsPipelineLayout;
    VkPipeline graphicsPipeline;

    VkPipelineLayout gridPipelineLayout;
    VkPipeline gridPipeline;
    uint32_t gridVertexCount = 0;
};
