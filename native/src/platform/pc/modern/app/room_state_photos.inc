// Called exclusively by the checkpoint file worker, never by Present.
// All input pixels are immutable copies. WIC never holds a renderer resource.
namespace room_photos {
using Microsoft::WRL::ComPtr;
using Strip=RoomStateStrip;
using Pixels=Strip::Pixels;
using Photo=Strip::Photo;
constexpr UINT width=Strip::width,height=Strip::height;
struct Apartment {
    HRESULT status=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~Apartment() {if(SUCCEEDED(status))CoUninitialize();}
};

Photo decode_bytes(IWICImagingFactory *factory,Pixels &jpeg,size_t size) {
    if(!factory || !size || size>jpeg.size())return {};
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    UINT w=0,h=0;
    if(FAILED(factory->CreateStream(&stream)) ||
       FAILED(stream->InitializeFromMemory(jpeg.data(),DWORD(size))) ||
       FAILED(factory->CreateDecoder(GUID_ContainerFormatJpeg,nullptr,&decoder)) ||
       FAILED(decoder->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand)) ||
       FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&w,&h)) || w!=width || h!=height ||
       FAILED(factory->CreateFormatConverter(&converter)) ||
       FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,
                                    nullptr,0,WICBitmapPaletteTypeCustom)))return {};
    auto pixels=std::make_shared<Pixels>(width*height*4u);
    if(FAILED(converter->CopyPixels(nullptr,width*4u,UINT(pixels->size()),pixels->data())))return {};
    return pixels;
}

Photo decode(IWICImagingFactory *factory,const RecvxRoomStateInfo &info,Pixels &jpeg) {
    if(!factory || info.status!=RECVX_ROOM_STATE_OK)return {};
    return decode_bytes(factory,jpeg,recvx_room_photo_read(&info,jpeg.data(),jpeg.size()));
}

bool encode(IWICImagingFactory *factory,const Pixels &pixels,Pixels &jpeg) {
    if(!factory || pixels.size()!=width*height*4u)return false;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> options;
    if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)) ||
       FAILED(factory->CreateEncoder(GUID_ContainerFormatJpeg,nullptr,&encoder)) ||
       FAILED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) ||
       FAILED(encoder->CreateNewFrame(&frame,&options)))return false;
    wchar_t key[]=L"ImageQuality";
    PROPBAG2 property{};property.pstrName=key;
    VARIANT quality{};quality.vt=VT_R4;quality.fltVal=0.85f;
    WICPixelFormatGUID format=GUID_WICPixelFormat24bppBGR;
    if(!options || FAILED(options->Write(1,&property,&quality)) || FAILED(frame->Initialize(options.Get())) ||
       FAILED(frame->SetSize(width,height)) || FAILED(frame->SetPixelFormat(&format)) ||
       !IsEqualGUID(format,GUID_WICPixelFormat24bppBGR))return false;
    Pixels bgr(width*height*3u);
    for(unsigned i=0;i<width*height;++i) {
        bgr[3*i]=pixels[4*i+2];bgr[3*i+1]=pixels[4*i+1];bgr[3*i+2]=pixels[4*i];
    }
    STATSTG stat{};
    if(FAILED(frame->WritePixels(height,width*3u,UINT(bgr.size()),bgr.data())) ||
       FAILED(frame->Commit()) || FAILED(encoder->Commit()) ||
       FAILED(stream->Stat(&stat,STATFLAG_NONAME)) || stat.cbSize.QuadPart<4 ||
       stat.cbSize.QuadPart>jpeg.size() || FAILED(stream->Seek(LARGE_INTEGER{},STREAM_SEEK_SET,nullptr)))return false;
    jpeg.resize(size_t(stat.cbSize.QuadPart));
    ULONG copied=0;
    return SUCCEEDED(stream->Read(jpeg.data(),ULONG(jpeg.size()),&copied)) && copied==jpeg.size() &&
           jpeg[0]==0xff && jpeg[1]==0xd8 && jpeg[jpeg.size()-2]==0xff && jpeg.back()==0xd9;
}

struct Request {
    RecvxRoomStateInfo destination{};
    Photo pixels;
    bool fill_missing=false;
};
struct Worker {
    Apartment apartment;
    ComPtr<IWICImagingFactory> factory;
    IWICImagingFactory *get() {
        if(!factory && SUCCEEDED(apartment.status))
            (void)CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory));
        return factory.Get();
    }
    void publish(const Request &request) noexcept {
        try {
            Pixels jpeg(RECVX_STATE_JPEG_LIMIT);
            if(request.fill_missing && decode(get(),request.destination,jpeg))return;
            if(encode(get(),*request.pixels,jpeg) &&
               recvx_room_photo_publish(&request.destination,jpeg.data(),jpeg.size()))return;
        } catch(...) {}
        fprintf(stderr,"Native state photo: optional write unavailable slot=%u sequence=%llu\n",
            request.destination.slot,static_cast<unsigned long long>(request.destination.sequence));
    }
    void catalog(const std::array<RecvxRoomStateInfo,Strip::count> &infos,Strip::Catalog &cards) noexcept {
        for(unsigned i=0;i<Strip::count;++i)cards[i]={infos[i],{},true};
        try {
            Pixels jpeg(RECVX_STATE_JPEG_LIMIT);
            for(auto &card:cards)card.image=decode(get(),card.info,jpeg);
        } catch(...) {fputs("Native state photo: optional preview allocation failed\n",stderr);}
    }
};
}
