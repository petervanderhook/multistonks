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

// Stateful Butterworth high and low passes at 300/3400 Hz followed by
// gentle saturation, then telephone companding. One instance per talk burst.
struct TelephoneCodec {
    struct Filter {
        double b0,b1,b2,a1,a2,x1=0,x2=0,y1=0,y2=0;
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
    } high{300,true},low{3400,false};
    Frame Compress(const Pcm& pcm){
        Frame result;
        for(size_t i=0;i<result.size();++i){
            double sample=low.Step(high.Step(pcm[i]));
            result[i]=Encode(static_cast<int>(22000*std::tanh(sample/18500)));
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
