#include "default_output.hpp"
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <cfgmgr32.h>
#include <wrl/client.h>
#include <array>
#include <string>
#include <vector>

namespace {
using Microsoft::WRL::ComPtr;
// Windows exposes default-role discovery publicly. The desktop policy setter is a
// versioned COM interface used by Windows audio settings and can be unavailable.
const CLSID policyClient{0x870af99c,0x171d,0x4f9e,{0xaf,0x0d,0xe6,0x3d,0xf4,0x0c,0x2b,0xc9}};
const IID policyInterface{0xf8679f50,0x850a,0x41cf,{0x9c,0x72,0x43,0x0f,0x29,0x02,0x90,0xc8}};
struct PolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(LPCWSTR,WAVEFORMATEX**)=0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(LPCWSTR,BOOL,WAVEFORMATEX**)=0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(LPCWSTR)=0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(LPCWSTR,WAVEFORMATEX*,WAVEFORMATEX*)=0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(LPCWSTR,BOOL,REFERENCE_TIME*,REFERENCE_TIME*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(LPCWSTR,REFERENCE_TIME*)=0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(LPCWSTR,void*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(LPCWSTR,void*)=0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(LPCWSTR,const PROPERTYKEY&,PROPVARIANT*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(LPCWSTR,const PROPERTYKEY&,const PROPVARIANT*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(LPCWSTR,ERole)=0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(LPCWSTR,BOOL)=0;
};
struct Apartment {
    HRESULT result=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
    bool valid() const {return SUCCEEDED(result) || result==RPC_E_CHANGED_MODE;}
};
struct Property {
    PROPVARIANT value{};
    ~Property() {PropVariantClear(&value);}
};
QString endpointId(IMMDevice* device) {
    LPWSTR id=nullptr;
    if (!device || FAILED(device->GetId(&id))) return {};
    const QString copy=QString::fromWCharArray(id);
    CoTaskMemFree(id);
    return copy;
}
bool hasDriverId(DEVINST node) {
    constexpr wchar_t hardware[]=L"Root\\LocalDesktopEQ";
    for (unsigned depth=0;depth<12;++depth) {
        ULONG bytes=0,type=0;
        if (CM_Get_DevNode_Registry_PropertyW(node,CM_DRP_HARDWAREID,&type,nullptr,&bytes,0)==CR_BUFFER_SMALL &&
            bytes && bytes<=65536) {
            std::vector<wchar_t> ids(bytes/sizeof(wchar_t)+2);
            if (CM_Get_DevNode_Registry_PropertyW(node,CM_DRP_HARDWAREID,&type,ids.data(),&bytes,0)==CR_SUCCESS && type==REG_MULTI_SZ) {
                for (const wchar_t* p=ids.data();*p;p+=wcslen(p)+1) if (_wcsicmp(p,hardware)==0) return true;
            }
        }
        DEVINST parent{};
        if (CM_Get_Parent(&parent,node,0)!=CR_SUCCESS || parent==node) break;
        node=parent;
    }
    return false;
}
bool isOurEndpoint(IMMDevice* device) {
    ComPtr<IPropertyStore> store;
    if (FAILED(device->OpenPropertyStore(STGM_READ,&store))) return false;
    constexpr PROPERTYKEY marker{{0x6984cbed,0x6594,0x4468,{0x96,0x58,0xe7,0x01,0xc5,0x5d,0xd7,0x19}},42};
    Property flag;
    if (SUCCEEDED(store->GetValue(marker,&flag.value)) && flag.value.vt==VT_UI4 && flag.value.ulVal==1) return true;
    Property instance;
    if (FAILED(store->GetValue(PKEY_Device_InstanceId,&instance.value)) || instance.value.vt!=VT_LPWSTR) return false;
    DEVINST node{};
    return CM_Locate_DevNodeW(&node,instance.value.pwszVal,CM_LOCATE_DEVNODE_NORMAL)==CR_SUCCESS && hasDriverId(node);
}
QString defaultId(IMMDeviceEnumerator* devices, ERole role) {
    ComPtr<IMMDevice> selected;
    if (FAILED(devices->GetDefaultAudioEndpoint(eRender,role,&selected))) return {};
    return endpointId(selected.Get());
}
constexpr std::array roles{eConsole,eMultimedia};
struct Route {
    QString target;
    std::array<QString,roles.size()> previous;
    ComPtr<IMMDeviceEnumerator> devices;
    DefaultRoute inspect() {
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices)))) return DefaultRoute::Unavailable;
        ComPtr<IMMDeviceCollection> active;
        if (FAILED(devices->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&active))) return DefaultRoute::Unavailable;
        UINT count=0;
        if (FAILED(active->GetCount(&count))) return DefaultRoute::Unavailable;
        for (UINT i=0;i<count;++i) {
            ComPtr<IMMDevice> endpoint;
            if (SUCCEEDED(active->Item(i,&endpoint)) && isOurEndpoint(endpoint.Get())) {
                target=endpointId(endpoint.Get());
                if (!target.isEmpty()) break;
            }
        }
        if (target.isEmpty()) return DefaultRoute::Unavailable;
        bool current=true;
        for (size_t i=0;i<roles.size();++i) {
            previous[i]=defaultId(devices.Get(),roles[i]);
            current=current && target.compare(previous[i],Qt::CaseInsensitive)==0;
        }
        return current?DefaultRoute::AlreadyDefault:DefaultRoute::Available;
    }
};
QString policyError(HRESULT hr) {
    return QStringLiteral("Windows could not set YogiEQ as the default output (0x%1). Select YogiEQ Virtual Output in Windows Sound settings.")
        .arg(static_cast<quint32>(hr),8,16,QChar(u'0'));
}
}

