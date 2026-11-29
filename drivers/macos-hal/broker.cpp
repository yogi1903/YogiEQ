#include "ring.hpp"
#include <SystemConfiguration/SystemConfiguration.h>
#include <dispatch/dispatch.h>
#include <libproc.h>
#include <pwd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <xpc/xpc.h>
#include <new>
#include <string_view>

using namespace yogi::bridge;
namespace {
// All peer mutations take place on this serial queue. Disconnecting the foreground host
// revokes its producer by handing the HAL a different memory object for the next host.
xpc_connection_t host{},hal{};
xpc_object_t memory{};
uid_t owner{};
uid_t consoleUID(){
    uid_t uid=static_cast<uid_t>(-1);
    if(auto name=SCDynamicStoreCopyConsoleUser(nullptr,&uid,nullptr))CFRelease(name);
    return uid;
}
bool isInstalledHost(xpc_connection_t peer) {
    constexpr char expected[]="/Applications/YogiEQ.app/Contents/MacOS/yogieq-host";
    char path[PROC_PIDPATHINFO_MAXSIZE]{};
    if(proc_pidpath(xpc_connection_get_pid(peer),path,sizeof(path))<=0||std::string_view(path)!=expected)return false;
    // Package installs root-owned executable and parent directories. An ordinary user must not
    // be able to replace the program to request another application's mixed output.
    for(auto file:{expected,"/Applications/YogiEQ.app/Contents/MacOS","/Applications/YogiEQ.app/Contents","/Applications/YogiEQ.app"}){
        struct stat st{};if(lstat(file,&st)!=0||st.st_uid!=0||(st.st_mode&0022)||S_ISLNK(st.st_mode))return false;
    }
    return xpc_connection_get_euid(peer)==consoleUID();
}
void notify(xpc_connection_t p){
    if(!p)return;
    auto msg=xpc_dictionary_create(nullptr,nullptr,0);
    if(memory)xpc_dictionary_set_value(msg,"memory",memory);
    xpc_connection_send_message(p,msg);xpc_release(msg);
}
void clearHost(){
    host=nullptr;if(memory){xpc_release(memory);memory=nullptr;}notify(hal);
}
void serve(xpc_connection_t p){
    auto worker=getpwnam("_coreaudiod");
    const uid_t audioUID=worker?worker->pw_uid:static_cast<uid_t>(-1);
    xpc_connection_set_event_handler(p,^(xpc_object_t msg){
        if(xpc_get_type(msg)==XPC_TYPE_ERROR){
            if(p==host)clearHost();if(p==hal)hal=nullptr;return;
        }
        if(xpc_get_type(msg)!=XPC_TYPE_DICTIONARY){xpc_connection_cancel(p);return;}
        if(xpc_dictionary_get_bool(msg,"driver")){
            auto uid=xpc_connection_get_euid(p);
            if((uid!=audioUID&&uid!=0)||(hal&&hal!=p)){xpc_connection_cancel(p);return;}
            hal=p;notify(hal);return;
        }
        if(!isInstalledHost(p)||(host&&host!=p)){xpc_connection_cancel(p);return;}
        if(!memory){
            void* addr=mmap(nullptr,sizeof(Ring),PROT_READ|PROT_WRITE,MAP_ANON|MAP_SHARED,-1,0);
            if(addr==MAP_FAILED){xpc_connection_cancel(p);return;}
            new(addr) Ring{};
            memory=xpc_shmem_create(addr,sizeof(Ring));munmap(addr,sizeof(Ring));
            if(!memory){xpc_connection_cancel(p);return;}
        }
        owner=xpc_connection_get_euid(p);host=p;notify(host);notify(hal);
    });
    xpc_connection_resume(p);
}
}
int main(){
    auto q=dispatch_queue_create("app.yogieq.broker",DISPATCH_QUEUE_SERIAL);
    auto server=xpc_connection_create_mach_service(service,q,XPC_CONNECTION_MACH_SERVICE_LISTENER);
    xpc_connection_set_event_handler(server,^(xpc_object_t obj){
        if(xpc_get_type(obj)==XPC_TYPE_CONNECTION){
            auto p=static_cast<xpc_connection_t>(obj);xpc_connection_set_target_queue(p,q);serve(p);
        }
    });
    auto timer=dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,0,0,q);
    dispatch_source_set_timer(timer,dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_SEC),NSEC_PER_SEC,100*NSEC_PER_MSEC);
    dispatch_source_set_event_handler(timer,^{if(host&&consoleUID()!=owner){xpc_connection_cancel(host);clearHost();}});
    dispatch_resume(timer);xpc_connection_resume(server);dispatch_main();
}

