#pragma once

#include <vulkan/vulkan.h>
#include <vector>

struct ParticleSystemInitInfo {
    VkDevice device;
    VkPhysicalDevice physicalDevice;
    VkRenderPass renderPass;
    VkQueue queue;
    VkCommandPool commandPool;
    uint32_t maxParticles;
};

class ParticleSystem {
public:
    void init(const ParticleSystemInitInfo& info);
    void cleanup();
    
    // Record compute commands (should be called outside of render pass)
    void compute(VkCommandBuffer cmd, float dt, float gravity, float damping, uint32_t activeParticles, float mouseX, float mouseY, float mouseMass, uint32_t stopFlag = 0);
    
    // Record draw commands (should be called inside the main render pass)
    void render(VkCommandBuffer cmd, uint32_t activeParticles, const float* viewProj);
    void renderGrid(VkCommandBuffer cmd, float mouseX, float mouseY, float mouseMass, float aspect, float camX, float camY, float camZoom, const float* viewProj);
    void spawnParticle(VkCommandBuffer cmd, uint32_t index, float x, float y, float mass, float vx, float vy);

    void resetGalaxy();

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
    VkBuffer nodeBuffer;
    VkDeviceMemory nodeBufferMemory;
    VkBuffer counterBuffer;
    VkDeviceMemory counterBufferMemory;
    VkDeviceMemory particleBufferMemory;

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
};
