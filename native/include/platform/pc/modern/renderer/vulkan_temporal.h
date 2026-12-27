#ifndef RECVX_VULKAN_TEMPORAL_H
#define RECVX_VULKAN_TEMPORAL_H
#include "platform/pc/modern/renderer/native_temporal.h"
namespace recvx {
// Independent Vulkan SDK device with explicit synchronous staging. DXVK keeps
// its own device/features; never claim this CPU bridge is zero-copy interop.
class VulkanTemporal {
public:
    VulkanTemporal();
    ~VulkanTemporal();
    bool initialize(ID3D11Device *,ID3D11DeviceContext *,const GraphicsOptions &,
        unsigned,unsigned,unsigned &,unsigned &);
    bool evaluate(ID3D11Texture2D *const[5],float,float,bool,float);
    const char *error() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
#endif
