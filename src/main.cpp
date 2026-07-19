// Dear ImGui: standalone example application for Glfw + Vulkan

// Learn about Dear ImGui:
// - FAQ                  https://dearimgui.com/faq
// - Getting Started      https://dearimgui.com/getting-started
// - Documentation        https://dearimgui.com/docs (same as your local docs/ folder).
// - Introduction, links and more at the top of imgui.cpp

// Important note to the reader who wish to integrate imgui_impl_vulkan.cpp/.h in their own engine/app.
// - Common ImGui_ImplVulkan_XXX functions and structures are used to interface with imgui_impl_vulkan.cpp/.h.
//   You will use those if you want to use this rendering backend in your engine/app.
// - Helper ImGui_ImplVulkanH_XXX functions and structures are only used by this example (main.cpp) and by
//   the backend itself (imgui_impl_vulkan.cpp), but should PROBABLY NOT be used by your own engine/app code.
// Read comments in imgui_impl_vulkan.h.

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_vulkan.h"
#include "ParticleSystem.hpp"
#include "Camera.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <stdio.h>          // printf, fprintf
#include <stdlib.h>         // abort
#define GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

// Volk headers
#ifdef IMGUI_IMPL_VULKAN_USE_VOLK
#define VOLK_IMPLEMENTATION
#include <volk.h>
#endif

// [Win32] Our example includes a copy of glfw3.lib pre-compiled with VS2010 to maximize ease of testing and compatibility with old VS compilers.
// To link with VS2010-era libraries, VS2015+ requires linking with legacy_stdio_definitions.lib, which we do using this pragma.
// Your own project should not be affected, as you are likely to link with a newer binary of GLFW that is adequate for your version of Visual Studio.
#if defined(_MSC_VER) && (_MSC_VER >= 1900) && !defined(IMGUI_DISABLE_WIN32_FUNCTIONS)
#pragma comment(lib, "legacy_stdio_definitions")
#endif

//#define APP_USE_UNLIMITED_FRAME_RATE
#ifdef _DEBUG
#define APP_USE_VULKAN_DEBUG_REPORT
#endif

// Data
static VkAllocationCallbacks*   g_Allocator = nullptr;
ParticleSystem g_ParticleSystem;
float g_TimeScale = 1.0f;
float g_Gravity = 9.81f;
int g_ParticleCount = 0;
bool g_ShowGrid = true;
bool g_GWVisualization = false;
float g_SimTime = 0.0f;
float g_MouseX = 0.0f;
float g_MouseY = 0.0f;
float g_MouseZ = 0.0f;
float g_MouseMass = 0.0f;
float g_SpawnMass = 100.0f;
float g_SpawnVelX = 0.0f;
float g_SpawnVelY = 0.0f;
float g_SpawnVelZ = 0.0f;
bool g_WantsToSpawn = false;
bool g_StopRequested = false;
int g_BatchSpawnCount = 0;
bool g_SpawnMode = false;
float g_SpawnMassInput = 100.0f;
int g_SpawnUnit = 0;
bool g_FollowObject = false;
bool g_Relativistic = false;
bool g_DebugMode = false;  // Debug mode flag
OrbitCamera g_Camera;
glm::vec3 g_MouseWorld(0.0f);

// Selection
int g_SelectedIndex = -1;
bool g_SelectRequested = false;
ParticleData g_SelectedData{};
glm::vec3 g_MouseRayOrigin(0.0f);
glm::vec3 g_MouseRayDir(0.0f);
bool g_ShowInfoWindow = false;

// Offscreen rendering for selected object preview
static VkImage g_OffscreenImage = VK_NULL_HANDLE;
static VkDeviceMemory g_OffscreenMemory = VK_NULL_HANDLE;
static VkImageView g_OffscreenView = VK_NULL_HANDLE;
static VkRenderPass g_OffscreenRenderPass = VK_NULL_HANDLE;
static VkFramebuffer g_OffscreenFramebuffer = VK_NULL_HANDLE;
static VkSampler g_OffscreenSampler = VK_NULL_HANDLE;
static VkPipeline g_OffscreenPipeline = VK_NULL_HANDLE;
static VkPipelineLayout g_OffscreenPipelineLayout = VK_NULL_HANDLE;
static VkDescriptorSet g_OffscreenDescSet = VK_NULL_HANDLE;
static VkCommandPool g_OffscreenCmdPool = VK_NULL_HANDLE;

// Second camera for selected object
static float g_SelCamZoom = 15.0f;
static float g_SelCamRotX = 0.5f;
static float g_SelCamRotY = 0.0f;

static VkInstance               g_Instance = VK_NULL_HANDLE;
static VkPhysicalDevice         g_PhysicalDevice = VK_NULL_HANDLE;
static VkDevice                 g_Device = VK_NULL_HANDLE;
static uint32_t                 g_QueueFamily = (uint32_t)-1;
static VkQueue                  g_Queue = VK_NULL_HANDLE;
static VkDebugReportCallbackEXT g_DebugReport = VK_NULL_HANDLE;
static VkPipelineCache          g_PipelineCache = VK_NULL_HANDLE;
static VkDescriptorPool         g_DescriptorPool = VK_NULL_HANDLE;

static ImGui_ImplVulkanH_Window g_MainWindowData;
static int                      g_MinImageCount = 2;
static bool                     g_SwapChainRebuild = false;

static void glfw_error_callback(int error, const char* description)
{
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}
static void check_vk_result(VkResult err)
{
    if (err == 0)
        return;
    fprintf(stderr, "[vulkan] Error: VkResult = %d\n", err);
    if (err < 0)
        abort();
}

#ifdef APP_USE_VULKAN_DEBUG_REPORT
static VKAPI_ATTR VkBool32 VKAPI_CALL debug_report(VkDebugReportFlagsEXT flags, VkDebugReportObjectTypeEXT objectType, uint64_t object, size_t location, int32_t messageCode, const char* pLayerPrefix, const char* pMessage, void* pUserData)
{
    (void)flags; (void)object; (void)location; (void)messageCode; (void)pUserData; (void)pLayerPrefix; // Unused arguments
    fprintf(stderr, "[vulkan] Debug report from ObjectType: %i\nMessage: %s\n\n", objectType, pMessage);
    return VK_FALSE;
}
#endif // APP_USE_VULKAN_DEBUG_REPORT

static bool IsExtensionAvailable(const ImVector<VkExtensionProperties>& properties, const char* extension)
{
    for (const VkExtensionProperties& p : properties)
        if (strcmp(p.extensionName, extension) == 0)
            return true;
    return false;
}

static VkPhysicalDevice SetupVulkan_SelectPhysicalDevice()
{
    uint32_t gpu_count;
    VkResult err = vkEnumeratePhysicalDevices(g_Instance, &gpu_count, nullptr);
    check_vk_result(err);
    IM_ASSERT(gpu_count > 0);

    ImVector<VkPhysicalDevice> gpus;
    gpus.resize(gpu_count);
    err = vkEnumeratePhysicalDevices(g_Instance, &gpu_count, gpus.Data);
    check_vk_result(err);

    // If a number >1 of GPUs got reported, find discrete GPU if present, or use first one available. This covers
    // most common cases (multi-gpu/integrated+dedicated graphics). Handling more complicated setups (multiple
    // dedicated GPUs) is out of scope of this sample.
    for (VkPhysicalDevice& device : gpus)
    {
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(device, &properties);
        if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
            return device;
    }

    // Use first GPU (Integrated) is a Discrete one is not available.
    if (gpu_count > 0)
        return gpus[0];
    return VK_NULL_HANDLE;
}

