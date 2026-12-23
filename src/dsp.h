#pragma once
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

// Single-threaded, fixed-capacity stereo ring. No allocations in the audio loop.
class StereoRing {
    std::vector<float> data_;
    size_t cap_, read_=0, write_=0, count_=0;
    double phase_=0, correction_=0;
    bool primed_=false;
public:
    explicit StereoRing(size_t frames):data_(frames*2),cap_(frames){}
    size_t size() const { return count_; }
    void clear(){read_=write_=count_=0;phase_=correction_=0;primed_=false;}
    void push(float l,float r){
        if(count_==cap_) { read_=(read_+1)%cap_; --count_; phase_=0; }
        data_[write_*2]=l; data_[write_*2+1]=r;
        write_=(write_+1)%cap_; ++count_;
    }
    // Output-clock paced; gently compensate unrelated audio device clocks.
    // WASAPI performs the large sample-rate conversion; this interpolation
    // is only for the small clock mismatch around the common mixer rate.
    void mix(float* out,size_t frames,size_t target,float gain){
        if(!primed_){
            if(count_<target+2) return;
            primed_=true; phase_=0;correction_=0;
        }
        // After a genuine discontinuity/long idle, avoid playing stale audio.
        if(count_>target+frames*8){
            size_t drop=count_-(target+frames);
            read_=(read_+drop)%cap_;count_-=drop;phase_=0;
        }
        const double error=static_cast<double>(count_)-static_cast<double>(target);
        const double wanted=std::clamp(error*0.000003,-0.004,0.004);
        correction_=correction_*0.98+wanted*0.02;
        const double step=1.0+correction_;
        for(size_t i=0;i<frames;++i){
            if(count_<2){clear();break;}
            size_t next=(read_+1)%cap_;
            float f=static_cast<float>(phase_);
            out[2*i]+=(data_[2*read_]+(data_[2*next]-data_[2*read_])*f)*gain;
            out[2*i+1]+=(data_[2*read_+1]+(data_[2*next+1]-data_[2*read_+1])*f)*gain;
            phase_+=step;
            size_t advance=static_cast<size_t>(phase_);
            advance=std::min(advance,count_);
            phase_-=static_cast<double>(advance);
            read_=(read_+advance)%cap_; count_-=advance;
        }
    }
};
inline float cleanSample(float x){return std::isfinite(x)?x:0.0f;}
inline float clipSample(float x){return std::clamp(cleanSample(x),-1.0f,1.0f);}
inline void mapStereo(float& l,float& r,int mode){
    if(mode==1) r=l;
    else if(mode==2) l=r;
}
