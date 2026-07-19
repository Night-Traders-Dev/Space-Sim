#include "ParticleSystem.hpp"
#include <fstream>
#include <stdexcept>
#include <random>
#include <array>
#include <iostream>
#include <cstring>

struct Particle {
    float pos[4]; // xyz = position, w = mass
    float vel[4]; // xyz = velocity, w = age/fuel
    float dat[4]; // x = type, y = seed, z = radius, w = temperature
};

static std::vector<char> readFile(const std::string& filename) {
    std::ifstream file(filename, std::ios::ate | std::ios::binary);
    if (!file.is_open()) throw std::runtime_error("failed to open file: " + filename);
    size_t fileSize = (size_t) file.tellg();
    std::vector<char> buffer(fileSize);
    file.seekg(0);
    file.read(buffer.data(), fileSize);
    file.close();
    return buffer;
}

uint32_t ParticleSystem::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    throw std::runtime_error("failed to find suitable memory type!");
}

void ParticleSystem::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory) {
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(device, &bufferInfo, nullptr, &buffer) != VK_SUCCESS) {
        throw std::runtime_error("failed to create buffer!");
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, properties);

    if (vkAllocateMemory(device, &allocInfo, nullptr, &bufferMemory) != VK_SUCCESS) {
        throw std::runtime_error("failed to allocate buffer memory!");
    }

    vkBindBufferMemory(device, buffer, bufferMemory, 0);
}

VkShaderModule ParticleSystem::createShaderModule(const std::vector<char>& code) {
    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = code.size();
    createInfo.pCode = reinterpret_cast<const uint32_t*>(code.data());
    VkShaderModule shaderModule;
    if (vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule) != VK_SUCCESS) {
        throw std::runtime_error("failed to create shader module!");
    }
    return shaderModule;
}

