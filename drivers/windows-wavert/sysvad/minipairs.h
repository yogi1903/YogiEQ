/*++

Copyright (c) Microsoft Corporation All Rights Reserved

Module Name:

    minipairs.h

Abstract:

    Local audio endpoint filter definitions. 

--*/

#ifndef _SYSVAD_MINIPAIRS_H_
#define _SYSVAD_MINIPAIRS_H_

#include "hdmitopo.h"
#include "hdmitoptable.h"
#include "hdmiwavtable.h"
NTSTATUS
CreateMiniportWaveRTSYSVAD
( 
    _Out_       PUNKNOWN *,
    _In_        REFCLSID,
    _In_opt_    PUNKNOWN,
    _In_        POOL_FLAGS,
    _In_        PUNKNOWN,
    _In_opt_    PVOID,
    _In_        PENDPOINT_MINIPAIR
);

NTSTATUS
CreateMiniportTopologySYSVAD
( 
    _Out_       PUNKNOWN *,
    _In_        REFCLSID,
    _In_opt_    PUNKNOWN,
    _In_        POOL_FLAGS,
    _In_        PUNKNOWN,
    _In_opt_    PVOID,
    _In_        PENDPOINT_MINIPAIR
);


PHYSICALCONNECTIONTABLE HdmiTopologyPhysicalConnections[] =
{
    {
        KSPIN_TOPO_WAVEOUT_SOURCE,  // TopologyIn
        KSPIN_WAVE_RENDER2_SOURCE,  // WaveOut (no offloading)
        CONNECTIONTYPE_WAVE_OUTPUT
    }
};

static
ENDPOINT_MINIPAIR HdmiMiniports =
{
    eHdmiRenderDevice,
    L"TopologyLocalEQ",                        // make sure this or the template name matches with KSNAME_TopologyLocalEQ in the inf's [Strings] section 
    NULL,                                   // optional template name
    CreateHdmiMiniportTopology,
    &HdmiTopoMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    L"WaveLocalEQ",                            // make sure this or the template name matches with KSNAME_WaveLocalEQ in the inf's [Strings] section
    NULL,                                   // optional template name
    CreateMiniportWaveRTSYSVAD,
    &HdmiWaveMiniportFilterDescriptor,
    0, NULL,                                // Interface properties
    HDMI_DEVICE_MAX_CHANNELS,
    HdmiPinDeviceFormatsAndModes,
    SIZEOF_ARRAY(HdmiPinDeviceFormatsAndModes),
    HdmiTopologyPhysicalConnections,
    SIZEOF_ARRAY(HdmiTopologyPhysicalConnections),
    ENDPOINT_NO_FLAGS,
    NULL, 0, NULL,                          // audio module settings.
};
static PENDPOINT_MINIPAIR g_RenderEndpoints[] = { &HdmiMiniports };
#define g_cRenderEndpoints 1u
#define g_MaxMiniports 2u
#endif
