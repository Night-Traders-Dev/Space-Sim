import re

# Read hpp
with open('src/ParticleSystem.hpp', 'r') as f:
    hpp = f.read()

# Add buffers and pipelines
hpp = hpp.replace('VkBuffer particleBuffer;', 'VkBuffer particleBuffer;\n    VkBuffer nodeBuffer;\n    VkDeviceMemory nodeBufferMemory;\n    VkBuffer counterBuffer;\n    VkDeviceMemory counterBufferMemory;')
hpp = hpp.replace('VkPipeline computePipeline;', 'VkPipeline computePipeline;\n    VkPipeline computePipelineReset;\n    VkPipeline computePipelineInsert;\n    VkPipeline computePipelineSummarize;\n    VkPipeline computePipelineBH;')

with open('src/ParticleSystem.hpp', 'w') as f:
    f.write(hpp)

# Read cpp
with open('src/ParticleSystem.cpp', 'r') as f:
    cpp = f.read()

# 1. SSBO creation
buffer_creation = """
    // Node Buffer (2M nodes * 64 bytes)
    VkDeviceSize nodeBufferSize = 2000000 * 64;
    createBuffer(nodeBufferSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, nodeBuffer, nodeBufferMemory);

    // Counter Buffer (4 bytes)
    VkDeviceSize counterBufferSize = 4;
    createBuffer(counterBufferSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, counterBuffer, counterBufferMemory);
"""
cpp = cpp.replace('resetGalaxy();', buffer_creation + '\n    resetGalaxy();')

# 2. Descriptors
layout_bindings = """
    VkDescriptorSetLayoutBinding bindings[3] = {};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 3;
    layoutInfo.pBindings = bindings;
"""
# Need to replace layout binding code
cpp = re.sub(r'VkDescriptorSetLayoutBinding layoutBinding\{\};.*?vkCreateDescriptorSetLayout\(device, &layoutInfo, nullptr, &descriptorSetLayout\);', layout_bindings + '\n    vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorSetLayout);', cpp, flags=re.DOTALL)

# Update pool sizes
cpp = cpp.replace('poolSize.descriptorCount = 1;', 'poolSize.descriptorCount = 3;')
cpp = cpp.replace('poolInfo.poolSizeCount = 1;', 'poolInfo.poolSizeCount = 1;')

# Update Descriptor Sets Write
desc_write = """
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
"""
cpp = re.sub(r'VkDescriptorBufferInfo dBufferInfo\{\};.*?vkUpdateDescriptorSets\(device, 1, &descriptorWrite, 0, nullptr\);', desc_write, cpp, flags=re.DOTALL)

# 3. Pipelines
pipelines = """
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
"""
cpp = re.sub(r'auto compCode = readFile\("build/shaders/particle\.comp\.spv"\);.*?vkDestroyShaderModule\(device, compModule, nullptr\);', pipelines, cpp, flags=re.DOTALL)

# Cleanup
cpp = cpp.replace('vkDestroyPipeline(device, computePipeline, nullptr);', 'vkDestroyPipeline(device, computePipeline, nullptr); vkDestroyPipeline(device, computePipelineReset, nullptr); vkDestroyPipeline(device, computePipelineInsert, nullptr); vkDestroyPipeline(device, computePipelineSummarize, nullptr); vkDestroyPipeline(device, computePipelineBH, nullptr); vkDestroyBuffer(device, nodeBuffer, nullptr); vkFreeMemory(device, nodeBufferMemory, nullptr); vkDestroyBuffer(device, counterBuffer, nullptr); vkFreeMemory(device, counterBufferMemory, nullptr);')

# Compute pass dispatch
compute_pass = """
    struct { float dt; float gravity; float damping; uint32_t count; float mx; float my; float mmass; uint32_t pad; } pcs = { dt, gravity, damping, activeParticles, mouseX, mouseY, mouseMass, 0 };
    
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
"""
cpp = re.sub(r'vkCmdBindPipeline\(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipeline\);.*?vkCmdDispatch\(cmd, \(activeParticles \+ 255\) / 256, 1, 1\);', compute_pass, cpp, flags=re.DOTALL)

with open('src/ParticleSystem.cpp', 'w') as f:
    f.write(cpp)

