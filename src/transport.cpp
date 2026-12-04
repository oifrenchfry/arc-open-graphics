// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define VK_USE_PLATFORM_WIN32_KHR
#define VK_NO_PROTOTYPES
#include <windows.h>
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <vulkan/vulkan.h>
#include "arc/transport.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

using Microsoft::WRL::ComPtr;
namespace {
constexpr uint32_t width = 64, height = 64, layers = 2;
constexpr VkDeviceSize buffer_size = width * height * layers * 4;

void hr_check(HRESULT hr, const char* operation) {
    if (FAILED(hr)) {
        std::ostringstream text;
        text << operation << ": HRESULT 0x" << std::hex << static_cast<uint32_t>(hr);
        throw std::runtime_error(text.str());
    }
}
void vk_check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + ": VkResult " + std::to_string(result));
}
struct Unsupported : std::runtime_error { using std::runtime_error::runtime_error; };

std::string utf8(const wchar_t* input) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, input, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string output(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, input, -1, output.data(), size, nullptr, nullptr);
    output.pop_back();
    return output;
}

struct Handle {
    HANDLE value = nullptr;
    ~Handle() { if (value) CloseHandle(value); }
};

// The loader and all Vulkan objects are process-local. No ICD registration,
// registry edits, kernel patching, or guessed Intel private-data submission.
struct Vulkan {
    HMODULE loader = nullptr;
    VkInstance instance = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t family = 0;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory image_memory = VK_NULL_HANDLE;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory buffer_memory = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    void* mapped = nullptr;

#define INSTANCE_FUNCTIONS(X) \
    X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties2) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkEnumerateDeviceExtensionProperties) \
    X(vkGetPhysicalDeviceImageFormatProperties2) X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkCreateDevice) X(vkGetDeviceProcAddr)
#define DEVICE_FUNCTIONS(X) \
    X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) \
    X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) \
    X(vkGetMemoryWin32HandlePropertiesKHR) X(vkAllocateMemory) X(vkFreeMemory) \
    X(vkBindImageMemory) X(vkCreateBuffer) X(vkDestroyBuffer) \
    X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkMapMemory) X(vkUnmapMemory) \
    X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) \
    X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkResetCommandBuffer) X(vkCmdPipelineBarrier) X(vkCmdClearColorImage) \
    X(vkCmdCopyImageToBuffer) X(vkCreateFence) X(vkDestroyFence) X(vkResetFences) \
    X(vkQueueSubmit) X(vkWaitForFences)
#define DECLARE(name) PFN_##name name = nullptr;
    INSTANCE_FUNCTIONS(DECLARE)
    DEVICE_FUNCTIONS(DECLARE)
