#include "platform/pc/modern/renderer/native_temporal.h"
#include "platform/pc/modern/renderer/vulkan_temporal.h"
#include <array>
#include <cstdio>
#include <filesystem>
#ifdef RECVX_NGX
#include <nvsdk_ngx_helpers.h>
#endif
#ifdef RECVX_XESS
#include <xess/xess_d3d12.h>
#endif

using Microsoft::WRL::ComPtr;
namespace recvx {
struct NativeTemporal::Impl {
    std::unique_ptr<VulkanTemporal> vulkan;
    BackendDevice *backend=nullptr;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11On12Device2> bridge;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> commands;
    GraphicsOptions options;
    unsigned iw=0,ih=0,ow=0,oh=0;
    std::string failure;
    HMODULE xess_dll=nullptr;
#ifdef RECVX_NGX
    NVSDK_NGX_Parameter *parameters=nullptr;
    NVSDK_NGX_Handle *feature=nullptr;
    bool ngx=false;
    bool check_ngx(NVSDK_NGX_Result result,const char *operation) {
        if(NVSDK_NGX_SUCCEED(result))return true;
        char text[256];snprintf(text,sizeof(text),"%s: NGX 0x%08x (no fallback)",operation,unsigned(result));failure=text;return false;
    }
#endif
#ifdef RECVX_XESS
    xess_context_handle_t xess=nullptr;
    bool check_xess(xess_result_t result,const char *operation) {
        if(result==XESS_RESULT_SUCCESS)return true;
        char text[256];snprintf(text,sizeof(text),"%s: XeSS %d (no fallback)",operation,int(result));failure=text;return false;
    }
#endif
    bool check(HRESULT result,const char *operation) {
        if(SUCCEEDED(result))return true;
        char text[256];snprintf(text,sizeof(text),"%s: HRESULT 0x%08lx",operation,static_cast<unsigned long>(result));failure=text;return false;
    }
    bool begin() {
        if(!backend->wait_idle()) {failure=backend->error();return false;}
        return check(allocator->Reset(),"Temporal allocator reset") &&
            check(commands->Reset(allocator.Get(),nullptr),"Temporal command reset");
    }
    bool submit() {
        if(!check(commands->Close(),"Temporal command close"))return false;
        ID3D12CommandList *lists[]={commands.Get()};
        backend->native_queue12()->ExecuteCommandLists(1,lists);
        if(!backend->wait_idle()) {failure=backend->error();return false;}
        return true;
    }
    ~Impl() {
        if(context)context->Flush();
        if(backend)backend->wait_idle();
#ifdef RECVX_XESS
        if(xess)xessDestroyContext(xess);
#endif
#ifdef RECVX_NGX
        if(feature)NVSDK_NGX_D3D12_ReleaseFeature(feature);
        if(parameters)NVSDK_NGX_D3D12_DestroyParameters(parameters);
        if(ngx)NVSDK_NGX_D3D12_Shutdown1(backend->native_device12());
#endif
        if(xess_dll)FreeLibrary(xess_dll);
    }
};
NativeTemporal::NativeTemporal():impl(std::make_unique<Impl>()) {}
NativeTemporal::~NativeTemporal()=default;
const char *NativeTemporal::error() const {return impl->failure.c_str();}
bool NativeTemporal::initialize(BackendDevice &backend,ID3D11Device *device,
    ID3D11DeviceContext *context,const GraphicsOptions &options,unsigned ow,unsigned oh,
    unsigned &iw,unsigned &ih) {
    auto &r=*impl;r.backend=&backend;r.context=context;r.options=options;r.ow=ow;r.oh=oh;
    if(options.backend==RenderBackend::Vulkan) {
        r.vulkan=std::make_unique<VulkanTemporal>();
        if(!r.vulkan->initialize(device,context,options,ow,oh,iw,ih)) {r.failure=r.vulkan->error();return false;}
        return true;
    }
    if(options.backend!=RenderBackend::D3D12) {r.failure="Native temporal API backend is unavailable";return false;}
    if(!r.check(device->QueryInterface(IID_PPV_ARGS(&r.bridge)),"Temporal requires ID3D11On12Device2") ||
       !r.check(backend.native_device12()->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
           IID_PPV_ARGS(&r.allocator)),"Temporal command allocator") ||
       !r.check(backend.native_device12()->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,
           r.allocator.Get(),nullptr,IID_PPV_ARGS(&r.commands)),"Temporal command list") ||
       !r.check(r.commands->Close(),"Temporal initial close"))return false;
    wchar_t executable[32768]={},local[32768]={};
    if(!GetModuleFileNameW(nullptr,executable,32768) || !GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768)) {
        r.failure="Vendor application/cache path missing";return false;
    }
    const auto directory=std::filesystem::path(executable).parent_path();
    (void)directory;
    const auto cache=std::filesystem::path(local)/L"recvx-native"/L"ngx-d3d12";
    std::error_code ec;std::filesystem::create_directories(cache,ec);
    if(ec) {r.failure="Cannot create native temporal cache";return false;}
    iw=ow;ih=oh;
