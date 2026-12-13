// Included by Resources.cpp. GPU resources are created/released only on the rendering thread.
struct OwnedItemImage {Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;ItemImage image;};
struct PendingItemImage {unsigned width,height;std::vector<unsigned char> rgba;};
std::map<int,OwnedItemImage> itemImages;
std::mutex itemImageMutex;std::map<int,PendingItemImage> pendingItemImages;
void UploadItemImage(ID3D11Device* device,int id,unsigned width,unsigned height,const std::vector<unsigned char>& pixels){
    if(!device||!width||!height||width>2048||height>2048||pixels.size()!=size_t(width)*height*4)return;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=width;desc.Height=height;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{pixels.data(),width*4,0};Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if(FAILED(device->CreateTexture2D(&desc,&data,&texture)))return;
    OwnedItemImage image;if(FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&image.view)))return;
    image.image={image.view.Get(),width,height};itemImages[id]=std::move(image);
}
const ItemImage* ItemIcon(int id){auto it=itemImages.find(id);return it==itemImages.end()?nullptr:&it->second.image;}
std::size_t ItemIconCount(){return itemImages.size();}
void QueueItemIcon(int id,unsigned width,unsigned height,std::vector<unsigned char> rgba){
    if(id<0||id>69||!width||!height||width>1024||height>1024||rgba.size()!=size_t(width)*height*4)return;
    std::lock_guard<std::mutex> guard(itemImageMutex);pendingItemImages[id]={width,height,std::move(rgba)};
}
void FlushItemIcons(ID3D11Device* device){
    std::map<int,PendingItemImage> pending;{std::lock_guard<std::mutex> guard(itemImageMutex);pending.swap(pendingItemImages);}
    for(auto& entry:pending)UploadItemImage(device,entry.first,entry.second.width,entry.second.height,entry.second.rgba);
}
void ReleaseItemIcons(){itemImages.clear();std::lock_guard<std::mutex> guard(itemImageMutex);pendingItemImages.clear();}
void LoadItemIcons(ID3D11Device* device){
    HRESULT init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))){
        for(int id=0;id<128;++id){auto blob=Get(2000+id);if(!blob.data||blob.size<8)continue;
            Microsoft::WRL::ComPtr<IWICStream> stream;Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
            if(FAILED(factory->CreateStream(&stream))||FAILED(stream->InitializeFromMemory(static_cast<BYTE*>(const_cast<void*>(blob.data)),blob.size)))continue;
            if(FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder))||FAILED(decoder->GetFrame(0,&frame)))continue;
            UINT width=0,height=0;if(FAILED(frame->GetSize(&width,&height))||!width||!height||width>1024||height>1024)continue;
            if(FAILED(factory->CreateFormatConverter(&converter))||FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))continue;
            std::vector<unsigned char> rgba(size_t(width)*height*4);
            if(SUCCEEDED(converter->CopyPixels(nullptr,width*4,UINT(rgba.size()),rgba.data())))UploadItemImage(device,id,width,height,rgba);
        }
    }
    factory.Reset();if(SUCCEEDED(init))CoUninitialize();
}