void ParticleSystem::init(const ParticleSystemInitInfo& info) {
    device = info.device;
    physicalDevice = info.physicalDevice;
    queue = info.queue;
    commandPool = info.commandPool;
    this->maxParticles = info.maxParticles;

    // 1. Create SSBO
    VkDeviceSize bufferSize = sizeof(Particle) * info.maxParticles;
    createBuffer(bufferSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, particleBuffer, particleBufferMemory);

    // Staging buffer for CPU readback
    createBuffer(bufferSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stagingBuffer, stagingBufferMemory);

    // Node Buffer (2M nodes * 64 bytes)
    VkDeviceSize nodeBufferSize = 2000000 * 64;
    createBuffer(nodeBufferSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, nodeBuffer, nodeBufferMemory);

    // Counter Buffer (4 bytes)
    VkDeviceSize counterBufferSize = 4;
    createBuffer(counterBufferSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, counterBuffer, counterBufferMemory);

    // 2. Descriptors
    
    VkDescriptorSetLayoutBinding bindings[3] = {};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT;

    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 3;
    layoutInfo.pBindings = bindings;

    vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorSetLayout);

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSize.descriptorCount = 3;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    poolInfo.maxSets = 1;
    vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool);

    VkDescriptorSetAllocateInfo allocSetInfo{};
    allocSetInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocSetInfo.descriptorPool = descriptorPool;
    allocSetInfo.descriptorSetCount = 1;
    allocSetInfo.pSetLayouts = &descriptorSetLayout;
    vkAllocateDescriptorSets(device, &allocSetInfo, &descriptorSet);

    
    VkDescriptorBufferInfo dBufferInfo[3] = {};
    dBufferInfo[0].buffer = particleBuffer;
    dBufferInfo[0].offset = 0;
    dBufferInfo[0].range = bufferSize;

    dBufferInfo[1].buffer = nodeBuffer;
    dBufferInfo[1].offset = 0;
    dBufferInfo[1].range = nodeBufferSize;

    dBufferInfo[2].buffer = counterBuffer;
    dBufferInfo[2].offset = 0;
    dBufferInfo[2].range = counterBufferSize;

    VkWriteDescriptorSet descriptorWrites[3] = {};
    for (int i=0; i<3; i++) {
        descriptorWrites[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[i].dstSet = descriptorSet;
        descriptorWrites[i].dstBinding = i;
        descriptorWrites[i].dstArrayElement = 0;
        descriptorWrites[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        descriptorWrites[i].descriptorCount = 1;
        descriptorWrites[i].pBufferInfo = &dBufferInfo[i];
    }
    vkUpdateDescriptorSets(device, 3, descriptorWrites, 0, nullptr);


    // 3. Compute Pipeline
    
    auto compCode = readFile("build/shaders/particle.comp.spv");
    auto resetCode = readFile("build/shaders/octree_reset.comp.spv");
    auto insertCode = readFile("build/shaders/octree_insert.comp.spv");
    auto summarizeCode = readFile("build/shaders/octree_summarize.comp.spv");
    auto bhCode = readFile("build/shaders/particle_bh.comp.spv");

    VkShaderModule compModule = createShaderModule(compCode);
    VkShaderModule resetModule = createShaderModule(resetCode);
    VkShaderModule insertModule = createShaderModule(insertCode);
    VkShaderModule summarizeModule = createShaderModule(summarizeCode);
    VkShaderModule bhModule = createShaderModule(bhCode);

    VkPipelineShaderStageCreateInfo compStageInfo{};
    compStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    compStageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    compStageInfo.pName = "main";

    VkPushConstantRange computePush{};
    computePush.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    computePush.offset = 0;
    computePush.size = 32;

    VkPipelineLayoutCreateInfo compLayoutInfo{};
    compLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    compLayoutInfo.setLayoutCount = 1;
    compLayoutInfo.pSetLayouts = &descriptorSetLayout;
    compLayoutInfo.pushConstantRangeCount = 1;
    compLayoutInfo.pPushConstantRanges = &computePush;
    vkCreatePipelineLayout(device, &compLayoutInfo, nullptr, &computePipelineLayout);

    VkComputePipelineCreateInfo compPipelineInfo{};
    compPipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    compPipelineInfo.layout = computePipelineLayout;

    compStageInfo.module = compModule; compPipelineInfo.stage = compStageInfo;
    vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &compPipelineInfo, nullptr, &computePipeline);

    compStageInfo.module = resetModule; compPipelineInfo.stage = compStageInfo;
    vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &compPipelineInfo, nullptr, &computePipelineReset);

    compStageInfo.module = insertModule; compPipelineInfo.stage = compStageInfo;
    vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &compPipelineInfo, nullptr, &computePipelineInsert);

    compStageInfo.module = summarizeModule; compPipelineInfo.stage = compStageInfo;
    vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &compPipelineInfo, nullptr, &computePipelineSummarize);

    compStageInfo.module = bhModule; compPipelineInfo.stage = compStageInfo;
    vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &compPipelineInfo, nullptr, &computePipelineBH);

    vkDestroyShaderModule(device, compModule, nullptr);
    vkDestroyShaderModule(device, resetModule, nullptr);
    vkDestroyShaderModule(device, insertModule, nullptr);
    vkDestroyShaderModule(device, summarizeModule, nullptr);
    vkDestroyShaderModule(device, bhModule, nullptr);


    // 4. Graphics Pipeline
    auto vertCode = readFile("build/shaders/particle.vert.spv");
    auto fragCode = readFile("build/shaders/particle.frag.spv");
    VkShaderModule vertModule = createShaderModule(vertCode);
    VkShaderModule fragModule = createShaderModule(fragCode);

    VkPipelineShaderStageCreateInfo vertStageInfo{};
    vertStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    vertStageInfo.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vertStageInfo.module = vertModule;
    vertStageInfo.pName = "main";

    VkPipelineShaderStageCreateInfo fragStageInfo{};
    fragStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    fragStageInfo.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    fragStageInfo.module = fragModule;
    fragStageInfo.pName = "main";

    VkPipelineShaderStageCreateInfo shaderStages[] = {vertStageInfo, fragStageInfo};

    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Particle);
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    std::array<VkVertexInputAttributeDescription, 3> attributeDescriptions{};
    attributeDescriptions[0].binding = 0;
    attributeDescriptions[0].location = 0;
    attributeDescriptions[0].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[0].offset = offsetof(Particle, pos);
    
    attributeDescriptions[1].binding = 0;
    attributeDescriptions[1].location = 1;
    attributeDescriptions[1].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[1].offset = offsetof(Particle, vel);

    attributeDescriptions[2].binding = 0;
    attributeDescriptions[2].location = 2;
    attributeDescriptions[2].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[2].offset = offsetof(Particle, dat);

    VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputInfo.vertexBindingDescriptionCount = 1;
    vertexInputInfo.pVertexBindingDescriptions = &bindingDescription;
    vertexInputInfo.vertexAttributeDescriptionCount = 3;
    vertexInputInfo.pVertexAttributeDescriptions = attributeDescriptions.data();

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = VK_CULL_MODE_NONE;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState colorBlendAttachment{};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_TRUE;
    colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;

    std::vector<VkDynamicState> dynamicStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates.data();

    VkPushConstantRange graphicsPush{};
    graphicsPush.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    graphicsPush.offset = 0;
    graphicsPush.size = 64; // mat4 viewProj

    VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &descriptorSetLayout;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &graphicsPush;

    vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &graphicsPipelineLayout);

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = shaderStages;
    pipelineInfo.pVertexInputState = &vertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = graphicsPipelineLayout;
    pipelineInfo.renderPass = info.renderPass;
    pipelineInfo.subpass = 0;

    if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &graphicsPipeline) != VK_SUCCESS) {
        throw std::runtime_error("failed to create graphics pipeline!");
    }

    vkDestroyShaderModule(device, fragModule, nullptr);
    vkDestroyShaderModule(device, vertModule, nullptr);

    // 5. Grid Pipeline
    auto gridVertCode = readFile("build/shaders/grid.vert.spv");
    auto gridFragCode = readFile("build/shaders/grid.frag.spv");
    VkShaderModule gridVertModule = createShaderModule(gridVertCode);
    VkShaderModule gridFragModule = createShaderModule(gridFragCode);

    VkPipelineShaderStageCreateInfo gridVertStageInfo{};
    gridVertStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    gridVertStageInfo.stage = VK_SHADER_STAGE_VERTEX_BIT;
    gridVertStageInfo.module = gridVertModule;
    gridVertStageInfo.pName = "main";

    VkPipelineShaderStageCreateInfo gridFragStageInfo{};
    gridFragStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    gridFragStageInfo.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    gridFragStageInfo.module = gridFragModule;
    gridFragStageInfo.pName = "main";

    VkPipelineShaderStageCreateInfo gridShaderStages[] = {gridVertStageInfo, gridFragStageInfo};

    VkPipelineVertexInputStateCreateInfo emptyVertexInputInfo{};
    emptyVertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;

    VkPushConstantRange gridPush{};
    gridPush.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    gridPush.offset = 0;
    gridPush.size = 96;

    VkPipelineLayoutCreateInfo gridPipelineLayoutInfo{};
    gridPipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    gridPipelineLayoutInfo.setLayoutCount = 1;
    gridPipelineLayoutInfo.pSetLayouts = &descriptorSetLayout;
    gridPipelineLayoutInfo.pushConstantRangeCount = 1;
    gridPipelineLayoutInfo.pPushConstantRanges = &gridPush;

    vkCreatePipelineLayout(device, &gridPipelineLayoutInfo, nullptr, &gridPipelineLayout);

    rasterizer.lineWidth = 1.0f;

    pipelineInfo.pStages = gridShaderStages;
    pipelineInfo.pVertexInputState = &emptyVertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.layout = gridPipelineLayout;

    if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &gridPipeline) != VK_SUCCESS) {
        throw std::runtime_error("failed to create grid pipeline!");
    }

    vkDestroyShaderModule(device, gridFragModule, nullptr);
    vkDestroyShaderModule(device, gridVertModule, nullptr);

    // Grid vertex count: SHELLS shells * SEGS lat * SEGS lon * 2 tris * 3 verts
    #define SHELLS 8
    #define SEGS 32
    gridVertexCount = SHELLS * SEGS * SEGS * 6;
    #undef SHELLS
    #undef SEGS
}

