#include "engine.h"
#include "dsp.h"
#include <audioclient.h>
#include <initguid.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#include <wrl/client.h>
#include <avrt.h>
#include <mmreg.h>
#include <memory>
#include <stdexcept>
#include <sstream>
#include <iomanip>
#include <cstring>
#include <algorithm>
using Microsoft::WRL::ComPtr;
namespace {
struct HrError { HRESULT hr; std::wstring where; };
void check(HRESULT hr,const wchar_t* where){if(FAILED(hr))throw HrError{hr,where};}
std::wstring errorText(const HrError& e){
    std::wstringstream s; s<<e.where<<L" (0x"<<std::hex<<std::uppercase<<static_cast<unsigned long>(e.hr)<<L")"; return s.str();
}
struct ComScope { HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED); ~ComScope(){if(SUCCEEDED(hr))CoUninitialize();}};
struct Event { HANDLE h=CreateEventW(nullptr,FALSE,FALSE,nullptr); Event(){if(!h)throw HrError{HRESULT_FROM_WIN32(GetLastError()),L"CreateEvent"};} ~Event(){CloseHandle(h);} Event(const Event&)=delete; Event& operator=(const Event&)=delete;};
struct CoFree { void operator()(WAVEFORMATEX* p) const {CoTaskMemFree(p);} };
using WavePtr=std::unique_ptr<WAVEFORMATEX,CoFree>;
ComPtr<IMMDeviceEnumerator> enumerator(){
    ComPtr<IMMDeviceEnumerator> e;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(e.GetAddressOf())),L"Audio device enumerator");return e;
}
ComPtr<IMMDevice> device(IMMDeviceEnumerator* e,const std::wstring& id,EDataFlow flow){
    ComPtr<IMMDevice> d;
    if(id.empty())check(e->GetDefaultAudioEndpoint(flow,eConsole,d.GetAddressOf()),L"Default audio endpoint");
    else check(e->GetDevice(id.c_str(),d.GetAddressOf()),L"Selected audio endpoint");
    return d;
}
std::wstring idOf(IMMDevice* d){
    LPWSTR id=nullptr;check(d->GetId(&id),L"Endpoint ID");std::wstring s=id;CoTaskMemFree(id);return s;
}
std::wstring nameOf(IMMDevice* d){
    ComPtr<IPropertyStore> p; check(d->OpenPropertyStore(STGM_READ,p.GetAddressOf()),L"Device properties");
    PROPVARIANT v;PropVariantInit(&v);
    HRESULT hr=p->GetValue(PKEY_Device_FriendlyName,&v);
    std::wstring s=SUCCEEDED(hr)&&v.vt==VT_LPWSTR&&v.pwszVal?v.pwszVal:L"Audio device";PropVariantClear(&v);return s;
}
ComPtr<IAudioClient> client(IMMDevice* d){
    ComPtr<IAudioClient> c;
    check(d->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(c.GetAddressOf())),L"Open WASAPI endpoint");
    return c;
}
WavePtr mixFormat(IAudioClient* c){
    WAVEFORMATEX* w=nullptr;check(c->GetMixFormat(&w),L"Read device format");return WavePtr(w);
}
std::wstring formatText(const WAVEFORMATEX& f){
    return std::to_wstring(f.nSamplesPerSec)+L" Hz / "+std::to_wstring(f.wBitsPerSample)+L" bit / "+std::to_wstring(f.nChannels)+L" ch";
}
WAVEFORMATEXTENSIBLE floatingFormat(unsigned rate,WORD channels){
    WAVEFORMATEXTENSIBLE f{};
    f.Format.wFormatTag=WAVE_FORMAT_EXTENSIBLE;f.Format.nChannels=channels;
    f.Format.nSamplesPerSec=rate;f.Format.wBitsPerSample=32;
    f.Format.nBlockAlign=channels*4;f.Format.nAvgBytesPerSec=rate*f.Format.nBlockAlign;
    f.Format.cbSize=22;f.Samples.wValidBitsPerSample=32;
    f.dwChannelMask=channels==1?4:3;
    const GUID ieee={0x00000003,0x0000,0x0010,{0x80,0x00,0x00,0xaa,0x00,0x38,0x9b,0x71}};
    f.SubFormat=ieee;return f;
}
constexpr DWORD convertFlags=AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
class Capture {
public:
    Event event;
    ComPtr<IAudioClient> c;
    ComPtr<IAudioCaptureClient> a;
    WORD channels=2;
    std::unique_ptr<StereoRing> ring;
    size_t target=0;
    bool active=false;
    Capture(IMMDevice* d,bool loop,unsigned rate,int buffer,int delay){
        c=client(d);auto f=mixFormat(c.Get());
        channels=f->nChannels==1?1:2;
        auto w=floatingFormat(rate,channels);
        DWORD flags=convertFlags|AUDCLNT_STREAMFLAGS_EVENTCALLBACK|(loop?AUDCLNT_STREAMFLAGS_LOOPBACK:0);
        check(c->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,static_cast<REFERENCE_TIME>(buffer)*10000,0,&w.Format,nullptr),loop?L"Open desktop capture":L"Open microphone capture");
        check(c->SetEventHandle(event.h),L"Capture event");
        check(c->GetService(IID_PPV_ARGS(a.GetAddressOf())),L"Capture service");
        ring=std::make_unique<StereoRing>(static_cast<size_t>(rate)*3);
        target=static_cast<size_t>(rate)*(buffer+delay)/1000;
    }
    ~Capture(){if(active)c->Stop();}
    void start(){check(c->Start(),L"Start capture");active=true;}
    void drain(int map,bool meter,std::atomic<float>& ml,std::atomic<float>& mr){
        UINT32 packets=0;
        check(a->GetNextPacketSize(&packets),L"Capture packet size");
        float lpeak=0,rpeak=0;
        bool received=false;
        while(packets){
            BYTE* bytes=nullptr;UINT32 frames=0;DWORD flags=0;
            check(a->GetBuffer(&bytes,&frames,&flags,nullptr,nullptr),L"Read capture buffer");
            if(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)ring->clear();
            const float* samples=reinterpret_cast<const float*>(bytes);
            bool silent=(flags&AUDCLNT_BUFFERFLAGS_SILENT)!=0||!samples;
            for(UINT32 i=0;i<frames;++i){
                float l=silent?0:cleanSample(samples[i*channels]);
                float r=silent?0:cleanSample(samples[i*channels+channels-1]);
                mapStereo(l,r,map);
                ring->push(l,r);
                if(meter){lpeak=std::max(lpeak,std::abs(l));rpeak=std::max(rpeak,std::abs(r));}
            }
            received=true;
            check(a->ReleaseBuffer(frames),L"Release capture buffer");
            check(a->GetNextPacketSize(&packets),L"Capture packet size");
        }
        if(meter&&received){
            ml.store(std::max(ml.load(std::memory_order_relaxed),lpeak),std::memory_order_relaxed);
            mr.store(std::max(mr.load(std::memory_order_relaxed),rpeak),std::memory_order_relaxed);
        }
    }
};
class Render {
public:
    Event event;
    ComPtr<IAudioClient> c;
    ComPtr<IAudioRenderClient> a;
    UINT32 frames=0;
    bool active=false;
    Render(IMMDevice* d,unsigned rate,int buffer){
        c=client(d);auto w=floatingFormat(rate,2);
        check(c->Initialize(AUDCLNT_SHAREMODE_SHARED,convertFlags|AUDCLNT_STREAMFLAGS_EVENTCALLBACK,static_cast<REFERENCE_TIME>(buffer)*10000,0,&w.Format,nullptr),L"Open output (HDMI)");
        check(c->SetEventHandle(event.h),L"Output event");
        check(c->GetService(IID_PPV_ARGS(a.GetAddressOf())),L"Output service");
        check(c->GetBufferSize(&frames),L"Output buffer size");
    }
    ~Render(){if(active)c->Stop();}
    void start(){
        BYTE* p=nullptr;check(a->GetBuffer(frames,&p),L"Prime output");
        check(a->ReleaseBuffer(frames,AUDCLNT_BUFFERFLAGS_SILENT),L"Prime silent output");
        check(c->Start(),L"Start output");active=true;
    }
};
class DeviceWatch final:public IMMNotificationClient {
    volatile LONG refs_=1;
    HANDLE event_;
    bool defaultDesktop_,defaultMic_;
    std::wstring desktop_,mic_,output_;
    bool relevant(LPCWSTR id)const{return id&&(desktop_==id||mic_==id||output_==id);}
public:
    DeviceWatch(HANDLE e,bool d,bool m,std::wstring desk,std::wstring mic,std::wstring out):event_(e),defaultDesktop_(d),defaultMic_(m),desktop_(std::move(desk)),mic_(std::move(mic)),output_(std::move(out)){}
    ULONG STDMETHODCALLTYPE AddRef() override{return InterlockedIncrement(&refs_);}
    ULONG STDMETHODCALLTYPE Release() override{LONG n=InterlockedDecrement(&refs_);if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** p) override{
        if(!p)return E_POINTER;*p=nullptr;
        if(iid==__uuidof(IUnknown)||iid==__uuidof(IMMNotificationClient)){*p=static_cast<IMMNotificationClient*>(this);AddRef();return S_OK;}return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f,ERole role,LPCWSTR)override{
        if(role==eConsole&&((f==eRender&&defaultDesktop_)||(f==eCapture&&defaultMic_)))SetEvent(event_);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR id)override{if(relevant(id))SetEvent(event_);return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR id,DWORD state)override{if(relevant(id)&&state!=DEVICE_STATE_ACTIVE)SetEvent(event_);return S_OK;}
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,const PROPERTYKEY)override{return S_OK;}
};
struct WatchRegistration {
    ComPtr<IMMDeviceEnumerator> e;
    ComPtr<IMMNotificationClient> w;
    WatchRegistration(ComPtr<IMMDeviceEnumerator> en,HANDLE ev,bool desktop,bool mic,const std::wstring& d,const std::wstring& m,const std::wstring& o):e(en){
        w.Attach(new DeviceWatch(ev,desktop,mic,d,m,o));
        check(e->RegisterEndpointNotificationCallback(w.Get()),L"Register device changes");
    }
    ~WatchRegistration(){e->UnregisterEndpointNotificationCallback(w.Get());}
};
struct Mmcss{
    HANDLE h=nullptr; DWORD index=0;
    Mmcss(){h=AvSetMmThreadCharacteristicsW(L"Audio",&index);}
    ~Mmcss(){if(h)AvRevertMmThreadCharacteristics(h);}
};
}
std::vector<Device> enumerateDevices(EDataFlow flow){
    std::vector<Device> out;
    try{
        auto e=enumerator();ComPtr<IMMDeviceCollection> col;
        check(e->EnumAudioEndpoints(flow,DEVICE_STATE_ACTIVE,col.GetAddressOf()),L"List devices");
        UINT n=0;check(col->GetCount(&n),L"Device count");
        for(UINT i=0;i<n;++i){try{
            ComPtr<IMMDevice> d;check(col->Item(i,d.GetAddressOf()),L"Device");
            Device v{idOf(d.Get()),nameOf(d.Get()),L""};
            try{auto c=client(d.Get());v.format=formatText(*mixFormat(c.Get()));}catch(...){}
            out.push_back(std::move(v));
        }catch(...){}}
    }catch(...){}
    return out;
}
std::wstring defaultDevice(EDataFlow flow){try{auto e=enumerator();return idOf(device(e.Get(),L"",flow).Get());}catch(...){return L"";}}
std::wstring describeDevice(const std::wstring& id,EDataFlow flow){try{auto e=enumerator();auto d=device(e.Get(),id,flow);auto c=client(d.Get());return formatText(*mixFormat(c.Get()));}catch(...){return L"—";}}
Engine::Engine(HWND hwnd):ui_(hwnd){ stop_=CreateEventW(nullptr,TRUE,FALSE,nullptr);}
Engine::~Engine(){stop();if(stop_)CloseHandle(stop_);}
void Engine::publish(State s,const std::wstring& detail,bool recovered){
    {std::lock_guard<std::mutex> lock(mutex_);status_={s,detail,recovered};}
    PostMessageW(ui_,WM_ENGINE_STATUS,0,0);
}
Status Engine::status(){std::lock_guard<std::mutex> lock(mutex_);return status_;}
void Engine::start(const Config& cfg){
    stop();if(!stop_){publish(State::Error,L"Cannot create stop event");return;}
    ResetEvent(stop_);desktopGain=cfg.desktopGain;micGain=cfg.micGain;micMuted=cfg.micMuted;
    publish(State::Starting);
    try{worker_=std::thread(&Engine::worker,this,cfg);}catch(...){publish(State::Error,L"Cannot start audio thread");}
}
void Engine::stop(){
    if(stop_)SetEvent(stop_);if(worker_.joinable())worker_.join();
    peakDL=0;peakDR=0;peakML=0;peakMR=0;publish(State::Stopped);
}
void Engine::worker(Config cfg){
    ComScope com;
    if(FAILED(com.hr)){publish(State::Error,L"COM initialization failed");return;}
    bool recovering=false;
    while(WaitForSingleObject(stop_,0)!=WAIT_OBJECT_0){
        try{
            auto e=enumerator();Event changed;
            auto dd=device(e.Get(),cfg.desktop,eRender);
            auto od=device(e.Get(),cfg.output,eRender);
            if(idOf(dd.Get())==idOf(od.Get()))throw HrError{E_INVALIDARG,L"Desktop and output cannot be the same device"};
            ComPtr<IMMDevice> md;
            if(cfg.mic!=L"@none")md=device(e.Get(),cfg.mic,eCapture);
            WatchRegistration watch(e,changed.h,cfg.desktop.empty(),cfg.mic.empty(),idOf(dd.Get()),md?idOf(md.Get()):L"",idOf(od.Get()));
            if((cfg.desktop.empty()&&idOf(device(e.Get(),L"",eRender).Get())!=idOf(dd.Get()))||(cfg.mic.empty()&&md&&idOf(device(e.Get(),L"",eCapture).Get())!=idOf(md.Get())))continue;
            auto oc=client(od.Get());auto of=mixFormat(oc.Get());
            unsigned rate=cfg.rate?static_cast<unsigned>(cfg.rate):of->nSamplesPerSec;
            oc.Reset();
            auto desk=std::make_unique<Capture>(dd.Get(),true,rate,cfg.buffer,cfg.desktopDelay);
            std::unique_ptr<Capture> mic;
            if(cfg.mic!=L"@none"){
                mic=std::make_unique<Capture>(md.Get(),false,rate,cfg.buffer,cfg.micDelay);
            }
            Render render(od.Get(),rate,cfg.buffer);
            std::vector<float> scratch(static_cast<size_t>(render.frames)*2);
            // Added output delay is exact in processing-rate frames, zero by default.
            size_t delayFrames=static_cast<size_t>(rate)*cfg.outputDelay/1000,delayPos=0;
            std::vector<float> delayLine(delayFrames*2,0);
            Mmcss priority;
            desk->start();if(mic)mic->start();render.start();
            publish(State::Running,L"",recovering);recovering=false;
            HANDLE handles[5]={stop_,changed.h,desk->event.h,render.event.h,mic?mic->event.h:nullptr};
            for(;;){
                DWORD ev=WaitForMultipleObjects(mic?5:4,handles,FALSE,INFINITE);
                if(ev==WAIT_OBJECT_0)return;
                if(ev==WAIT_OBJECT_0+1){publish(State::Starting);break;}
                if(ev==WAIT_FAILED)throw HrError{HRESULT_FROM_WIN32(GetLastError()),L"Audio event wait"};
                const bool meters=meterEnabled.load(std::memory_order_relaxed);
                // Drain capture before rendering, even if both events were signaled.
                desk->drain(0,meters,peakDL,peakDR);
                if(mic)mic->drain(cfg.channel,meters,peakML,peakMR);
                if(ev!=WAIT_OBJECT_0+3)continue;
                UINT32 padding=0;check(render.c->GetCurrentPadding(&padding),L"Output padding");
                UINT32 n=padding<=render.frames?render.frames-padding:0;
                // Write only on the render clock event, not on every capture wake.
                if(!n)continue;
                std::fill_n(scratch.data(),static_cast<size_t>(n)*2,0.0f);
                desk->ring->mix(scratch.data(),n,desk->target,desktopGain.load(std::memory_order_relaxed)/100.f);
                if(mic)mic->ring->mix(scratch.data(),n,mic->target,micMuted.load(std::memory_order_relaxed)?0.f:micGain.load(std::memory_order_relaxed)/100.f);
                for(size_t i=0;i<static_cast<size_t>(n)*2;++i){
                    float x=clipSample(scratch[i]);
                    if(!delayLine.empty()){std::swap(x,delayLine[delayPos]);if(++delayPos==delayLine.size())delayPos=0;}
                    scratch[i]=x;
                }
                BYTE* dest=nullptr;check(render.a->GetBuffer(n,&dest),L"Write output buffer");
                std::memcpy(dest,scratch.data(),static_cast<size_t>(n)*2*sizeof(float));
                check(render.a->ReleaseBuffer(n,0),L"Release output");
            }
        }catch(const HrError& err){
            if(WaitForSingleObject(stop_,0)==WAIT_OBJECT_0)return;
            // Configuration failures should not loop indefinitely.
            if(!cfg.reconnect||err.hr==E_INVALIDARG||err.hr==AUDCLNT_E_UNSUPPORTED_FORMAT){publish(State::Error,errorText(err));return;}
            if(!recovering)publish(State::Retrying,errorText(err));
            recovering=true;
            if(WaitForSingleObject(stop_,2000)==WAIT_OBJECT_0)return;
        }catch(...){publish(State::Error,L"Unexpected audio engine failure");return;}
    }
}
