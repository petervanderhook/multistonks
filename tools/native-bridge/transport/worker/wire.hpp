#pragma once
#include "session-worker.hpp"
#include <algorithm>
#include <span>
#include <stdexcept>

namespace stonks::transport::wire {
constexpr std::size_t HeaderBytes = 20;
inline bool ValidAdapter(Adapter a) { return a == Adapter::Steam || a == Adapter::Gog; }
inline bool ValidUtf8(std::string_view text) {
    const auto* p = reinterpret_cast<const unsigned char*>(text.data());
    std::size_t i = 0;
    while (i < text.size()) {
        auto c = p[i++];
        if (c < 0x80) { if (!c) return false; continue; }
        unsigned extra; std::uint32_t value, minimum;
        if (c >= 0xC2 && c <= 0xDF) { extra=1; value=c&31; minimum=0x80; }
        else if (c >= 0xE0 && c <= 0xEF) { extra=2; value=c&15; minimum=0x800; }
        else if (c >= 0xF0 && c <= 0xF4) { extra=3; value=c&7; minimum=0x10000; }
        else return false;
        if (extra > text.size()-i) return false;
        while (extra--) { c=p[i++]; if ((c&0xC0)!=0x80) return false; value=(value<<6)|(c&63); }
        if(value<minimum || value>0x10FFFF || (value>=0xD800 && value<=0xDFFF)) return false;
    }
    return true;
}
inline std::uint32_t Read32(const unsigned char* p) {
    return std::uint32_t(p[0])<<24 | std::uint32_t(p[1])<<16 | std::uint32_t(p[2])<<8 | p[3];
}
inline void Put32(unsigned char* p, std::uint32_t n) {
    for(int i=3;i>=0;--i){p[i]=static_cast<unsigned char>(n);n>>=8;}
}
struct Header { MessageType type; Role role; Adapter adapter; std::uint64_t revision; };
inline std::vector<unsigned char> Encode(Header h, std::string_view body={},
    std::uint16_t protocol=ProtocolVersion, std::uint16_t schema=WorldSchemaVersion) {
    if(body.size()>MaxWorldBytes) throw std::length_error("Frame bound");
    std::vector<unsigned char> b(4+HeaderBytes+body.size());
    Put32(b.data(),static_cast<std::uint32_t>(b.size()-4));
    auto* p=b.data()+4; p[0]='S';p[1]='T';p[2]='N';p[3]='K';
    p[4]=protocol>>8;p[5]=protocol&255;p[6]=schema>>8;p[7]=schema&255;
    p[8]=static_cast<unsigned char>(h.type);p[9]=static_cast<unsigned char>(h.role);
    p[10]=static_cast<unsigned char>(h.adapter);p[11]=0;
    for(int i=19;i>=12;--i){p[i]=static_cast<unsigned char>(h.revision);h.revision>>=8;}
    std::copy(body.begin(),body.end(),b.begin()+4+HeaderBytes);return b;
}
inline Reason Decode(std::span<const unsigned char> b, Header& h) {
    if(b.size()<HeaderBytes || b[0]!='S'||b[1]!='T'||b[2]!='N'||b[3]!='K'||b[11]) return Reason::MalformedFrame;
    if((unsigned(b[4])<<8|b[5])!=ProtocolVersion || (unsigned(b[6])<<8|b[7])!=WorldSchemaVersion) return Reason::ProtocolMismatch;
    h.type=static_cast<MessageType>(b[8]);h.role=static_cast<Role>(b[9]);h.adapter=static_cast<Adapter>(b[10]);h.revision=0;
    if(!ValidAdapter(h.adapter))return Reason::ProtocolMismatch;
    for(int i=12;i<20;++i)h.revision=(h.revision<<8)|b[i];
    return Reason::None;
}
}
