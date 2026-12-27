#ifndef RECVX_BACKEND_DEVICE_H
#define RECVX_BACKEND_DEVICE_H

#include "platform/pc/modern/renderer/d3d11/quad.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11on12.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <string>

namespace recvx {
// Owns API services beneath the shared D3D11 submission contract. Declare before
// all COM resources so the loaded implementations outlive their resource vtables.
class BackendDevice {
public:
    BackendDevice() = default;
    ~BackendDevice();
    BackendDevice(const BackendDevice &) = delete;
    BackendDevice &operator=(const BackendDevice &) = delete;
    bool create(RenderBackend backend, bool warp, bool debug,
                ID3D11Device **device, ID3D11DeviceContext **context);
    bool create_swapchain(ID3D11Device *device, HWND window, unsigned width,
                          unsigned height, IDXGISwapChain **swapchain);
    bool wait_idle();
    ID3D12Device *native_device12() const { return device12.Get(); }
    ID3D12CommandQueue *native_queue12() const { return queue.Get(); }
    ID3D11On12Device *on12() const { return bridge.Get(); }
    const std::string &error() const { return failure; }
private:
    bool check(HRESULT result, const char *operation);
    HMODULE d3d11_module=nullptr, dxgi_module=nullptr, d3d12_module=nullptr;
    Microsoft::WRL::ComPtr<ID3D12Device> device12;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
    Microsoft::WRL::ComPtr<ID3D12Fence> fence;
    Microsoft::WRL::ComPtr<ID3D11On12Device> bridge;
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory12;
    HANDLE event=nullptr;
    UINT64 serial=0;
    std::string failure;
};
}
#endif