void ParticleSystem::cleanup() {
    vkDestroyPipeline(device, gridPipeline, nullptr);
    vkDestroyPipelineLayout(device, gridPipelineLayout, nullptr);
    vkDestroyPipeline(device, graphicsPipeline, nullptr);
    vkDestroyPipelineLayout(device, graphicsPipelineLayout, nullptr);
    vkDestroyPipeline(device, computePipeline, nullptr); vkDestroyPipeline(device, computePipelineReset, nullptr); vkDestroyPipeline(device, computePipelineInsert, nullptr); vkDestroyPipeline(device, computePipelineSummarize, nullptr); vkDestroyPipeline(device, computePipelineBH, nullptr); vkDestroyBuffer(device, nodeBuffer, nullptr); vkFreeMemory(device, nodeBufferMemory, nullptr); vkDestroyBuffer(device, counterBuffer, nullptr); vkFreeMemory(device, counterBufferMemory, nullptr);
    vkDestroyPipelineLayout(device, computePipelineLayout, nullptr);
    vkDestroyDescriptorPool(device, descriptorPool, nullptr);
    vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);
    vkDestroyBuffer(device, stagingBuffer, nullptr);
    vkFreeMemory(device, stagingBufferMemory, nullptr);
    vkDestroyBuffer(device, particleBuffer, nullptr);
    vkFreeMemory(device, particleBufferMemory, nullptr);
}

