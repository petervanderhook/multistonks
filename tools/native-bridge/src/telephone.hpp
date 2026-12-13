#pragma once
#include "telephone-codec.hpp"
#include <windows.h>
#include <mmsystem.h>
#include <atomic>
#include <memory>
#include <thread>
#pragma comment(lib,"winmm.lib")

namespace stonks::voice {
inline WAVEFORMATEX TelephoneFormat(){
    return {WAVE_FORMAT_PCM,1,8000,16000,2,16,0};
}

// No callbacks into the mod or engine. Buffers stay pinned until reset and
// unprepare on the audio thread. Input and output have independent lifetimes.
template<bool Capture> class Device {
    HWAVEOUT output{};
    HWAVEIN input{};
    std::array<Pcm,4> buffers{};
    std::array<WAVEHDR,4> headers{};
    unsigned next=0;
public:
    Device()=default;
    Device(const Device&)=delete;
    ~Device(){Close();}
    void Close(){
        if(input)waveInReset(input);
        if(output)waveOutReset(output);
        for(auto& h:headers)if(h.dwFlags&WHDR_PREPARED){
            if(input)waveInUnprepareHeader(input,&h,sizeof h);
            if(output)waveOutUnprepareHeader(output,&h,sizeof h);
        }
        if(input)waveInClose(input);
        if(output)waveOutClose(output);
        input=nullptr;output=nullptr;headers={};buffers={};next=0;
    }
    bool Open(){
        if(input||output)return true;
        auto format=TelephoneFormat();
        const auto err=Capture?waveInOpen(&input,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)
                              :waveOutOpen(&output,WAVE_MAPPER,&format,0,0,CALLBACK_NULL);
        if(err!=MMSYSERR_NOERROR)return false;
        for(unsigned i=0;i<headers.size();++i){
            auto& h=headers[i];
            h.lpData=reinterpret_cast<char*>(buffers[i].data());
            h.dwBufferLength=sizeof(Pcm);
            if(Capture?(waveInPrepareHeader(input,&h,sizeof h)||waveInAddBuffer(input,&h,sizeof h))
                       :waveOutPrepareHeader(output,&h,sizeof h)){Close();return false;}
        }
        if(Capture&&waveInStart(input)){Close();return false;}
        return true;
    }
    bool Read(TelephoneCodec& codec,Channel& channel,Id id){
        static_assert(Capture);
        auto& h=headers[next];
        if(!(h.dwFlags&WHDR_DONE))return true;
        if(h.dwBytesRecorded==sizeof(Pcm))channel.Record(id,codec.Compress(buffers[next]));
        h.dwBytesRecorded=0;
        next=(next+1)%4;
        return waveInAddBuffer(input,&h,sizeof h)==MMSYSERR_NOERROR;
    }
    bool Play(Channel& channel,Id id){
        static_assert(!Capture);
        auto& h=headers[next];
        if(h.dwFlags&WHDR_INQUEUE)return true;
        auto frame=channel.Play(id);
        if(!frame)return true;
        if(!Open())return false;
        buffers[next]=TelephoneCodec::Expand(*frame);
        next=(next+1)%4;
        return waveOutWrite(output,&h,sizeof h)==MMSYSERR_NOERROR;
    }
};

class Telephone {
    std::thread audio;
    std::atomic<Id> desired{0},listenUntil{0};
    std::atomic<bool> armed{false},liveMic{false};
    std::atomic<bool> finished{true},micError{false},speakerError{false};
    std::shared_ptr<Channel> pipe;
    static bool Held(){
        DWORD pid=0;
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        return pid==GetCurrentProcessId()&&(GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON)?VK_RBUTTON:VK_LBUTTON)&0x8000);
    }
    void Run(std::shared_ptr<Channel> channel,Id id){
        Device<true> mic;
        Device<false> speaker;
        TelephoneCodec codec;
        bool recording=false;
        while(desired.load()==id&&channel->Live(id)&&GetTickCount64()<listenUntil.load()){
            if(!speakerError&&!speaker.Play(*channel,id)){speaker.Close();speakerError=true;}
            // GameMaker consumes the press. Releasing the physical button,
            // losing focus or a stalled input loop disarms it until a new click.
            if(armed&&!Held())armed=false;
            const bool talk=armed.load();
            if(!talk){
                liveMic=false;
                if(recording){mic.Close();recording=false;codec=TelephoneCodec{};}
                micError=false;
            }else if(!micError){
                recording=mic.Open();
                liveMic=recording;
                if(!recording||!mic.Read(codec,*channel,id)){
                    mic.Close();liveMic=false;recording=false;micError=true;
                }
            }
            Sleep(4);
        }
    }
public:
    ~Telephone(){desired=0;if(audio.joinable())audio.join();}
    void Mute(){armed=false;desired=0;}
    // Only a local press on Hold mic arms capture. A grant from
    // the host alone can never open the recording device.
    int Update(std::shared_ptr<Channel> channel,Id id,bool talk){
        if(!channel||!id||!channel->Live(id)){Mute();return 0;}
        if(!finished&&(pipe!=channel||desired!=id)){Mute();return 0;}
        const auto now=GetTickCount64();
        listenUntil=now+500;
        if(talk&&Held())armed=true;
        if(finished){
            if(audio.joinable())audio.join();
            pipe=channel;micError=false;speakerError=false;desired=id;finished=false;
            try{
                audio=std::thread([this,channel,id]{
                    try{Run(channel,id);}catch(...){micError=true;speakerError=true;}
                    armed=false;liveMic=false;finished=true;
                });
            }catch(...){finished=true;Mute();return 3;}
        }
        return (micError?1:0)|(speakerError?2:0)|(liveMic?4:0);
    }
};
}
