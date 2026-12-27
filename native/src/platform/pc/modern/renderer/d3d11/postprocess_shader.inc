R"(
cbuffer Grade : register(b0) {
    float4 tone; // EV, gamma, contrast, saturation
    float4 levels; // shadow lift, highlight compression, black, white
    float4 zones; // shadows, midtones, highlights, vibrance
    float4 balance; // temperature, tint, red gain, green gain
    float4 detail; // blue gain, LUT mix, sharpness, sharp limit
    float4 glow; // bloom strength, threshold, radius, vignette strength
    float4 art; // vignette start, softness, grain strength, size
    float4 outputSize; // dither, grain clock, width, height
    float4 lutMin; // domain min.xyz, edge size
    float4 lutMax; // domain max.xyz, unused
    float4 stepMode; // blur direction xy, movie focus, LUT enabled
};
Texture2D image : register(t0);
Texture2D bloomImage : register(t1);
Texture3D colorLut : register(t2);
SamplerState linearClamp : register(s0);
struct Pixel { float4 position:SV_Position; float2 uv:TEXCOORD0; };
Pixel gradeVertex(uint id:SV_VertexID) {
    Pixel p; p.uv=float2((id<<1)&2,id&2);
    p.position=float4(p.uv*float2(2,-2)+float2(-1,1),0,1); return p;
}
float3 fetch(float2 uv) {
    return image.SampleLevel(linearClamp,uv,0).rgb;
}
float luminance(float3 c) { return dot(c,float3(0.2126,0.7152,0.0722)); }
float randomValue(float2 p) { return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453); }
float3 decodeSrgb(float3 c) {
    return float3(c.r<=0.04045?c.r/12.92:pow((c.r+0.055)/1.055,2.4),
                  c.g<=0.04045?c.g/12.92:pow((c.g+0.055)/1.055,2.4),
                  c.b<=0.04045?c.b/12.92:pow((c.b+0.055)/1.055,2.4));
}
float3 encodeSrgb(float3 c) {
    return float3(c.r<=0.0031308?c.r*12.92:1.055*pow(c.r,1.0/2.4)-0.055,
                  c.g<=0.0031308?c.g*12.92:1.055*pow(c.g,1.0/2.4)-0.055,
                  c.b<=0.0031308?c.b*12.92:1.055*pow(c.b,1.0/2.4)-0.055);
}
float4 extractPixel(Pixel p):SV_Target {
    // Four-tap downsample avoids losing small bright features at quarter size.
    float2 d=1.0/outputSize.zw;
    float3 c=0;
    [unroll] for(int y=-1;y<=1;y+=2) [unroll] for(int x=-1;x<=1;x+=2) {
        float3 v=fetch(p.uv+float2(x,y)*d);
        float l=luminance(v);
        c+=v*saturate((l-glow.y)/max(1.0-glow.y,0.001));
    }
    return float4(c*0.25,1);
}
float4 blurPixel(Pixel p):SV_Target {
    float3 c=image.SampleLevel(linearClamp,p.uv,0).rgb*0.227027;
    c+=image.SampleLevel(linearClamp,p.uv+stepMode.xy*1.384615,0).rgb*0.316216;
    c+=image.SampleLevel(linearClamp,p.uv-stepMode.xy*1.384615,0).rgb*0.316216;
    c+=image.SampleLevel(linearClamp,p.uv+stepMode.xy*3.230769,0).rgb*0.070270;
    c+=image.SampleLevel(linearClamp,p.uv-stepMode.xy*3.230769,0).rgb*0.070270;
    return float4(c,1);
}
float4 gradePixel(Pixel p):SV_Target {
    float4 source=image.SampleLevel(linearClamp,p.uv,0);
    float3 c=source.rgb;
    {
        if(detail.z!=0) {
            float2 d=1.0/outputSize.zw;
            float3 a=fetch(p.uv+float2(d.x,0)), b=fetch(p.uv-float2(d.x,0));
            float3 e=fetch(p.uv+float2(0,d.y)), f=fetch(p.uv-float2(0,d.y));
            float3 average=(a+b+e+f)*0.25;
            if(detail.z<0) {
                // Retain the centre tap even at maximum softness to suppress pixel alternation.
                c=lerp(c,average,-0.5*detail.z);
            } else {
                float3 low=min(c,min(min(a,b),min(e,f))), high=max(c,max(max(a,b),max(e,f)));
                c=clamp(c+clamp((c-average)*detail.z,-detail.w,detail.w),low,high);
            }
        }
        if(glow.x>0) c+=bloomImage.SampleLevel(linearClamp,p.uv,0).rgb*glow.x;
        c=max(0,(c-levels.z)/(levels.w-levels.z));
        // Optional artistic SDR transforms; never imply HDR scene recovery.
        if(tone.x!=0) c=encodeSrgb(decodeSrgb(c)*exp2(tone.x));
        c*=float3(balance.z, balance.w, detail.x)*
            exp2(float3(balance.x*0.2-balance.y*0.1,balance.y*0.2,-balance.x*0.2-balance.y*0.1));
        float l=saturate(luminance(c));
        float s=1-smoothstep(0,0.55,l), h=smoothstep(0.45,1,l), m=max(0,1-s-h);
        c*=exp2(zones.x*s+zones.y*m+zones.z*h);
        c+=levels.x*4*c*(1-saturate(c))*(1-saturate(c));
        if(tone.y!=1) c=pow(max(c,0),1.0/tone.y);
        if(tone.z!=1) c=0.5*pow(max(2*c,0),tone.z);
        float3 excess=max(c-0.6,0);
        c-=excess*(1-1/(1+levels.y*excess*4));
        float grey=luminance(c);
        float chroma=max(c.r,max(c.g,c.b))-min(c.r,min(c.g,c.b));
        c=lerp(grey.xxx,c,max(0,tone.w*(1+zones.w*(1-saturate(chroma)))));
        c=saturate(c);
        if(stepMode.w>0) {
            float3 uv=saturate((c-lutMin.xyz)/(lutMax.xyz-lutMin.xyz));
            uv=(uv*(lutMin.w-1)+0.5)/lutMin.w;
            c=lerp(c,colorLut.SampleLevel(linearClamp,uv,0).rgb,detail.y);
        }
        float2 center=p.uv*2-1;
        float radius=length(center)*0.70710678;
        c*=1-glow.w*smoothstep(art.x,art.x+art.y,radius);
        float gate=saturate(luminance(c)*255)*saturate((1-luminance(c))*255);
        if(art.z>0) {
            float2 cell=floor(p.position.xy/(art.w*outputSize.w/1080));
            c+=(randomValue(cell+outputSize.y)-0.5)*2*art.z*gate;
        }
        // Static spatial dither: no frame noise or temporal feedback.
        if(outputSize.x>0) c+=(randomValue(floor(p.position.xy))-0.5)*outputSize.x/255*gate;
        if(stepMode.z>0) {
            // Soft rectangular falloff around the original central emphasis.
            // The two axes join continuously without doubling corner contrast.
            float2 edge=smoothstep(float2(0.61,0.61),float2(0.92,0.92),abs(center));
            float focus=(1-edge.x)*(1-edge.y);
            c=lerp(source.rgb*0.97,c,focus);
        }
    }
    return float4(saturate(c),source.a);
}
)"