#ifdef RECVX_NGX
    if(options.temporal==TemporalAA::Dlss || options.temporal==TemporalAA::Dlaa) {
        const wchar_t *paths[]={directory.c_str()};
        NVSDK_NGX_FeatureCommonInfo info={};info.PathListInfo.Path=paths;info.PathListInfo.Length=1;
        if(!r.check_ngx(NVSDK_NGX_D3D12_Init_with_ProjectID("7f2f3e9d-f878-4c39-b3d8-0d8896ddbcad",
            NVSDK_NGX_ENGINE_TYPE_CUSTOM,"recvx-native-1",cache.c_str(),backend.native_device12(),&info),"D3D12 NGX init"))return false;
        r.ngx=true;
        if(!r.check_ngx(NVSDK_NGX_D3D12_GetCapabilityParameters(&r.parameters),"D3D12 NGX capabilities"))return false;
        int available=0;
        if(!r.check_ngx(r.parameters->Get(NVSDK_NGX_Parameter_SuperSampling_Available,&available),"D3D12 DLSS availability"))return false;
        if(!available) {r.failure="DLSS/DLAA unavailable on this D3D12 GPU/driver";return false;}
        const NVSDK_NGX_PerfQuality_Value qualities[]={NVSDK_NGX_PerfQuality_Value_MaxQuality,
            NVSDK_NGX_PerfQuality_Value_Balanced,NVSDK_NGX_PerfQuality_Value_MaxPerf,NVSDK_NGX_PerfQuality_Value_UltraPerformance};
        const auto quality=options.temporal==TemporalAA::Dlaa?NVSDK_NGX_PerfQuality_Value_DLAA:qualities[options.dlss_quality];
        unsigned maxw=0,maxh=0,minw=0,minh=0;float sharpness=0;
        if(options.temporal==TemporalAA::Dlss && !r.check_ngx(NGX_DLSS_GET_OPTIMAL_SETTINGS(r.parameters,ow,oh,quality,
            &iw,&ih,&maxw,&maxh,&minw,&minh,&sharpness),"D3D12 DLSS input size"))return false;
        NVSDK_NGX_DLSS_Create_Params create={};create.Feature={iw,ih,ow,oh,quality};
        create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes|
            NVSDK_NGX_DLSS_Feature_Flags_DepthInverted|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
        if(!r.begin() || !r.check_ngx(NGX_D3D12_CREATE_DLSS_EXT(r.commands.Get(),1,1,&r.feature,r.parameters,&create),"D3D12 DLSS create") || !r.submit())return false;
    } else
