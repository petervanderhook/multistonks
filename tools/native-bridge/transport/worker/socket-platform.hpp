#pragma once
#include <array>
#include <cstddef>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/random.h>
#include <unistd.h>
#endif

namespace stonks::transport::net {
#ifdef _WIN32
using Handle=SOCKET;
using Length=int;
constexpr auto Invalid=INVALID_SOCKET;
constexpr int SendFlags=0, Both=SD_BOTH, Refused=WSAECONNREFUSED, InProgress=WSAEINPROGRESS;
inline bool WouldBlock(int e){return e==WSAEWOULDBLOCK;}
inline int Error(){return WSAGetLastError();}
inline void Close(Handle s){closesocket(s);}
inline bool SetNonblocking(Handle s){u_long yes=1;return ioctlsocket(s,FIONBIO,&yes)==0;}
inline int PollConnect(Handle s){
    WSAPOLLFD check{s,POLLOUT,0};
    return WSAPoll(&check,1,0);
}
template<std::size_t N> bool Random(std::array<unsigned char,N>& bytes) noexcept {
    return BCryptGenRandom(nullptr,bytes.data(),static_cast<ULONG>(N),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0;
}
#else
using Handle=int;
using Length=socklen_t;
// Never let a dropped connection send SIGPIPE to the game process.
constexpr int Invalid=-1, SendFlags=MSG_NOSIGNAL, Both=SHUT_RDWR, Refused=ECONNREFUSED, InProgress=EINPROGRESS;
inline bool WouldBlock(int e){return e==EAGAIN||e==EWOULDBLOCK||e==EINTR;}
inline int Error(){return errno;}
inline void Close(Handle s){close(s);}
inline bool SetNonblocking(Handle s){
    int flags=fcntl(s,F_GETFL);
    return flags>=0 && fcntl(s,F_SETFL,flags|O_NONBLOCK)==0 && fcntl(s,F_SETFD,FD_CLOEXEC)==0;
}
inline int PollConnect(Handle s){
    pollfd check{s,POLLOUT,0};
    int status=poll(&check,1,0);
    return status<0 && errno==EINTR ? 0 : status;
}
template<std::size_t N> bool Random(std::array<unsigned char,N>& bytes) noexcept {
    std::size_t used=0;
    while(used<N){
        auto n=getrandom(bytes.data()+used,N-used,0);
        if(n<0 && errno==EINTR)continue;
        if(n<=0)return false;
        used+=static_cast<std::size_t>(n);
    }
    return true;
}
#endif
}