void ParticleSystem::compute(VkCommandBuffer cmd, float dt, float gravity, float damping, uint32_t activeParticles, float mouseX, float mouseY, float mouseZ, float mouseMass, uint32_t stopFlag, uint32_t relativisticFlag) {
    
    uint32_t flags = (stopFlag << 1) | (relativisticFlag & 1u);
    struct { float dt; float gravity; float damping; uint32_t count; float mx; float my; float mz; float mmass; uint32_t flags; } pcs = { dt, gravity, damping, activeParticles, mouseX, mouseY, mouseZ, mouseMass, flags };
    
    // Reset
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineReset);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
    vkCmdPushConstants(cmd, computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pcs), &pcs);
    vkCmdDispatch(cmd, 1, 1, 1);

    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);

    // Insert
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineInsert);
    vkCmdDispatch(cmd, (activeParticles + 63) / 64, 1, 1);
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);

    // Summarize
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineSummarize);
    vkCmdDispatch(cmd, (2000000 + 63) / 64, 1, 1);
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);

    // BH
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineBH);
    vkCmdDispatch(cmd, (activeParticles + 255) / 256, 1, 1);

}

void ParticleSystem::render(VkCommandBuffer cmd, uint32_t activeParticles, const float* viewProj) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
    vkCmdPushConstants(cmd, graphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 64, viewProj);
    
    VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(cmd, 0, 1, &particleBuffer, offsets);
    vkCmdDraw(cmd, activeParticles, 1, 0, 0);
}

void ParticleSystem::renderWithPipeline(VkCommandBuffer cmd, uint32_t activeParticles, const float* viewProj, VkPipeline pipeline, VkPipelineLayout layout) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &descriptorSet, 0, nullptr);
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, 64, viewProj);
    VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(cmd, 0, 1, &particleBuffer, offsets);
    vkCmdDraw(cmd, activeParticles, 1, 0, 0);
}

void ParticleSystem::readParticles(VkCommandBuffer cmd, uint32_t count) {
    VkBufferCopy region{};
    region.srcOffset = 0;
    region.dstOffset = 0;
    region.size = count * sizeof(Particle);
    vkCmdCopyBuffer(cmd, particleBuffer, stagingBuffer, 1, &region);
}

void ParticleSystem::copyParticleToStaging(VkCommandBuffer cmd, uint32_t index) {
    VkBufferCopy region{};
    region.srcOffset = index * sizeof(Particle);
    region.dstOffset = index * sizeof(Particle);
    region.size = sizeof(Particle);
    vkCmdCopyBuffer(cmd, particleBuffer, stagingBuffer, 1, &region);
}

ParticleData ParticleSystem::getParticle(uint32_t index) const {
    ParticleData data;
    void* mapped;
    vkMapMemory(device, stagingBufferMemory, index * sizeof(Particle), sizeof(Particle), 0, &mapped);
    memcpy(&data, mapped, sizeof(Particle));
    vkUnmapMemory(device, stagingBufferMemory);
    return data;
}

