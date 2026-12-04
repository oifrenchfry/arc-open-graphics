// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define XR_NO_PROTOTYPES
#define XR_USE_GRAPHICS_API_VULKAN
#define VK_NO_PROTOTYPES
#include <windows.h>
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <openxr/openxr_loader_negotiation.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace {
constexpr const char* layer_name = "XR_APILAYER_ARC_vr_compat";
struct Instance {
    XrInstance handle = XR_NULL_HANDLE;
    PFN_xrGetInstanceProcAddr next = nullptr;
    PFN_xrDestroyInstance destroy = nullptr;
    PFN_xrCreateSession create_session = nullptr;
    PFN_xrDestroySession destroy_session = nullptr;
    PFN_xrCreateSwapchain create_swapchain = nullptr;
    PFN_xrDestroySwapchain destroy_swapchain = nullptr;
    PFN_xrReleaseSwapchainImage release_image = nullptr;
    PFN_xrEndFrame end_frame = nullptr;
    bool serialize = false;
    std::mutex log_mutex;
    std::ofstream log_file;
    void log(const std::string& text) noexcept {
        try {
            std::lock_guard lock(log_mutex);
            if (log_file.is_open()) { log_file << text << '\n'; log_file.flush(); }
            OutputDebugStringA(("ArcVR: " + text + "\n").c_str());
        } catch (...) { /* Logging must never change application behavior. */ }
    }
};
struct Session {
    std::shared_ptr<Instance> instance;
    HMODULE vulkan = nullptr;
    VkQueue queue = VK_NULL_HANDLE;
    PFN_vkQueueWaitIdle wait_idle = nullptr;
    std::atomic<uint64_t> frames{0};
    ~Session() { if (vulkan) FreeLibrary(vulkan); }
};
struct Swapchain {
    std::shared_ptr<Session> session;
};
std::mutex state_mutex;
std::unordered_map<XrInstance, std::shared_ptr<Instance>> instances;
std::unordered_map<XrSession, std::shared_ptr<Session>> sessions;
std::unordered_map<XrSwapchain, std::shared_ptr<Swapchain>> swapchains;

template<class Map, class Handle>
auto lookup(Map& map, Handle handle) -> typename Map::mapped_type {
    std::lock_guard lock(state_mutex);
    const auto item = map.find(handle);
    return item == map.end() ? nullptr : item->second;
}
bool enabled(const char* name) {
    char value[16]{};
    return GetEnvironmentVariableA(name, value, sizeof(value)) == 1 && value[0] == '1';
}
template<class T> bool resolve(const std::shared_ptr<Instance>& state, const char* name, T& target) {
    PFN_xrVoidFunction function = nullptr;
    const auto status = state->next(state->handle, name, &function);
    target = reinterpret_cast<T>(function);
    return XR_SUCCEEDED(status) && target;
}

XrResult XRAPI_CALL destroy_instance(XrInstance instance) {
    const auto state = lookup(instances, instance);
    if (!state) return XR_ERROR_HANDLE_INVALID;
    const auto result = state->destroy(instance);
    if (XR_SUCCEEDED(result)) {
        std::lock_guard lock(state_mutex);
        std::erase_if(swapchains, [&](const auto& item) { return item.second->session->instance == state; });
        std::erase_if(sessions, [&](const auto& item) { return item.second->instance == state; });
        instances.erase(instance);
    }
    return result;
}

XrResult XRAPI_CALL create_session(XrInstance instance, const XrSessionCreateInfo* info, XrSession* session) {
    const auto state = lookup(instances, instance);
    if (!state) return XR_ERROR_HANDLE_INVALID;
    if (!info || !session) return XR_ERROR_VALIDATION_FAILURE;
    std::shared_ptr<Session> next;
    try {
        next = std::make_shared<Session>();
        next->instance = state;
        bool vulkan_binding = false;
        for (auto item = static_cast<const XrBaseInStructure*>(info->next); item; item = item->next) {
            if (item->type != XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR) continue;
            vulkan_binding = true;
            if (!state->serialize) break;
            const auto binding = reinterpret_cast<const XrGraphicsBindingVulkanKHR*>(item);
            next->vulkan = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!next->vulkan) return XR_ERROR_GRAPHICS_DEVICE_INVALID;
            const auto get = reinterpret_cast<PFN_vkGetDeviceProcAddr>(GetProcAddress(next->vulkan, "vkGetDeviceProcAddr"));
            if (!get) return XR_ERROR_GRAPHICS_DEVICE_INVALID;
            const auto get_queue = reinterpret_cast<PFN_vkGetDeviceQueue>(get(binding->device, "vkGetDeviceQueue"));
            next->wait_idle = reinterpret_cast<PFN_vkQueueWaitIdle>(get(binding->device, "vkQueueWaitIdle"));
            if (!get_queue || !next->wait_idle) return XR_ERROR_GRAPHICS_DEVICE_INVALID;
            get_queue(binding->device, binding->queueFamilyIndex, binding->queueIndex, &next->queue);
            if (!next->queue) return XR_ERROR_GRAPHICS_DEVICE_INVALID;
            break;
        }
        const auto result = state->create_session(instance, info, session);
        if (XR_FAILED(result)) return result;
        try { std::lock_guard lock(state_mutex); sessions.emplace(*session, next); }
        catch (...) { state->destroy_session(*session); *session = XR_NULL_HANDLE; return XR_ERROR_OUT_OF_MEMORY; }
        try { state->log(std::string("session created; graphics=") + (vulkan_binding ? "Vulkan" : "other")
            + "; serialize=" + (next->wait_idle ? "on" : "off")); } catch (...) {}
        return result;
    } catch (...) { return XR_ERROR_OUT_OF_MEMORY; }
}

