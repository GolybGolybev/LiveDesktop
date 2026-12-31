#pragma once
#include "common.hpp"
#include <d3d11.h>
#include <wrl/client.h>
extern "C" {
#include <libavutil/hwcontext_d3d11va.h>
}
namespace ld {
// The decoder and video processor share FFmpeg's immediate context.
// Only the profile-sized image crosses the device boundary when downscaling.
class VideoScaler {
    template<typename T> using Ref=Microsoft::WRL::ComPtr<T>;
    Ref<ID3D11VideoProcessorEnumerator> caps;
    Ref<ID3D11VideoProcessor> processor;
    Ref<ID3D11VideoProcessorOutputView> target;
    Ref<ID3D11Texture2D> output,staging;
    int width=0,height=0,sourceWidth=0,sourceHeight=0;
    bool disabled=false;
    struct ContextLock {
        AVD3D11VADeviceContext *ctx;
        explicit ContextLock(AVD3D11VADeviceContext *d):ctx(d){ctx->lock(ctx->lock_ctx);}
        ~ContextLock(){ctx->unlock(ctx->lock_ctx);}
    };
    bool setup(AVD3D11VADeviceContext *d,const Frame &frame){
        if(width==frame.w && height==frame.h && sourceWidth==frame.originalW && sourceHeight==frame.originalH)return true;
        target.Reset();staging.Reset();output.Reset();processor.Reset();caps.Reset();
        width=frame.w;height=frame.h;sourceWidth=frame.originalW;sourceHeight=frame.originalH;
        D3D11_VIDEO_PROCESSOR_CONTENT_DESC spec{};
        spec.InputFrameFormat=D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        spec.InputWidth=sourceWidth;spec.InputHeight=sourceHeight;
        spec.OutputWidth=width;spec.OutputHeight=height;
        spec.InputFrameRate=spec.OutputFrameRate={30,1};
        spec.Usage=D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
        if(FAILED(d->video_device->CreateVideoProcessorEnumerator(&spec,&caps)) ||
           FAILED(d->video_device->CreateVideoProcessor(caps.Get(),0,&processor)))return false;
        D3D11_TEXTURE2D_DESC t{};
        t.Width=width;t.Height=height;t.ArraySize=t.MipLevels=1;
        t.SampleDesc.Count=1;t.Format=DXGI_FORMAT_B8G8R8A8_UNORM;t.BindFlags=D3D11_BIND_RENDER_TARGET;
        if(FAILED(d->device->CreateTexture2D(&t,nullptr,&output)))return false;
        t.BindFlags=0;t.Usage=D3D11_USAGE_STAGING;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(d->device->CreateTexture2D(&t,nullptr,&staging)))return false;
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC out{};
        out.ViewDimension=D3D11_VPOV_DIMENSION_TEXTURE2D;
        if(FAILED(d->video_device->CreateVideoProcessorOutputView(output.Get(),caps.Get(),&out,&target)))return false;
        RECT src{0,0,sourceWidth,sourceHeight},dst{0,0,width,height};
        auto vc=d->video_context;auto p=processor.Get();
        vc->VideoProcessorSetStreamAutoProcessingMode(p,0,FALSE);
        vc->VideoProcessorSetStreamFrameFormat(p,0,D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
        vc->VideoProcessorSetStreamSourceRect(p,0,TRUE,&src);
        vc->VideoProcessorSetStreamDestRect(p,0,TRUE,&dst);
        vc->VideoProcessorSetOutputTargetRect(p,TRUE,&dst);
        return true;
    }
public:
    bool shrink(AVD3D11VADeviceContext *d,ID3D11Texture2D *texture,UINT slice,Frame &f,bool bt709,bool full){
        if(disabled || !d || !d->video_context || !d->video_device ||
            int64_t(f.w)*f.h*2>int64_t(f.originalW)*f.originalH)return false;
        ContextLock lock(d);
        disabled=true;
        if(!setup(d,f))return false;
        D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC desc{};
        desc.ViewDimension=D3D11_VPIV_DIMENSION_TEXTURE2D;
        desc.Texture2D.ArraySlice=slice;
        Ref<ID3D11VideoProcessorInputView> input;
        if(FAILED(d->video_device->CreateVideoProcessorInputView(texture,caps.Get(),&desc,&input)))return false;
        D3D11_VIDEO_PROCESSOR_STREAM stream{};
        stream.Enable=TRUE;stream.pInputSurface=input.Get();
        D3D11_VIDEO_PROCESSOR_COLOR_SPACE color{};
        color.YCbCr_Matrix=bt709;color.Nominal_Range=full?2:1;
        d->video_context->VideoProcessorSetStreamColorSpace(processor.Get(),0,&color);
        if(FAILED(d->video_context->VideoProcessorBlt(processor.Get(),target.Get(),0,1,&stream)))return false;
        auto dc=d->device_context;
        dc->CopyResource(staging.Get(),output.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(dc->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)))return false;
        for(int y=0;y<height;y++)
            memcpy(f.pixels.data()+y*width,static_cast<BYTE*>(mapped.pData)+mapped.RowPitch*y,width*4);
        dc->Unmap(staging.Get(),0);
        disabled=false;return true;
    }
};
}
