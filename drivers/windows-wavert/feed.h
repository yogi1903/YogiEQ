#pragma once
#include "bridge.h"

// One SPSC per instantiated render stream. PortCls serializes the DMA writer.
struct EqFeed {
    UCHAR* audio = nullptr;
    volatile LONG64 written = 0, consumed = 0;
    volatile LONG lost = 0, protectedContent = 0, ppm = 0;
    ULONGLONG frameCarry = 0;
    EqFormatState format{};
    ULONG session = 0;

    NTSTATUS start(const WAVEFORMATEXTENSIBLE* fmt);
    void stop();
    void dispose();
    void write(const UCHAR* data, ULONG size);
    ULONG advance(ULONGLONG elapsedHns, ULONG dmaBytes, ULONG blockAlign);
};
NTSTATUS EqHandleProperty(PPCPROPERTY_REQUEST request);
