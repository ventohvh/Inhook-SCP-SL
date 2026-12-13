#include "RecoveredBlur.h"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstring>
using Microsoft::WRL::ComPtr;
namespace {
// Port of ps_3_0 at 0x4226192C. Original callbacks: 0x41740370,
// horizontal 0x41741820, vertical 0x41740680. No game binary code is loaded.
const char* shader=R"hlsl(
Texture2D sourceTex:register(t0); SamplerState linearClamp:register(s0);
cbuffer Params:register(b0) { float2 resolution; float dim; float strength; };
struct Vertex {float4 position:SV_Position;float2 uv:TEXCOORD0;};
Vertex VS(uint id:SV_VertexID) {Vertex o;o.uv=float2((id<<1)&2,id&2);o.position=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);return o;}
float4 PS(Vertex v):SV_Target {
 const float w[11]={.1324,.1253,.1063,.0807,.0549,.0334,.0183,.0089,.0039,.0015,.0005};
 float2 stepUV=dim==0?float2(strength/resolution.x,0):float2(0,strength/resolution.y);
 float3 sum=sourceTex.Sample(linearClamp,v.uv).rgb*w[0];
 [unroll] for(int i=1;i<=10;++i)sum+=(sourceTex.Sample(linearClamp,v.uv+stepUV*i).rgb+sourceTex.Sample(linearClamp,v.uv-stepUV*i).rgb)*w[i];
 return float4(sum,1);
}
float4 Copy(Vertex v):SV_Target {return sourceTex.Sample(linearClamp,v.uv);}
)hlsl";
ComPtr<ID3D11Device> dev;
ComPtr<ID3D11DeviceContext> ctx;
ComPtr<ID3D11Texture2D> back,copyTex,downTex,pingTex,resultTex;
ComPtr<ID3D11ShaderResourceView> copySrv,downSrv,pingSrv,resultSrv;
ComPtr<ID3D11RenderTargetView> downRtv,pingRtv,resultRtv;
ComPtr<ID3D11VertexShader> vs;
ComPtr<ID3D11PixelShader> ps,copyPs;
ComPtr<ID3D11SamplerState> sampler;
ComPtr<ID3D11Buffer> params;
ComPtr<ID3D11RasterizerState> raster;
ComPtr<ID3D11BlendState> blend;
ComPtr<ID3D11DepthStencilState> depth;
UINT width=0,height=0,smallW=0,smallH=0;
bool valid=false,queued=false;
void ResetTextures(){back.Reset();copyTex.Reset();downTex.Reset();pingTex.Reset();resultTex.Reset();copySrv.Reset();downSrv.Reset();pingSrv.Reset();resultSrv.Reset();downRtv.Reset();pingRtv.Reset();resultRtv.Reset();width=height=0;valid=false;}
bool Setup(IDXGISwapChain* chain,ID3D11Device* device,ID3D11DeviceContext* context){
 if(dev.Get()!=device){recovered_blur::Release();dev=device;ctx=context;}
 if(!vs){
  ComPtr<ID3DBlob> v,p,c,error;
  if(FAILED(D3DCompile(shader,strlen(shader),nullptr,nullptr,nullptr,"VS","vs_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&v,&error))||
     FAILED(D3DCompile(shader,strlen(shader),nullptr,nullptr,nullptr,"PS","ps_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&p,&error))||
     FAILED(D3DCompile(shader,strlen(shader),nullptr,nullptr,nullptr,"Copy","ps_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&c,&error)))return false;
  if(FAILED(dev->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,&vs))||FAILED(dev->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,&ps))||FAILED(dev->CreatePixelShader(c->GetBufferPointer(),c->GetBufferSize(),nullptr,&copyPs)))return false;
  D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;
  D3D11_BUFFER_DESC bd{};bd.ByteWidth=16;bd.Usage=D3D11_USAGE_DEFAULT;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
  D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
  D3D11_BLEND_DESC bl{};bl.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
  D3D11_DEPTH_STENCIL_DESC dd{};dd.DepthEnable=FALSE;dd.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;dd.DepthFunc=D3D11_COMPARISON_ALWAYS;
  if(FAILED(dev->CreateSamplerState(&sd,&sampler))||FAILED(dev->CreateBuffer(&bd,nullptr,&params))||FAILED(dev->CreateRasterizerState(&rd,&raster))||FAILED(dev->CreateBlendState(&bl,&blend))||FAILED(dev->CreateDepthStencilState(&dd,&depth)))return false;
 }
 ComPtr<ID3D11Texture2D> buffer;if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(&buffer))))return false;
 D3D11_TEXTURE2D_DESC d{};buffer->GetDesc(&d);
 if(d.Width!=width||d.Height!=height||back.Get()!=buffer.Get()){
  ResetTextures();back=buffer;width=d.Width;height=d.Height;
  // The multiplier in the native callback at 0x420BEC60 is 0.25.
  smallW=std::max(1u,width/4);smallH=std::max(1u,height/4);
  d.SampleDesc={1,0};d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.CPUAccessFlags=0;d.MiscFlags=0;
  if(FAILED(dev->CreateTexture2D(&d,nullptr,&copyTex))||FAILED(dev->CreateShaderResourceView(copyTex.Get(),nullptr,&copySrv)))return false;
  d.Width=smallW;d.Height=smallH;d.BindFlags|=D3D11_BIND_RENDER_TARGET;
  if(FAILED(dev->CreateTexture2D(&d,nullptr,&downTex))||FAILED(dev->CreateShaderResourceView(downTex.Get(),nullptr,&downSrv))||FAILED(dev->CreateRenderTargetView(downTex.Get(),nullptr,&downRtv))||
     FAILED(dev->CreateTexture2D(&d,nullptr,&pingTex))||FAILED(dev->CreateTexture2D(&d,nullptr,&resultTex))||
     FAILED(dev->CreateShaderResourceView(pingTex.Get(),nullptr,&pingSrv))||FAILED(dev->CreateShaderResourceView(resultTex.Get(),nullptr,&resultSrv))||
     FAILED(dev->CreateRenderTargetView(pingTex.Get(),nullptr,&pingRtv))||FAILED(dev->CreateRenderTargetView(resultTex.Get(),nullptr,&resultRtv)))return false;
 }
 return resultSrv&&sampler&&params&&raster&&blend&&depth;
}
void Callback(const ImDrawList*,const ImDrawCmd*){
 valid=false;if(!back||!resultSrv)return;
 // ImGui's reset callback restores pipeline state. PS constant slot 0 and
 // OM targets are saved explicitly because its backend does not restore them here.
 ID3D11RenderTargetView* targets[8]{};ID3D11DepthStencilView* ds=nullptr;ID3D11Buffer* cb=nullptr;
 ctx->OMGetRenderTargets(8,targets,&ds);ctx->PSGetConstantBuffers(0,1,&cb);
 ctx->OMSetRenderTargets(0,nullptr,nullptr);
 D3D11_TEXTURE2D_DESC d{};back->GetDesc(&d);
 if(d.SampleDesc.Count>1)ctx->ResolveSubresource(copyTex.Get(),0,back.Get(),0,d.Format);else ctx->CopyResource(copyTex.Get(),back.Get());
 D3D11_VIEWPORT vp{0,0,float(smallW),float(smallH),0,1};ctx->RSSetViewports(1,&vp);ctx->RSSetState(raster.Get());
 ctx->OMSetBlendState(blend.Get(),nullptr,~0u);ctx->OMSetDepthStencilState(depth.Get(),0);
 ctx->IASetInputLayout(nullptr);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
 ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);ctx->GSSetShader(nullptr,nullptr,0);
 auto* sm=sampler.Get();ctx->PSSetSamplers(0,1,&sm);auto* pb=params.Get();ctx->PSSetConstantBuffers(0,1,&pb);
 // Native 0x41741360 uses StretchRect(D3DTEXF_LINEAR) into a quarter-size surface.
 auto* down=downRtv.Get();auto* source=copySrv.Get();ctx->OMSetRenderTargets(1,&down,nullptr);ctx->PSSetShader(copyPs.Get(),nullptr,0);ctx->PSSetShaderResources(0,1,&source);ctx->Draw(3,0);
 ID3D11ShaderResourceView* zero=nullptr;ctx->PSSetShaderResources(0,1,&zero);ctx->OMSetRenderTargets(0,nullptr,nullptr);ctx->PSSetShader(ps.Get(),nullptr,0);
 for(int pass=0;pass<2;++pass){
  float data[]={float(smallW),float(smallH),float(pass),1.f};ctx->UpdateSubresource(params.Get(),0,nullptr,data,0,0);
  auto* rt=pass?resultRtv.Get():pingRtv.Get();auto* src=pass?pingSrv.Get():downSrv.Get();
  ctx->OMSetRenderTargets(1,&rt,nullptr);ctx->PSSetShaderResources(0,1,&src);ctx->Draw(3,0);
  ID3D11ShaderResourceView* zero=nullptr;ctx->PSSetShaderResources(0,1,&zero);ctx->OMSetRenderTargets(0,nullptr,nullptr);
 }
 ctx->PSSetConstantBuffers(0,1,&cb);if(cb)cb->Release();ctx->OMSetRenderTargets(8,targets,ds);
 for(auto* p:targets)if(p)p->Release();if(ds)ds->Release();valid=true;
}
}
namespace recovered_blur {
void Queue(IDXGISwapChain* chain,ID3D11Device* device,ID3D11DeviceContext* context){
 queued=Setup(chain,device,context);if(!queued)return;
 auto* dl=ImGui::GetBackgroundDrawList();dl->AddCallback(Callback,nullptr);dl->AddCallback(ImDrawCallback_ResetRenderState,nullptr);
}
void Rect(ImDrawList* dl,ImVec2 a,ImVec2 b,float rounding,float alpha){
 if(!queued||!resultSrv)return;auto size=ImGui::GetIO().DisplaySize;
 dl->AddImageRounded((ImTextureID)(intptr_t)resultSrv.Get(),a,b,ImVec2(a.x/size.x,a.y/size.y),ImVec2(b.x/size.x,b.y/size.y),IM_COL32(255,255,255,int(alpha*255)),rounding);
}
void Release(){ResetTextures();vs.Reset();ps.Reset();copyPs.Reset();sampler.Reset();params.Reset();raster.Reset();blend.Reset();depth.Reset();ctx.Reset();dev.Reset();queued=false;}
bool Ready(){return valid;}
}
