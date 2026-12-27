#include "platform/pc/modern/renderer/d3d11/postprocess_pass.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <locale>
#include <iomanip>
#include <vector>
#include <cstdio>
#include <cstring>

using Microsoft::WRL::ComPtr;
namespace recvx {
namespace {
const char *shader =
#include "postprocess_shader.inc"
;
bool check(HRESULT hr, const char *operation, std::string &error) {
    if(SUCCEEDED(hr)) return true;
    char message[160];
    snprintf(message,sizeof(message),"%s failed: HRESULT 0x%08lx",operation,static_cast<unsigned long>(hr));
    error=message; return false;
}
struct Lut {
    unsigned size=0;
    std::array<float,3> minimum={0,0,0}, maximum={1,1,1};
    std::vector<std::array<float,4>> pixels;
};
bool load_lut(const std::wstring &path, Lut &lut, std::string &error) {
    std::ifstream file{std::filesystem::path(path)};
    if(!file) {error="Cannot read configured .cube LUT"; return false;}
    bool size_seen=false, min_seen=false, max_seen=false, title_seen=false;
    std::string line; unsigned number=0;
    while(std::getline(file,line)) {
        ++number;
        if(number==1 && line.compare(0,3,"\xEF\xBB\xBF")==0) line.erase(0,3);
        line=line.substr(0,line.find('#'));
        std::istringstream row(line); row.imbue(std::locale::classic()); std::string token;
        if(!(row>>token)) continue;
        error="Malformed/unsupported .cube LUT at line "+std::to_string(number);
        std::string extra;
        if(token=="TITLE") {
            if(title_seen || !lut.pixels.empty()) return false;
            row>>std::ws;
            std::string title;
            if(row.peek()!='"' || !(row>>std::quoted(title)) || row>>extra) return false;
            title_seen=true; // Descriptive text has no color semantics.
        } else if(token=="LUT_3D_SIZE") {
            if(size_seen || !lut.pixels.empty() || !(row>>lut.size) || lut.size<2 || lut.size>64 || row>>extra) return false;
            size_seen=true; lut.pixels.reserve(size_t(lut.size)*lut.size*lut.size);
        } else if(token=="DOMAIN_MIN" || token=="DOMAIN_MAX") {
            bool &seen=token=="DOMAIN_MIN"?min_seen:max_seen;
            auto &domain=token=="DOMAIN_MIN"?lut.minimum:lut.maximum;
            if(seen || !lut.pixels.empty() || !(row>>domain[0]>>domain[1]>>domain[2]) || row>>extra) return false;
            for(float v:domain) if(!std::isfinite(v)) return false;
            seen=true;
        } else {
            if(!size_seen || lut.pixels.size()>=size_t(lut.size)*lut.size*lut.size) return false;
            std::istringstream values(line); values.imbue(std::locale::classic()); std::array<float,4> pixel={0,0,0,1};
            if(!(values>>pixel[0]>>pixel[1]>>pixel[2]) || values>>extra) return false;
            // SDR table outputs only. HDR/1D/shaper LUTs are explicitly unsupported.
            for(float v:pixel) if(!std::isfinite(v) || v<0 || v>1) return false;
            lut.pixels.push_back(pixel); // .cube red-fastest order matches D3D x/y/z.
        }
    }
    if(file.bad() || !size_seen || lut.pixels.size()!=size_t(lut.size)*lut.size*lut.size) {
        error="Incomplete/unreadable .cube 3D LUT"; return false;
    }
    for(unsigned axis=0;axis<3;++axis) if(!(lut.maximum[axis]>lut.minimum[axis]) ||
        !std::isfinite(lut.maximum[axis]-lut.minimum[axis])) {error="Invalid .cube input domain"; return false;}
    error.clear(); return true;
}
}
struct PostProcessPass::Impl {
    PostProcessOptions options;
    unsigned width=0,height=0,bloom_width=0,bloom_height=0;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> grade,extract,blur;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11DepthStencilState> depth;
    ComPtr<ID3D11Texture2D> bloom[2];
    ComPtr<ID3D11RenderTargetView> bloom_rtv[2];
    ComPtr<ID3D11ShaderResourceView> bloom_srv[2],lut_srv;
    Lut lut;
    std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
};
PostProcessPass::PostProcessPass():impl(std::make_unique<Impl>()) {}
PostProcessPass::~PostProcessPass()=default;
bool PostProcessPass::initialize(ID3D11Device *device,const PostProcessOptions &options,
                                  unsigned width,unsigned height,std::string &error) {
    if(!device || !width || !height || !valid_postprocess(options)) {error="Invalid postprocess options/target"; return false;}
    impl=std::make_unique<Impl>(); auto &r=*impl;
    r.device=device; r.options=options; r.width=width; r.height=height;
    // Validate configured assets even when bypassed; never silently substitute a LUT.
    if(!options.lut_path.empty() && !load_lut(options.lut_path,r.lut,error)) {
        error+=" ("+std::filesystem::path(options.lut_path).u8string()+")"; return false;
    }
    if(!options.enabled) return true;
    auto compile=[&](const char *entry,const char *profile,ComPtr<ID3DBlob> &code) {
        ComPtr<ID3DBlob> diagnostics;
        const HRESULT hr=D3DCompile(shader,strlen(shader),"recvx_grade",nullptr,nullptr,entry,profile,
            D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_WARNINGS_ARE_ERRORS,0,&code,&diagnostics);
        if(FAILED(hr) && diagnostics) {
            error=std::string("Postprocess ")+entry+": "+static_cast<const char*>(diagnostics->GetBufferPointer()); return false;
        }
        return check(hr,entry,error);
    };
    ComPtr<ID3DBlob> code;
    if(!compile("gradeVertex","vs_5_0",code) || !check(device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&r.vs),"Grade VS",error)) return false;
    const char *entries[]={"gradePixel","extractPixel","blurPixel"};
    ID3D11PixelShader **outputs[]={r.grade.GetAddressOf(),r.extract.GetAddressOf(),r.blur.GetAddressOf()};
    for(unsigned i=0;i<3;++i) {
        code.Reset();
        if(!compile(entries[i],"ps_5_0",code) || !check(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,outputs[i]),entries[i],error)) return false;
    }
    D3D11_BUFFER_DESC cb={}; cb.ByteWidth=11*16; cb.Usage=D3D11_USAGE_DEFAULT; cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SAMPLER_DESC sampler={}; sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc=D3D11_COMPARISON_NEVER; sampler.MaxLOD=D3D11_FLOAT32_MAX;
    D3D11_RASTERIZER_DESC raster={}; raster.FillMode=D3D11_FILL_SOLID; raster.CullMode=D3D11_CULL_NONE; raster.DepthClipEnable=TRUE;
    D3D11_BLEND_DESC blend={}; blend.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_DEPTH_STENCIL_DESC depth={};
    if(!check(device->CreateBuffer(&cb,nullptr,&r.constants),"Grade constants",error) ||
       !check(device->CreateSamplerState(&sampler,&r.sampler),"Grade sampler",error) ||
       !check(device->CreateRasterizerState(&raster,&r.raster),"Grade raster",error) ||
       !check(device->CreateBlendState(&blend,&r.blend),"Grade blend",error) ||
       !check(device->CreateDepthStencilState(&depth,&r.depth),"Grade depth",error)) return false;
    if(options.bloom>0) {
        r.bloom_width=(std::max)(1u,(width+3)/4); r.bloom_height=(std::max)(1u,(height+3)/4);
        D3D11_TEXTURE2D_DESC desc={}; desc.Width=r.bloom_width; desc.Height=r.bloom_height;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1; desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.Usage=D3D11_USAGE_DEFAULT; desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        for(unsigned i=0;i<2;++i) if(!check(device->CreateTexture2D(&desc,nullptr,&r.bloom[i]),"Bloom allocation",error) ||
           !check(device->CreateRenderTargetView(r.bloom[i].Get(),nullptr,&r.bloom_rtv[i]),"Bloom RTV",error) ||
           !check(device->CreateShaderResourceView(r.bloom[i].Get(),nullptr,&r.bloom_srv[i]),"Bloom SRV",error)) return false;
    }
    if(r.lut.size) {
        D3D11_TEXTURE3D_DESC desc={}; desc.Width=desc.Height=desc.Depth=r.lut.size; desc.MipLevels=1;
        desc.Format=DXGI_FORMAT_R32G32B32A32_FLOAT; desc.Usage=D3D11_USAGE_IMMUTABLE; desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data={r.lut.pixels.data(),r.lut.size*16,r.lut.size*r.lut.size*16};
        ComPtr<ID3D11Texture3D> texture;
        if(!check(device->CreateTexture3D(&desc,&data,&texture),"LUT allocation",error) ||
           !check(device->CreateShaderResourceView(texture.Get(),nullptr,&r.lut_srv),"LUT SRV",error)) return false;
        r.lut.pixels.clear(); r.lut.pixels.shrink_to_fit();
    }
    return true;
}
bool PostProcessPass::update(const PostProcessOptions &options,std::string &error) {
    auto &r=*impl;
    if(!valid_postprocess(options)) {error="Invalid live postprocess options";return false;}
    if(r.options.enabled==options.enabled && (r.options.bloom>0)==(options.bloom>0) &&
       r.options.lut_path==options.lut_path) {
        r.options=options;
        return true;
    }
    PostProcessPass next;
    if(!next.initialize(r.device.Get(),options,r.width,r.height,error))return false;
    impl.swap(next.impl);
    return true;
}
bool PostProcessPass::draw(ID3D11DeviceContext *context,ID3D11ShaderResourceView *source,
                            ID3D11RenderTargetView *destination,const MovieViewport *movie,bool reconstructed,std::string &error) {
    auto &r=*impl; const auto &p=r.options;
    if(!p.enabled || (movie && !p.movies)) {error="Postprocess draw called while disabled"; return false;}
    if(!context || !source || !destination || !r.grade) {error="Postprocess state missing"; return false;}
    if(movie && (!std::isfinite(movie->left) || !std::isfinite(movie->top) ||
       !std::isfinite(movie->width) || !std::isfinite(movie->height) ||
       movie->width<=0 || movie->height<=0)) {
        error="Invalid movie viewport";return false;
    }
    const float width=movie?(std::max)(1.0f,movie->width):float(r.width);
    const float height=movie?(std::max)(1.0f,movie->height):float(r.height);
    const float seconds=float(std::chrono::duration<double>(std::chrono::steady_clock::now()-r.start).count());
    float c[44]={p.exposure,p.gamma,p.contrast,p.saturation,
        p.shadow_lift,p.highlight_compression,p.black_point,p.white_point,
        p.shadows,p.midtones,p.highlights,p.vibrance,p.temperature,p.tint,p.red_gain,p.green_gain,
        p.blue_gain,p.lut_strength,(reconstructed && p.sharpen>0)?0.0f:p.sharpen,p.sharpen_limit,
        p.bloom,p.bloom_threshold,p.bloom_radius,p.vignette,
        p.vignette_start,p.vignette_softness,p.grain,p.grain_size,
        p.dither,std::floor(seconds*30),width,height,
        r.lut.minimum[0],r.lut.minimum[1],r.lut.minimum[2],float(r.lut.size),
        r.lut.maximum[0],r.lut.maximum[1],r.lut.maximum[2],0,
        0,0,(movie && p.movie_focus)?1.0f:0.0f,r.lut_srv?1.0f:0.0f};
    auto pass=[&](ID3D11ShaderResourceView *input,ID3D11RenderTargetView *output,
                   ID3D11PixelShader *pixel,unsigned w,unsigned h,bool final) {
        context->OMSetRenderTargets(0,nullptr,nullptr);
        ID3D11ShaderResourceView *empty[5]={}; context->PSSetShaderResources(0,5,empty);
        context->UpdateSubresource(r.constants.Get(),0,nullptr,c,0,0);
        // Bloom scratch uses the whole texture in film UV space. Only the
        // final pass maps those UVs into the displayed movie rectangle.
        D3D11_VIEWPORT viewport={0,0,float(w),float(h),0,1};
        if(final && movie)viewport={movie->left,movie->top,movie->width,movie->height,0,1};
        context->RSSetViewports(1,&viewport); context->RSSetState(r.raster.Get());
        context->OMSetRenderTargets(1,&output,nullptr); context->OMSetDepthStencilState(r.depth.Get(),0);
        context->OMSetBlendState(r.blend.Get(),nullptr,0xffffffff);
        context->IASetInputLayout(nullptr); context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(r.vs.Get(),nullptr,0); context->PSSetShader(pixel,nullptr,0);
        context->PSSetConstantBuffers(0,1,r.constants.GetAddressOf());
        ID3D11ShaderResourceView *inputs[]={input,final?r.bloom_srv[0].Get():nullptr,final?r.lut_srv.Get():nullptr};
        context->PSSetShaderResources(0,3,inputs); context->PSSetSamplers(0,1,r.sampler.GetAddressOf());
        context->Draw(3,0); context->OMSetRenderTargets(0,nullptr,nullptr); context->PSSetShaderResources(0,5,empty);
    };
    if(p.bloom>0) {
        pass(source,r.bloom_rtv[0].Get(),r.extract.Get(),r.bloom_width,r.bloom_height,false);
        // Radius is in 1080p pixels; constant physical look across output sizes.
        c[40]=p.bloom_radius*height/1080/width; c[41]=0;
        pass(r.bloom_srv[0].Get(),r.bloom_rtv[1].Get(),r.blur.Get(),r.bloom_width,r.bloom_height,false);
        c[40]=0; c[41]=p.bloom_radius/1080;
        pass(r.bloom_srv[1].Get(),r.bloom_rtv[0].Get(),r.blur.Get(),r.bloom_width,r.bloom_height,false);
    }
    c[40]=c[41]=0;
    pass(source,destination,r.grade.Get(),r.width,r.height,true);
    return check(r.device->GetDeviceRemovedReason(),"Postprocess draw/device",error);
}
}
