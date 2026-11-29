#include "ring.hpp"
#include <array>
#include <cassert>
using namespace yogi::bridge;
int main() {
    Ring ring{};
    std::array<unsigned char, 4096> src{},out{};
    for(unsigned i=0;i<src.size();++i) src[i]=static_cast<unsigned char>(i*37);
    const auto format=encode(48000,Encoding::int16);
    assert(push(ring,src.data(),1024,format,1));
    Reader r;
    for(int i=0;i<4;++i) assert(r.pull(ring,out.data()+i*1024,256,format,1)==256);
    assert(src==out);
    assert(r.pull(ring,out.data(),256,format,1)==0);
    assert(push(ring,src.data(),512,format,1));
    assert(push(ring,src.data(),512,format,2));
    assert(r.pull(ring,out.data(),512,format,2)==512);
    for(unsigned i=0;i<slots;++i) assert(push(ring,src.data(),1,format,2));
    assert(!push(ring,src.data(),1,format,2));
}