VkPipeline ParticleSystem::createGraphicsPipeline(VkRenderPass renderPass, VkPipelineLayout pipelineLayout) {
    auto vertCode = readFile("build/shaders/particle.vert.spv");
    auto fragCode = readFile("build/shaders/particle.frag.spv");
    VkShaderModule vertModule = createShaderModule(vertCode);
    VkShaderModule fragModule = createShaderModule(fragCode);

    VkPipelineShaderStageCreateInfo vertStageInfo{};
    vertStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    vertStageInfo.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vertStageInfo.module = vertModule;
    vertStageInfo.pName = "main";

    VkPipelineShaderStageCreateInfo fragStageInfo{};
    fragStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    fragStageInfo.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    fragStageInfo.module = fragModule;
    fragStageInfo.pName = "main";

    VkPipelineShaderStageCreateInfo shaderStages[] = {vertStageInfo, fragStageInfo};

    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Particle);
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    std::array<VkVertexInputAttributeDescription, 3> attributeDescriptions{};
    attributeDescriptions[0].binding = 0;
    attributeDescriptions[0].location = 0;
    attributeDescriptions[0].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[0].offset = offsetof(Particle, pos);
    attributeDescriptions[1].binding = 0;
    attributeDescriptions[1].location = 1;
    attributeDescriptions[1].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[1].offset = offsetof(Particle, vel);
    attributeDescriptions[2].binding = 0;
    attributeDescriptions[2].location = 2;
    attributeDescriptions[2].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[2].offset = offsetof(Particle, dat);

    VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputInfo.vertexBindingDescriptionCount = 1;
    vertexInputInfo.pVertexBindingDescriptions = &bindingDescription;
    vertexInputInfo.vertexAttributeDescriptionCount = 3;
    vertexInputInfo.pVertexAttributeDescriptions = attributeDescriptions.data();

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = VK_CULL_MODE_NONE;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState colorBlendAttachment{};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_TRUE;
    colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;

    std::vector<VkDynamicState> dynamicStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates.data();

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = shaderStages;
    pipelineInfo.pVertexInputState = &vertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = pipelineLayout;
    pipelineInfo.renderPass = renderPass;
    pipelineInfo.subpass = 0;

    VkPipeline pipeline;
    if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) != VK_SUCCESS) {
        throw std::runtime_error("failed to create graphics pipeline!");
    }

    vkDestroyShaderModule(device, fragModule, nullptr);
    vkDestroyShaderModule(device, vertModule, nullptr);
    return pipeline;
}

void ParticleSystem::renderGrid(VkCommandBuffer cmd, const float* viewProj, float gridSize, float strength, float time, uint32_t flags, float camX, float camY, float camZ, float camZoom) {
    if (gridVertexCount == 0) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, gridPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, gridPipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
    struct { float mat[16]; float gs; float st; float tm; uint32_t fl; float cx; float cy; float cz; float czm; } pcs = { {0}, gridSize, strength, time, flags, camX, camY, camZ, camZoom };
    memcpy(pcs.mat, viewProj, 64);
    vkCmdPushConstants(cmd, gridPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 96, &pcs);
    vkCmdDraw(cmd, gridVertexCount, 1, 0, 0);
}

void ParticleSystem::spawnParticle(VkCommandBuffer cmd, uint32_t index, float x, float y, float z, float mass, float vx, float vy, float vz) {
    if (index >= maxParticles) return;
    Particle p;
    p.pos[0] = x; p.pos[1] = y; p.pos[2] = z; p.pos[3] = mass;
    p.vel[0] = vx; p.vel[1] = vy; p.vel[2] = vz; p.vel[3] = 0.0f;
    p.dat[0] = 0.0f; p.dat[1] = fabs(fmod(x * 73856093.0 + y * 19349663.0, 1.0));
    p.dat[2] = 1.0f; p.dat[3] = 0.0f;
    vkCmdUpdateBuffer(cmd, particleBuffer, index * sizeof(Particle), sizeof(Particle), &p);
}

