#pragma once
#include "ring.hpp"
#include <CoreAudio/CoreAudioTypes.h>
#include <optional>
namespace yogi::bridge {
constexpr unsigned rates[]={44100,48000,88200,96000,176400,192000,352800,384000,705600,768000};
constexpr Encoding encodings[]={Encoding::float32,Encoding::int16,Encoding::int24,Encoding::int24in32,Encoding::int32};
inline AudioStreamBasicDescription asbd(uint64_t fmt){
    auto enc=Encoding(uint32_t(fmt)&0xff); const bool padded=enc==Encoding::int24in32;
    unsigned bytes=width(fmt);
    return {double(rateOf(fmt)),kAudioFormatLinearPCM,
        (enc==Encoding::float32?kAudioFormatFlagIsFloat:kAudioFormatFlagIsSignedInteger)|
        (padded?kAudioFormatFlagIsAlignedHigh:kAudioFormatFlagIsPacked)|((fmt&0x8000)?kAudioFormatFlagIsNonMixable:0u),
        bytes*2,1,bytes*2,2,padded?24:bytes*8,0};
}
inline std::optional<uint64_t> fromAsbd(AudioStreamBasicDescription a){
    if(a.mFormatID!=kAudioFormatLinearPCM||a.mChannelsPerFrame!=2||a.mFramesPerPacket!=1||
       (a.mFormatFlags&(kAudioFormatFlagIsBigEndian|kAudioFormatFlagIsNonInterleaved)))return {};
    for(auto enc:encodings){
        auto f=encode(unsigned(a.mSampleRate),enc);auto b=asbd(f);
        constexpr unsigned match=kAudioFormatFlagIsSignedInteger|kAudioFormatFlagIsFloat|kAudioFormatFlagIsAlignedHigh;
        if(a.mSampleRate==b.mSampleRate && a.mBitsPerChannel==b.mBitsPerChannel &&
           a.mBytesPerFrame==b.mBytesPerFrame && (a.mFormatFlags&match)==(b.mFormatFlags&match)) return f | ((a.mFormatFlags&kAudioFormatFlagIsNonMixable)?0x8000u:0u);
    }
    return {};
}
}

