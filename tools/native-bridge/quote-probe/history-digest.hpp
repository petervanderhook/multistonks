#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace stonks::quoteprobe::detail {
// Native history grows for the lifetime of the world. Hash EVERY serialized
// row in order without retaining the full history in each quote snapshot.
// These are trusted local DS values, never a wire decoding allowance.
class HistoryDigest {
public:
    static constexpr std::size_t MaxEntries=65536;
    static constexpr std::size_t MaxEntryBytes=8*1024*1024;
    static constexpr std::size_t MaxBytes=32*1024*1024;
    explicit HistoryDigest(std::size_t expected):expected_(expected) {
        if(expected>MaxEntries)return;
        if(BCryptOpenAlgorithmProvider(&algorithm_,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0
            ||BCryptCreateHash(algorithm_,&hash_,nullptr,0,nullptr,0,0)<0)return;
        valid_=true;
        constexpr char domain[]="STONKS-QUOTE-HISTORY-v1";
        Feed({reinterpret_cast<const unsigned char*>(domain),sizeof(domain)-1});
        Number(expected);
    }
    ~HistoryDigest(){if(hash_)BCryptDestroyHash(hash_);if(algorithm_)BCryptCloseAlgorithmProvider(algorithm_,0);}
    HistoryDigest(const HistoryDigest&)=delete;
    HistoryDigest& operator=(const HistoryDigest&)=delete;
    bool Add(std::span<const unsigned char> row) {
        if(!valid_||finished_||rows_>=expected_||row.size()>MaxEntryBytes||row.size()>MaxBytes-total_){valid_=false;return false;}
        Number(row.size());Feed(row);
        if(!valid_)return false;
        ++rows_;total_+=row.size();return true;
    }
    std::optional<std::array<unsigned char,32>> Finish() {
        if(!valid_||finished_||rows_!=expected_){valid_=false;return {};}
        finished_=true;std::array<unsigned char,32> digest{};
        if(BCryptFinishHash(hash_,digest.data(),static_cast<ULONG>(digest.size()),0)<0){valid_=false;return {};}
        return digest;
    }
private:
    BCRYPT_ALG_HANDLE algorithm_=nullptr;BCRYPT_HASH_HANDLE hash_=nullptr;
    std::size_t expected_=0,rows_=0,total_=0;bool valid_=false,finished_=false;
    void Feed(std::span<const unsigned char> bytes){if(valid_&&!bytes.empty()&&BCryptHashData(hash_,const_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),0)<0)valid_=false;}
    void Number(std::uint64_t value){std::array<unsigned char,8> bytes{};for(unsigned i=0;i<8;++i)bytes[i]=static_cast<unsigned char>(value>>(8*i));Feed(bytes);}
};
}
