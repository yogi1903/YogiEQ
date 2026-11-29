#include <windows.h>
#include <setupapi.h>
#include <newdev.h>
#include <devguid.h>
#include <cfgmgr32.h>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {
constexpr wchar_t hardwareId[]=L"Root\\LocalDesktopEQ";
struct List { HDEVINFO h; ~List(){if (h!=INVALID_HANDLE_VALUE) SetupDiDestroyDeviceInfoList(h);} };
bool matches(HDEVINFO h, SP_DEVINFO_DATA& item) {
    DWORD type=0,bytes=0;
    SetupDiGetDeviceRegistryPropertyW(h,&item,SPDRP_HARDWAREID,&type,nullptr,0,&bytes);
    if (!bytes || bytes>65536) return false;
    std::vector<wchar_t> values(bytes/sizeof(wchar_t)+2);
    if (!SetupDiGetDeviceRegistryPropertyW(h,&item,SPDRP_HARDWAREID,&type,
        reinterpret_cast<BYTE*>(values.data()),bytes,nullptr) || type!=REG_MULTI_SZ) return false;
    for (const wchar_t* v=values.data();*v;v+=wcslen(v)+1)
        if (_wcsicmp(v,hardwareId)==0) return true;
    return false;
}
int error(const wchar_t* context,DWORD code=GetLastError()) {
    std::wcerr<<context<<L" (Win32 "<<code<<L")\n";return 1;
}
}
int wmain(int argc,wchar_t* argv[]) {
    if (argc<2) { std::wcerr<<L"Use install <absolute INF path> or remove\n";return 2; }
    const bool remove=_wcsicmp(argv[1],L"remove")==0;
    if (!remove && (argc!=3 || _wcsicmp(argv[1],L"install")!=0)) return 2;
    List installed{SetupDiGetClassDevsW(&GUID_DEVCLASS_MEDIA,nullptr,nullptr,0)};
    if (installed.h==INVALID_HANDLE_VALUE) return error(L"Cannot enumerate Media devices");
    bool exists=false;
    for (DWORD i=0;;++i) {
        SP_DEVINFO_DATA dev{};dev.cbSize=sizeof(dev);
        if (!SetupDiEnumDeviceInfo(installed.h,i,&dev)) {
            if (GetLastError()!=ERROR_NO_MORE_ITEMS) return error(L"Device enumeration failed");
            break;
        }
        if (!matches(installed.h,dev)) continue;
        exists=true;
        if (remove && !SetupDiCallClassInstaller(DIF_REMOVE,installed.h,&dev)) return error(L"Cannot remove Local Desktop EQ device");
    }
    if (remove) return 0;
    const auto inf=std::filesystem::absolute(argv[2]);
    GUID cls{};wchar_t clsName[MAX_CLASS_NAME_LEN]{};
    if (!SetupDiGetINFClassW(inf.c_str(),&cls,clsName,MAX_CLASS_NAME_LEN,nullptr) || !IsEqualGUID(cls,GUID_DEVCLASS_MEDIA))
        return error(L"Invalid audio driver INF");
    List fresh{SetupDiCreateDeviceInfoList(&cls,nullptr)};
    if (fresh.h==INVALID_HANDLE_VALUE) return error(L"Cannot allocate device list");
    SP_DEVINFO_DATA dev{};dev.cbSize=sizeof(dev);
    if (!exists) {
        wchar_t ids[sizeof(hardwareId)/sizeof(wchar_t)+1]{};
        wcscpy_s(ids,hardwareId);
        if (!SetupDiCreateDeviceInfoW(fresh.h,clsName,&cls,nullptr,nullptr,DICD_GENERATE_ID,&dev) ||
            !SetupDiSetDeviceRegistryPropertyW(fresh.h,&dev,SPDRP_HARDWAREID,reinterpret_cast<BYTE*>(ids),sizeof(ids)) ||
            !SetupDiCallClassInstaller(DIF_REGISTERDEVICE,fresh.h,&dev)) return error(L"Cannot register virtual render device");
    }
    BOOL reboot=FALSE;
    if (!UpdateDriverForPlugAndPlayDevicesW(nullptr,hardwareId,inf.c_str(),INSTALLFLAG_NONINTERACTIVE,&reboot)) {
        DWORD code=GetLastError();
        if (!exists) SetupDiCallClassInstaller(DIF_REMOVE,fresh.h,&dev);
        return error(L"Windows rejected the driver package",code);
    }
    std::wcout<<(reboot?L"Installed. Restart Windows to load the device.\n":L"YogiEQ Virtual Output installed.\n");
    return 0;
}
