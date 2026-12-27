// AMD FSR1 EASU + RCAS, FP32 Shader Model 5.0 integration.
// Third-party algorithms and license are embedded verbatim by embed_fsr1.cmake.
#define A_GPU 1
#define A_HLSL 1
// RECVX_FSR_TYPES
#define FSR_EASU_F 1
#define FSR_RCAS_F 1
Texture2D<float4> source:register(t0); SamplerState sampleState:register(s0);
cbuffer Post:register(b0) {float4 dimensions;float4 reserved;};
AF4 FsrEasuRF(AF2 p) {return source.GatherRed(sampleState,p);}
AF4 FsrEasuGF(AF2 p) {return source.GatherGreen(sampleState,p);}
AF4 FsrEasuBF(AF2 p) {return source.GatherBlue(sampleState,p);}
AF4 FsrRcasLoadF(ASU2 p) {return source.Load(int3(clamp(p,int2(0,0),int2(dimensions.xy)-1),0));}
void FsrRcasInputF(inout AF1 r,inout AF1 g,inout AF1 b) {}
// RECVX_FSR_ALGORITHM
struct Input {float4 position:SV_Position;float2 uv:TEXCOORD0;};
float4 easuPixel(Input input):SV_Target {
    AU4 a,b,c,d;
    FsrEasuCon(a,b,c,d,dimensions.x,dimensions.y,dimensions.x,dimensions.y,dimensions.z,dimensions.w);
    AF3 color;FsrEasuF(color,AU2(input.position.xy),a,b,c,d);
    return float4(color,source.SampleLevel(sampleState,input.uv,0).a);
}
float4 rcasPixel(Input input):SV_Target {
    AU4 con;FsrRcasCon(con,0.2);
    AF3 color;FsrRcasF(color.r,color.g,color.b,AU2(input.position.xy),con);
    return float4(color,source.Load(int3(int2(input.position.xy),0)).a);
}