#undef DECLARE

    ~Vulkan() {
        if (device && vkDeviceWaitIdle) vkDeviceWaitIdle(device);
        if (mapped && vkUnmapMemory) vkUnmapMemory(device, buffer_memory);
        if (fence && vkDestroyFence) vkDestroyFence(device, fence, nullptr);
        if (pool && vkDestroyCommandPool) vkDestroyCommandPool(device, pool, nullptr);
        if (buffer && vkDestroyBuffer) vkDestroyBuffer(device, buffer, nullptr);
        if (buffer_memory && vkFreeMemory) vkFreeMemory(device, buffer_memory, nullptr);
        if (image && vkDestroyImage) vkDestroyImage(device, image, nullptr);
        if (image_memory && vkFreeMemory) vkFreeMemory(device, image_memory, nullptr);
        if (device && vkDestroyDevice) vkDestroyDevice(device, nullptr);
        if (instance && vkDestroyInstance) vkDestroyInstance(instance, nullptr);
        if (loader) FreeLibrary(loader);
    }

    void initialize(const arc::Adapter& adapter) {
        loader = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!loader) throw Unsupported("System Vulkan loader not installed.");
        const auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader, "vkGetInstanceProcAddr"));
        if (!get) throw Unsupported("Vulkan loader has no vkGetInstanceProcAddr.");
        const auto create = reinterpret_cast<PFN_vkCreateInstance>(get(nullptr, "vkCreateInstance"));
        if (!create) throw Unsupported("Vulkan loader has no vkCreateInstance.");
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "Arc Windows Port transport host";
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        vk_check(create(&info, nullptr, &instance), "vkCreateInstance");
#define LOAD_INSTANCE(name) \
        name = reinterpret_cast<PFN_##name>(get(instance, #name)); \
        if (!name) throw Unsupported("Missing instance entry point: " #name);
        INSTANCE_FUNCTIONS(LOAD_INSTANCE)
#undef LOAD_INSTANCE
        uint32_t count = 0;
        vk_check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "Enumerate Vulkan devices");
        std::vector<VkPhysicalDevice> devices(count);
        vk_check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "Enumerate Vulkan devices");
        for (const auto candidate : devices) {
            VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
            VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
            properties.pNext = &id;
            vkGetPhysicalDeviceProperties2(candidate, &properties);
            LUID luid{adapter.luid_low, adapter.luid_high};
            if (id.deviceLUIDValid && std::memcmp(id.deviceLUID, &luid, VK_LUID_SIZE) == 0) {
                physical = candidate;
                break;
            }
        }
        if (!physical) throw Unsupported("No Vulkan device matches the DXGI adapter LUID.");
        count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
        std::vector<VkQueueFamilyProperties> queues(count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, queues.data());
        bool found = false;
        for (uint32_t i = 0; i < count; ++i) {
            if (queues[i].queueCount && (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
                family = i; found = true; break;
            }
        }
        if (!found) throw Unsupported("Selected Vulkan device has no graphics queue.");
        vk_check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr), "Enumerate extensions");
        std::vector<VkExtensionProperties> extensions(count);
        vk_check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, extensions.data()), "Enumerate extensions");
        const char* required[] = {VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_WIN32_KEYED_MUTEX_EXTENSION_NAME};
        for (const auto name : required) {
            bool present = false;
            for (const auto& extension : extensions)
                if (std::strcmp(extension.extensionName, name) == 0) present = true;
            if (!present) throw Unsupported(std::string("Required extension missing: ") + name);
        }
        const float priority = 1.0f;
        VkDeviceQueueCreateInfo queue_info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queue_info.queueFamilyIndex = family;
        queue_info.queueCount = 1;
        queue_info.pQueuePriorities = &priority;
        VkDeviceCreateInfo device_info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        device_info.queueCreateInfoCount = 1;
        device_info.pQueueCreateInfos = &queue_info;
        device_info.enabledExtensionCount = 2;
        device_info.ppEnabledExtensionNames = required;
        vk_check(vkCreateDevice(physical, &device_info, nullptr, &device), "vkCreateDevice");
