#pragma once
#include "../transport/worker/voice-channel.hpp"
#include <algorithm>
#include <cmath>

namespace stonks::voice {
using Pcm=std::array<std::int16_t,Frame{}.size()>;
inline unsigned char Encode(int sample){
    unsigned n=static_cast<unsigned>((std::min)(32635,std::abs(sample)))+132;
    unsigned exponent=0;
    while(exponent<7&&n>=(256u<<exponent))++exponent;
    const unsigned mantissa=(n>>(exponent+3))&15;
    return static_cast<unsigned char>((sample<0?0x7f:0xff)^(exponent<<4)^mantissa);
}
inline int Decode(unsigned char byte){
    const unsigned n=byte^255;
    const int value=((132+8*(n&15))<<((n>>4)&7))-132;
    return n&128?-value:value;
}

// Narrow handset band, resonant earpiece and soft overload before mu-law.
// Applied once on transmit. Filter state spans frames within a talk burst.
struct TelephoneCodec {
    struct Filter {
        double b0,b1,b2,a1,a2,x1=0,x2=0,y1=0,y2=0;
        Filter()=default;
        Filter(double hz,bool high){
            const double k=std::tan(3.141592653589793*hz/8000.0);
            const double norm=1/(1+std::sqrt(2.0)*k+k*k);
            b0=b2=(high?1:k*k)*norm;
            b1=(high?-2:2)*b0;
            a1=2*(k*k-1)*norm;
            a2=(1-std::sqrt(2.0)*k+k*k)*norm;
        }
        double Step(double x){
            const double y=b0*x+b1*x1+b2*x2-a1*y1-a2*y2;
            x2=x1;x1=x;y2=y1;y1=y;return y;
        }
            static Filter Presence(){
            // Unity-peak band pass at 1.6 kHz, Q = 1.2 for an 8 kHz stream.
            const double w=2*3.141592653589793*1600/8000;
            const double alpha=std::sin(w)/(2*1.2);
            Filter f{};
            f.b0=alpha/(1+alpha);
            f.b1=0;
            f.b2=-f.b0;
            f.a1=-2*std::cos(w)/(1+alpha);
            f.a2=(1-alpha)/(1+alpha);
            return f;
        }
    } high{460,true},low{2600,false},presence=Filter::Presence();
    Frame Compress(const Pcm& pcm){
        Frame result;
        for(size_t i=0;i<result.size();++i){
            const double band=high.Step(pcm[i]);
            const double driven=band+0.8*presence.Step(band);
            const double sample=low.Step(16500*std::tanh(driven/12500));
            result[i]=Encode(static_cast<int>(sample));
        }
        return result;
    }
    static Pcm Expand(const Frame& frame){
        Pcm result;
        for(size_t i=0;i<frame.size();++i)
            result[i]=static_cast<std::int16_t>(Decode(frame[i])/2);
        return result;
    }
};
}