XrResult XRAPI_CALL destroy_session(XrSession session) {
    const auto state = lookup(sessions, session);
    if (!state) return XR_ERROR_HANDLE_INVALID;
    const auto result = state->instance->destroy_session(session);
    if (XR_SUCCEEDED(result)) {
        std::lock_guard lock(state_mutex);
        std::erase_if(swapchains, [&](const auto& item) { return item.second->session == state; });
        sessions.erase(session);
    }
    return result;
}

XrResult XRAPI_CALL create_swapchain(XrSession session, const XrSwapchainCreateInfo* info, XrSwapchain* swapchain) {
    const auto state = lookup(sessions, session);
    if (!state) return XR_ERROR_HANDLE_INVALID;
    if (!info || !swapchain) return XR_ERROR_VALIDATION_FAILURE;
    try {
        auto next = std::make_shared<Swapchain>();
        next->session = state;
        const auto result = state->instance->create_swapchain(session, info, swapchain);
        if (XR_FAILED(result)) return result;
        try { std::lock_guard lock(state_mutex); swapchains.emplace(*swapchain, next); }
        catch (...) { state->instance->destroy_swapchain(*swapchain); *swapchain = XR_NULL_HANDLE; return XR_ERROR_OUT_OF_MEMORY; }
        try {
            std::ostringstream text;
            text << "swapchain created; width=" << info->width << "; height=" << info->height
                 << "; layers=" << info->arraySize << "; format=" << info->format;
            state->instance->log(text.str());
        } catch (...) {}
        return result;
    } catch (...) { return XR_ERROR_OUT_OF_MEMORY; }
}

XrResult XRAPI_CALL destroy_swapchain(XrSwapchain swapchain) {
    const auto state = lookup(swapchains, swapchain);
    if (!state) return XR_ERROR_HANDLE_INVALID;
    const auto result = state->session->instance->destroy_swapchain(swapchain);
    if (XR_SUCCEEDED(result)) { std::lock_guard lock(state_mutex); swapchains.erase(swapchain); }
    return result;
}

XrResult XRAPI_CALL release_image(XrSwapchain swapchain, const XrSwapchainImageReleaseInfo* info) {
    const auto state = lookup(swapchains, swapchain);
    if (!state) return XR_ERROR_HANDLE_INVALID;
    const auto& session = state->session;
    // Experimental, explicit opt-in workaround. The OpenXR Vulkan shared queue
    // must already be externally synchronized by the application at this call.
    // No image-layout, ownership, or format changes are guessed here.
    if (session->wait_idle) {
        const auto result = session->wait_idle(session->queue);
        if (result != VK_SUCCESS) {
            session->instance->log("vkQueueWaitIdle failed before swapchain release");
            return result == VK_ERROR_DEVICE_LOST ? XR_ERROR_GRAPHICS_DEVICE_INVALID : XR_ERROR_RUNTIME_FAILURE;
        }
    }
    const auto result = session->instance->release_image(swapchain, info);
    if (XR_FAILED(result)) session->instance->log("xrReleaseSwapchainImage failed");
    return result;
}

XrResult XRAPI_CALL end_frame(XrSession session, const XrFrameEndInfo* info) {
    const auto state = lookup(sessions, session);
    if (!state) return XR_ERROR_HANDLE_INVALID;
    const auto result = state->instance->end_frame(session, info);
    const auto frame = ++state->frames;
    if (frame == 1 || frame % 120 == 0 || XR_FAILED(result)) {
        try {
            std::ostringstream text;
            text << "xrEndFrame; frame=" << frame << "; layerCount=" << (info ? info->layerCount : 0)
                 << "; result=" << result;
            state->instance->log(text.str());
        } catch (...) {}
    }
    return result;
}

