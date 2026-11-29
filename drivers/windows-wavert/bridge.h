#pragma once
#include <stdint.h>

// Private filter-level KS properties. The KS class driver validates/maps user buffers.
static const GUID EqPropertySet = {0x6984cbed,0x6594,0x4468,{0x96,0x58,0xe7,0x01,0xc5,0x5d,0xd7,0x19}};
enum EqProperty : uint32_t { EqGetStatus = 1, EqGetAudio = 2, EqSetPace = 3 };
struct EqFormatState {
    uint32_t version, generation, rate, bits, validBits, channels, floatingPoint;
    uint32_t queuedBytes, lostChunks, protectedContent, draining;
};
struct EqRequest { KSPROPERTY property; uint32_t generation; };
struct EqPace { int32_t ppm; };
