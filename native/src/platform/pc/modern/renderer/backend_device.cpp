#include "platform/pc/modern/renderer/backend_device.h"
#include <d3d12sdklayers.h>
#include <cstdio>
#include <filesystem>

using Microsoft::WRL::ComPtr;
namespace recvx {
bool BackendDevice::check(HRESULT result, const char *operation) {
    if(SUCCEEDED(result))return true;
    char message[256];
    snprintf(message,sizeof(message),"%s: HRESULT 0x%08lx",operation,static_cast<unsigned long>(result));
    failure=message;return false;
}
BackendDevice::~BackendDevice() {
    wait_idle();
    bridge.Reset();fence.Reset();queue.Reset();device12.Reset();factory12.Reset();
    if(event)CloseHandle(event);
    if(d3d11_module)FreeLibrary(d3d11_module);
    if(dxgi_module)FreeLibrary(dxgi_module);
    if(d3d12_module)FreeLibrary(d3d12_module);
}
bool BackendDevice::wait_idle() {
    if(!queue || !fence)return true;
    if(!check(queue->Signal(fence.Get(),++serial),"D3D12 queue signal"))return false;
    if(fence->GetCompletedValue()<serial) {
        if(!check(fence->SetEventOnCompletion(serial,event),"D3D12 fence event"))return false;
        const DWORD result=WaitForSingleObject(event,10000);
        if(result!=WAIT_OBJECT_0) {failure="D3D12 GPU wait failed or timed out (10s)";return false;}
    }
    return check(device12->GetDeviceRemovedReason(),"D3D12 device state");
}
bool BackendDevice::create(RenderBackend backend,bool warp,bool debug,
                           ID3D11Device **device,ID3D11DeviceContext **context) {
    if(backend==RenderBackend::Vulkan && warp) {
        failure="Vulkan/DXVK does not implement the WARP diagnostic driver; select hardware";return false;
    }
    if(backend==RenderBackend::Vulkan) {
        wchar_t executable[32768];
        const DWORD count=GetModuleFileNameW(nullptr,executable,32768);
        if(!count || count>=32768) {failure="Cannot locate executable for DXVK runtime";return false;}
        const auto directory=std::filesystem::path(executable).parent_path()/L"render-backends"/L"dxvk";
        // The reproducible fetch step changes only the dxgi.dll import name in
        // d3d11.dll. System DXGI remains usable by the native D3D11/D3D12 paths.
        dxgi_module=LoadLibraryExW((directory/L"rvgi.dll").c_str(),nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        d3d11_module=dxgi_module?LoadLibraryExW((directory/L"rv11.dll").c_str(),nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32):nullptr;
        if(!d3d11_module) {
            failure="Vulkan requires isolated DXVK runtime: restore the pinned package in source/sdk/dxvk; see deps/manifests/runtime-packages.json";return false;
        }
    } else {
        d3d11_module=LoadLibraryExW(L"d3d11.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!d3d11_module) {failure="System d3d11.dll unavailable";return false;}
    }
    const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0};
    if(backend!=RenderBackend::D3D12) {
        const auto create_device=reinterpret_cast<decltype(&D3D11CreateDevice)>(GetProcAddress(d3d11_module,"D3D11CreateDevice"));
        if(!create_device) {failure="D3D11CreateDevice export unavailable";return false;}
        if(!check(create_device(nullptr,warp?D3D_DRIVER_TYPE_WARP:D3D_DRIVER_TYPE_HARDWARE,nullptr,
            debug && backend==RenderBackend::D3D11?D3D11_CREATE_DEVICE_DEBUG:0,levels,1,
            D3D11_SDK_VERSION,device,nullptr,context),"Create shared submission device"))return false;
    } else {
        dxgi_module=LoadLibraryExW(L"dxgi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        d3d12_module=LoadLibraryExW(L"d3d12.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!dxgi_module || !d3d12_module) {failure="D3D12 requires Windows 10+ system D3D12/DXGI runtimes";return false;}
        const auto create_factory=reinterpret_cast<decltype(&CreateDXGIFactory1)>(GetProcAddress(dxgi_module,"CreateDXGIFactory1"));
        const auto create_device=reinterpret_cast<decltype(&D3D12CreateDevice)>(GetProcAddress(d3d12_module,"D3D12CreateDevice"));
        const auto create_bridge=reinterpret_cast<decltype(&D3D11On12CreateDevice)>(GetProcAddress(d3d11_module,"D3D11On12CreateDevice"));
        if(!create_factory || !create_device || !create_bridge) {failure="D3D12/11On12 runtime entry points unavailable";return false;}
        if(debug) {
            const auto get_debug=reinterpret_cast<decltype(&D3D12GetDebugInterface)>(GetProcAddress(d3d12_module,"D3D12GetDebugInterface"));
            ComPtr<ID3D12Debug> layer;
            if(!get_debug) {failure="D3D12 debug entry point unavailable";return false;}
            if(!check(get_debug(IID_PPV_ARGS(&layer)),"D3D12 debug layer (install Graphics Tools)"))return false;
            layer->EnableDebugLayer();
        }
        if(!check(create_factory(IID_PPV_ARGS(&factory12)),"System DXGI factory"))return false;
        ComPtr<IDXGIAdapter> adapter;
        if(warp && !check(factory12->EnumWarpAdapter(IID_PPV_ARGS(&adapter)),"D3D12 WARP adapter"))return false;
        if(!check(create_device(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device12)),"D3D12CreateDevice"))return false;
        D3D12_COMMAND_QUEUE_DESC desc={};desc.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
        if(!check(device12->CreateCommandQueue(&desc,IID_PPV_ARGS(&queue)),"D3D12 graphics queue") ||
            !check(device12->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"D3D12 fence"))return false;
        event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!event) {failure="Cannot create D3D12 fence event";return false;}
        IUnknown *queues[]={queue.Get()};
        if(!check(create_bridge(device12.Get(),debug?D3D11_CREATE_DEVICE_DEBUG:0,levels,1,queues,1,0,
            device,context,nullptr),"D3D11On12CreateDevice") ||
            !check((*device)->QueryInterface(IID_PPV_ARGS(&bridge)),"ID3D11On12Device"))return false;
    }
    if(backend==RenderBackend::Vulkan) {
        // DXVK ID3D11VkExtDevice. Only query and release the interface.
        const GUID dxvk_device={0x8a6e3c42,0xf74c,0x45b7,{0x82,0x65,0xa2,0x31,0xb6,0x77,0xca,0x17}};
        ComPtr<IUnknown> proof;
        if(!check((*device)->QueryInterface(dxvk_device,reinterpret_cast<void**>(proof.GetAddressOf())),"Verify actual DXVK device"))return false;
    }
#ifndef RECVX_DISTRIBUTION
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC adapter_desc={};
    if(SUCCEEDED((*device)->QueryInterface(IID_PPV_ARGS(&dxgi))) &&
        SUCCEEDED(dxgi->GetAdapter(&adapter)) && SUCCEEDED(adapter->GetDesc(&adapter_desc)))
        fprintf(stdout,"Native renderer adapter: vendor=0x%04x device=0x%04x name=%ls\n",
            adapter_desc.VendorId,adapter_desc.DeviceId,adapter_desc.Description);
    fprintf(stdout,"Native renderer backend: %s submission=D3D11-contract no-fallback=true\n",
        backend==RenderBackend::D3D11?"D3D11":backend==RenderBackend::D3D12?"D3D12/Microsoft-D3D11On12":"Vulkan/DXVK-3.2.1");
#endif
    return true;
}
bool BackendDevice::create_swapchain(ID3D11Device *device,HWND window,unsigned width,
                                    unsigned height,IDXGISwapChain **swapchain) {
    ComPtr<IDXGIFactory> factory;
    if(queue)factory=factory12;
    else {
        ComPtr<IDXGIDevice> dxgi;ComPtr<IDXGIAdapter> adapter;
        if(!check(device->QueryInterface(IID_PPV_ARGS(&dxgi)),"DXGI device") ||
            !check(dxgi->GetAdapter(&adapter),"DXGI adapter") ||
            !check(adapter->GetParent(IID_PPV_ARGS(&factory)),"Device-owned DXGI factory"))return false;
    }
    DXGI_SWAP_CHAIN_DESC desc={};
    desc.BufferDesc.Width=width;desc.BufferDesc.Height=height;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;
    desc.OutputWindow=window;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
    IUnknown *owner=queue?static_cast<IUnknown*>(queue.Get()):static_cast<IUnknown*>(device);
    return check(factory->CreateSwapChain(owner,&desc,swapchain),"Backend swapchain") &&
        check(factory->MakeWindowAssociation(window,DXGI_MWA_NO_ALT_ENTER),"Disable implicit fullscreen");
}
}