void ParticleSystem::resetGalaxy() {
    VkDeviceSize bufferSize = sizeof(Particle) * maxParticles;
    
    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;
    createBuffer(bufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stagingBuffer, stagingBufferMemory);

    std::vector<Particle> particles(maxParticles);
    std::mt19937 rnd((unsigned)time(nullptr));
    std::uniform_real_distribution<float> seedDist(0.0f, 1.0f);
    std::uniform_real_distribution<float> gasMassDist(0.02f, 0.15f);
    std::normal_distribution<float> cloudDist(0.0f, 8.0f);

    // Cloud center positions (6 dense hydrogen clouds)
    struct Cloud { float x, y, z; float radius; };
    Cloud clouds[6] = {
        {  0.0f,  0.0f,  0.0f, 6.0f },
        { 12.0f,  8.0f,  5.0f, 5.0f },
        { -8.0f, 14.0f, -6.0f, 4.5f },
        { 15.0f, -10.0f,  3.0f, 5.5f },
        { -12.0f, -12.0f, -4.0f, 4.0f },
        {  5.0f, -18.0f,  6.0f, 5.0f },
    };

    float cloudParticleRatio = 0.85f; // 85% gas in clouds, 15% diffuse background
    uint32_t cloudParticles = (uint32_t)(maxParticles * cloudParticleRatio);
    uint32_t idx = 0;

    // Dense hydrogen gas clouds (zero velocity)
    for (uint32_t i = 0; i < cloudParticles && idx < maxParticles; i++, idx++) {
        int ci = i % 6;
        Cloud& c = clouds[ci];
        float scale = c.radius / 8.0f * 4.0f;
        float px = cloudDist(rnd) * scale + c.x;
        float py = cloudDist(rnd) * scale + c.y;
        float pz = cloudDist(rnd) * scale + c.z;

        float mass = gasMassDist(rnd);
        particles[idx].pos[0] = px;
        particles[idx].pos[1] = py;
        particles[idx].pos[2] = pz;
        particles[idx].pos[3] = mass;

        particles[idx].vel[0] = 0.0f;
        particles[idx].vel[1] = 0.0f;
        particles[idx].vel[2] = 0.0f;
        particles[idx].vel[3] = 0.0f;

        float seed = seedDist(rnd);
        particles[idx].dat[0] = 0.0f; // type (set by compute)
        particles[idx].dat[1] = seed; // mostly hydrogen (seed < 0.5)
        particles[idx].dat[2] = 1.0f;
        particles[idx].dat[3] = 0.0f;
    }

    // Diffuse background gas (sparse, zero velocity)
    for (; idx < maxParticles * 0.95f && idx < maxParticles; idx++) {
        std::uniform_real_distribution<float> bgDist(-40.0f, 40.0f);
        float mass = 0.01f + seedDist(rnd) * 0.04f;
        particles[idx].pos[0] = bgDist(rnd);
        particles[idx].pos[1] = bgDist(rnd);
        particles[idx].pos[2] = bgDist(rnd);
        particles[idx].pos[3] = mass;
        particles[idx].vel[0] = 0.0f;
        particles[idx].vel[1] = 0.0f;
        particles[idx].vel[2] = 0.0f;
        particles[idx].vel[3] = 0.0f;
        particles[idx].dat[0] = 0.0f;
        particles[idx].dat[1] = seedDist(rnd);
        particles[idx].dat[2] = 1.0f;
        particles[idx].dat[3] = 0.0f;
    }
    
    // Zero out remaining particles
    for (; idx < maxParticles; idx++) {
        particles[idx].pos[3] = 0.0f;
    }
    
    void* data;
    vkMapMemory(device, stagingBufferMemory, 0, bufferSize, 0, &data);
    memcpy(data, particles.data(), (size_t)bufferSize);
    vkUnmapMemory(device, stagingBufferMemory);

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandPool = commandPool;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmd;
    vkAllocateCommandBuffers(device, &allocInfo, &cmd);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &beginInfo);

    VkBufferCopy copyRegion{};
    copyRegion.srcOffset = 0;
    copyRegion.dstOffset = 0;
    copyRegion.size = bufferSize;
    vkCmdCopyBuffer(cmd, stagingBuffer, particleBuffer, 1, &copyRegion);

    vkEndCommandBuffer(cmd);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;

    vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);

    vkFreeCommandBuffers(device, commandPool, 1, &cmd);
    vkDestroyBuffer(device, stagingBuffer, nullptr);
    vkFreeMemory(device, stagingBufferMemory, nullptr);
}
