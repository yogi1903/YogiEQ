#ifndef StagePath
  #error StagePath must name the CMake installation staging directory
#endif
#ifndef ReleaseDir
  #error ReleaseDir must name the installer output directory
#endif
#ifndef ProductVersion
  #define ProductVersion "0.1.0"
#endif

[Setup]
AppId={{AEE962D9-001B-4762-B11A-BA374F14E1C5}
AppName=YogiEQ
AppVersion={#ProductVersion}
DefaultDirName={autopf64}\YogiEQ
DefaultGroupName=YogiEQ
OutputDir={#ReleaseDir}
#ifdef AppOnly
OutputBaseFilename=YogiEQ-{#ProductVersion}-windows-x64-app-only
#else
OutputBaseFilename=YogiEQ-{#ProductVersion}-windows-x64
#endif
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041
PrivilegesRequired=admin
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\bin\YogiEQ.exe
CloseApplications=yes

[Files]
Source: "{#StagePath}\bin\*"; DestDir: "{app}\bin"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StagePath}\share\*"; DestDir: "{app}\share"; Flags: ignoreversion recursesubdirs createallsubdirs
#ifndef AppOnly
Source: "{#StagePath}\driver\LocalEqWave.sys"; DestDir: "{app}\driver"; Flags: ignoreversion
Source: "{#StagePath}\driver\LocalEqWave.cat"; DestDir: "{app}\driver"; Flags: ignoreversion
Source: "{#StagePath}\driver\LocalEqWave.inf"; DestDir: "{app}\driver"; Flags: ignoreversion; AfterInstall: InstallVirtualDevice
#endif

[Icons]
Name: "{group}\YogiEQ"; Filename: "{app}\bin\YogiEQ.exe"

#ifndef AppOnly
[UninstallRun]
Filename: "{app}\bin\eq-device-setup.exe"; Parameters: "remove"; Flags: waituntilterminated runhidden; RunOnceId: "RemoveYogiEQDevice"
#endif

[Code]
#ifndef AppOnly
procedure InstallVirtualDevice;
var
  Code: Integer;
begin
  if not Exec(ExpandConstant('{app}\bin\eq-device-setup.exe'),
    'install "' + ExpandConstant('{app}\driver\LocalEqWave.inf') + '"',
    '', SW_HIDE, ewWaitUntilTerminated, Code) then
    RaiseException('Could not launch the audio-device installer.');
  if Code <> 0 then
    RaiseException(Format('Windows could not register the virtual audio device (installer exit %d).', [Code]));
end;
#endif