static void SetupVulkan(ImVector<const char*> instance_extensions)
{
    VkResult err;
#ifdef IMGUI_IMPL_VULKAN_USE_VOLK
    volkInitialize();
#endif

    // Create Vulkan Instance
    {
        VkInstanceCreateInfo create_info = {};
        create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;

        // Enumerate available extensions
        uint32_t properties_count;
        ImVector<VkExtensionProperties> properties;
        vkEnumerateInstanceExtensionProperties(nullptr, &properties_count, nullptr);
        properties.resize(properties_count);
        err = vkEnumerateInstanceExtensionProperties(nullptr, &properties_count, properties.Data);
        check_vk_result(err);

        // Enable required extensions
        if (IsExtensionAvailable(properties, VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME))
            instance_extensions.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
#ifdef VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME
        if (IsExtensionAvailable(properties, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME))
        {
            instance_extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
            create_info.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
        }
#endif

        // Enabling validation layers
#ifdef APP_USE_VULKAN_DEBUG_REPORT
        const char* layers[] = { "VK_LAYER_KHRONOS_validation" };
        create_info.enabledLayerCount = 1;
        create_info.ppEnabledLayerNames = layers;
        instance_extensions.push_back("VK_EXT_debug_report");
#endif

        // Create Vulkan Instance
        create_info.enabledExtensionCount = (uint32_t)instance_extensions.Size;
        create_info.ppEnabledExtensionNames = instance_extensions.Data;
        err = vkCreateInstance(&create_info, g_Allocator, &g_Instance);
        check_vk_result(err);
#ifdef IMGUI_IMPL_VULKAN_USE_VOLK
        volkLoadInstance(g_Instance);
#endif

        // Setup the debug report callback
#ifdef APP_USE_VULKAN_DEBUG_REPORT
        auto f_vkCreateDebugReportCallbackEXT = (PFN_vkCreateDebugReportCallbackEXT)vkGetInstanceProcAddr(g_Instance, "vkCreateDebugReportCallbackEXT");
        IM_ASSERT(f_vkCreateDebugReportCallbackEXT != nullptr);
        VkDebugReportCallbackCreateInfoEXT debug_report_ci = {};
        debug_report_ci.sType = VK_STRUCTURE_TYPE_DEBUG_REPORT_CALLBACK_CREATE_INFO_EXT;
        debug_report_ci.flags = VK_DEBUG_REPORT_ERROR_BIT_EXT | VK_DEBUG_REPORT_WARNING_BIT_EXT | VK_DEBUG_REPORT_PERFORMANCE_WARNING_BIT_EXT;
        debug_report_ci.pfnCallback = debug_report;
        debug_report_ci.pUserData = nullptr;
        err = f_vkCreateDebugReportCallbackEXT(g_Instance, &debug_report_ci, g_Allocator, &g_DebugReport);
        check_vk_result(err);
#endif
    }

    // Select Physical Device (GPU)
    g_PhysicalDevice = SetupVulkan_SelectPhysicalDevice();

    // Select graphics queue family
    {
        uint32_t count;
        vkGetPhysicalDeviceQueueFamilyProperties(g_PhysicalDevice, &count, nullptr);
        VkQueueFamilyProperties* queues = (VkQueueFamilyProperties*)malloc(sizeof(VkQueueFamilyProperties) * count);
        vkGetPhysicalDeviceQueueFamilyProperties(g_PhysicalDevice, &count, queues);
        for (uint32_t i = 0; i < count; i++)
            if (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
            {
                g_QueueFamily = i;
                break;
            }
        free(queues);
        IM_ASSERT(g_QueueFamily != (uint32_t)-1);
    }

    // Create Logical Device (with 1 queue)
    {
        ImVector<const char*> device_extensions;
        device_extensions.push_back("VK_KHR_swapchain");

        // Enumerate physical device extension
        uint32_t properties_count;
        ImVector<VkExtensionProperties> properties;
        vkEnumerateDeviceExtensionProperties(g_PhysicalDevice, nullptr, &properties_count, nullptr);
        properties.resize(properties_count);
        vkEnumerateDeviceExtensionProperties(g_PhysicalDevice, nullptr, &properties_count, properties.Data);
#ifdef VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME
        if (IsExtensionAvailable(properties, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME))
            device_extensions.push_back(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);
#endif

        const float queue_priority[] = { 1.0f };
        VkDeviceQueueCreateInfo queue_info[1] = {};
        queue_info[0].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queue_info[0].queueFamilyIndex = g_QueueFamily;
        queue_info[0].queueCount = 1;
        queue_info[0].pQueuePriorities = queue_priority;
        VkDeviceCreateInfo create_info = {};
        create_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        create_info.queueCreateInfoCount = sizeof(queue_info) / sizeof(queue_info[0]);
        create_info.pQueueCreateInfos = queue_info;
        create_info.enabledExtensionCount = (uint32_t)device_extensions.Size;
        create_info.ppEnabledExtensionNames = device_extensions.Data;
        err = vkCreateDevice(g_PhysicalDevice, &create_info, g_Allocator, &g_Device);
        check_vk_result(err);
        vkGetDeviceQueue(g_Device, g_QueueFamily, 0, &g_Queue);
    }

    // Create Descriptor Pool
    // The example only requires a single combined image sampler descriptor for the font image and only uses one descriptor set (for that)
    // If you wish to load e.g. additional textures you may need to alter pools sizes.
    {
        VkDescriptorPoolSize pool_sizes[] =
        {
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 },
        };
        VkDescriptorPoolCreateInfo pool_info = {};
        pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        pool_info.maxSets = 4;
        pool_info.poolSizeCount = (uint32_t)IM_ARRAYSIZE(pool_sizes);
        pool_info.pPoolSizes = pool_sizes;
        err = vkCreateDescriptorPool(g_Device, &pool_info, g_Allocator, &g_DescriptorPool);
        check_vk_result(err);
    }
}

// All the ImGui_ImplVulkanH_XXX structures/functions are optional helpers used by the demo.
// Your real engine/app may not use them.
static void SetupVulkanWindow(ImGui_ImplVulkanH_Window* wd, VkSurfaceKHR surface, int width, int height)
{
    wd->Surface = surface;

    // Check for WSI support
    VkBool32 res;
    vkGetPhysicalDeviceSurfaceSupportKHR(g_PhysicalDevice, g_QueueFamily, wd->Surface, &res);
    if (res != VK_TRUE)
    {
        fprintf(stderr, "Error no WSI support on physical device 0\n");
        exit(-1);
    }

    // Select Surface Format
    const VkFormat requestSurfaceImageFormat[] = { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8_UNORM, VK_FORMAT_R8G8B8_UNORM };
    const VkColorSpaceKHR requestSurfaceColorSpace = VK_COLORSPACE_SRGB_NONLINEAR_KHR;
    wd->SurfaceFormat = ImGui_ImplVulkanH_SelectSurfaceFormat(g_PhysicalDevice, wd->Surface, requestSurfaceImageFormat, (size_t)IM_ARRAYSIZE(requestSurfaceImageFormat), requestSurfaceColorSpace);

    // Select Present Mode
#ifdef APP_USE_UNLIMITED_FRAME_RATE
    VkPresentModeKHR present_modes[] = { VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_FIFO_KHR };
#else
    VkPresentModeKHR present_modes[] = { VK_PRESENT_MODE_FIFO_KHR };
#endif
    wd->PresentMode = ImGui_ImplVulkanH_SelectPresentMode(g_PhysicalDevice, wd->Surface, &present_modes[0], IM_ARRAYSIZE(present_modes));
    //printf("[vulkan] Selected PresentMode = %d\n", wd->PresentMode);

    // Create SwapChain, RenderPass, Framebuffer, etc.
    IM_ASSERT(g_MinImageCount >= 2);
    ImGui_ImplVulkanH_CreateOrResizeWindow(g_Instance, g_PhysicalDevice, g_Device, wd, g_QueueFamily, g_Allocator, width, height, g_MinImageCount);
}

static void CleanupVulkan()
{
    vkDestroyDescriptorPool(g_Device, g_DescriptorPool, g_Allocator);

#ifdef APP_USE_VULKAN_DEBUG_REPORT
    // Remove the debug report callback
    auto f_vkDestroyDebugReportCallbackEXT = (PFN_vkDestroyDebugReportCallbackEXT)vkGetInstanceProcAddr(g_Instance, "vkDestroyDebugReportCallbackEXT");
    f_vkDestroyDebugReportCallbackEXT(g_Instance, g_DebugReport, g_Allocator);
#endif // APP_USE_VULKAN_DEBUG_REPORT

    vkDestroyDevice(g_Device, g_Allocator);
    vkDestroyInstance(g_Instance, g_Allocator);
}

static void CleanupVulkanWindow()
{
    ImGui_ImplVulkanH_DestroyWindow(g_Instance, g_Device, &g_MainWindowData, g_Allocator);
}

