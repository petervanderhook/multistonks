#include "telephone.hpp"
#include "../src/telephone-codec.hpp"
#include <atomic>
#include <thread>
#include <unistd.h>
#include <SDL2/SDL.h>
#include <X11/Xlib.h>
#include <X11/extensions/XRes.h>

namespace stonks::linuxclient {
namespace {
using namespace voice;
using namespace std::chrono_literals;
using Millis=std::int64_t;
Millis Now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

// The runner does not set _NET_WM_PID. Ask the X server which process
// owns the focused window. A title match or mouse position alone is unsafe.
class PushToTalk {
    Display* display=nullptr;
    Window window=None;
    Window Focus() const {
        Window focus=None;
        int revert;
        XGetInputFocus(display,&focus,&revert);
        return focus;
    }
public:
    ~PushToTalk() { if (display) XCloseDisplay(display); }
    bool Press() {
        if (!display) display=XOpenDisplay(nullptr);
        if (!display) return false;
        int major=0,minor=0;
        if (!XResQueryVersion(display,&major,&minor) || major<1 || (major==1 && minor<2)) return false;
        window=Focus();
        if (window==None || window==PointerRoot) return false;
        XResClientIdSpec spec{window,XRES_CLIENT_ID_PID_MASK};
        XResClientIdValue* ids=nullptr;
        long count=0;
        XResQueryClientIds(display,1,&spec,&count,&ids);
        const bool owned=ids && count==1 && XResGetClientPid(ids)==getpid();
        if (ids) XResClientIdsDestroy(count,ids);
        return owned;
    }
    bool Held() const {
        Window root,child;
        int x,y,u,v;
        unsigned mask=0;
        return display && window==Focus() &&
            XQueryPointer(display,DefaultRootWindow(display),&root,&child,&x,&y,&u,&v,&mask) &&
            (mask&Button1Mask);
    }
};

struct Audio {
    bool ready=SDL_InitSubSystem(SDL_INIT_AUDIO)==0;
    ~Audio() { if (ready) SDL_QuitSubSystem(SDL_INIT_AUDIO); }
};
struct Device {
    SDL_AudioDeviceID id=0;
    ~Device() { Close(); }
    void Close() {
        if (id) SDL_CloseAudioDevice(id);
        id=0;
    }
    bool Open(bool input) {
        if (!id) {
            SDL_AudioSpec spec{};
            spec.freq=8000;
            spec.format=AUDIO_S16SYS;
            spec.channels=1;
            spec.samples=128;
            id=SDL_OpenAudioDevice(nullptr,input,&spec,nullptr,0);
            if (id) SDL_PauseAudioDevice(id,0);
        }
        return id && SDL_GetAudioDeviceStatus(id)==SDL_AUDIO_PLAYING;
    }
};

// Only the game thread changes calls. Device startup, focus checks and
// queues live on a separate thread so game frames never wait for audio.
class Phone {
    std::thread thread;
    std::shared_ptr<Channel> pipe;
    Id call=0;
    Millis started=0;
    std::atomic<Millis> until{0},pressed{0};
    std::atomic<int> status{0};
    std::atomic<bool> finished{true};

    void Run() {
        Audio audio;
        if (!audio.ready) { status=3; return; }
        Device microphone,speaker;
        PushToTalk button;
        TelephoneCodec codec;
        bool inputFault=false,outputFault=false;
        auto live=[&]{return Now()<until.load() && pipe->Live(call);};
        while (live()) {
            if (!outputFault && (!speaker.id || SDL_GetQueuedAudioSize(speaker.id)<sizeof(Pcm)*2)) {
                if (auto frame=pipe->Play(call)) {
                    auto samples=TelephoneCodec::Expand(*frame);
                    outputFault=!speaker.Open(false) || SDL_QueueAudio(speaker.id,samples.data(),sizeof(samples))!=0;
                    if (outputFault) speaker.Close();
                }
            }
            // A grant or a held mouse never initiates recording. A fresh
            // local press expires if processing stalls during device startup.
            if (const auto at=pressed.exchange(0); at && Now()-at<200 && live()) {
                microphone.Close();
                codec=TelephoneCodec{};
                inputFault=!button.Press();
                if (!inputFault && Now()-at<200 && button.Held() && live())
                    inputFault=!microphone.Open(true);
                if (inputFault) microphone.Close();
            }
            if (microphone.id) {
                if (!button.Held() || !live()) {
                    microphone.Close();
                } else if (SDL_GetAudioDeviceStatus(microphone.id)!=SDL_AUDIO_PLAYING) {
                    microphone.Close();
                    inputFault=true;
                } else {
                    const auto bytes=SDL_GetQueuedAudioSize(microphone.id);
                    if (bytes>sizeof(Pcm)*4) SDL_ClearQueuedAudio(microphone.id);
                    else if (bytes>=sizeof(Pcm)) {
                        Pcm samples{};
                        if (SDL_DequeueAudio(microphone.id,samples.data(),sizeof(samples))==sizeof(samples)
                            && button.Held() && live()) pipe->Record(call,codec.Compress(samples));
                    }
                }
            }
            status=(inputFault?1:0)|(outputFault?2:0)|(microphone.id?4:0);
            std::this_thread::sleep_for(4ms);
        }
    }
public:
    ~Phone() { Mute(); if (thread.joinable()) thread.join(); }
    void Mute() noexcept { until=0; pressed=0; }
    int Update(std::shared_ptr<Channel> channel,Id id,bool press) {
        if (!channel || !channel->Live(id)) { Mute(); return 0; }
        const auto now=Now();
        if (finished) {
            if (thread.joinable()) thread.join();
            // An unavailable audio backend must not start a new thread on
            // every frame. Drop any press during backoff, never replay it.
            if (pipe==channel && call==id && status==3 && now-started<5000) return 3;
            started=now;
            call=id;
            pipe=std::move(channel);
            status=0;
            pressed=press?now:0;
            until=now+500;
            finished=false;
            try {
                thread=std::thread([this]{
                    try { Run(); } catch (...) { status=3; }
                    finished=true;
                });
            } catch (...) { finished=true; return 3; }
        } else if (channel!=pipe || id!=call || now>=until.load()) {
            Mute();
            return 0;
        } else {
            until=now+500;
            if (press) pressed=now;
        }
        return status.load();
    }
};
Phone& CurrentPhone() { static Phone phone; return phone; }
}
int UpdatePhone(std::shared_ptr<voice::Channel> channel,voice::Id id,bool press) {
    return CurrentPhone().Update(std::move(channel),id,press);
}
void MutePhone() noexcept { CurrentPhone().Mute(); }
}