XrResult XRAPI_CALL get_proc(XrInstance instance, const char* name, PFN_xrVoidFunction* function) {
    if (!name || !function) return XR_ERROR_VALIDATION_FAILURE;
    *function = nullptr;
    if (std::strcmp(name, "xrGetInstanceProcAddr") == 0) {
        *function = reinterpret_cast<PFN_xrVoidFunction>(get_proc); return XR_SUCCESS;
    }
    const auto state = lookup(instances, instance);
    if (!state) return XR_ERROR_HANDLE_INVALID;
#define INTERCEPT(api, implementation) \
    if (std::strcmp(name, #api) == 0) { *function = reinterpret_cast<PFN_xrVoidFunction>(implementation); return XR_SUCCESS; }
    INTERCEPT(xrDestroyInstance, destroy_instance)
    INTERCEPT(xrCreateSession, create_session)
    INTERCEPT(xrDestroySession, destroy_session)
    INTERCEPT(xrCreateSwapchain, create_swapchain)
    INTERCEPT(xrDestroySwapchain, destroy_swapchain)
    INTERCEPT(xrReleaseSwapchainImage, release_image)
    INTERCEPT(xrEndFrame, end_frame)
#undef INTERCEPT
    return state->next(instance, name, function);
}

XrResult XRAPI_CALL create_instance(const XrInstanceCreateInfo* info, const XrApiLayerCreateInfo* layer_info, XrInstance* instance) {
    if (!info || !instance || !layer_info || !layer_info->nextInfo
        || layer_info->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_CREATE_INFO
        || layer_info->structVersion != XR_API_LAYER_CREATE_INFO_STRUCT_VERSION
        || layer_info->structSize < sizeof(XrApiLayerCreateInfo)) return XR_ERROR_INITIALIZATION_FAILED;
    const auto next = layer_info->nextInfo;
    if (next->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_NEXT_INFO
        || next->structVersion != XR_API_LAYER_NEXT_INFO_STRUCT_VERSION
        || next->structSize < sizeof(XrApiLayerNextInfo)
        || !next->nextGetInstanceProcAddr || !next->nextCreateApiLayerInstance)
        return XR_ERROR_INITIALIZATION_FAILED;
    try {
        auto state = std::make_shared<Instance>();
        state->next = next->nextGetInstanceProcAddr;
        state->serialize = enabled("ARC_VR_SERIALIZE_VULKAN");
        // Preserve the caller's chain. Only our local copy advances to the next layer.
        auto forwarded = *layer_info;
        forwarded.nextInfo = next->next;
        const auto result = next->nextCreateApiLayerInstance(info, &forwarded, instance);
        if (XR_FAILED(result)) return result;
        state->handle = *instance;
        const bool complete = resolve(state, "xrDestroyInstance", state->destroy)
            && resolve(state, "xrCreateSession", state->create_session)
            && resolve(state, "xrDestroySession", state->destroy_session)
            && resolve(state, "xrCreateSwapchain", state->create_swapchain)
            && resolve(state, "xrDestroySwapchain", state->destroy_swapchain)
            && resolve(state, "xrReleaseSwapchainImage", state->release_image)
            && resolve(state, "xrEndFrame", state->end_frame);
        if (!complete) {
            if (state->destroy) state->destroy(*instance);
            *instance = XR_NULL_HANDLE;
            return XR_ERROR_INITIALIZATION_FAILED;
        }
        try { std::lock_guard lock(state_mutex); instances.emplace(*instance, state); }
        catch (...) { state->destroy(*instance); *instance = XR_NULL_HANDLE; return XR_ERROR_OUT_OF_MEMORY; }
        try {
            wchar_t path[32768]{};
            const auto length = GetEnvironmentVariableW(L"ARC_VR_LOG", path, 32768);
            if (length && length < 32768) state->log_file.open(path, std::ios::app);
            state->log("Arc VR layer loaded; serializeVulkan=" + std::to_string(state->serialize));
        } catch (...) {}
        return result;
    } catch (...) { return XR_ERROR_OUT_OF_MEMORY; }
}
}

extern "C" __declspec(dllexport) XrResult XRAPI_CALL xrNegotiateLoaderApiLayerInterface(
    const XrNegotiateLoaderInfo* loader, const char* name, XrNegotiateApiLayerRequest* request) {
    if (!loader || !request || !name || std::strcmp(name, layer_name) != 0
        || loader->structType != XR_LOADER_INTERFACE_STRUCT_LOADER_INFO
        || loader->structVersion != XR_LOADER_INFO_STRUCT_VERSION
        || loader->structSize < sizeof(XrNegotiateLoaderInfo)
        || request->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_REQUEST
        || request->structVersion != XR_API_LAYER_INFO_STRUCT_VERSION
        || request->structSize < sizeof(XrNegotiateApiLayerRequest)
        || loader->minInterfaceVersion > XR_CURRENT_LOADER_API_LAYER_VERSION
        || loader->maxInterfaceVersion < XR_CURRENT_LOADER_API_LAYER_VERSION)
        return XR_ERROR_INITIALIZATION_FAILED;
    const auto api_version = (std::min)(XR_CURRENT_API_VERSION, loader->maxApiVersion);
    if (api_version < loader->minApiVersion || XR_VERSION_MAJOR(api_version) != 1)
        return XR_ERROR_INITIALIZATION_FAILED;
    request->layerInterfaceVersion = XR_CURRENT_LOADER_API_LAYER_VERSION;
    request->layerApiVersion = api_version;
    request->getInstanceProcAddr = get_proc;
    request->createApiLayerInstance = create_instance;
    return XR_SUCCESS;
}