#define LOAD_DEVICE(name) \
        name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name)); \
        if (!name) throw Unsupported("Missing device entry point: " #name);
        DEVICE_FUNCTIONS(LOAD_DEVICE)
#undef LOAD_DEVICE
        vkGetDeviceQueue(device, family, 0, &queue);
    }

    uint32_t memory_type(uint32_t bits, VkMemoryPropertyFlags flags) {
        VkPhysicalDeviceMemoryProperties memory{};
        vkGetPhysicalDeviceMemoryProperties(physical, &memory);
        for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags) return i;
        throw Unsupported("No memory type satisfies the shared image/readback requirements.");
    }

    void import_image(HANDLE shared) {
        VkPhysicalDeviceExternalImageFormatInfo external{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
        external.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
        VkPhysicalDeviceImageFormatInfo2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
        query.pNext = &external;
        query.format = VK_FORMAT_R8G8B8A8_UNORM;
        query.type = VK_IMAGE_TYPE_2D;
        query.tiling = VK_IMAGE_TILING_OPTIMAL;
        query.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT
            | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VkExternalImageFormatProperties external_properties{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
        VkImageFormatProperties2 properties{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
        properties.pNext = &external_properties;
        const auto status = vkGetPhysicalDeviceImageFormatProperties2(physical, &query, &properties);
        if (status == VK_ERROR_FORMAT_NOT_SUPPORTED) throw Unsupported("RGBA8 D3D11 texture import format is unsupported.");
        vk_check(status, "Query external image support");
        if (!(external_properties.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT))
            throw Unsupported("RGBA8 D3D11 texture memory is not importable.");
        if (properties.imageFormatProperties.maxArrayLayers < layers)
            throw Unsupported("Shared image format does not support stereo array layers.");
        VkExternalMemoryImageCreateInfo external_image{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
        external_image.handleTypes = external.handleType;
        VkImageCreateInfo image_info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        image_info.pNext = &external_image;
        image_info.imageType = VK_IMAGE_TYPE_2D;
        image_info.format = query.format;
        image_info.extent = {width, height, 1};
        image_info.mipLevels = 1;
        image_info.arrayLayers = layers;
        image_info.samples = VK_SAMPLE_COUNT_1_BIT;
        image_info.tiling = query.tiling;
        image_info.usage = query.usage;
        image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        vk_check(vkCreateImage(device, &image_info, nullptr, &image), "vkCreateImage");
        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements(device, image, &requirements);
        VkMemoryWin32HandlePropertiesKHR handle_properties{VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR};
        vk_check(vkGetMemoryWin32HandlePropertiesKHR(device, external.handleType, shared, &handle_properties), "Query shared NT-handle memory");
        VkImportMemoryWin32HandleInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR};
        import.handleType = external.handleType;
        import.handle = shared;
        VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
        dedicated.pNext = &import;
        dedicated.image = image;
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.pNext = &dedicated;
        allocation.allocationSize = requirements.size;
        allocation.memoryTypeIndex = memory_type(requirements.memoryTypeBits & handle_properties.memoryTypeBits, 0);
        vk_check(vkAllocateMemory(device, &allocation, nullptr, &image_memory), "Import D3D11 texture allocation");
        vk_check(vkBindImageMemory(device, image, image_memory, 0), "Bind imported image");

        VkBufferCreateInfo buffer_info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        buffer_info.size = buffer_size;
        buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        vk_check(vkCreateBuffer(device, &buffer_info, nullptr, &buffer), "Create readback buffer");
        vkGetBufferMemoryRequirements(device, buffer, &requirements);
        allocation.pNext = nullptr;
        allocation.allocationSize = requirements.size;
        allocation.memoryTypeIndex = memory_type(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vk_check(vkAllocateMemory(device, &allocation, nullptr, &buffer_memory), "Allocate readback buffer");
        vk_check(vkBindBufferMemory(device, buffer, buffer_memory, 0), "Bind readback buffer");
        vk_check(vkMapMemory(device, buffer_memory, 0, buffer_size, 0, &mapped), "Map readback buffer");
    }

    VkCommandBuffer record_copy() {
        VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool_info.queueFamilyIndex = family;
        vk_check(vkCreateCommandPool(device, &pool_info, nullptr, &pool), "Create command pool");
        VkCommandBufferAllocateInfo allocation{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocation.commandPool = pool;
        allocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocation.commandBufferCount = 1;
        VkCommandBuffer command = VK_NULL_HANDLE;
        vk_check(vkAllocateCommandBuffers(device, &allocation, &command), "Allocate command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vk_check(vkBeginCommandBuffer(command, &begin), "Begin command buffer");
        VkImageMemoryBarrier acquire{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        acquire.srcAccessMask = 0;
        acquire.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        acquire.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        acquire.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        acquire.srcQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
        acquire.dstQueueFamilyIndex = family;
        acquire.image = image;
        acquire.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers};
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &acquire);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, layers};
        copy.imageExtent = {width, height, 1};
        vkCmdCopyImageToBuffer(command, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
        VkImageMemoryBarrier release = acquire;
        release.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        release.dstAccessMask = 0;
        release.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        release.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        release.srcQueueFamilyIndex = family;
        release.dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
        VkBufferMemoryBarrier readback{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        readback.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        readback.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        readback.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        readback.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        readback.buffer = buffer;
        readback.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
            0, 0, nullptr, 1, &readback, 1, &release);
        vk_check(vkEndCommandBuffer(command), "End command buffer");
        VkFenceCreateInfo fence_info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        vk_check(vkCreateFence(device, &fence_info, nullptr, &fence), "Create completion fence");
        return command;
    }

    VkCommandBuffer allocate_reverse() {
        VkCommandBufferAllocateInfo allocation{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocation.commandPool = pool;
        allocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocation.commandBufferCount = 1;
        VkCommandBuffer command = VK_NULL_HANDLE;
        vk_check(vkAllocateCommandBuffers(device, &allocation, &command), "Allocate reverse command buffer");
        return command;
    }

    void record_reverse(VkCommandBuffer command, const float (&colors)[layers][4]) {
        vk_check(vkResetCommandBuffer(command, 0), "Reset reverse command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vk_check(vkBeginCommandBuffer(command, &begin), "Begin reverse command buffer");
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
        barrier.dstQueueFamilyIndex = family;
        barrier.image = image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers};
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &barrier);
        for (uint32_t eye = 0; eye < layers; ++eye) {
            VkClearColorValue color{};
            std::memcpy(color.float32, colors[eye], sizeof(color.float32));
            VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, eye, 1};
            vkCmdClearColorImage(command, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &range);
        }
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = 0;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.srcQueueFamilyIndex = family;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
            0, 0, nullptr, 0, nullptr, 1, &barrier);
        vk_check(vkEndCommandBuffer(command), "End reverse command buffer");
    }

    void copy(VkCommandBuffer command, uint64_t acquire_key, uint64_t release_key) {
        uint32_t timeout = 2000;
        VkWin32KeyedMutexAcquireReleaseInfoKHR mutex{VK_STRUCTURE_TYPE_WIN32_KEYED_MUTEX_ACQUIRE_RELEASE_INFO_KHR};
        mutex.acquireCount = 1;
        mutex.pAcquireSyncs = &image_memory;
        mutex.pAcquireKeys = &acquire_key;
        mutex.pAcquireTimeouts = &timeout;
        mutex.releaseCount = 1;
        mutex.pReleaseSyncs = &image_memory;
        mutex.pReleaseKeys = &release_key;
        VkSubmitInfo submission{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submission.pNext = &mutex;
        submission.commandBufferCount = 1;
        submission.pCommandBuffers = &command;
        vk_check(vkResetFences(device, 1, &fence), "Reset completion fence");
        vk_check(vkQueueSubmit(queue, 1, &submission, fence), "Submit keyed-mutex copy");
        vk_check(vkWaitForFences(device, 1, &fence, VK_TRUE, 5'000'000'000ULL), "Wait for shared-texture copy");
    }
};
}

namespace arc {
std::vector<Adapter> enumerate_adapters() {
    ComPtr<IDXGIFactory1> factory;
    hr_check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1");
    std::vector<Adapter> output;
    for (UINT i = 0;; ++i) {
        ComPtr<IDXGIAdapter1> adapter;
        const auto status = factory->EnumAdapters1(i, &adapter);
        if (status == DXGI_ERROR_NOT_FOUND) break;
        hr_check(status, "EnumAdapters1");
        DXGI_ADAPTER_DESC1 desc{};
        hr_check(adapter->GetDesc1(&desc), "GetDesc1");
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
        output.push_back({utf8(desc.Description), desc.VendorId, desc.DeviceId,
            desc.DedicatedVideoMemory, desc.AdapterLuid.LowPart, desc.AdapterLuid.HighPart});
    }
    return output;
}

Result test_stereo_interop(const Adapter& selected, uint32_t frames) {
    Result result;
    try {
        if (frames < 1 || frames > 1000) throw std::runtime_error("Frame count must be 1..1000.");
        ComPtr<IDXGIFactory1> factory;
        hr_check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1");
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT index = 0;; ++index) {
            ComPtr<IDXGIAdapter1> candidate;
            const auto status = factory->EnumAdapters1(index, &candidate);
            if (status == DXGI_ERROR_NOT_FOUND) break;
            hr_check(status, "EnumAdapters1");
            DXGI_ADAPTER_DESC1 desc{};
            hr_check(candidate->GetDesc1(&desc), "GetDesc1");
            if (desc.AdapterLuid.LowPart == selected.luid_low && desc.AdapterLuid.HighPart == selected.luid_high) {
                adapter = candidate; break;
            }
        }
        if (!adapter) throw std::runtime_error("Selected adapter disappeared.");
        ComPtr<ID3D11Device> d3d;
        ComPtr<ID3D11DeviceContext> context;
        const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
        hr_check(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
            levels, 2, D3D11_SDK_VERSION, &d3d, nullptr, &context), "Create hardware D3D11 device");
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width; desc.Height = height;
        desc.MipLevels = 1; desc.ArraySize = layers;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
        ComPtr<ID3D11Texture2D> texture;
        hr_check(d3d->CreateTexture2D(&desc, nullptr, &texture), "Create shared stereo texture");
        ComPtr<IDXGIKeyedMutex> mutex;
        hr_check(texture.As(&mutex), "Get shared keyed mutex");
        ComPtr<IDXGIResource1> resource;
        hr_check(texture.As(&resource), "Get shared DXGI resource");
        Handle handle;
        hr_check(resource->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE,
            nullptr, &handle.value), "Create shared NT handle");
        std::array<ComPtr<ID3D11RenderTargetView>, layers> views;
        for (uint32_t eye = 0; eye < layers; ++eye) {
            D3D11_RENDER_TARGET_VIEW_DESC view{};
            view.Format = desc.Format;
            view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
            view.Texture2DArray.FirstArraySlice = eye;
            view.Texture2DArray.ArraySize = 1;
            hr_check(d3d->CreateRenderTargetView(texture.Get(), &view, &views[eye]), "Create eye render target");
        }
        D3D11_TEXTURE2D_DESC staging_desc = desc;
        staging_desc.Usage = D3D11_USAGE_STAGING;
        staging_desc.BindFlags = 0;
        staging_desc.MiscFlags = 0;
        staging_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> staging;
        hr_check(d3d->CreateTexture2D(&staging_desc, nullptr, &staging), "Create D3D11 readback texture");
        Vulkan vk;
        vk.initialize(selected);
        vk.import_image(handle.value);
        const auto command = vk.record_copy();
        const auto reverse_command = vk.allocate_reverse();
        for (uint32_t frame = 0; frame < frames; ++frame) {
            const uint64_t d3d_key = static_cast<uint64_t>(frame) * 4;
            const uint64_t vk_key = d3d_key + 1;
            // AcquireSync can return WAIT_TIMEOUT/WAIT_ABANDONED as success HRESULTs.
            const auto acquire = mutex->AcquireSync(d3d_key, 2000);
            if (acquire != S_OK) {
                std::ostringstream error;
                error << "D3D11 keyed-mutex acquire failed/timed out: 0x" << std::hex << acquire;
                throw std::runtime_error(error.str());
            }
            const float changing = static_cast<float>((frame % 4) + 1) / 5.0f;
            const float colors[layers][4] = {{changing, 0.25f, 0.75f, 1.0f}, {0.75f, changing, 0.25f, 1.0f}};
            for (uint32_t eye = 0; eye < layers; ++eye)
                context->ClearRenderTargetView(views[eye].Get(), colors[eye]);
            context->Flush();
            hr_check(mutex->ReleaseSync(vk_key), "D3D11 release to Vulkan");
            vk.copy(command, vk_key, d3d_key + 2);
            const auto* pixels = static_cast<const uint8_t*>(vk.mapped);
            for (uint32_t eye = 0; eye < layers; ++eye) {
                for (uint32_t pixel = 0; pixel < width * height; ++pixel) {
                    for (uint32_t component = 0; component < 4; ++component) {
                        const int expected = static_cast<int>(std::lround(colors[eye][component] * 255));
                        const int actual = pixels[(eye * width * height + pixel) * 4 + component];
                        if (std::abs(actual - expected) > 1) {
                            std::ostringstream error;
                            error << "Pixel mismatch: frame " << frame << ", eye " << eye
                                  << ", pixel " << pixel << ", component " << component
                                  << ", expected " << expected << ", got " << actual;
                            throw std::runtime_error(error.str());
                        }
                    }
                    ++result.checked_pixels;
                }
            }
            // Exercise the frame-delivery direction too: Vulkan writes both eye
            // layers, then D3D11 consumes exactly the same allocation.
            const float reverse_colors[layers][4] = {{0.25f, 0.75f, changing, 1.0f}, {changing, 0.75f, 0.25f, 1.0f}};
            vk.record_reverse(reverse_command, reverse_colors);
            vk.copy(reverse_command, d3d_key + 2, d3d_key + 3);
            const auto reverse_acquire = mutex->AcquireSync(d3d_key + 3, 2000);
            if (reverse_acquire != S_OK) throw std::runtime_error("D3D11 acquire after Vulkan write failed or timed out.");
            context->CopyResource(staging.Get(), texture.Get());
            for (uint32_t eye = 0; eye < layers; ++eye) {
                D3D11_MAPPED_SUBRESOURCE readback{};
                hr_check(context->Map(staging.Get(), eye, D3D11_MAP_READ, 0, &readback), "Map D3D11 readback");
                std::vector<uint8_t> eye_pixels(width * height * 4);
                for (uint32_t row = 0; row < height; ++row)
                    std::memcpy(eye_pixels.data() + row * width * 4,
                        static_cast<const uint8_t*>(readback.pData) + row * readback.RowPitch, width * 4);
                context->Unmap(staging.Get(), eye);
                for (uint32_t pixel = 0; pixel < width * height; ++pixel) {
                    for (uint32_t component = 0; component < 4; ++component) {
                        const int expected = static_cast<int>(std::lround(reverse_colors[eye][component] * 255));
                        const int actual = eye_pixels[pixel * 4 + component];
                        if (std::abs(actual - expected) > 1) {
                            std::ostringstream error;
                            error << "Vulkan -> D3D11 pixel mismatch: frame " << frame << ", eye " << eye
                                  << ", pixel " << pixel << ", component " << component
                                  << ", expected " << expected << ", got " << actual;
                            throw std::runtime_error(error.str());
                        }
                    }
                    ++result.checked_pixels;
                }
            }
            context->Flush();
            hr_check(mutex->ReleaseSync(d3d_key + 4), "D3D11 release for next frame");
        }
        result.passed = true;
        result.message = "Bidirectional D3D11 <-> Vulkan stereo sharing verified across changing frames. Uses installed ICD, not ANV.";
    } catch (const Unsupported& error) {
        result.unsupported = true;
        result.message = error.what();
    } catch (const std::exception& error) {
        result.message = error.what();
    }
    return result;
}
}
