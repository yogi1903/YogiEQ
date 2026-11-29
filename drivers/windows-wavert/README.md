# Windows WaveRT virtual endpoint

LocalEqWave exposes one stereo PCM render stream. The native engine discovers its WaveLocalEQ KS filter and reads original, frame-aligned words using private generation-checked PortCls properties. A nonpaged single-producer FIFO connects DMA movement to the host. DAC-clock and queue-depth feedback adjust the virtual device clock. The input stream retains its original samples. The host reports underrun, protected content and lost data. A physical digital capture is required to qualify any hardware route.

Build the x64 project from the Visual Studio 2022 Developer PowerShell with the Windows SDK and WDK installed. Windows 10 version 2004 and newer supply the pool APIs used by the driver.

    msbuild LocalEqWave.vcxproj /m /p:Configuration=Release /p:Platform=x64

The sysvad directory derives from Microsoft's Windows Driver Samples at commit d49bb7d72f3651952b2b6e4ad28d14fe2247eb69, under audio/sysvad. It retains the non-offload topology, PortCls adapter, WDF lifetime and WaveRT stream implementation. Product-specific changes register one endpoint, expose stereo PCM at ten rates, publish format generations, feed the audio FIFO, and advance the device position and packet notifications from the corrected clock. The driver does not load sample APOs or install sample microphone devices. Microsoft and contributor source terms are in MS-PL.txt.

https://github.com/microsoft/Windows-driver-samples/tree/d49bb7d72f3651952b2b6e4ad28d14fe2247eb69/audio/sysvad
