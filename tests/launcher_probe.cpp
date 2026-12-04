// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstring>
#include <fstream>
#include <iostream>
int main(int argc, char** argv) {
    const char* expected[] = {"spaces here", "quote\"inside", "trailing slash\\", "", "x\\\" spaces"};
    if (argc != 7) return 1;
    for (int i = 0; i < 5; ++i) {
        if (std::strcmp(argv[i + 2], expected[i]) != 0) {
            std::cerr << "Argument " << i << " did not survive quoting.\n"; return 2;
        }
    }
    char layers[4096]{}, path[32768]{}, serialize[8]{}, log[32768]{};
    GetEnvironmentVariableA("XR_ENABLE_API_LAYERS", layers, sizeof(layers));
    GetEnvironmentVariableA("XR_API_LAYER_PATH", path, sizeof(path));
    GetEnvironmentVariableA("ARC_VR_SERIALIZE_VULKAN", serialize, sizeof(serialize));
    GetEnvironmentVariableA("ARC_VR_LOG", log, sizeof(log));
    if (!std::strstr(layers, "XR_APILAYER_ARC_vr_compat") || !std::strstr(layers, "PARENT_LAYER")
        || !std::strstr(path, "PARENT_PATH") || std::strcmp(serialize, "1") || !log[0]) return 3;
    std::ofstream output(argv[1]);
    output << "PASS";
    return output.good() ? 0 : 4;
}
