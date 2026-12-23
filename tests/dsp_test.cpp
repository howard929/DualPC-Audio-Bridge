#include "../src/dsp.h"
#include <cassert>
#include <iostream>
#include <cmath>
int main(){
    assert(clipSample(2)==1.f&&clipSample(-2)==-1.f);
    assert(clipSample(NAN)==0.f);
    float l=.25f,r=.75f;mapStereo(l,r,1);assert(l==r&&l==.25f);
    l=.25f;r=.75f;mapStereo(l,r,2);assert(l==r&&l==.75f);
    StereoRing ring(48000);
    float b[960]{};
    ring.mix(b,480,960,1.f);assert(b[0]==0);
    for(int i=0;i<1500;i++)ring.push(.25f,-.25f);
    ring.mix(b,480,960,2.f);assert(std::abs(b[0]-.5f)<.001f&&std::abs(b[1]+.5f)<.001f);
    ring.clear();std::fill_n(b,960,0.f);
    ring.mix(b,480,960,1.f);assert(b[0]==0);
    // Simulate a slow, independent capture clock for 30 minutes of output.
    for(double captureFrames : {480.048,479.952}){
    StereoRing drift(48000*3);
    for(int i=0;i<960;i++)drift.push(.1f,.2f);
    double acc=0;
    for(int n=0;n<180000;n++){
        acc+=captureFrames;size_t frames=static_cast<size_t>(acc);acc-=frames;
        for(size_t i=0;i<frames;i++)drift.push(.1f,.2f);
        std::fill_n(b,960,0.f);drift.mix(b,480,960,1.f);
        assert(std::abs(b[0]-.1f)<.001f);assert(std::abs(b[958]-.1f)<.001f);
        assert(drift.size()<3500);
    }
    }
    StereoRing tiny(8);for(int i=0;i<16;i++)tiny.push(float(i),float(i));assert(tiny.size()==8);
    std::cout<<"DSP tests passed (including simulated 30-minute 100 ppm clock difference).\n";
}
