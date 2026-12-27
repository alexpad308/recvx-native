#ifndef RECVX_NATIVE_TEMPORAL_H
#define RECVX_NATIVE_TEMPORAL_H
#include "platform/pc/modern/renderer/backend_device.h"
#include <memory>
namespace recvx {
// Native vendor SDK work runs between shared scene and UI composition.
class NativeTemporal {
public:
    NativeTemporal();
    ~NativeTemporal();
    bool initialize(BackendDevice &backend, ID3D11Device *device, ID3D11DeviceContext *context,
        const GraphicsOptions &options, unsigned output_width, unsigned output_height,
        unsigned &input_width, unsigned &input_height);
    // color, velocity, depth-as-R32_FLOAT, responsive mask, output (FP16/UAV).
    bool evaluate(ID3D11Texture2D *const textures[5], float jitter_x, float jitter_y,
                  bool reset, float milliseconds);
    const char *error() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
#endif
