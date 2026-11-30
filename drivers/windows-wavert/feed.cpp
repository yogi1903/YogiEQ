#include <ntifs.h>
#include <portcls.h>
#include <ksmedia.h>
#include "feed.h"

namespace {
constexpr ULONG capacity = 1u << 20;
constexpr ULONG mask = capacity - 1;
EX_PUSH_LOCK registryLock{};
EqFeed* current = nullptr;
ULONG nextGeneration = 0;
// Keep the final bytes readable while PortCls closes a stream and negotiates the next.
constexpr ULONG tailSlots = 2;
EqFeed tails[tailSlots]{};
UCHAR tailSamples[tailSlots][capacity]{};
ULONG firstTail = 0, tailCount = 0;
ULONG droppedTails = 0;
class RegistryAccess {
public:
    RegistryAccess() {
        KeEnterCriticalRegion();
        ExAcquirePushLockExclusive(&registryLock);
    }
    ~RegistryAccess() {
        ExReleasePushLockExclusive(&registryLock);
        KeLeaveCriticalRegion();
    }
};
}

NTSTATUS EqFeed::start(const WAVEFORMATEXTENSIBLE* fmt) {
    RegistryAccess lock;
    if (current && current != this) return STATUS_DEVICE_BUSY;
    if (current == this) return STATUS_SUCCESS;
    if (!audio) audio = static_cast<UCHAR*>(ExAllocatePool2(POOL_FLAG_NON_PAGED, capacity, 'qEdL'));
    if (!audio) return STATUS_INSUFFICIENT_RESOURCES;
    const bool extended = fmt->Format.wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
        fmt->Format.cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
    format = {1, ++nextGeneration, fmt->Format.nSamplesPerSec, fmt->Format.wBitsPerSample,
        extended ? static_cast<ULONG>(fmt->Samples.wValidBitsPerSample) : static_cast<ULONG>(fmt->Format.wBitsPerSample),
        fmt->Format.nChannels, fmt->Format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
        (extended && IsEqualGUID(fmt->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)), 0, 0, 0, 0};
    InterlockedExchange64(&written, 0);
    InterlockedExchange64(&consumed, 0);
    InterlockedExchange(&lost, 0);
    InterlockedExchange(&ppm, 0);
    frameCarry = 0;
    session = RtlGetActiveConsoleId();
    current = this;
    return STATUS_SUCCESS;
}

void EqFeed::stop() {
    RegistryAccess lock;
    if (current != this) return;
    current = nullptr;
    const ULONG bytes = static_cast<ULONG>(written-consumed);
    if (!bytes || protectedContent || !audio) return;
    if (tailCount == tailSlots) {
        firstTail = (firstTail+1) % tailSlots;
        --tailCount;
        ++droppedTails;
    }
    const ULONG index = (firstTail+tailCount) % tailSlots;
    EqFeed& tail = tails[index];
    tail.format = format;
    tail.format.draining = 1;
    tail.session = session;
    tail.audio = tailSamples[index];
    tail.written = bytes;
    tail.consumed = 0;
    tail.lost = lost;
    const ULONG pos = static_cast<ULONG>(consumed) & mask;
    const ULONG first = min(bytes,capacity-pos);
    RtlCopyMemory(tail.audio,audio+pos,first);
    RtlCopyMemory(tail.audio+first,audio,bytes-first);
    ++tailCount;
}

void EqFeed::dispose() {
    stop();
    if (audio) ExFreePoolWithTag(audio, 'qEdL');
    audio = nullptr;
}

void EqFeed::write(const UCHAR* data, ULONG bytes) {
    if (!audio || !bytes || InterlockedCompareExchange(&protectedContent, 0, 0)) return;
    const ULONG64 w = static_cast<ULONG64>(written);
    const ULONG64 r = static_cast<ULONG64>(InterlockedCompareExchange64(&consumed, 0, 0));
    if (bytes > capacity || w-r > capacity-bytes) {
        InterlockedIncrement(&lost);
        return;
    }
    const ULONG off = static_cast<ULONG>(w & mask);
    const ULONG first = min(bytes, capacity-off);
    RtlCopyMemory(audio+off, data, first);
    RtlCopyMemory(audio, data+first, bytes-first);
    InterlockedExchange64(&written, static_cast<LONG64>(w+bytes));
}

