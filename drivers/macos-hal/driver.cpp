#include "connection.hpp"
#include "format.hpp"
#include <CoreAudio/AudioHardware.h>
#include <CoreAudio/AudioServerPlugIn.h>
#include <CoreFoundation/CFPlugInCOM.h>
#include <mach/mach_time.h>
#include <iterator>
#include <map>

namespace {
using namespace yogi::bridge;
using Driver=AudioServerPlugInDriverRef;
constexpr AudioObjectID plugin=kAudioObjectPlugInObject, device=2, stream=3;
std::atomic<UInt32> refs{1},ioUsers{},enabled{1};
std::atomic<int> hog{-1};
std::atomic<uint64_t> currentFormat{encode(48000,Encoding::float32)},epoch{1},startHost{};
double ticksPerSecond=1e9;
Connection link;
std::mutex clientsMutex;
std::map<UInt32,pid_t> clients;
AudioServerPlugInHostRef server=nullptr;
extern AudioServerPlugInDriverInterface* iface;

void change(AudioObjectID obj,AudioObjectPropertySelector key){
    if(!server)return;
    AudioObjectPropertyAddress address{key,kAudioObjectPropertyScopeGlobal,0};
    server->PropertiesChanged(server,obj,1,&address);
}
void meta(Ring& r){
    r.beginHost.store(startHost.load());r.generation.store(epoch.load());
    auto f=currentFormat.load();
    r.format.store(f);r.exclusive.store(hog.load()!=-1 && (f&0x8000) && ioUsers.load()==1);
    r.active.store(ioUsers.load());
}
HRESULT query(void*,REFIID id,LPVOID* out){
    if(!out)return E_POINTER;
    auto type=CFUUIDCreateFromUUIDBytes(nullptr,id);
    bool match=CFEqual(type,IUnknownUUID)||CFEqual(type,kAudioServerPlugInDriverInterfaceUUID);
    CFRelease(type);*out=match?&iface:nullptr;if(match)++refs;return match?S_OK:E_NOINTERFACE;
}
ULONG retain(void*){return ++refs;}
ULONG release(void*){auto v=refs.load();while(v>1&&!refs.compare_exchange_weak(v,v-1)){}return refs.load();}
OSStatus init(Driver,AudioServerPlugInHostRef host){
    server=host;mach_timebase_info_data_t t{};mach_timebase_info(&t);
    ticksPerSecond=1e9*double(t.denom)/t.numer;startHost.store(mach_absolute_time());link.start(true);return noErr;
}
OSStatus create(Driver,CFDictionaryRef,const AudioServerPlugInClientInfo*,AudioObjectID*){return kAudioHardwareUnsupportedOperationError;}
OSStatus destroy(Driver,AudioObjectID){return kAudioHardwareUnsupportedOperationError;}
OSStatus addClient(Driver,AudioObjectID obj,const AudioServerPlugInClientInfo* c){
    if(obj!=device||!c)return kAudioHardwareBadObjectError;
    std::scoped_lock guard(clientsMutex);clients[c->mClientID]=c->mProcessID;return noErr;
}
OSStatus removeClient(Driver,AudioObjectID obj,const AudioServerPlugInClientInfo* c){
    if(obj!=device||!c)return kAudioHardwareBadObjectError;
    bool changed=false;{
        std::scoped_lock guard(clientsMutex);clients.erase(c->mClientID);
        if(hog==c->mProcessID && std::none_of(clients.begin(),clients.end(),[&](auto& pair){return pair.second==c->mProcessID;})){
            hog=-1;changed=true;
        }
    }
    if(changed) change(device,kAudioDevicePropertyHogMode);return noErr;
}
OSStatus perform(Driver,AudioObjectID obj,UInt64 action,void*){
    if(obj!=device)return kAudioHardwareBadObjectError;
    currentFormat=action;++epoch;startHost=mach_absolute_time();
    auto lease=link.lease();if(lease.ring)meta(*lease.ring);
    change(device,kAudioDevicePropertyNominalSampleRate);
    change(stream,kAudioStreamPropertyPhysicalFormat);change(stream,kAudioStreamPropertyVirtualFormat);return noErr;
}
OSStatus abortConfig(Driver,AudioObjectID,UInt64,void*){return noErr;}

struct Output {
    void* data;UInt32 capacity;UInt32* used;
    template<typename T> OSStatus array(const T* source,size_t count){
        auto amount=UInt32(count*sizeof(T));
        if(data){amount=std::min(UInt32(capacity/sizeof(T)*sizeof(T)),amount);if(amount)std::memcpy(data,source,amount);}
        *used=amount;return noErr;
    }
    template<typename T> OSStatus one(T value){
        if(data && capacity<sizeof(T))return kAudioHardwareBadPropertySizeError;
        return array(&value,1);
    }
    OSStatus string(CFStringRef v){
        if(data && capacity>=sizeof(v))CFRetain(v);
        return one(v);
    }
};
OSStatus property(AudioObjectID obj,const AudioObjectPropertyAddress& a,UInt32 qn,const void* qualifier,Output out){
    if(obj!=plugin&&obj!=device&&obj!=stream)return kAudioHardwareBadObjectError;
    auto key=a.mSelector;
    bool input=a.mScope==kAudioObjectPropertyScopeInput;
    constexpr UInt32 yes=1,no=0;
    switch(key){
        case kAudioObjectPropertyBaseClass:return out.one(AudioClassID(kAudioObjectClassID));
        case kAudioObjectPropertyClass:return out.one(AudioClassID(obj==plugin?kAudioPlugInClassID:obj==device?kAudioDeviceClassID:kAudioStreamClassID));
        case kAudioObjectPropertyOwner:return out.one(AudioObjectID(obj==plugin?kAudioObjectSystemObject:obj==device?plugin:device));
        case kAudioObjectPropertyName:return out.string(obj==stream?CFSTR("Stereo output"):CFSTR("YogiEQ"));
        case kAudioObjectPropertyManufacturer:return out.string(CFSTR("YogiEQ"));
        case kAudioObjectPropertyOwnedObjects:{
            auto child=obj==plugin?device:stream;return out.array(&child,obj==stream||(obj==device&&input)?0:1);
        }
    }
    if(obj==plugin){
        switch(key){
            case kAudioPlugInPropertyDeviceList:return out.one(device);
            case kAudioPlugInPropertyResourceBundle:return out.string(CFSTR(""));
            case kAudioPlugInPropertyTranslateUIDToDevice:{
                if(!out.data)return out.one(AudioObjectID(0));
                if(qn!=sizeof(CFStringRef)||!qualifier)return kAudioHardwareBadPropertySizeError;
                auto s=*static_cast<CFStringRef const*>(qualifier);
                return out.one(s&&CFEqual(s,CFSTR("app.yogieq.virtual-output"))?device:AudioObjectID(kAudioObjectUnknown));
            }
        }
    }
    if(obj==device){
        switch(key){
            case kAudioDevicePropertyModelUID:return out.string(CFSTR("app.yogieq.virtual-output.model"));
            case kAudioDevicePropertyDeviceUID:return out.string(CFSTR("app.yogieq.virtual-output"));
            case kAudioDevicePropertyTransportType:return out.one(UInt32(kAudioDeviceTransportTypeVirtual));
            case kAudioDevicePropertyRelatedDevices:return out.one(device);
            case kAudioDevicePropertyClockDomain:case kAudioDevicePropertyLatency:
            case kAudioDevicePropertySafetyOffset:case kAudioDevicePropertyIsHidden:return out.one(no);
            case kAudioDevicePropertyDeviceIsAlive:return out.one(yes);
            case kAudioDevicePropertyDeviceCanBeDefaultDevice:case kAudioDevicePropertyDeviceCanBeDefaultSystemDevice:return out.one(input?no:yes);
            case kAudioDevicePropertyDeviceIsRunning:return out.one(ioUsers.load()?yes:no);
            case kAudioDevicePropertyHogMode:return out.one(pid_t(hog.load()));
            case kAudioDevicePropertyStreams:return out.array(&stream,input?0:1);
            case kAudioObjectPropertyControlList:return out.array(&stream,0);
            case kAudioDevicePropertyZeroTimeStampPeriod:return out.one(UInt32(period));
            case kAudioDevicePropertyNominalSampleRate:return out.one(Float64(rateOf(currentFormat.load())));
            case kAudioDevicePropertyAvailableNominalSampleRates:{
                std::array<AudioValueRange,std::size(rates)> list{};
                for(size_t i=0;i<list.size();++i)list[i]={double(rates[i]),double(rates[i])};
                return out.array(list.data(),list.size());
            }
            case kAudioDevicePropertyPreferredChannelsForStereo:{
                UInt32 pair[]={1,2};return out.array(pair,input?0:2);
            }
        }
    }
    if(obj==stream){
        switch(key){
            case kAudioStreamPropertyIsActive:return out.one(enabled.load());
            case kAudioStreamPropertyDirection:case kAudioStreamPropertyLatency:return out.one(no);
            case kAudioStreamPropertyTerminalType:return out.one(UInt32(kAudioStreamTerminalTypeSpeaker));
            case kAudioStreamPropertyStartingChannel:return out.one(yes);
            case kAudioStreamPropertyVirtualFormat:case kAudioStreamPropertyPhysicalFormat:return out.one(asbd(currentFormat.load()));
            case kAudioStreamPropertyAvailablePhysicalFormats:case kAudioStreamPropertyAvailableVirtualFormats:{
                std::array<AudioStreamRangedDescription,std::size(rates)*std::size(encodings)*2> list{};size_t n=0;
                for(unsigned rate:rates)for(auto enc:encodings)for(unsigned flag:{0u,0x8000u})
                    list[n++]={asbd(encode(rate,enc)|flag),{double(rate),double(rate)}};
                return out.array(list.data(),n);
            }
        }
    }
    return kAudioHardwareUnknownPropertyError;
}
Boolean has(Driver,AudioObjectID obj,pid_t,const AudioObjectPropertyAddress* a){UInt32 n;return a&&property(obj,*a,0,nullptr,{nullptr,0,&n})==noErr;}
OSStatus settable(Driver d,AudioObjectID obj,pid_t pid,const AudioObjectPropertyAddress* a,Boolean* result){
    if(!result||!has(d,obj,pid,a))return kAudioHardwareUnknownPropertyError;
    *result=(obj==device&&(a->mSelector==kAudioDevicePropertyHogMode||a->mSelector==kAudioDevicePropertyNominalSampleRate))||
        (obj==stream&&(a->mSelector==kAudioStreamPropertyIsActive||a->mSelector==kAudioStreamPropertyVirtualFormat||a->mSelector==kAudioStreamPropertyPhysicalFormat));
    return noErr;
}
OSStatus sizeProp(Driver,AudioObjectID obj,pid_t,const AudioObjectPropertyAddress* a,UInt32 n,const void* q,UInt32* bytes){
    return a&&bytes?property(obj,*a,n,q,{nullptr,0,bytes}):kAudioHardwareBadPropertySizeError;
}
OSStatus get(Driver,AudioObjectID obj,pid_t,const AudioObjectPropertyAddress* a,UInt32 n,const void* q,UInt32 capacity,UInt32* used,void* data){
    if(!a||!used)return kAudioHardwareBadPropertySizeError;
    return property(obj,*a,n,q,{data,capacity,used});
}
OSStatus set(Driver driver,AudioObjectID obj,pid_t pid,const AudioObjectPropertyAddress* a,UInt32,const void*,UInt32 n,const void* data){
    Boolean allowed=false;
    if(!data || settable(driver,obj,pid,a,&allowed)||!allowed)return kAudioHardwareIllegalOperationError;
    auto key=a->mSelector;auto old=currentFormat.load();auto fmt=old;
    if(key==kAudioDevicePropertyHogMode){
        if(n!=sizeof(pid_t))return kAudioHardwareBadPropertySizeError;
        {
            std::scoped_lock guard(clientsMutex);
            pid_t want=*static_cast<const pid_t*>(data),owner=hog.load();
            if(want!=-1&&want!=pid)return kAudioHardwareIllegalOperationError;
            if(owner!=-1 && owner!=pid)return kAudioHardwareIllegalOperationError;
            if(want!=-1 && ioUsers.load() && owner!=pid)return kAudioHardwareIllegalOperationError;
            hog.store(want);
        }
        change(device,key);return noErr;
    }
    if(hog!=-1&&hog!=pid)return kAudioHardwareIllegalOperationError;
    if(key==kAudioStreamPropertyIsActive){
        if(n!=sizeof(UInt32))return kAudioHardwareBadPropertySizeError;
        enabled.store(*static_cast<UInt32 const*>(data)!=0);change(stream,key);return noErr;
    }
    if(key==kAudioDevicePropertyNominalSampleRate){
        if(n!=sizeof(Float64))return kAudioHardwareBadPropertySizeError;
        auto rate=*static_cast<Float64 const*>(data);
        if(std::find(std::begin(rates),std::end(rates),rate)==std::end(rates))return kAudioDeviceUnsupportedFormatError;
        fmt=(uint64_t(rate)<<32)|uint32_t(old);
    }else{
        if(n!=sizeof(AudioStreamBasicDescription))return kAudioHardwareBadPropertySizeError;
        auto input=*static_cast<AudioStreamBasicDescription const*>(data);
        if(std::find(std::begin(rates),std::end(rates),input.mSampleRate)==std::end(rates))return kAudioDeviceUnsupportedFormatError;
        auto f=fromAsbd(input);if(!f)return kAudioDeviceUnsupportedFormatError;fmt=*f;
    }
    if(fmt!=old)dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{server->RequestDeviceConfigurationChange(server,device,fmt,nullptr);});
    return noErr;
}
OSStatus start(Driver,AudioObjectID obj,UInt32 client){
    if(obj!=device)return kAudioHardwareBadObjectError;
    {std::scoped_lock guard(clientsMutex);auto it=clients.find(client);
        if(hog!=-1 && (it==clients.end()||it->second!=hog))return kAudioHardwareIllegalOperationError;
        if(ioUsers.fetch_add(1)==0){++epoch;startHost.store(mach_absolute_time());}
    }
    auto lease=link.lease();if(lease.ring)meta(*lease.ring);return noErr;
}
OSStatus stop(Driver,AudioObjectID obj,UInt32){
    if(obj!=device)return kAudioHardwareBadObjectError;
    {std::scoped_lock guard(clientsMutex);if(ioUsers) --ioUsers;}
    auto lease=link.lease();if(lease.ring)meta(*lease.ring);return noErr;
}
OSStatus zero(Driver,AudioObjectID obj,UInt32,Float64* sample,UInt64* host,UInt64* seed){
    if(obj!=device||!sample||!host||!seed)return kAudioHardwareBadObjectError;
    auto now=mach_absolute_time();auto generation=epoch.load();
    ClockAnchor anchor{startHost.load(),generation,0,ticksPerSecond/rateOf(currentFormat.load())};
    auto lease=link.lease();ClockAnchor feedback;
    if(lease.ring && clock(*lease.ring,feedback) && feedback.generation==generation)anchor=feedback;
    double position=anchor.frames+(double(now)-double(anchor.host))/anchor.ticks;
    *sample=std::max(0.,std::floor(position/period)*period);
    *host=UInt64(std::max(0.,double(anchor.host)+(*sample-anchor.frames)*anchor.ticks));
    *seed=generation;return noErr;
}
OSStatus will(Driver,AudioObjectID obj,UInt32,UInt32 op,Boolean* yes,Boolean* inplace){
    if(obj!=device||!yes||!inplace)return kAudioHardwareBadObjectError;
    *yes=op==kAudioServerPlugInIOOperationWriteMix;*inplace=true;return noErr;
}
OSStatus noop(Driver,AudioObjectID,UInt32,UInt32,UInt32,const AudioServerPlugInIOCycleInfo*){return noErr;}
OSStatus io(Driver,AudioObjectID d,AudioObjectID s,UInt32,UInt32 op,UInt32 frames,const AudioServerPlugInIOCycleInfo*,void* input,void*){
    if(d!=device||s!=stream)return kAudioHardwareBadObjectError;
    if(op==kAudioServerPlugInIOOperationWriteMix&&enabled){
        auto lease=link.lease();
        if(lease.ring){meta(*lease.ring);push(*lease.ring,input,frames,currentFormat.load(),epoch.load());}
    }
    return noErr;
}
AudioServerPlugInDriverInterface functions={nullptr,query,retain,release,init,create,destroy,addClient,removeClient,
    perform,abortConfig,has,settable,sizeProp,get,set,start,stop,zero,will,noop,io,noop};
AudioServerPlugInDriverInterface* iface=&functions;
}
extern "C" __attribute__((visibility("default"))) void* YogiEQFactory(CFAllocatorRef,CFUUIDRef type){
    return type&&CFEqual(type,kAudioServerPlugInTypeUUID)?&iface:nullptr;
}