static void FrameRender(ImGui_ImplVulkanH_Window* wd, ImDrawData* draw_data)
{
    VkResult err;

    VkSemaphore image_acquired_semaphore  = wd->FrameSemaphores[wd->SemaphoreIndex].ImageAcquiredSemaphore;
    VkSemaphore render_complete_semaphore = wd->FrameSemaphores[wd->SemaphoreIndex].RenderCompleteSemaphore;
    err = vkAcquireNextImageKHR(g_Device, wd->Swapchain, UINT64_MAX, image_acquired_semaphore, VK_NULL_HANDLE, &wd->FrameIndex);
    if (err == VK_ERROR_OUT_OF_DATE_KHR || err == VK_SUBOPTIMAL_KHR)
    {
        g_SwapChainRebuild = true;
        return;
    }
    check_vk_result(err);

    ImGui_ImplVulkanH_Frame* fd = &wd->Frames[wd->FrameIndex];
    {
        err = vkWaitForFences(g_Device, 1, &fd->Fence, VK_TRUE, UINT64_MAX);
        check_vk_result(err);

        g_SimTime += 0.016f * g_TimeScale;

        // Read selected particle data (copied to staging in previous frame)
        if (g_SelectedIndex >= 0) {
            g_SelectedData = g_ParticleSystem.getParticle(g_SelectedIndex);
        }

        // Camera follow selected object
        if (g_FollowObject && g_SelectedIndex >= 0) {
            g_Camera.setTarget(glm::vec3(g_SelectedData.pos[0], g_SelectedData.pos[1], g_SelectedData.pos[2]));
            g_Camera.setDistance(std::max(g_SelectedData.dat[2] * 10.0f, 10.0f));
        }

        err = vkResetFences(g_Device, 1, &fd->Fence);
        check_vk_result(err);
    }
    {
        err = vkResetCommandPool(g_Device, fd->CommandPool, 0);
        check_vk_result(err);
        VkCommandBufferBeginInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        info.flags |= VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        err = vkBeginCommandBuffer(fd->CommandBuffer, &info);
        check_vk_result(err);
    }

    if (g_BatchSpawnCount > 0 || g_WantsToSpawn) {
        bool needsBarrier = false;
        if (g_WantsToSpawn && g_ParticleCount < 100000) {
            g_ParticleSystem.spawnParticle(fd->CommandBuffer, g_ParticleCount, g_MouseX, g_MouseY, g_MouseZ, g_SpawnMass, g_SpawnVelX, g_SpawnVelY, g_SpawnVelZ);
            g_ParticleCount++;
            g_WantsToSpawn = false;
            needsBarrier = true;
        }
        if (g_BatchSpawnCount > 0 && g_ParticleCount < 100000) {
            int batch = std::min(g_BatchSpawnCount, 200);
            for (int i = 0; i < batch && g_ParticleCount < 100000; i++) {
                // Spherical distribution for true 3D gas cloud
                float phi = acos(1.0f - 2.0f * (float(i) / float(batch)));
                float theta = (float(i) / float(batch)) * 6.2831853f * 3.0f + (i % 3) * 2.094f;
                float dist = (float(i % 10) + 1.0f) * 0.3f;
                
                float gx = g_MouseX + sin(phi) * cos(theta) * dist;
                float gy = g_MouseY + sin(phi) * sin(theta) * dist;
                float gz = g_MouseZ + cos(phi) * dist;
                
                float gmass = 0.02f + ((float)(i % 7) * 0.01f);
                g_ParticleSystem.spawnParticle(fd->CommandBuffer, g_ParticleCount, gx, gy, gz, gmass, 0.0f, 0.0f, 0.0f);
                g_ParticleCount++;
            }
            g_BatchSpawnCount -= batch;
            needsBarrier = true;
        }
        if (needsBarrier) {
            VkMemoryBarrier updateBarrier = {};
            updateBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            updateBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            updateBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            vkCmdPipelineBarrier(fd->CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &updateBarrier, 0, nullptr, 0, nullptr);
        }
    }

    g_ParticleSystem.compute(fd->CommandBuffer, 0.016f * g_TimeScale, g_Gravity, 1.0f, g_ParticleCount, g_MouseX, g_MouseY, g_MouseZ, g_MouseMass, g_StopRequested ? 1u : 0u, g_Relativistic ? 1u : 0u);
    g_StopRequested = false;

    VkMemoryBarrier memBarrier = {};
    memBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    memBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    memBarrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(fd->CommandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &memBarrier, 0, nullptr, 0, nullptr);

    // Readback particle data for selection
    if (g_SelectRequested && g_ParticleCount > 0) {
        g_ParticleSystem.readParticles(fd->CommandBuffer, g_ParticleCount);
        VkMemoryBarrier copyBarrier{};
        copyBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        copyBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        copyBarrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(fd->CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &copyBarrier, 0, nullptr, 0, nullptr);
    }

    // Real-time per-frame readback for selected object
    if (g_SelectedIndex >= 0) {
        g_ParticleSystem.copyParticleToStaging(fd->CommandBuffer, g_SelectedIndex);
        VkMemoryBarrier frameBarrier{};
        frameBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        frameBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        frameBarrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(fd->CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &frameBarrier, 0, nullptr, 0, nullptr);
    }

    // Offscreen preview render (before main render pass)
    if (g_ShowInfoWindow && g_SelectedIndex >= 0 && g_SelectedData.pos[3] > 0.0f) {
        glm::vec3 selPos(g_SelectedData.pos[0], g_SelectedData.pos[1], g_SelectedData.pos[2]);
        float selRadius = g_SelectedData.dat[2];
        g_SelCamZoom = selRadius * 5.0f + 5.0f;

        g_SelCamRotY += 0.005f;
        glm::mat4 selProj = glm::perspective(glm::radians(45.0f), 1.0f, 0.1f, 1e7f);
        glm::vec3 selCamPos(
            g_SelCamZoom * cos(g_SelCamRotX) * sin(g_SelCamRotY),
            g_SelCamZoom * sin(g_SelCamRotX),
            g_SelCamZoom * cos(g_SelCamRotX) * cos(g_SelCamRotY)
        );
        selCamPos += selPos;
        glm::mat4 selView = glm::lookAt(selCamPos, selPos, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 selVP = selProj * selView;

        VkClearValue clear = {{{0.0f, 0.0f, 0.0f, 0.0f}}};
        VkRenderPassBeginInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpInfo.renderPass = g_OffscreenRenderPass;
        rpInfo.framebuffer = g_OffscreenFramebuffer;
        rpInfo.renderArea.extent = {256, 256};
        rpInfo.clearValueCount = 1;
        rpInfo.pClearValues = &clear;
        vkCmdBeginRenderPass(fd->CommandBuffer, &rpInfo, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport vp = {0, 0, 256, 256, 0.0f, 1.0f};
        VkRect2D sc = {{0, 0}, {256, 256}};
        vkCmdSetViewport(fd->CommandBuffer, 0, 1, &vp);
        vkCmdSetScissor(fd->CommandBuffer, 0, 1, &sc);

        g_ParticleSystem.renderWithPipeline(fd->CommandBuffer, g_ParticleCount, &selVP[0][0], g_OffscreenPipeline, g_OffscreenPipelineLayout);
        vkCmdEndRenderPass(fd->CommandBuffer);

        // Transition offscreen image for shader read (render pass does this via finalLayout)
    }

    {
        VkRenderPassBeginInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        info.renderPass = wd->RenderPass;
        info.framebuffer = fd->Framebuffer;
        info.renderArea.extent.width = wd->Width;
        info.renderArea.extent.height = wd->Height;
        info.clearValueCount = 1;
        info.pClearValues = &wd->ClearValue;
        vkCmdBeginRenderPass(fd->CommandBuffer, &info, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport mainVp = {0, 0, (float)wd->Width, (float)wd->Height, 0.0f, 1.0f};
        VkRect2D mainSc = {{0, 0}, {(uint32_t)wd->Width, (uint32_t)wd->Height}};
        vkCmdSetViewport(fd->CommandBuffer, 0, 1, &mainVp);
        vkCmdSetScissor(fd->CommandBuffer, 0, 1, &mainSc);
    }

    float aspect = (float)wd->Width / (float)wd->Height;
    glm::mat4 proj = g_Camera.getProjectionMatrix(aspect, 45.0f, 0.1f, 1e7f);
    glm::mat4 view = g_Camera.getViewMatrix();
    glm::mat4 viewProj = proj * view;
    if (g_ShowGrid) {
        float gridSize = g_Camera.getDistance() * 4.0f;
        float strength = g_Gravity * 0.002f;
        uint32_t gwFlags = g_GWVisualization ? 1u : 0u;
        glm::vec3 tgt = g_Camera.getTarget();
        g_ParticleSystem.renderGrid(fd->CommandBuffer, &viewProj[0][0], gridSize, strength, g_SimTime, gwFlags, tgt.x, tgt.y, tgt.z, g_Camera.getDistance());
    }
    g_ParticleSystem.render(fd->CommandBuffer, g_ParticleCount, &viewProj[0][0]);

    // Record dear imgui primitives into command buffer
    ImGui_ImplVulkan_RenderDrawData(draw_data, fd->CommandBuffer);

    // Submit command buffer
    vkCmdEndRenderPass(fd->CommandBuffer);
    {
        VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &image_acquired_semaphore;
        info.pWaitDstStageMask = &wait_stage;
        info.commandBufferCount = 1;
        info.pCommandBuffers = &fd->CommandBuffer;
        info.signalSemaphoreCount = 1;
        info.pSignalSemaphores = &render_complete_semaphore;

        err = vkEndCommandBuffer(fd->CommandBuffer);
        check_vk_result(err);
        err = vkQueueSubmit(g_Queue, 1, &info, fd->Fence);
        check_vk_result(err);
    }
}

static void FramePresent(ImGui_ImplVulkanH_Window* wd)
{
    if (g_SwapChainRebuild)
        return;
    VkSemaphore render_complete_semaphore = wd->FrameSemaphores[wd->SemaphoreIndex].RenderCompleteSemaphore;
    VkPresentInfoKHR info = {};
    info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &render_complete_semaphore;
    info.swapchainCount = 1;
    info.pSwapchains = &wd->Swapchain;
    info.pImageIndices = &wd->FrameIndex;
    VkResult err = vkQueuePresentKHR(g_Queue, &info);
    if (err == VK_ERROR_OUT_OF_DATE_KHR || err == VK_SUBOPTIMAL_KHR)
    {
        g_SwapChainRebuild = true;
        return;
    }
    check_vk_result(err);
    wd->SemaphoreIndex = (wd->SemaphoreIndex + 1) % wd->SemaphoreCount; // Now we can use the next set of semaphores
}

// ---- Helpers for object info ----
// 1 sim mass unit = 5.972e24 kg (1 Earth mass)
static const double MASS_SCALE = 5.972e24;

static std::string formatMetricMass(double simMass) {
    double kg = simMass * MASS_SCALE;
    if (kg > 1.989e30) {
        char buf[64]; snprintf(buf, sizeof(buf), "%.2f M☉ (%.2e kg)", kg / 1.989e30, kg); return buf;
    } else if (kg > 1.898e27) {
        char buf[64]; snprintf(buf, sizeof(buf), "%.2f M_Jup (%.2e kg)", kg / 1.898e27, kg); return buf;
    } else if (kg > 5.972e24) {
        char buf[64]; snprintf(buf, sizeof(buf), "%.2f M_Earth (%.2e kg)", kg / 5.972e24, kg); return buf;
    } else if (kg > 1.0) {
        char buf[64]; snprintf(buf, sizeof(buf), "%.2e kg", kg); return buf;
    } else {
        return "< 1 kg";
    }
}

static std::string getTypeName(float type) {
    if (type == 5.0) return "Black Hole";
    else if (type == 0.0) return "Star";
    else if (type == 1.0) return "Planet";
    else if (type == 2.0) return "Moon";
    else if (type == 3.0) return "Asteroid";
    else if (type == 4.0) return "Comet";
    else if (type == 6.0) return "Hydrogen Gas";
    else if (type == 7.0) return "Helium Gas";
    else if (type == 8.0) return "Nitrogen Gas";
    else if (type == 9.0) return "Oxygen Gas";
    else return "Unknown";
}

static std::string generateName(float seed, float type) {
    const char* prefixes[] = {"Kraken", "Nova", "Vega", "Orion", "Lyra", "Aether", "Nexus", "Sol", "Astra", "Umbra"};
    const char* typePref[] = {"STAR", "PLA", "MOON", "AST", "COM", "BH", "H", "HE", "N", "O"};
    int ti = (int)type;
    if (ti < 0 || ti > 9) ti = 0;
    int pi = (int)(seed * 1000) % 10;
    int serial = (int)(seed * 100000) % 9999;
    char buf[64];
    snprintf(buf, sizeof(buf), "%s-%s-%04d", prefixes[pi], typePref[ti], serial);
    return buf;
}

static std::string formatVelocity(float vx, float vy, float vz) {
    float speed = sqrt(vx*vx + vy*vy + vz*vz);
    char buf[64]; snprintf(buf, sizeof(buf), "%.2f km/s", (double)speed);
    return buf;
}

static std::string formatDensity(float mass, float radius) {
    if (radius <= 0.0f) return "N/A";
    double volume = (4.0 / 3.0) * 3.14159 * pow(radius, 3.0);
    if (volume <= 0.0) return "N/A";
    double density = (mass * MASS_SCALE * 1000.0) / (volume * 1e6); // g/cm³ (convert kg to g, radius in sim units ≈ 10³ km)
    char buf[64]; snprintf(buf, sizeof(buf), "%.2f g/cm³", density);
    return buf;
}

// ---- Sci-Fi UI Theme ----
static void SetupSciFiTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding    = ImVec2(14, 14);
    s.FramePadding     = ImVec2(10, 6);
    s.ItemSpacing      = ImVec2(10, 6);
    s.ItemInnerSpacing = ImVec2(8, 6);
    s.IndentSpacing    = 20.0f;
    s.ScrollbarSize    = 14.0f;
    s.GrabMinSize      = 8.0f;

    s.WindowBorderSize  = 1.0f;
    s.ChildBorderSize   = 0.0f;
    s.PopupBorderSize   = 1.0f;
    s.FrameBorderSize   = 0.0f;

    s.WindowRounding    = 8.0f;
    s.ChildRounding     = 4.0f;
    s.FrameRounding     = 4.0f;
    s.PopupRounding     = 6.0f;
    s.ScrollbarRounding = 6.0f;
    s.GrabRounding      = 4.0f;
    s.TabRounding       = 4.0f;

    // Sci-fi color palette (deep space + cyan accents)
    auto c = [](float r, float g, float b, float a=1.0f) { return ImVec4(r,g,b,a); };
    s.Colors[ImGuiCol_WindowBg]          = c(0.05f, 0.05f, 0.10f, 0.94f);
    s.Colors[ImGuiCol_ChildBg]           = c(0.04f, 0.04f, 0.08f, 1.00f);
    s.Colors[ImGuiCol_PopupBg]           = c(0.08f, 0.08f, 0.14f, 0.94f);
    s.Colors[ImGuiCol_Border]            = c(0.15f, 0.25f, 0.35f, 0.50f);
    s.Colors[ImGuiCol_BorderShadow]      = c(0.00f, 0.00f, 0.00f, 0.00f);
    s.Colors[ImGuiCol_FrameBg]           = c(0.08f, 0.09f, 0.16f, 0.60f);
    s.Colors[ImGuiCol_FrameBgHovered]    = c(0.12f, 0.14f, 0.24f, 0.80f);
    s.Colors[ImGuiCol_FrameBgActive]     = c(0.00f, 0.35f, 0.45f, 0.60f);
    s.Colors[ImGuiCol_TitleBg]           = c(0.04f, 0.04f, 0.08f, 1.00f);
    s.Colors[ImGuiCol_TitleBgActive]     = c(0.06f, 0.08f, 0.16f, 1.00f);
    s.Colors[ImGuiCol_TitleBgCollapsed]  = c(0.04f, 0.04f, 0.08f, 0.80f);
    s.Colors[ImGuiCol_MenuBarBg]         = c(0.06f, 0.06f, 0.12f, 1.00f);
    s.Colors[ImGuiCol_ScrollbarBg]       = c(0.04f, 0.04f, 0.08f, 1.00f);
    s.Colors[ImGuiCol_ScrollbarGrab]     = c(0.10f, 0.20f, 0.30f, 1.00f);
    s.Colors[ImGuiCol_ScrollbarGrabHovered]  = c(0.00f, 0.50f, 0.60f, 1.00f);
    s.Colors[ImGuiCol_ScrollbarGrabActive]   = c(0.00f, 0.70f, 0.80f, 1.00f);
    s.Colors[ImGuiCol_CheckMark]         = c(0.00f, 0.80f, 0.85f, 1.00f);
    s.Colors[ImGuiCol_SliderGrab]        = c(0.00f, 0.50f, 0.60f, 1.00f);
    s.Colors[ImGuiCol_SliderGrabActive]  = c(0.00f, 0.80f, 0.85f, 1.00f);
    s.Colors[ImGuiCol_Button]            = c(0.10f, 0.12f, 0.20f, 1.00f);
    s.Colors[ImGuiCol_ButtonHovered]     = c(0.18f, 0.22f, 0.35f, 1.00f);
    s.Colors[ImGuiCol_ButtonActive]      = c(0.00f, 0.45f, 0.55f, 1.00f);
    s.Colors[ImGuiCol_Header]            = c(0.00f, 0.35f, 0.45f, 0.35f);
    s.Colors[ImGuiCol_HeaderHovered]     = c(0.00f, 0.40f, 0.55f, 0.55f);
    s.Colors[ImGuiCol_HeaderActive]      = c(0.00f, 0.50f, 0.65f, 0.65f);
    s.Colors[ImGuiCol_Separator]         = c(0.15f, 0.25f, 0.35f, 0.50f);
    s.Colors[ImGuiCol_SeparatorHovered]  = c(0.00f, 0.50f, 0.60f, 0.60f);
    s.Colors[ImGuiCol_SeparatorActive]   = c(0.00f, 0.70f, 0.80f, 0.80f);
    s.Colors[ImGuiCol_ResizeGrip]        = c(0.00f, 0.40f, 0.50f, 0.30f);
    s.Colors[ImGuiCol_ResizeGripHovered] = c(0.00f, 0.50f, 0.60f, 0.60f);
    s.Colors[ImGuiCol_ResizeGripActive]  = c(0.00f, 0.70f, 0.80f, 0.90f);
    s.Colors[ImGuiCol_Tab]               = c(0.06f, 0.06f, 0.12f, 1.00f);
    s.Colors[ImGuiCol_TabHovered]        = c(0.12f, 0.18f, 0.30f, 1.00f);
    s.Colors[ImGuiCol_TabActive]         = c(0.00f, 0.35f, 0.45f, 1.00f);
    s.Colors[ImGuiCol_TabUnfocused]      = c(0.06f, 0.06f, 0.12f, 1.00f);
    s.Colors[ImGuiCol_TabUnfocusedActive]= c(0.08f, 0.10f, 0.18f, 1.00f);
    s.Colors[ImGuiCol_Text]              = c(0.80f, 0.85f, 0.95f, 1.00f);
    s.Colors[ImGuiCol_TextDisabled]      = c(0.40f, 0.45f, 0.55f, 1.00f);
    s.Colors[ImGuiCol_TextSelectedBg]    = c(0.00f, 0.50f, 0.60f, 0.40f);
    s.Colors[ImGuiCol_NavHighlight]      = c(0.00f, 0.70f, 0.80f, 0.80f);
    s.Colors[ImGuiCol_NavWindowingHighlight] = c(0.60f, 0.70f, 0.90f, 0.70f);
    s.Colors[ImGuiCol_NavWindowingDimBg] = c(0.80f, 0.80f, 0.80f, 0.20f);
    s.Colors[ImGuiCol_ModalWindowDimBg]  = c(0.04f, 0.04f, 0.08f, 0.60f);
}

// ---- Offscreen resource management ----
struct OffscreenRes {
    VkDevice device;
} g_Offscreen;

static void initOffscreenResources(VkDevice device, VkPhysicalDevice physicalDevice, VkDescriptorSetLayout descSetLayout) {
    g_Offscreen.device = device;
    const uint32_t OW = 256, OH = 256;

    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = VK_FORMAT_B8G8R8A8_UNORM;
    imgInfo.extent = {OW, OH, 1};
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    vkCreateImage(device, &imgInfo, nullptr, &g_OffscreenImage);

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device, g_OffscreenImage, &memReqs);
    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) && (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            allocInfo.memoryTypeIndex = i; break;
        }
    }
    vkAllocateMemory(device, &allocInfo, nullptr, &g_OffscreenMemory);
    vkBindImageMemory(device, g_OffscreenImage, g_OffscreenMemory, 0);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = g_OffscreenImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_B8G8R8A8_UNORM;
    viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCreateImageView(device, &viewInfo, nullptr, &g_OffscreenView);

    VkAttachmentDescription colorAtt{};
    colorAtt.format = VK_FORMAT_B8G8R8A8_UNORM;
    colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAtt.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkAttachmentReference colorRef{};
    colorRef.attachment = 0;
    colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    VkRenderPassCreateInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpInfo.attachmentCount = 1;
    rpInfo.pAttachments = &colorAtt;
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    vkCreateRenderPass(device, &rpInfo, nullptr, &g_OffscreenRenderPass);

    VkFramebufferCreateInfo fbInfo{};
    fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbInfo.renderPass = g_OffscreenRenderPass;
    fbInfo.attachmentCount = 1;
    fbInfo.pAttachments = &g_OffscreenView;
    fbInfo.width = OW;
    fbInfo.height = OH;
    fbInfo.layers = 1;
    vkCreateFramebuffer(device, &fbInfo, nullptr, &g_OffscreenFramebuffer);

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    vkCreateSampler(device, &samplerInfo, nullptr, &g_OffscreenSampler);

    // Offscreen pipeline layout (same as graphics: push_const 64 bytes vertex)
    VkPushConstantRange push{};
    push.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    push.offset = 0;
    push.size = 64;

    VkPipelineLayoutCreateInfo plInfo{};
    plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plInfo.setLayoutCount = 1;
    plInfo.pSetLayouts = &descSetLayout;
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges = &push;
    vkCreatePipelineLayout(device, &plInfo, nullptr, &g_OffscreenPipelineLayout);

    g_OffscreenPipeline = g_ParticleSystem.createGraphicsPipeline(g_OffscreenRenderPass, g_OffscreenPipelineLayout);

    g_OffscreenDescSet = ImGui_ImplVulkan_AddTexture(g_OffscreenSampler, g_OffscreenView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

static void destroyOffscreenResources() {
    VkDevice device = g_Offscreen.device;
    if (!device) return;
    if (g_OffscreenPipeline) vkDestroyPipeline(device, g_OffscreenPipeline, nullptr);
    if (g_OffscreenPipelineLayout) vkDestroyPipelineLayout(device, g_OffscreenPipelineLayout, nullptr);
    if (g_OffscreenFramebuffer) vkDestroyFramebuffer(device, g_OffscreenFramebuffer, nullptr);
    if (g_OffscreenRenderPass) vkDestroyRenderPass(device, g_OffscreenRenderPass, nullptr);
    if (g_OffscreenSampler) vkDestroySampler(device, g_OffscreenSampler, nullptr);
    if (g_OffscreenView) vkDestroyImageView(device, g_OffscreenView, nullptr);
    if (g_OffscreenImage) vkDestroyImage(device, g_OffscreenImage, nullptr);
    if (g_OffscreenMemory) vkFreeMemory(device, g_OffscreenMemory, nullptr);
    g_OffscreenPipeline = VK_NULL_HANDLE; g_OffscreenPipelineLayout = VK_NULL_HANDLE;
    g_OffscreenFramebuffer = VK_NULL_HANDLE; g_OffscreenRenderPass = VK_NULL_HANDLE;
    g_OffscreenSampler = VK_NULL_HANDLE; g_OffscreenView = VK_NULL_HANDLE;
    g_OffscreenImage = VK_NULL_HANDLE; g_OffscreenMemory = VK_NULL_HANDLE;
    g_OffscreenDescSet = VK_NULL_HANDLE;
}

// Main code
int main(int, char**)
{
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit())
        return 1;

    // Create window with Vulkan context
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    GLFWwindow* window = glfwCreateWindow(1280, 720, "Space-Time Simulation Sandbox", nullptr, nullptr);
    if (!glfwVulkanSupported())
    {
        printf("GLFW: Vulkan Not Supported\n");
        return 1;
    }

    ImVector<const char*> extensions;
    uint32_t extensions_count = 0;
    const char** glfw_extensions = glfwGetRequiredInstanceExtensions(&extensions_count);
    for (uint32_t i = 0; i < extensions_count; i++)
        extensions.push_back(glfw_extensions[i]);
    SetupVulkan(extensions);

    // Create Window Surface
    VkSurfaceKHR surface;
    VkResult err = glfwCreateWindowSurface(g_Instance, window, g_Allocator, &surface);
    check_vk_result(err);

    // Create Framebuffers
    int w, h;
    glfwGetFramebufferSize(window, &w, &h);
    ImGui_ImplVulkanH_Window* wd = &g_MainWindowData;
    SetupVulkanWindow(wd, surface, w, h);

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls

    // Setup Dear ImGui style
    SetupSciFiTheme();

    // Setup Platform/Renderer backends
    ImGui_ImplGlfw_InitForVulkan(window, true);
    ImGui_ImplVulkan_InitInfo init_info = {};
    init_info.Instance = g_Instance;
    init_info.PhysicalDevice = g_PhysicalDevice;
    init_info.Device = g_Device;
    init_info.QueueFamily = g_QueueFamily;
    init_info.Queue = g_Queue;
    init_info.PipelineCache = g_PipelineCache;
    init_info.DescriptorPool = g_DescriptorPool;
    init_info.RenderPass = wd->RenderPass;
    init_info.Subpass = 0;
    init_info.MinImageCount = g_MinImageCount;
    init_info.ImageCount = wd->ImageCount;
    init_info.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    init_info.Allocator = g_Allocator;
    init_info.CheckVkResultFn = check_vk_result;
    ImGui_ImplVulkan_Init(&init_info);

    // Create a temporary command pool for init
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = g_QueueFamily;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    VkCommandPool tempPool;
    vkCreateCommandPool(g_Device, &poolInfo, nullptr, &tempPool);

    ParticleSystemInitInfo psInfo{};
    psInfo.device = g_Device;
    psInfo.physicalDevice = g_PhysicalDevice;
    psInfo.renderPass = wd->RenderPass;
    psInfo.queue = g_Queue;
    psInfo.commandPool = tempPool;
    psInfo.maxParticles = 1000000;
    g_ParticleSystem.init(psInfo);
    
    // Init offscreen preview resources
    VkDescriptorSetLayout descLayout = g_ParticleSystem.getDescriptorSetLayout();
    initOffscreenResources(g_Device, g_PhysicalDevice, descLayout);
    
    vkDestroyCommandPool(g_Device, tempPool, nullptr);

    // Load Fonts
    // - If no fonts are loaded, dear imgui will use the default font. You can also load multiple fonts and use ImGui::PushFont()/PopFont() to select them.
    // - AddFontFromFileTTF() will return the ImFont* so you can store it if you need to select the font among multiple.
    // - If the file cannot be loaded, the function will return a nullptr. Please handle those errors in your application (e.g. use an assertion, or display an error and quit).
    // - The fonts will be rasterized at a given size (w/ oversampling) and stored into a texture when calling ImFontAtlas::Build()/GetTexDataAsXXXX(), which ImGui_ImplXXXX_NewFrame below will call.
    // - Use '#define IMGUI_ENABLE_FREETYPE' in your imconfig file to use Freetype for higher quality font rendering.
    // - Read 'docs/FONTS.md' for more instructions and details.
    // - Remember that in C/C++ if you want to include a backslash \ in a string literal you need to write a double backslash \\ !
    //io.Fonts->AddFontDefault();
    //io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\segoeui.ttf", 18.0f);
    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/DroidSans.ttf", 16.0f);
    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Roboto-Medium.ttf", 16.0f);
    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Cousine-Regular.ttf", 15.0f);
    //ImFont* font = io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\ArialUni.ttf", 18.0f, nullptr, io.Fonts->GetGlyphRangesJapanese());
    //IM_ASSERT(font != nullptr);

    // Our state
    ImVec4 clear_color = ImVec4(0.01f, 0.02f, 0.05f, 1.00f);
    bool firstFrame = true;
    
    // Main loop
    while (!glfwWindowShouldClose(window))
    {
        // Poll and handle events (inputs, window resize, etc.)
        // You can read the io.WantCaptureMouse, io.WantCaptureKeyboard flags to tell if dear imgui wants to use your inputs.
        // - When io.WantCaptureMouse is true, do not dispatch mouse input data to your main application, or clear/overwrite your copy of the mouse data.
        // - When io.WantCaptureKeyboard is true, do not dispatch keyboard input data to your main application, or clear/overwrite your copy of the keyboard data.
        // Generally you may always pass all inputs to dear imgui, and hide them from your application based on those two flags.
        glfwPollEvents();

        // Resize swap chain?
        int fb_width, fb_height;
        glfwGetFramebufferSize(window, &fb_width, &fb_height);
        if (fb_width > 0 && fb_height > 0 && (g_SwapChainRebuild || g_MainWindowData.Width != fb_width || g_MainWindowData.Height != fb_height))
        {
            ImGui_ImplVulkan_SetMinImageCount(g_MinImageCount);
            ImGui_ImplVulkanH_CreateOrResizeWindow(g_Instance, g_PhysicalDevice, g_Device, &g_MainWindowData, g_QueueFamily, g_Allocator, fb_width, fb_height, g_MinImageCount);
            g_MainWindowData.FrameIndex = 0;
            g_SwapChainRebuild = false;
        }

        // Start the Dear ImGui frame
        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // Auto-spawn galaxy on first frame
        if (firstFrame) {
            g_ParticleSystem.resetGalaxy();
            g_ParticleCount = 100000;
            firstFrame = false;
        }

        // Space-Time Simulation Settings Window
        {
            ImGui::SetNextWindowSizeConstraints(ImVec2(280, 400), ImVec2(500, 800));
            ImGui::Begin("SIM CONTROL", nullptr, ImGuiWindowFlags_NoCollapse);

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("PHYSICS");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::SliderFloat("Time Scale", &g_TimeScale, 0.0f, 10.0f, "%.2fx");
            ImGui::SliderFloat("Gravity (G)", &g_Gravity, 0.0f, 100.0f, "%.1f");
            ImGui::Checkbox("Relativistic Effects", &g_Relativistic);

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("SCENE");
            ImGui::PopStyleColor();
            ImGui::Separator();
            
            ImGui::SliderInt("Particles", &g_ParticleCount, 0, 100000);
            ImGui::ColorEdit3("Background", (float*)&clear_color);
            ImGui::Checkbox("Show Grid", &g_ShowGrid);
            ImGui::Checkbox("GW Visualization", &g_GWVisualization);

            ImGui::Spacing();
            if (ImGui::Button("Spawn Galaxy", ImVec2(-1, 0))) {
                vkDeviceWaitIdle(g_Device);
                g_ParticleSystem.resetGalaxy();
                g_ParticleCount = 100000;
            }
            if (ImGui::Button("Gas Cloud (500 H)", ImVec2(-1, 0))) {
                g_BatchSpawnCount = 500;
            }
            if (ImGui::Button("Clear All", ImVec2(-1, 0))) {
                vkDeviceWaitIdle(g_Device);
                g_ParticleCount = 0;
            }

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("TOOLS");
            ImGui::PopStyleColor();
            ImGui::Separator();

            ImGui::Checkbox("Left-Click Spawn", &g_SpawnMode);
            if (g_SpawnMode) {
                ImGui::Indent();
                static const char* massUnits[] = {"Earth Mass", "Solar Mass", "Jupiter Mass", "kg", "g", "µg"};
                static const double massConv[] = {1.0, 333000.0, 318.0, 1.674e-25, 1.674e-28, 1.674e-34};
                ImGui::InputFloat("Spawn Mass", &g_SpawnMassInput, 0.0f, 0.0f, "%.6f");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(100);
                if (ImGui::BeginCombo("##unit", massUnits[g_SpawnUnit])) {
                    for (int n = 0; n < IM_ARRAYSIZE(massUnits); n++) {
                        if (ImGui::Selectable(massUnits[n], g_SpawnUnit == n))
                            g_SpawnUnit = n;
                    }
                    ImGui::EndCombo();
                }
                g_SpawnMass = (float)(g_SpawnMassInput * massConv[g_SpawnUnit]);
                ImGui::SliderFloat("Vel X", &g_SpawnVelX, -50.0f, 50.0f);
                ImGui::SliderFloat("Vel Y", &g_SpawnVelY, -50.0f, 50.0f);
                ImGui::SliderFloat("Vel Z", &g_SpawnVelZ, -50.0f, 50.0f);
                ImGui::SliderFloat("Spawn Depth (Z)", &g_MouseZ, -100.0f, 100.0f, "%.1f");
                ImGui::Unindent();
            }

            ImGui::Spacing();
            if (ImGui::Button("Stop All Motion", ImVec2(-1, 0))) {
                g_StopRequested = true;
            }

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.45f, 0.55f, 1.0f));
            ImGui::Text("PERF: %.1f FPS", io.Framerate);
            ImGui::PopStyleColor();
            
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Checkbox("Debug Mode", &g_DebugMode);
            
            ImGui::End();
        }

        // Debug Window
        if (g_DebugMode) {
            ImGui::SetNextWindowSize(ImVec2(400, 600), ImGuiCond_FirstUseEver);
            ImGui::Begin("DEBUG CONSOLE", &g_DebugMode, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMouseInputs | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoFocusOnAppearing);
            
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 1.0f, 0.0f, 1.0f));
            ImGui::Text("=== SIMULATION STATE ===");
            ImGui::PopStyleColor();
            ImGui::Separator();
            
            ImGui::Text("Frame Time: %.4f ms", 1000.0f / io.Framerate);
            ImGui::Text("FPS: %.1f", io.Framerate);
            ImGui::Text("Sim Time: %.2f", g_SimTime);
            ImGui::Text("Active Particles: %d", g_ParticleCount);
            ImGui::Text("Max Particles: %d", g_ParticleSystem.getMaxParticles());
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 1.0f, 0.0f, 1.0f));
            ImGui::Text("=== PHYSICS ===");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Time Scale: %.2f", g_TimeScale);
            ImGui::Text("Gravity (G): %.2f", g_Gravity);
            ImGui::Text("Relativistic: %s", g_Relativistic ? "ON" : "OFF");
            ImGui::Text("GW Visualization: %s", g_GWVisualization ? "ON" : "OFF");
            ImGui::Text("Show Grid: %s", g_ShowGrid ? "ON" : "OFF");
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 1.0f, 0.0f, 1.0f));
            ImGui::Text("=== MOUSE / INTERACTION ===");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Mouse World: (%.2f, %.2f, %.2f)", g_MouseWorld.x, g_MouseWorld.y, g_MouseWorld.z);
            ImGui::Text("Mouse Ray Origin: (%.2f, %.2f, %.2f)", g_MouseRayOrigin.x, g_MouseRayOrigin.y, g_MouseRayOrigin.z);
            ImGui::Text("Mouse Ray Dir: (%.2f, %.2f, %.2f)", g_MouseRayDir.x, g_MouseRayDir.y, g_MouseRayDir.z);
            ImGui::Text("Mouse Mass: %.2f", g_MouseMass);
            ImGui::Text("Spawn Depth Z: %.2f", g_MouseZ);
            ImGui::Text("Spawn Mode: %s", g_SpawnMode ? "ON" : "OFF");
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 1.0f, 0.0f, 1.0f));
            ImGui::Text("=== CAMERA ===");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Target: (%.2f, %.2f, %.2f)", g_Camera.getTarget().x, g_Camera.getTarget().y, g_Camera.getTarget().z);
            ImGui::Text("Distance: %.2f", g_Camera.getDistance());
            ImGui::Text("Yaw: %.2f", g_Camera.getYaw());
            ImGui::Text("Pitch: %.2f", g_Camera.getPitch());
            ImGui::Text("Position: (%.2f, %.2f, %.2f)", g_Camera.getPosition().x, g_Camera.getPosition().y, g_Camera.getPosition().z);
            ImGui::Text("Forward: (%.2f, %.2f, %.2f)", g_Camera.getForward().x, g_Camera.getForward().y, g_Camera.getForward().z);
            ImGui::Text("Right: (%.2f, %.2f, %.2f)", g_Camera.getRight().x, g_Camera.getRight().y, g_Camera.getRight().z);
            ImGui::Text("Up: (%.2f, %.2f, %.2f)", g_Camera.getUp().x, g_Camera.getUp().y, g_Camera.getUp().z);
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 1.0f, 0.0f, 1.0f));
            ImGui::Text("=== SPAWN SETTINGS ===");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Spawn Mass: %.6f", g_SpawnMass);
            ImGui::Text("Spawn Vel: (%.2f, %.2f, %.2f)", g_SpawnVelX, g_SpawnVelY, g_SpawnVelZ);
            ImGui::Text("Spawn Unit: %d", g_SpawnUnit);
            ImGui::Text("Batch Spawn Count: %d", g_BatchSpawnCount);
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 1.0f, 0.0f, 1.0f));
            ImGui::Text("=== SELECTION ===");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Selected Index: %d", g_SelectedIndex);
            ImGui::Text("Select Requested: %s", g_SelectRequested ? "YES" : "NO");
            if (g_SelectedIndex >= 0) {
                ImGui::Text("Selected Mass: %.2f", g_SelectedData.pos[3]);
                ImGui::Text("Selected Pos: (%.2f, %.2f, %.2f)", g_SelectedData.pos[0], g_SelectedData.pos[1], g_SelectedData.pos[2]);
                ImGui::Text("Selected Vel: (%.2f, %.2f, %.2f)", g_SelectedData.vel[0], g_SelectedData.vel[1], g_SelectedData.vel[2]);
                ImGui::Text("Selected Type: %s", getTypeName(g_SelectedData.dat[0]).c_str());
                ImGui::Text("Selected Radius: %.2f", g_SelectedData.dat[2]);
                ImGui::Text("Selected Temp: %.0f K", g_SelectedData.dat[3]);
            }
            
            ImGui::Spacing();
            if (ImGui::Button("Log Particle Buffer Info", ImVec2(-1, 0))) {
                printf("[DEBUG] Particle buffer: %d active, max %d\n", g_ParticleCount, g_ParticleSystem.getMaxParticles());
                printf("[DEBUG] Staging buffer: %p\n", (void*)g_ParticleSystem.getStagingBuffer());
            }
            if (ImGui::Button("Log Camera Matrices", ImVec2(-1, 0))) {
                float aspect = (float)g_MainWindowData.Width / (float)g_MainWindowData.Height;
                glm::mat4 proj = g_Camera.getProjectionMatrix(aspect, 45.0f, 0.1f, 1e7f);
                glm::mat4 view = g_Camera.getViewMatrix();
                printf("[DEBUG] Projection:\n");
                for (int i = 0; i < 4; i++) {
                    for (int j = 0; j < 4; j++) printf("  %.4f", proj[i][j]);
                    printf("\n");
                }
                printf("[DEBUG] View:\n");
                for (int i = 0; i < 4; i++) {
                    for (int j = 0; j < 4; j++) printf("  %.4f", view[i][j]);
                    printf("\n");
                }
            }
            
            ImGui::End();
        }

        // Object Info Window
        if (g_ShowInfoWindow && g_SelectedIndex >= 0) {
            ImGui::SetNextWindowSize(ImVec2(380, 520), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSizeConstraints(ImVec2(300, 400), ImVec2(600, 800));
            ImGui::Begin(("##OBJ_" + generateName(g_SelectedData.dat[1], g_SelectedData.dat[0])).c_str(), &g_ShowInfoWindow, ImGuiWindowFlags_NoSavedSettings);

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("%s", generateName(g_SelectedData.dat[1], g_SelectedData.dat[0]).c_str());
            ImGui::PopStyleColor();
            ImGui::Separator();

            // Preview image from offscreen camera
            if (g_OffscreenDescSet) {
                float previewSize = ImGui::GetContentRegionAvail().x;
                previewSize = std::min(previewSize, 256.0f);
                ImGui::Image(g_OffscreenDescSet, ImVec2(previewSize, previewSize * 0.75f));
                
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
                ImGui::Text("ORBIT CAMERA");
                ImGui::PopStyleColor();
                ImGui::Separator();
                ImGui::SliderFloat("X##selX", &g_SelCamRotX, -3.14f, 3.14f, "%.2f rad");
                ImGui::SliderFloat("Y##selY", &g_SelCamRotY, -3.14f, 3.14f, "%.2f rad");
                ImGui::SliderFloat("Zoom##selZ", &g_SelCamZoom, 0.5f, 500.0f, "%.1f");
            }

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("PROPERTIES");
            ImGui::PopStyleColor();
            ImGui::Separator();
            
            ImGui::Columns(2, "objProps", false);
            ImGui::Text("Type"); ImGui::NextColumn();
            ImGui::Text("%s", getTypeName(g_SelectedData.dat[0]).c_str()); ImGui::NextColumn();
            ImGui::Text("Mass"); ImGui::NextColumn();
            ImGui::Text("%s", formatMetricMass(g_SelectedData.pos[3]).c_str()); ImGui::NextColumn();
            ImGui::Text("Velocity"); ImGui::NextColumn();
            ImGui::Text("%s", formatVelocity(g_SelectedData.vel[0], g_SelectedData.vel[1], g_SelectedData.vel[2]).c_str()); ImGui::NextColumn();
            ImGui::Text("Temperature"); ImGui::NextColumn();
            ImGui::Text("%.0f K", g_SelectedData.dat[3]); ImGui::NextColumn();
            ImGui::Text("Density"); ImGui::NextColumn();
            ImGui::Text("%s", formatDensity(g_SelectedData.pos[3], g_SelectedData.dat[2]).c_str()); ImGui::NextColumn();
            ImGui::Text("Radius"); ImGui::NextColumn();
            ImGui::Text("%.2f u", g_SelectedData.dat[2]); ImGui::NextColumn();
            ImGui::Text("Time Dilation"); ImGui::NextColumn();
            {
                float mass = g_SelectedData.pos[3];
                float radius = g_SelectedData.dat[2] + 1.0f;
                float td = 1.0f / sqrt(std::max(1.0f - std::min(mass / radius * 0.002f, 0.99f), 0.01f));
                ImGui::Text("%.4f", td);
            }
            ImGui::NextColumn();
            ImGui::Columns(1);
            
            ImGui::Spacing();
            ImGui::Separator();
            if (ImGui::Button(g_FollowObject ? "Stop Following" : "Focus Camera", ImVec2(-1, 0))) {
                g_FollowObject = !g_FollowObject;
                if (g_FollowObject) {
                    g_Camera.setTarget(glm::vec3(g_SelectedData.pos[0], g_SelectedData.pos[1], g_SelectedData.pos[2]));
                    g_Camera.setDistance(g_SelectedData.dat[2] * 10.0f + 10.0f);
                }
            }
            if (ImGui::Button("Deselect", ImVec2(-1, 0))) {
                g_SelectedIndex = -1;
                g_ShowInfoWindow = false;
            }
            ImGui::End();
        }

        // Debug Window (F1 to toggle)
        if (g_DebugMode) {
            ImGui::SetNextWindowSize(ImVec2(600, 800), ImGuiCond_FirstUseEver);
            ImGui::Begin("DEBUG PANEL", &g_DebugMode, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoFocusOnAppearing);
            
            // Input Handling Debug
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("INPUT STATE");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("WantCaptureMouse: %s", io.WantCaptureMouse ? "YES" : "NO");
            ImGui::Text("WantCaptureKeyboard: %s", io.WantCaptureKeyboard ? "YES" : "NO");
            ImGui::Text("MousePos: (%.1f, %.1f)", io.MousePos.x, io.MousePos.y);
            ImGui::Text("MouseDelta: (%.1f, %.1f)", io.MouseDelta.x, io.MouseDelta.y);
            ImGui::Text("MouseWheel: %.1f", io.MouseWheel);
            ImGui::Text("MouseDown[0]: %s", ImGui::IsMouseDown(0) ? "YES" : "NO");
            ImGui::Text("MouseDown[1]: %s", ImGui::IsMouseDown(1) ? "YES" : "NO");
            ImGui::Text("MouseDown[2]: %s", ImGui::IsMouseDown(2) ? "YES" : "NO");
            ImGui::Text("MouseClicked[0]: %s", ImGui::IsMouseClicked(0) ? "YES" : "NO");
            ImGui::Text("MouseDragging[0]: %s", ImGui::IsMouseDragging(0) ? "YES" : "NO");
            ImGui::Text("MouseDragging[1]: %s", ImGui::IsMouseDragging(1) ? "YES" : "NO");
            ImGui::Text("MouseDragging[2]: %s", ImGui::IsMouseDragging(2) ? "YES" : "NO");
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("CAMERA STATE");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Target: (%.3f, %.3f, %.3f)", g_Camera.getTarget().x, g_Camera.getTarget().y, g_Camera.getTarget().z);
            ImGui::Text("Position: (%.3f, %.3f, %.3f)", g_Camera.getPosition().x, g_Camera.getPosition().y, g_Camera.getPosition().z);
            ImGui::Text("Distance: %.3f", g_Camera.getDistance());
            ImGui::Text("Yaw: %.3f rad (%.1f deg)", g_Camera.getYaw(), glm::degrees(g_Camera.getYaw()));
            ImGui::Text("Pitch: %.3f rad (%.1f deg)", g_Camera.getPitch(), glm::degrees(g_Camera.getPitch()));
            ImGui::Text("Forward: (%.3f, %.3f, %.3f)", g_Camera.getForward().x, g_Camera.getForward().y, g_Camera.getForward().z);
            ImGui::Text("Right: (%.3f, %.3f, %.3f)", g_Camera.getRight().x, g_Camera.getRight().y, g_Camera.getRight().z);
            ImGui::Text("Up: (%.3f, %.3f, %.3f)", g_Camera.getUp().x, g_Camera.getUp().y, g_Camera.getUp().z);
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("MOUSE RAY PROJECTION");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("MouseRayOrigin: (%.3f, %.3f, %.3f)", g_MouseRayOrigin.x, g_MouseRayOrigin.y, g_MouseRayOrigin.z);
            ImGui::Text("MouseRayDir: (%.3f, %.3f, %.3f)", g_MouseRayDir.x, g_MouseRayDir.y, g_MouseRayDir.z);
            ImGui::Text("MouseWorld: (%.3f, %.3f, %.3f)", g_MouseWorld.x, g_MouseWorld.y, g_MouseWorld.z);
            ImGui::Text("MouseX/Y/Z: (%.3f, %.3f, %.3f)", g_MouseX, g_MouseY, g_MouseZ);
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("SIMULATION STATE");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Time Scale: %.2f", g_TimeScale);
            ImGui::Text("Gravity: %.2f", g_Gravity);
            ImGui::Text("Particle Count: %d", g_ParticleCount);
            ImGui::Text("Sim Time: %.3f", g_SimTime);
            ImGui::Text("Relativistic: %s", g_Relativistic ? "ON" : "OFF");
            ImGui::Text("Stop Requested: %s", g_StopRequested ? "YES" : "NO");
            ImGui::Text("Mouse Mass: %.1f", g_MouseMass);
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("SPAWN TOOL STATE");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Spawn Mode: %s", g_SpawnMode ? "ON" : "OFF");
            ImGui::Text("Wants To Spawn: %s", g_WantsToSpawn ? "YES" : "NO");
            ImGui::Text("Batch Spawn Count: %d", g_BatchSpawnCount);
            ImGui::Text("Spawn Mass: %.6f", g_SpawnMass);
            ImGui::Text("Spawn Vel: (%.3f, %.3f, %.3f)", g_SpawnVelX, g_SpawnVelY, g_SpawnVelZ);
            ImGui::Text("Spawn Depth Z: %.1f", g_MouseZ);
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("SELECTION STATE");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Selected Index: %d", g_SelectedIndex);
            ImGui::Text("Select Requested: %s", g_SelectRequested ? "YES" : "NO");
            if (g_SelectedIndex >= 0) {
                ImGui::Text("Sel Mass: %.6f", g_SelectedData.pos[3]);
                ImGui::Text("Sel Pos: (%.3f, %.3f, %.3f)", g_SelectedData.pos[0], g_SelectedData.pos[1], g_SelectedData.pos[2]);
                ImGui::Text("Sel Vel: (%.3f, %.3f, %.3f)", g_SelectedData.vel[0], g_SelectedData.vel[1], g_SelectedData.vel[2]);
                ImGui::Text("Sel Type: %.0f", g_SelectedData.dat[0]);
                ImGui::Text("Sel Radius: %.3f", g_SelectedData.dat[2]);
                ImGui::Text("Sel Temp: %.1f", g_SelectedData.dat[3]);
            }
            
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.80f, 0.85f, 1.0f));
            ImGui::Text("VULKAN STATE");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Text("Frame Index: %d", g_MainWindowData.FrameIndex);
            ImGui::Text("Semaphore Index: %d", g_MainWindowData.SemaphoreIndex);
            ImGui::Text("Image Count: %d", g_MainWindowData.ImageCount);
            ImGui::Text("Width: %d", g_MainWindowData.Width);
            ImGui::Text("Height: %d", g_MainWindowData.Height);
            ImGui::Text("Min Image Count: %d", g_MinImageCount);
            ImGui::Text("Swap Chain Rebuild: %s", g_SwapChainRebuild ? "YES" : "NO");
            
            ImGui::Spacing();
            if (ImGui::Button("Log Particle 0 Data")) {
                if (g_ParticleCount > 0) {
                    ParticleData p0 = g_ParticleSystem.getParticle(0);
                    fprintf(stderr, "Particle 0: pos=(%.3f,%.3f,%.3f, mass=%.6f) vel=(%.3f,%.3f,%.3f) dat=(%.0f,%.3f,%.3f,%.1f)\n",
                        p0.pos[0], p0.pos[1], p0.pos[2], p0.pos[3],
                        p0.vel[0], p0.vel[1], p0.vel[2],
                        p0.dat[0], p0.dat[1], p0.dat[2], p0.dat[3]);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Log All Particles (first 10)")) {
                for (int i = 0; i < std::min(g_ParticleCount, 10); i++) {
                    ParticleData p = g_ParticleSystem.getParticle(i);
                    if (p.pos[3] > 0.0f) {
                        fprintf(stderr, "P%d: pos=(%.3f,%.3f,%.3f, m=%.6f) type=%.0f\n",
                            i, p.pos[0], p.pos[1], p.pos[2], p.pos[3], p.dat[0]);
                    }
                }
            }
            
            ImGui::End();
        }

        // Rendering
        ImGui::Render();
        ImDrawData* draw_data = ImGui::GetDrawData();
        const bool is_minimized = (draw_data->DisplaySize.x <= 0.0f || draw_data->DisplaySize.y <= 0.0f);
        if (!is_minimized)
        {
            if (!io.WantCaptureKeyboard || ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_S) || ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_D) || ImGui::IsKeyDown(ImGuiKey_R) || ImGui::IsKeyDown(ImGuiKey_F) || ImGui::IsKeyDown(ImGuiKey_Q) || ImGui::IsKeyDown(ImGuiKey_E)) {
                // F1 to toggle debug mode
                if (ImGui::IsKeyPressed(ImGuiKey_F1)) {
                    g_DebugMode = !g_DebugMode;
                }
                
                float moveSpeed = 0.5f * (g_Camera.getDistance() / 25.0f);
                if (ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) moveSpeed *= 3.0f;
                // Camera-local movement (Universe Sandbox style)
                float fwd = 0.0f, rgt = 0.0f, up = 0.0f;
                if (ImGui::IsKeyDown(ImGuiKey_W)) fwd += moveSpeed;
                if (ImGui::IsKeyDown(ImGuiKey_S)) fwd -= moveSpeed;
                if (ImGui::IsKeyDown(ImGuiKey_A)) rgt -= moveSpeed;
                if (ImGui::IsKeyDown(ImGuiKey_D)) rgt += moveSpeed;
                if (ImGui::IsKeyDown(ImGuiKey_R)) up += moveSpeed;
                if (ImGui::IsKeyDown(ImGuiKey_F)) up -= moveSpeed;
                if (fwd != 0.0f || rgt != 0.0f || up != 0.0f)
                    g_Camera.moveLocal(fwd, rgt, up);
                
                if (ImGui::IsKeyDown(ImGuiKey_Q)) g_Camera.zoom(moveSpeed * 2.0f);
                if (ImGui::IsKeyDown(ImGuiKey_E)) g_Camera.zoom(-moveSpeed * 2.0f);
            }

            if (!io.WantCaptureMouse) {
                // Camera Zoom
                if (io.MouseWheel != 0.0f) g_Camera.zoom(-io.MouseWheel * 2.0f);
                
                // Camera Pan
                if (ImGui::IsMouseDragging(2) || (ImGui::IsMouseDragging(0) && !g_SpawnMode)) {
                    g_FollowObject = false;
                    float aspect = (float)wd->Width / (float)wd->Height;
                    g_Camera.pan(io.MouseDelta.x / (float)wd->Width, io.MouseDelta.y / (float)wd->Height, aspect, 45.0f);
                }
                
                // Camera Orbit
                if (ImGui::IsMouseDragging(1)) {
                    g_Camera.orbit(io.MouseDelta.x * 0.01f, io.MouseDelta.y * 0.01f);
                }

                // Mouse ray projection to 3D world
                float ndcX = (io.MousePos.x / (float)wd->Width) * 2.0f - 1.0f;
                float ndcY = 1.0f - (io.MousePos.y / (float)wd->Height) * 2.0f;
                glm::vec3 worldPos;
                g_Camera.screenToWorld(ndcX, ndcY, wd->Width, wd->Height, worldPos);
                g_MouseX = worldPos.x;
                g_MouseY = worldPos.y;
                g_MouseZ = worldPos.z;
                g_MouseWorld = worldPos;
                g_MouseRayOrigin = g_Camera.getPosition();
                g_MouseRayDir = glm::normalize(worldPos - g_Camera.getPosition());
                g_MouseMass = ImGui::IsKeyDown(ImGuiKey_Space) ? -50000.0f : 0.0f;
                
                if (ImGui::IsMouseClicked(0) && g_SpawnMode) {
                    g_WantsToSpawn = true;
                } else if (ImGui::IsMouseClicked(0) && !g_SpawnMode) {
                    g_SelectRequested = true;
                }
            } else {
                g_MouseMass = 0.0f;
            }

            wd->ClearValue.color.float32[0] = clear_color.x * clear_color.w;
            wd->ClearValue.color.float32[1] = clear_color.y * clear_color.w;
            wd->ClearValue.color.float32[2] = clear_color.z * clear_color.w;
            wd->ClearValue.color.float32[3] = clear_color.w;
            FrameRender(wd, draw_data);
            FramePresent(wd);

            if (g_SelectRequested && g_ParticleCount > 0) {
                vkQueueWaitIdle(g_Queue);
                float bestDist = 5.0f; // max selection distance
                int bestIdx = -1;
                for (int i = 0; i < g_ParticleCount; i++) {
                    ParticleData pd = g_ParticleSystem.getParticle(i);
                    if (pd.pos[3] <= 0.0f) continue;
                    glm::vec3 pPos(pd.pos[0], pd.pos[1], pd.pos[2]);
                    glm::vec3 diff = pPos - g_MouseRayOrigin;
                    float proj = glm::dot(diff, g_MouseRayDir);
                    float closestDist = glm::length(diff - g_MouseRayDir * proj);
                    if (closestDist < bestDist) {
                        bestDist = closestDist;
                        bestIdx = i;
                    }
                }
                if (bestIdx >= 0) {
                    g_SelectedIndex = bestIdx;
                    g_SelectedData = g_ParticleSystem.getParticle(bestIdx);
                    g_ShowInfoWindow = true;
                } else {
                    g_SelectedIndex = -1;
                    g_ShowInfoWindow = false;
                }
                g_SelectRequested = false;
            }
        }
    }

    // Cleanup
    err = vkDeviceWaitIdle(g_Device);
    check_vk_result(err);
    destroyOffscreenResources();
    g_ParticleSystem.cleanup();
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    CleanupVulkanWindow();
    CleanupVulkan();

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}