DefaultRoute queryVirtualDefault() {
    Apartment com;
    if (!com.valid()) return DefaultRoute::Unavailable;
    return Route{}.inspect();
}
QString makeVirtualDefault() {
    Apartment com;
    if (!com.valid()) return policyError(com.result);
    Route route;
    const auto current=route.inspect();
    if (current==DefaultRoute::AlreadyDefault) return {};
    if (current==DefaultRoute::Unavailable) return QStringLiteral("The YogiEQ virtual render device is unavailable. Check its driver in Windows Sound settings.");
    ComPtr<PolicyConfig> policy;
    HRESULT hr=CoCreateInstance(policyClient,nullptr,CLSCTX_INPROC_SERVER,policyInterface,
                                reinterpret_cast<void**>(policy.GetAddressOf()));
    if (FAILED(hr)) return policyError(hr);
    const std::wstring id=route.target.toStdWString();
    std::array<bool,roles.size()> changed{};
    for (size_t i=0;i<roles.size();++i) {
        if (route.previous[i].compare(route.target,Qt::CaseInsensitive)==0) continue;
        hr=policy->SetDefaultEndpoint(id.c_str(),roles[i]);
        if (FAILED(hr)) break;
        changed[i]=true;
    }
    if (SUCCEEDED(hr)) {
        // Policy writes can complete before the endpoint enumerator sees the change.
        for (unsigned attempt=0;attempt<8;++attempt) {
            bool selected=true;
            for (const auto role:roles)
                selected=selected && defaultId(route.devices.Get(),role).compare(route.target,Qt::CaseInsensitive)==0;
            if (selected) return {};
            if (attempt+1<8) Sleep(25);
        }
        hr=E_FAIL;
    }
    for (size_t i=0;i<roles.size();++i) {
        if (changed[i] && !route.previous[i].isEmpty() && defaultId(route.devices.Get(),roles[i]).compare(route.target,Qt::CaseInsensitive)==0)
            policy->SetDefaultEndpoint(route.previous[i].toStdWString().c_str(),roles[i]);
    }
    return policyError(hr);
}
