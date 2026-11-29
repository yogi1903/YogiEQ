#pragma once
#include "ring.hpp"
#include <dispatch/dispatch.h>
#include <sys/mman.h>
#include <xpc/xpc.h>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace yogi::bridge {
// Map changed only on a control queue. A real-time lease protects the old mapping until the callback exits.
class Connection {
    struct State {
        std::atomic<Ring*> current{};
        std::atomic<unsigned> readers{};
        std::mutex mutex;
        std::vector<Ring*> retired;
        ~State(){ replace(nullptr); }
        void replace(Ring* p){
            std::scoped_lock lock(mutex);
            if(auto* old=current.exchange(p)) retired.push_back(old);
            if(!readers.load()) {for(auto* old:retired) munmap(old,sizeof(Ring)); retired.clear();}
        }
        void accept(xpc_object_t msg){
            if(xpc_get_type(msg)!=XPC_TYPE_DICTIONARY){replace(nullptr);return;}
            auto item=xpc_dictionary_get_value(msg,"memory");
            if(!item||xpc_get_type(item)!=XPC_TYPE_SHMEM){replace(nullptr);return;}
            void* p=nullptr;size_t n=xpc_shmem_map(item,&p);
            if(!p || n<sizeof(Ring)){if(p)munmap(p,n);replace(nullptr);return;}
            if(static_cast<Ring*>(p)->abi!=version){munmap(p,n);replace(nullptr);return;}
            replace(static_cast<Ring*>(p));
        }
    };
    std::shared_ptr<State> state=std::make_shared<State>();
    xpc_connection_t conn{};
public:
    struct Lease {
        State& state;
        Ring* ring;
        explicit Lease(State& s):state(s){state.readers.fetch_add(1);ring=state.current.load();}
        ~Lease(){state.readers.fetch_sub(1);}
        Lease(const Lease&)=delete;
    };
    Lease lease() noexcept {return Lease(*state);}
    Connection()=default;
    Connection(const Connection&)=delete;
    ~Connection(){if(conn){xpc_connection_cancel(conn);xpc_release(conn);} }
    void start(bool driver) {
        if(conn)return;
        auto q=dispatch_queue_create("app.yogieq.bridge.peer",DISPATCH_QUEUE_SERIAL);
        conn=xpc_connection_create_mach_service(service,q,XPC_CONNECTION_MACH_SERVICE_PRIVILEGED);
        auto s=state;
        auto c=conn;
        // Capturing a raw C XPC pointer here (compiled as C++) avoids a retain cycle.
        xpc_connection_set_event_handler(conn,^(xpc_object_t msg){
            if(msg==XPC_ERROR_CONNECTION_INTERRUPTED){
                s->replace(nullptr);
                auto hello=xpc_dictionary_create(nullptr,nullptr,0);
                xpc_dictionary_set_bool(hello,"driver",driver);
                xpc_connection_send_message(c,hello);xpc_release(hello);
            } else s->accept(msg);
        });
        xpc_connection_resume(conn);
        auto hello=xpc_dictionary_create(nullptr,nullptr,0);
        xpc_dictionary_set_bool(hello,"driver",driver);
        xpc_connection_send_message(conn,hello);xpc_release(hello);
        dispatch_release(q);
    }
};
}