#endif
#ifdef RECVX_XESS
    if(options.temporal==TemporalAA::Xess) {
        r.xess_dll=LoadLibraryExW((directory/L"libxess.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!r.xess_dll) {r.failure="Native XeSS libxess.dll missing beside executable";return false;}
        if(!r.check_xess(xessD3D12CreateContext(backend.native_device12(),&r.xess),"D3D12 XeSS create"))return false;
        const xess_quality_settings_t qualities[]={XESS_QUALITY_SETTING_QUALITY,XESS_QUALITY_SETTING_BALANCED,
            XESS_QUALITY_SETTING_PERFORMANCE,XESS_QUALITY_SETTING_ULTRA_PERFORMANCE};
        xess_2d_t output={ow,oh},input={};
        if(!r.check_xess(xessGetInputResolution(r.xess,&output,qualities[options.xess_quality],&input),"D3D12 XeSS input size"))return false;
        iw=input.x;ih=input.y;
        xess_d3d12_init_params_t init={};init.outputResolution=output;init.qualitySetting=qualities[options.xess_quality];
        init.initFlags=XESS_INIT_FLAG_INVERTED_DEPTH|XESS_INIT_FLAG_LDR_INPUT_COLOR|
            XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE|XESS_INIT_FLAG_RESPONSIVE_PIXEL_MASK;
        if(!r.check_xess(xessD3D12Init(r.xess,&init),"D3D12 XeSS init") ||
            !r.check_xess(xessSetVelocityScale(r.xess,float(iw),float(ih)),"D3D12 XeSS velocity"))return false;
    } else
#endif
    {r.failure="Selected native temporal SDK was not compiled";return false;}
    if(!iw || !ih || iw>ow || ih>oh) {r.failure="Native temporal SDK returned invalid input size";return false;}
    r.iw=iw;r.ih=ih;
    fprintf(stderr,"Native vendor temporal: API=D3D12 mode=%u input=%ux%u output=%ux%u\n",unsigned(options.temporal),iw,ih,ow,oh);
    return true;
}
bool NativeTemporal::evaluate(ID3D11Texture2D *const textures[5],float jx,float jy,bool reset,float milliseconds) {
    auto &r=*impl;
    (void)jx;(void)jy;(void)reset;(void)milliseconds;
    if(r.vulkan) {
        if(!r.vulkan->evaluate(textures,jx,jy,reset,milliseconds)) {r.failure=r.vulkan->error();return false;}
        return true;
    }
    r.context->ClearState();r.context->Flush();
    if(!r.begin())return false;
    std::array<ComPtr<ID3D12Resource>,5> resources;
    unsigned borrowed=0;
    // Unwrap schedules the producer wait on our queue and hands back COMMON.
    // Drain that queue before returning ownership; no foreign resource is used
    // again by D3D11 until all vendor writes and return barriers have completed.
    struct ReturnResources {
        Impl &r;ID3D11Texture2D *const *textures;unsigned &borrowed;
        bool finish() {
            bool okay=true;
            for(unsigned i=0;i<borrowed;++i)
                if(!r.check(r.bridge->ReturnUnderlyingResource(textures[i],0,nullptr,nullptr),"Return temporal texture"))okay=false;
            borrowed=0;return okay;
        }
        ~ReturnResources() {finish();}
    } returned{r,textures,borrowed};
    std::array<D3D12_RESOURCE_BARRIER,5> barriers={};
    for(unsigned i=0;i<5;++i) {
        if(!textures[i] || !r.check(r.bridge->UnwrapUnderlyingResource(textures[i],r.backend->native_queue12(),
            IID_PPV_ARGS(&resources[i])),"Unwrap temporal texture"))return false;
        ++borrowed;
        auto &b=barriers[i];b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource=resources[i].Get();b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore=D3D12_RESOURCE_STATE_COMMON;
        b.Transition.StateAfter=i==4?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    }
    r.commands->ResourceBarrier(5,barriers.data());
    bool evaluated=false;
#ifdef RECVX_NGX
    if(r.feature) {
        NVSDK_NGX_D3D12_DLSS_Eval_Params eval={};eval.Feature.pInColor=resources[0].Get();eval.Feature.pInOutput=resources[4].Get();
        eval.pInDepth=resources[2].Get();eval.pInMotionVectors=resources[1].Get();eval.pInBiasCurrentColorMask=resources[3].Get();
        eval.InJitterOffsetX=jx;eval.InJitterOffsetY=jy;eval.InReset=reset;eval.InRenderSubrectDimensions={r.iw,r.ih};
        eval.InMVScaleX=float(r.iw);eval.InMVScaleY=float(r.ih);eval.InPreExposure=1;eval.InExposureScale=1;
        eval.InFrameTimeDeltaInMsec=milliseconds;
        evaluated=r.check_ngx(NGX_D3D12_EVALUATE_DLSS_EXT(r.commands.Get(),r.feature,r.parameters,&eval),"D3D12 DLSS evaluate");
    }
#endif
#ifdef RECVX_XESS
    if(r.xess) {
        xess_d3d12_execute_params_t eval={};eval.pColorTexture=resources[0].Get();eval.pVelocityTexture=resources[1].Get();
        eval.pDepthTexture=resources[2].Get();eval.pResponsivePixelMaskTexture=resources[3].Get();eval.pOutputTexture=resources[4].Get();
        eval.jitterOffsetX=jx;eval.jitterOffsetY=jy;eval.exposureScale=1;eval.resetHistory=reset;eval.inputWidth=r.iw;eval.inputHeight=r.ih;
        evaluated=r.check_xess(xessD3D12Execute(r.xess,r.commands.Get(),&eval),"D3D12 XeSS execute");
    }
#endif
    for(auto &b:barriers)std::swap(b.Transition.StateBefore,b.Transition.StateAfter);
    r.commands->ResourceBarrier(5,barriers.data());
    const bool submitted=r.submit();
    const bool restored=returned.finish();
    return submitted && evaluated && restored;
}
}
