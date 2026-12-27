#include "platform/pc/modern/renderer/vulkan_temporal.h"
#ifdef RECVX_VULKAN_TEMPORAL
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <algorithm>
#include <array>
#include <vector>
#include <cstring>
#include <cstdio>
#include <filesystem>
#ifdef RECVX_NGX
#include <nvsdk_ngx_helpers.h>
#include <nvsdk_ngx_helpers_vk.h>
#endif
#ifdef RECVX_XESS
#include <xess/xess_vk.h>
#endif

using Microsoft::WRL::ComPtr;
namespace recvx {
struct VulkanTemporal::Impl {
    HMODULE loader=nullptr,xess_dll=nullptr;
    PFN_vkGetInstanceProcAddr gipa=nullptr;
    PFN_vkGetDeviceProcAddr gdpa=nullptr;
    VkInstance instance=VK_NULL_HANDLE;VkPhysicalDevice physical=VK_NULL_HANDLE;
    VkDevice device=VK_NULL_HANDLE;VkQueue queue=VK_NULL_HANDLE;
    VkCommandPool pool=VK_NULL_HANDLE;VkCommandBuffer commands=VK_NULL_HANDLE;
    VkFence fence=VK_NULL_HANDLE;
    ComPtr<ID3D11Device> d3d;
    ComPtr<ID3D11DeviceContext> context;
    GraphicsOptions options;unsigned iw=0,ih=0,ow=0,oh=0;
    std::string failure;
#define VK_FUNCTIONS(X) \
    X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) X(ResetCommandPool) \
    X(BeginCommandBuffer) X(EndCommandBuffer) X(CreateFence) X(DestroyFence) X(ResetFences) \
    X(WaitForFences) X(QueueSubmit) X(DeviceWaitIdle) X(DestroyDevice) X(CreateImage) \
    X(DestroyImage) X(GetImageMemoryRequirements) X(AllocateMemory) X(FreeMemory) \
    X(BindImageMemory) X(CreateImageView) X(DestroyImageView) X(CreateBuffer) X(DestroyBuffer) \
    X(GetBufferMemoryRequirements) X(BindBufferMemory) X(MapMemory) X(UnmapMemory) \
    X(CmdPipelineBarrier) X(CmdCopyBufferToImage) X(CmdCopyImageToBuffer)
#define DECLARE(name) PFN_vk##name name=nullptr;
    VK_FUNCTIONS(DECLARE)
#undef DECLARE
    struct Image {
        VkImage image=VK_NULL_HANDLE;VkImageView view=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;
        VkBuffer buffer=VK_NULL_HANDLE;VkDeviceMemory host=VK_NULL_HANDLE;void *mapped=nullptr;
        unsigned width=0,height=0,bytes=0;VkFormat format=VK_FORMAT_UNDEFINED;
        VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
        ComPtr<ID3D11Texture2D> staging;
    };
    std::array<Image,5> images;
    VkPhysicalDeviceMemoryProperties memory_properties={};
#ifdef RECVX_NGX
    NVSDK_NGX_Parameter *parameters=nullptr;NVSDK_NGX_Handle *feature=nullptr;bool ngx=false;
    bool check_ngx(NVSDK_NGX_Result result,const char *op) {
        if(NVSDK_NGX_SUCCEED(result))return true;
        char text[256];snprintf(text,sizeof(text),"%s NGX 0x%08x (no fallback)",op,unsigned(result));failure=text;return false;
    }
#endif
#ifdef RECVX_XESS
    xess_context_handle_t xess=nullptr;
    bool check_xess(xess_result_t result,const char *op) {
        if(result==XESS_RESULT_SUCCESS)return true;
        char text[256];snprintf(text,sizeof(text),"%s XeSS %d (no fallback)",op,int(result));failure=text;return false;
    }
#endif
    bool check(VkResult result,const char *op) {
        if(result==VK_SUCCESS)return true;
        char text[256];snprintf(text,sizeof(text),"%s VkResult=%d (no fallback)",op,int(result));failure=text;return false;
    }
    bool hresult(HRESULT result,const char *op) {
        if(SUCCEEDED(result))return true;
        char text[256];snprintf(text,sizeof(text),"%s HRESULT=0x%08lx",op,static_cast<unsigned long>(result));failure=text;return false;
    }
    bool memory_type(uint32_t bits,VkMemoryPropertyFlags flags,unsigned &index) {
        for(unsigned i=0;i<memory_properties.memoryTypeCount;++i)
            if((bits&(1u<<i)) && (memory_properties.memoryTypes[i].propertyFlags&flags)==flags) {index=i;return true;}
        failure="Vulkan temporal required memory type unavailable";return false;
    }
    bool begin() {
        if(!check(ResetCommandPool(device,pool,0),"Reset temporal pool"))return false;
        VkCommandBufferBeginInfo info={};info.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        info.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        return check(BeginCommandBuffer(commands,&info),"Begin temporal commands");
    }
    bool submit() {
        if(!check(EndCommandBuffer(commands),"End temporal commands") || !check(ResetFences(device,1,&fence),"Reset temporal fence"))return false;
        VkSubmitInfo info={};info.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;info.commandBufferCount=1;info.pCommandBuffers=&commands;
        return check(QueueSubmit(queue,1,&info,fence),"Submit temporal commands") &&
            check(WaitForFences(device,1,&fence,VK_TRUE,10000000000ull),"Wait temporal fence (10s)");
    }
    void transition(Image &image,VkImageLayout layout) {
        VkImageMemoryBarrier b={};b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcAccessMask=image.layout==VK_IMAGE_LAYOUT_UNDEFINED?0:VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;
        b.dstAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;
        b.oldLayout=image.layout;b.newLayout=layout;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        b.image=image.image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        CmdPipelineBarrier(commands,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
        image.layout=layout;
    }
    bool allocate(Image &image,unsigned width,unsigned height,VkFormat format,unsigned bytes) {
        image.width=width;image.height=height;image.format=format;image.bytes=bytes;
        VkImageCreateInfo ci={};ci.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;ci.imageType=VK_IMAGE_TYPE_2D;
        ci.format=format;ci.extent={width,height,1};ci.mipLevels=ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
        ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT|
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if(&image==&images[4])ci.usage|=VK_IMAGE_USAGE_STORAGE_BIT;
        if(!check(CreateImage(device,&ci,nullptr,&image.image),"Temporal image"))return false;
        VkMemoryRequirements req={};GetImageMemoryRequirements(device,image.image,&req);
        VkMemoryAllocateInfo ai={};ai.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;ai.allocationSize=req.size;
        if(!memory_type(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,ai.memoryTypeIndex) ||
            !check(AllocateMemory(device,&ai,nullptr,&image.memory),"Temporal image memory") ||
            !check(BindImageMemory(device,image.image,image.memory,0),"Bind temporal image"))return false;
        VkImageViewCreateInfo vi={};vi.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;vi.image=image.image;
        vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        if(!check(CreateImageView(device,&vi,nullptr,&image.view),"Temporal image view"))return false;
        VkBufferCreateInfo bi={};bi.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;bi.size=VkDeviceSize(width)*height*bytes;
        bi.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if(!check(CreateBuffer(device,&bi,nullptr,&image.buffer),"Temporal staging buffer"))return false;
        GetBufferMemoryRequirements(device,image.buffer,&req);ai.allocationSize=req.size;
        return memory_type(req.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,ai.memoryTypeIndex) &&
            check(AllocateMemory(device,&ai,nullptr,&image.host),"Temporal host memory") &&
            check(BindBufferMemory(device,image.buffer,image.host,0),"Bind staging buffer") &&
            check(MapMemory(device,image.host,0,VK_WHOLE_SIZE,0,&image.mapped),"Map staging buffer");
    }
    ~Impl() {
        if(device && DeviceWaitIdle)DeviceWaitIdle(device);
#ifdef RECVX_XESS
        if(xess)xessDestroyContext(xess);
#endif
#ifdef RECVX_NGX
        if(feature)NVSDK_NGX_VULKAN_ReleaseFeature(feature);
        if(parameters)NVSDK_NGX_VULKAN_DestroyParameters(parameters);
        if(ngx)NVSDK_NGX_VULKAN_Shutdown1(device);
#endif
        if(device && DestroyDevice) {
            for(auto &i:images) {
                if(i.mapped)UnmapMemory(device,i.host);
                if(i.buffer)DestroyBuffer(device,i.buffer,nullptr);
                if(i.host)FreeMemory(device,i.host,nullptr);
                if(i.view)DestroyImageView(device,i.view,nullptr);
                if(i.image)DestroyImage(device,i.image,nullptr);
                if(i.memory)FreeMemory(device,i.memory,nullptr);
            }
            if(fence)DestroyFence(device,fence,nullptr);
            if(pool)DestroyCommandPool(device,pool,nullptr);
            DestroyDevice(device,nullptr);
        }
        if(instance)reinterpret_cast<PFN_vkDestroyInstance>(gipa(instance,"vkDestroyInstance"))(instance,nullptr);
        if(xess_dll)FreeLibrary(xess_dll);
        if(loader)FreeLibrary(loader);
    }
};
VulkanTemporal::VulkanTemporal():impl(std::make_unique<Impl>()) {}
VulkanTemporal::~VulkanTemporal()=default;
const char *VulkanTemporal::error() const {return impl->failure.c_str();}
bool VulkanTemporal::initialize(ID3D11Device *d3d,ID3D11DeviceContext *context,const GraphicsOptions &options,
    unsigned ow,unsigned oh,unsigned &iw,unsigned &ih) {
    auto &r=*impl;r.d3d=d3d;r.context=context;r.options=options;r.ow=ow;r.oh=oh;
    r.loader=LoadLibraryExW(L"vulkan-1.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!r.loader) {r.failure="System Vulkan loader unavailable";return false;}
    r.gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(r.loader,"vkGetInstanceProcAddr"));
    if(!r.gipa) {r.failure="Vulkan instance dispatcher unavailable";return false;}
    wchar_t executable[32768]={},local[32768]={};
    if(!GetModuleFileNameW(nullptr,executable,32768) || !GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768)) {
        r.failure="Vulkan vendor paths unavailable";return false;
    }
    const auto directory=std::filesystem::path(executable).parent_path();
    const auto cache=std::filesystem::path(local)/L"recvx-native"/L"ngx-vulkan";
    std::error_code ec;std::filesystem::create_directories(cache,ec);
    if(ec) {r.failure="Cannot create Vulkan vendor cache";return false;}
    const wchar_t *paths[]={directory.c_str()};
    (void)paths;
    std::vector<const char*> instance_extensions,device_extensions;
#ifdef RECVX_NGX
    NVSDK_NGX_FeatureCommonInfo common={};common.PathListInfo.Path=paths;common.PathListInfo.Length=1;
    NVSDK_NGX_FeatureDiscoveryInfo discovery={};discovery.SDKVersion=NVSDK_NGX_Version_API;
    discovery.FeatureID=NVSDK_NGX_Feature_SuperSampling;discovery.ApplicationDataPath=cache.c_str();discovery.FeatureInfo=&common;
    discovery.Identifier.IdentifierType=NVSDK_NGX_Application_Identifier_Type_Project_Id;
    discovery.Identifier.v.ProjectDesc={"7f2f3e9d-f878-4c39-b3d8-0d8896ddbcad",NVSDK_NGX_ENGINE_TYPE_CUSTOM,"recvx-native-1"};
    if(options.temporal!=TemporalAA::Xess) {
        uint32_t count=0;VkExtensionProperties *extensions=nullptr;
        if(!r.check_ngx(NVSDK_NGX_VULKAN_GetFeatureInstanceExtensionRequirements(&discovery,&count,&extensions),"Vulkan NGX instance extensions"))return false;
        for(uint32_t i=0;i<count;++i)instance_extensions.push_back(extensions[i].extensionName);
    }
#endif
    uint32_t version=VK_API_VERSION_1_3;
#ifdef RECVX_XESS
    if(options.temporal==TemporalAA::Xess) {
        r.xess_dll=LoadLibraryExW((directory/L"libxess.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!r.xess_dll) {r.failure="Vulkan XeSS libxess.dll unavailable";return false;}
        uint32_t count=0;const char *const *extensions=nullptr;uint32_t minimum=0;
        if(!r.check_xess(xessVKGetRequiredInstanceExtensions(&count,&extensions,&minimum),"XeSS instance requirements"))return false;
        instance_extensions.assign(extensions,extensions+count);version=(std::max)(version,minimum);
    }
#endif
    VkApplicationInfo app={};app.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO;app.pApplicationName="recvx-native temporal staging";app.apiVersion=version;
    VkInstanceCreateInfo ici={};ici.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;ici.pApplicationInfo=&app;
    ici.enabledExtensionCount=uint32_t(instance_extensions.size());ici.ppEnabledExtensionNames=instance_extensions.data();
    const auto create_instance=reinterpret_cast<PFN_vkCreateInstance>(r.gipa(nullptr,"vkCreateInstance"));
    if(!create_instance || !r.check(create_instance(&ici,nullptr,&r.instance),"Vendor Vulkan instance"))return false;
#define INSTANCE(name) const auto name=reinterpret_cast<PFN_vk##name>(r.gipa(r.instance,"vk" #name))
    INSTANCE(EnumeratePhysicalDevices);INSTANCE(GetPhysicalDeviceProperties2);INSTANCE(GetPhysicalDeviceQueueFamilyProperties);
    INSTANCE(GetPhysicalDeviceMemoryProperties);INSTANCE(CreateDevice);
    if(!EnumeratePhysicalDevices || !GetPhysicalDeviceProperties2 || !GetPhysicalDeviceQueueFamilyProperties ||
       !GetPhysicalDeviceMemoryProperties || !CreateDevice) {r.failure="Vulkan 1.3 instance dispatch unavailable";return false;}
    ComPtr<IDXGIDevice> dxgi;ComPtr<IDXGIAdapter> adapter;DXGI_ADAPTER_DESC desc={};
    if(!r.hresult(d3d->QueryInterface(IID_PPV_ARGS(&dxgi)),"DXVK adapter device") ||
        !r.hresult(dxgi->GetAdapter(&adapter),"DXVK adapter") || !r.hresult(adapter->GetDesc(&desc),"DXVK adapter LUID"))return false;
    uint32_t count=0;
    if(!r.check(EnumeratePhysicalDevices(r.instance,&count,nullptr),"Vulkan physical devices"))return false;
    std::vector<VkPhysicalDevice> physicals(count);
    if(!r.check(EnumeratePhysicalDevices(r.instance,&count,physicals.data()),"Vulkan physical devices"))return false;
    for(auto candidate:physicals) {
        VkPhysicalDeviceIDProperties id={};id.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES;
        VkPhysicalDeviceProperties2 properties={};properties.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;properties.pNext=&id;
        GetPhysicalDeviceProperties2(candidate,&properties);
        if(id.deviceLUIDValid && !memcmp(id.deviceLUID,&desc.AdapterLuid,VK_LUID_SIZE)) {r.physical=candidate;break;}
    }
    if(!r.physical) {r.failure="No Vulkan temporal device matches DXVK adapter LUID";return false;}
    uint32_t family_count=0;GetPhysicalDeviceQueueFamilyProperties(r.physical,&family_count,nullptr);
    std::vector<VkQueueFamilyProperties> families(family_count);GetPhysicalDeviceQueueFamilyProperties(r.physical,&family_count,families.data());
    unsigned family=0;while(family<family_count && !(families[family].queueFlags&VK_QUEUE_COMPUTE_BIT))++family;
    if(family==family_count) {r.failure="Vulkan compute queue unavailable";return false;}
    void *features=nullptr;
#ifdef RECVX_NGX
    VkPhysicalDeviceVulkan13Features features13={};features13.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    VkPhysicalDeviceVulkan12Features features12={};features12.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;features12.pNext=&features13;
    VkPhysicalDeviceVulkan11Features features11={};features11.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;features11.pNext=&features12;
    VkPhysicalDeviceFeatures2 core={};core.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;core.pNext=&features11;
    if(options.temporal!=TemporalAA::Xess) {
        uint32_t extension_count=0;VkExtensionProperties *extensions=nullptr;
        if(!r.check_ngx(NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements(r.instance,r.physical,&discovery,&extension_count,&extensions),"NGX device extensions"))return false;
        for(uint32_t i=0;i<extension_count;++i)device_extensions.push_back(extensions[i].extensionName);
        const auto get_features=reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(r.gipa(r.instance,"vkGetPhysicalDeviceFeatures2"));
        if(!get_features) {r.failure="Vulkan feature query unavailable";return false;}
        get_features(r.physical,&core);features=&core;
    }
#endif
#ifdef RECVX_XESS
    if(options.temporal==TemporalAA::Xess) {
        uint32_t extension_count=0;const char *const *extensions=nullptr;
        if(!r.check_xess(xessVKGetRequiredDeviceExtensions(r.instance,r.physical,&extension_count,&extensions),"XeSS device extensions") ||
            !r.check_xess(xessVKGetRequiredDeviceFeatures(r.instance,r.physical,&features),"XeSS device features"))return false;
        device_extensions.assign(extensions,extensions+extension_count);
    }
#endif
    const float priority=1;
    VkDeviceQueueCreateInfo qci={};qci.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;qci.queueFamilyIndex=family;qci.queueCount=1;qci.pQueuePriorities=&priority;
    VkDeviceCreateInfo dci={};dci.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;dci.pNext=features;
    dci.queueCreateInfoCount=1;dci.pQueueCreateInfos=&qci;dci.enabledExtensionCount=uint32_t(device_extensions.size());dci.ppEnabledExtensionNames=device_extensions.data();
    if(!r.check(CreateDevice(r.physical,&dci,nullptr,&r.device),"Vendor Vulkan device"))return false;
    r.gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(r.gipa(r.instance,"vkGetDeviceProcAddr"));
    if(!r.gdpa) {r.failure="Vulkan device dispatcher unavailable";return false;}
#define LOAD(name) r.name=reinterpret_cast<PFN_vk##name>(r.gdpa(r.device,"vk" #name)); if(!r.name) {r.failure="Vulkan dispatch missing: " #name;return false;}
    VK_FUNCTIONS(LOAD)
#undef LOAD
    const auto get_queue=reinterpret_cast<PFN_vkGetDeviceQueue>(r.gdpa(r.device,"vkGetDeviceQueue"));
    if(!get_queue) {r.failure="Vulkan queue dispatcher unavailable";return false;}
    get_queue(r.device,family,0,&r.queue);
    GetPhysicalDeviceMemoryProperties(r.physical,&r.memory_properties);
    VkCommandPoolCreateInfo pci={};pci.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;pci.queueFamilyIndex=family;
    if(!r.check(r.CreateCommandPool(r.device,&pci,nullptr,&r.pool),"Vendor command pool"))return false;
    VkCommandBufferAllocateInfo cai={};cai.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;cai.commandPool=r.pool;cai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;cai.commandBufferCount=1;
    VkFenceCreateInfo fci={};fci.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if(!r.check(r.AllocateCommandBuffers(r.device,&cai,&r.commands),"Vendor command buffer") ||
        !r.check(r.CreateFence(r.device,&fci,nullptr,&r.fence),"Vendor fence"))return false;
    iw=ow;ih=oh;
#ifdef RECVX_NGX
    if(options.temporal!=TemporalAA::Xess) {
        if(!r.check_ngx(NVSDK_NGX_VULKAN_Init_with_ProjectID("7f2f3e9d-f878-4c39-b3d8-0d8896ddbcad",
            NVSDK_NGX_ENGINE_TYPE_CUSTOM,"recvx-native-1",cache.c_str(),r.instance,r.physical,r.device,r.gipa,r.gdpa,&common),"Vulkan NGX init"))return false;
        r.ngx=true;
        if(!r.check_ngx(NVSDK_NGX_VULKAN_GetCapabilityParameters(&r.parameters),"Vulkan NGX capabilities"))return false;
        int available=0;if(!r.check_ngx(r.parameters->Get(NVSDK_NGX_Parameter_SuperSampling_Available,&available),"Vulkan DLSS availability"))return false;
        if(!available) {r.failure="Vulkan DLSS/DLAA unsupported GPU/driver";return false;}
        const NVSDK_NGX_PerfQuality_Value qualities[]={NVSDK_NGX_PerfQuality_Value_MaxQuality,NVSDK_NGX_PerfQuality_Value_Balanced,
            NVSDK_NGX_PerfQuality_Value_MaxPerf,NVSDK_NGX_PerfQuality_Value_UltraPerformance};
        const auto quality=options.temporal==TemporalAA::Dlaa?NVSDK_NGX_PerfQuality_Value_DLAA:qualities[options.dlss_quality];
        unsigned maxw=0,maxh=0,minw=0,minh=0;float sharpness=0;
        if(options.temporal==TemporalAA::Dlss && !r.check_ngx(NGX_DLSS_GET_OPTIMAL_SETTINGS(r.parameters,ow,oh,quality,&iw,&ih,
            &maxw,&maxh,&minw,&minh,&sharpness),"Vulkan optimal size"))return false;
        NVSDK_NGX_DLSS_Create_Params create={};create.Feature={iw,ih,ow,oh,quality};
        create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes|NVSDK_NGX_DLSS_Feature_Flags_DepthInverted|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
        if(!r.begin() || !r.check_ngx(NGX_VULKAN_CREATE_DLSS_EXT1(r.device,r.commands,1,1,&r.feature,r.parameters,&create),"Vulkan DLSS create") || !r.submit())return false;
    }
#endif
#ifdef RECVX_XESS
    if(options.temporal==TemporalAA::Xess) {
        if(!r.check_xess(xessVKCreateContext(r.instance,r.physical,r.device,&r.xess),"Vulkan XeSS context"))return false;
        const xess_quality_settings_t qualities[]={XESS_QUALITY_SETTING_QUALITY,XESS_QUALITY_SETTING_BALANCED,XESS_QUALITY_SETTING_PERFORMANCE,XESS_QUALITY_SETTING_ULTRA_PERFORMANCE};
        xess_2d_t output={ow,oh},input={};
        if(!r.check_xess(xessGetInputResolution(r.xess,&output,qualities[options.xess_quality],&input),"Vulkan XeSS input size"))return false;
        iw=input.x;ih=input.y;
        xess_vk_init_params_t init={};init.outputResolution=output;init.qualitySetting=qualities[options.xess_quality];
        init.initFlags=XESS_INIT_FLAG_INVERTED_DEPTH|XESS_INIT_FLAG_LDR_INPUT_COLOR|XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE|XESS_INIT_FLAG_RESPONSIVE_PIXEL_MASK;
        if(!r.check_xess(xessVKInit(r.xess,&init),"Vulkan XeSS init") ||
            !r.check_xess(xessSetVelocityScale(r.xess,float(iw),float(ih)),"Vulkan XeSS velocity scale"))return false;
    }
#endif
    if(!iw || !ih || iw>ow || ih>oh) {r.failure="Vulkan SDK input size invalid";return false;}
    r.iw=iw;r.ih=ih;
    const VkFormat formats[]={VK_FORMAT_R16G16B16A16_SFLOAT,VK_FORMAT_R16G16_SFLOAT,VK_FORMAT_R32_SFLOAT,VK_FORMAT_R8_UNORM,VK_FORMAT_R16G16B16A16_SFLOAT};
    const unsigned bytes[]={8,4,4,1,8};
    for(unsigned i=0;i<5;++i)if(!r.allocate(r.images[i],i==4?ow:iw,i==4?oh:ih,formats[i],bytes[i]))return false;
    fprintf(stderr,"Native vendor temporal: API=Vulkan mode=%u transport=CPU-synchronous-staging experimental=true input=%ux%u output=%ux%u\n",unsigned(options.temporal),iw,ih,ow,oh);
    return true;
}
bool VulkanTemporal::evaluate(ID3D11Texture2D *const textures[5],float jx,float jy,bool reset,float milliseconds) {
    auto &r=*impl;r.context->ClearState();
    for(unsigned i=0;i<4;++i) {
        auto &image=r.images[i];
        if(!image.staging) {
            D3D11_TEXTURE2D_DESC desc={};textures[i]->GetDesc(&desc);desc.Usage=D3D11_USAGE_STAGING;
            desc.BindFlags=desc.MiscFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(!r.hresult(r.d3d->CreateTexture2D(&desc,nullptr,&image.staging),"Vulkan bridge readback texture"))return false;
        }
        r.context->CopyResource(image.staging.Get(),textures[i]);
        D3D11_MAPPED_SUBRESOURCE map={};
        if(!r.hresult(r.context->Map(image.staging.Get(),0,D3D11_MAP_READ,0,&map),"Vulkan bridge readback"))return false;
        for(unsigned y=0;y<image.height;++y)memcpy(static_cast<uint8_t*>(image.mapped)+size_t(y)*image.width*image.bytes,
            static_cast<const uint8_t*>(map.pData)+size_t(y)*map.RowPitch,size_t(image.width)*image.bytes);
        r.context->Unmap(image.staging.Get(),0);
    }
    if(!r.begin())return false;
    for(unsigned i=0;i<4;++i) {
        auto &image=r.images[i];r.transition(image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy copy={};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={image.width,image.height,1};
        r.CmdCopyBufferToImage(r.commands,image.buffer,image.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
        r.transition(image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    r.transition(r.images[4],VK_IMAGE_LAYOUT_GENERAL);
    bool evaluated=false;
#ifdef RECVX_NGX
    if(r.feature) {
        std::array<NVSDK_NGX_Resource_VK,5> resources={};
        for(unsigned i=0;i<5;++i) {const auto &image=r.images[i];resources[i]=NVSDK_NGX_Create_ImageView_Resource_VK(image.view,image.image,
            {VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1},image.format,image.width,image.height,i==4);}
        NVSDK_NGX_VK_DLSS_Eval_Params eval={};eval.Feature.pInColor=&resources[0];eval.Feature.pInOutput=&resources[4];
        eval.pInDepth=&resources[2];eval.pInMotionVectors=&resources[1];eval.pInBiasCurrentColorMask=&resources[3];
        eval.InJitterOffsetX=jx;eval.InJitterOffsetY=jy;eval.InReset=reset;eval.InRenderSubrectDimensions={r.iw,r.ih};
        eval.InMVScaleX=float(r.iw);eval.InMVScaleY=float(r.ih);eval.InPreExposure=1;eval.InExposureScale=1;eval.InFrameTimeDeltaInMsec=milliseconds;
        evaluated=r.check_ngx(NGX_VULKAN_EVALUATE_DLSS_EXT(r.commands,r.feature,r.parameters,&eval),"Vulkan DLSS evaluate");
    }
#endif
#ifdef RECVX_XESS
    if(r.xess) {
        xess_vk_execute_params_t eval={};
        const auto view=[](const Impl::Image &i) {return xess_vk_image_view_info{i.view,i.image,{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1},i.format,i.width,i.height};};
        eval.colorTexture=view(r.images[0]);eval.velocityTexture=view(r.images[1]);eval.depthTexture=view(r.images[2]);
        eval.responsivePixelMaskTexture=view(r.images[3]);eval.outputTexture=view(r.images[4]);
        eval.jitterOffsetX=jx;eval.jitterOffsetY=jy;eval.resetHistory=reset;eval.exposureScale=1;eval.inputWidth=r.iw;eval.inputHeight=r.ih;
        evaluated=r.check_xess(xessVKExecute(r.xess,r.commands,&eval),"Vulkan XeSS execute");
    }
#endif
    auto &output=r.images[4];r.transition(output,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy copy={};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={output.width,output.height,1};
    r.CmdCopyImageToBuffer(r.commands,output.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,output.buffer,1,&copy);
    VkMemoryBarrier host={};host.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER;host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
    r.CmdPipelineBarrier(r.commands,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);
    if(!r.submit() || !evaluated)return false;
    // The shared output is a DEFAULT FP16 texture; upload before its next SRV use.
    r.context->UpdateSubresource(textures[4],0,nullptr,output.mapped,output.width*output.bytes,0);
    return true;
}
}
#else
namespace recvx {
struct VulkanTemporal::Impl {};
VulkanTemporal::VulkanTemporal():impl(std::make_unique<Impl>()) {}
VulkanTemporal::~VulkanTemporal()=default;
const char *VulkanTemporal::error() const {return "Vulkan vendor SDK bridge not compiled; fetch Vulkan headers and reconfigure";}
bool VulkanTemporal::initialize(ID3D11Device *,ID3D11DeviceContext *,const GraphicsOptions &,unsigned,unsigned,unsigned &,unsigned &) {return false;}
bool VulkanTemporal::evaluate(ID3D11Texture2D *const[5],float,float,bool,float) {return false;}
}
#endif
