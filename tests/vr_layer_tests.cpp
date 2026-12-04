// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define XR_NO_PROTOTYPES
#include <windows.h>
#include <openxr/openxr.h>
#include <openxr/openxr_loader_negotiation.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
uintptr_t next_handle = 100;
int creates = 0, destroys = 0, releases = 0, end_frames = 0;
bool fail_create = false, fail_session = false, missing_end_frame = false;
bool chain_advanced = false;
XrApiLayerNextInfo tail{};
template<class T> T handle() { return reinterpret_cast<T>(++next_handle); }
void check(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
XrResult XRAPI_CALL runtime_destroy(XrInstance) { ++destroys; return XR_SUCCESS; }
XrResult XRAPI_CALL runtime_create(const XrInstanceCreateInfo*, const XrApiLayerCreateInfo* info, XrInstance* instance) {
    ++creates;
    chain_advanced = info->nextInfo == &tail;
    if (fail_create) return XR_ERROR_RUNTIME_FAILURE;
    *instance = handle<XrInstance>(); return XR_SUCCESS;
}
XrResult XRAPI_CALL runtime_session(XrInstance, const XrSessionCreateInfo*, XrSession* session) {
    if (fail_session) return XR_ERROR_LIMIT_REACHED;
    *session = handle<XrSession>(); return XR_SUCCESS;
}
XrResult XRAPI_CALL runtime_destroy_session(XrSession) { return XR_SUCCESS; }
XrResult XRAPI_CALL runtime_swapchain(XrSession, const XrSwapchainCreateInfo*, XrSwapchain* swapchain) {
    *swapchain = handle<XrSwapchain>(); return XR_SUCCESS;
}
XrResult XRAPI_CALL runtime_destroy_swapchain(XrSwapchain) { return XR_SUCCESS; }
XrResult XRAPI_CALL runtime_release(XrSwapchain, const XrSwapchainImageReleaseInfo*) { ++releases; return XR_SUCCESS; }
XrResult XRAPI_CALL runtime_end(XrSession, const XrFrameEndInfo*) { ++end_frames; return XR_FRAME_DISCARDED; }
XrResult XRAPI_CALL runtime_poll(XrInstance, XrEventDataBuffer*) { return XR_EVENT_UNAVAILABLE; }
XrResult XRAPI_CALL runtime_get(XrInstance, const char* name, PFN_xrVoidFunction* function) {
    *function = nullptr;
#define PROVIDE(api, implementation) \
    if (std::strcmp(name, #api) == 0) { *function = reinterpret_cast<PFN_xrVoidFunction>(implementation); return XR_SUCCESS; }
    PROVIDE(xrDestroyInstance, runtime_destroy)
    PROVIDE(xrCreateSession, runtime_session)
    PROVIDE(xrDestroySession, runtime_destroy_session)
    PROVIDE(xrCreateSwapchain, runtime_swapchain)
    PROVIDE(xrDestroySwapchain, runtime_destroy_swapchain)
    PROVIDE(xrReleaseSwapchainImage, runtime_release)
    if (!missing_end_frame) { PROVIDE(xrEndFrame, runtime_end) }
    PROVIDE(xrPollEvent, runtime_poll)
#undef PROVIDE
    return XR_ERROR_FUNCTION_UNSUPPORTED;
}
template<class T> T proc(const XrNegotiateApiLayerRequest& layer, XrInstance instance, const char* name) {
    PFN_xrVoidFunction function = nullptr;
    check(layer.getInstanceProcAddr(instance, name, &function) == XR_SUCCESS && function, "Function lookup failed");
    return reinterpret_cast<T>(function);
}
}

int main() {
    HMODULE library = LoadLibraryExW(L"arc_vr_layer.dll", nullptr,
        LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) { std::cerr << "Cannot load arc_vr_layer.dll\n"; return 1; }
    try {
        SetEnvironmentVariableW(L"ARC_VR_SERIALIZE_VULKAN", nullptr);
        SetEnvironmentVariableW(L"ARC_VR_LOG", nullptr);
        const auto negotiate = reinterpret_cast<PFN_xrNegotiateLoaderApiLayerInterface>(
            GetProcAddress(library, "xrNegotiateLoaderApiLayerInterface"));
        check(negotiate != nullptr, "Missing negotiation export");
        XrNegotiateLoaderInfo loader{};
        loader.structType = XR_LOADER_INTERFACE_STRUCT_LOADER_INFO;
        loader.structVersion = XR_LOADER_INFO_STRUCT_VERSION;
        loader.structSize = sizeof(loader);
        loader.minInterfaceVersion = 1; loader.maxInterfaceVersion = 1;
        loader.minApiVersion = XR_MAKE_VERSION(1, 0, 0);
        loader.maxApiVersion = XR_CURRENT_API_VERSION;
        XrNegotiateApiLayerRequest layer{};
        layer.structType = XR_LOADER_INTERFACE_STRUCT_API_LAYER_REQUEST;
        layer.structVersion = XR_API_LAYER_INFO_STRUCT_VERSION;
        layer.structSize = sizeof(layer);
        check(negotiate(&loader, "wrong_layer", &layer) == XR_ERROR_INITIALIZATION_FAILED, "Wrong name accepted");
        loader.minInterfaceVersion = 2;
        check(negotiate(&loader, "XR_APILAYER_ARC_vr_compat", &layer) == XR_ERROR_INITIALIZATION_FAILED, "Unsupported ABI accepted");
        loader.minInterfaceVersion = 1;
        check(negotiate(&loader, "XR_APILAYER_ARC_vr_compat", &layer) == XR_SUCCESS, "Valid negotiation failed");
        XrApiLayerNextInfo next{};
        next.structType = XR_LOADER_INTERFACE_STRUCT_API_LAYER_NEXT_INFO;
        next.structVersion = XR_API_LAYER_NEXT_INFO_STRUCT_VERSION;
        next.structSize = sizeof(next);
        next.nextGetInstanceProcAddr = runtime_get;
        next.nextCreateApiLayerInstance = runtime_create;
        next.next = &tail;
        XrApiLayerCreateInfo chain{};
        chain.structType = XR_LOADER_INTERFACE_STRUCT_API_LAYER_CREATE_INFO;
        chain.structVersion = XR_API_LAYER_CREATE_INFO_STRUCT_VERSION;
        chain.structSize = sizeof(chain);
        chain.nextInfo = &next;
        XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
        XrInstance first = XR_NULL_HANDLE, second = XR_NULL_HANDLE;
        check(layer.createApiLayerInstance(&info, &chain, &first) == XR_SUCCESS, "First instance failed");
        check(chain_advanced && chain.nextInfo == &next, "Layer chain mutated or not advanced");
        check(layer.createApiLayerInstance(&info, &chain, &second) == XR_SUCCESS && second != first, "Second instance failed");
        const auto create_session = proc<PFN_xrCreateSession>(layer, first, "xrCreateSession");
        const auto create_swapchain = proc<PFN_xrCreateSwapchain>(layer, first, "xrCreateSwapchain");
        const auto release = proc<PFN_xrReleaseSwapchainImage>(layer, first, "xrReleaseSwapchainImage");
        const auto end = proc<PFN_xrEndFrame>(layer, first, "xrEndFrame");
        const auto destroy_session = proc<PFN_xrDestroySession>(layer, first, "xrDestroySession");
        const auto destroy = proc<PFN_xrDestroyInstance>(layer, first, "xrDestroyInstance");
        XrSessionCreateInfo session_info{XR_TYPE_SESSION_CREATE_INFO};
        XrSession session = XR_NULL_HANDLE;
        fail_session = true;
        check(create_session(first, &session_info, &session) == XR_ERROR_LIMIT_REACHED, "Runtime failure was not preserved");
        fail_session = false;
        check(create_session(first, &session_info, &session) == XR_SUCCESS, "Session failed");
        XrSwapchainCreateInfo swap_info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        swap_info.width = 64; swap_info.height = 64; swap_info.arraySize = 2;
        XrSwapchain swap = XR_NULL_HANDLE;
        check(create_swapchain(session, &swap_info, &swap) == XR_SUCCESS, "Swapchain failed");
        XrSwapchainImageReleaseInfo release_info{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        check(release(swap, &release_info) == XR_SUCCESS && releases == 1, "Release not forwarded exactly once");
        XrFrameEndInfo frame{XR_TYPE_FRAME_END_INFO};
        check(end(session, &frame) == XR_FRAME_DISCARDED && end_frames == 1, "Frame result not preserved");
        const auto poll = proc<PFN_xrPollEvent>(layer, second, "xrPollEvent");
        XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
        check(poll(second, &event) == XR_EVENT_UNAVAILABLE, "Unknown entry point not forwarded");
        check(destroy_session(session) == XR_SUCCESS, "Destroy session failed");
        check(release(swap, &release_info) == XR_ERROR_HANDLE_INVALID, "Destroyed child swapchain retained");
        check(destroy(first) == XR_SUCCESS, "Destroy first failed");
        PFN_xrVoidFunction function = nullptr;
        check(layer.getInstanceProcAddr(first, "xrPollEvent", &function) == XR_ERROR_HANDLE_INVALID, "Destroyed instance retained");
        check(layer.getInstanceProcAddr(second, "xrPollEvent", &function) == XR_SUCCESS, "Instance state mixed");
        check(destroy(second) == XR_SUCCESS, "Destroy second failed");
        missing_end_frame = true;
        XrInstance failed = XR_NULL_HANDLE;
        const auto destroyed_before = destroys;
        check(layer.createApiLayerInstance(&info, &chain, &failed) == XR_ERROR_INITIALIZATION_FAILED,
            "Incomplete runtime dispatch was accepted");
        check(failed == XR_NULL_HANDLE && destroys == destroyed_before + 1, "Failed instance leaked");
        missing_end_frame = false; fail_create = true;
        check(layer.createApiLayerInstance(&info, &chain, &failed) == XR_ERROR_RUNTIME_FAILURE, "Create failure hidden");
        std::cout << "PASS: OpenXR negotiation, chain preservation, dispatch, two instances, lifetimes, error forwarding and cleanup.\n";
        FreeLibrary(library);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        FreeLibrary(library);
        return 1;
    }
}