ULONG EqFeed::advance(ULONGLONG elapsed, ULONG dmaBytes, ULONG align) {
    if (!align || !format.rate) return 0;
    // Large host time jumps represent a suspension, never replay old DMA pages.
    if (elapsed > 10000000) { elapsed = 10000000; InterlockedIncrement(&lost); }
    const LONG correction = InterlockedCompareExchange(&ppm, 0, 0);
    const ULONGLONG adjusted = elapsed * static_cast<ULONG>(1000000 + correction) / 1000000;
    const ULONGLONG amount = adjusted * format.rate + frameCarry;
    frameCarry = amount % 10000000;
    const ULONGLONG bytes = amount / 10000000 * align;
    if (bytes > dmaBytes) { InterlockedIncrement(&lost); return dmaBytes; }
    return static_cast<ULONG>(bytes);
}

NTSTATUS EqHandleProperty(PPCPROPERTY_REQUEST request) {
    PAGED_CODE();
    if (!request || !request->Irp || KeGetCurrentIrql() != PASSIVE_LEVEL) return STATUS_INVALID_DEVICE_REQUEST;
    ULONG session;
    if (!NT_SUCCESS(IoGetRequestorSessionId(request->Irp, &session)) || session != RtlGetActiveConsoleId())
        return STATUS_ACCESS_DENIED;
    RegistryAccess lock;
    while (tailCount && (tails[firstTail].consumed == tails[firstTail].written ||
                         tails[firstTail].session != session)) {
        firstTail = (firstTail+1) % tailSlots;
        --tailCount;
    }
    EqFeed* f = tailCount ? &tails[firstTail] : current;
    if (f && f->session != session) return STATUS_ACCESS_DENIED;
    const ULONG id = request->PropertyItem->Id;
    if (id == EqGetStatus && (request->Verb & KSPROPERTY_TYPE_GET)) {
        if (request->ValueSize < sizeof(EqFormatState)) {
            request->ValueSize = sizeof(EqFormatState); return STATUS_BUFFER_OVERFLOW;
        }
        EqFormatState s{};
        s.version = 1;
        if (f) {
            s = f->format;
            s.queuedBytes = static_cast<ULONG>(InterlockedCompareExchange64(&f->written,0,0) - f->consumed);
            s.lostChunks = static_cast<ULONG>(InterlockedCompareExchange(&f->lost,0,0)) + droppedTails;
            s.protectedContent = static_cast<ULONG>(InterlockedCompareExchange(&f->protectedContent,0,0));
        }
        RtlCopyMemory(request->Value, &s, sizeof(s)); request->ValueSize = sizeof(s);
        return STATUS_SUCCESS;
    }
    if (!f || !request->Instance || request->InstanceSize < sizeof(ULONG)) return STATUS_DEVICE_NOT_READY;
    ULONG generation;
    RtlCopyMemory(&generation, request->Instance, sizeof(generation));
    if (generation != f->format.generation) return STATUS_DEVICE_NOT_READY;
    if (InterlockedCompareExchange(&f->protectedContent,0,0)) return STATUS_ACCESS_DENIED;
    if (id == EqSetPace && (request->Verb & KSPROPERTY_TYPE_SET) && request->ValueSize == sizeof(EqPace)) {
        EqPace pace;
        RtlCopyMemory(&pace, request->Value, sizeof(pace));
        if (pace.ppm < -5000 || pace.ppm > 5000) return STATUS_INVALID_PARAMETER;
        InterlockedExchange(&f->ppm, pace.ppm); return STATUS_SUCCESS;
    }
    if (id != EqGetAudio || !(request->Verb & KSPROPERTY_TYPE_GET)) return STATUS_INVALID_DEVICE_REQUEST;
    const ULONG align = f->format.channels * (f->format.bits / 8);
    if (!align || !request->Value || request->ValueSize > capacity) return STATUS_INVALID_PARAMETER;
    const ULONG64 r = static_cast<ULONG64>(f->consumed);
    const ULONG available = static_cast<ULONG>(InterlockedCompareExchange64(&f->written,0,0)-r);
    if (available < request->ValueSize || request->ValueSize % align != 0) return STATUS_DEVICE_NOT_READY;
    const ULONG off = static_cast<ULONG>(r & mask);
    const ULONG first = min(request->ValueSize, capacity-off);
    auto out = static_cast<UCHAR*>(request->Value);
    RtlCopyMemory(out, f->audio+off, first);
    RtlCopyMemory(out+first, f->audio, request->ValueSize-first);
    InterlockedExchange64(&f->consumed, static_cast<LONG64>(r+request->ValueSize));
    return STATUS_SUCCESS;
}
