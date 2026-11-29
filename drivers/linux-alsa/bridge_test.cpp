#include "bridge.hpp"
#include <array>
#include <cstdlib>
#include <iostream>

using namespace yogi::linux_audio;
void check(bool v,const char* why) {if(!v){std::cerr<<why<<"\n";std::exit(1);}}
int main() {
    char dir[]="/tmp/yogieq-ring-XXXXXX";
    check(mkdtemp(dir)!=nullptr,"runtime directory");setenv("XDG_RUNTIME_DIR",dir,1);
    Reader consumer,otherConsumer;
    check(consumer.open(),"read endpoint");
    check(!otherConsumer.open(),"one consumer per user");
    Writer producer,otherProducer;check(producer.prepare({false,true,44100,24,24,false,0}),"prepare packed PCM");
    check(!otherProducer.prepare({false,false,48000,16,16,false,0}),"one producer per endpoint");
    std::array<unsigned char,96> input{},out{};
    for(unsigned i=0;i<input.size();i++) input[i]=i*97;
    check(producer.write(input.data(),16)==16 && !consumer.stream().active && consumer.available()==0,"preroll waits for start");
    producer.start(); auto s=consumer.stream();
    check(s.active && s.exclusive && s.rate==44100 && s.validBits==24 && !s.floatingPoint,"source format");
    check(consumer.read(out.data(),9)==9 && producer.consumed()==9,"DAC-driven position");
    producer.finish(); check(!consumer.stream().active && consumer.available()==7,"tail remains on normal end");
    check(consumer.read(out.data()+54,7)==7 && out==input,"unaltered tail");
    auto old=s.generation;
    check(otherProducer.prepare({false,false,48000,32,32,true,0}),"next producer");
    otherProducer.start();s=consumer.stream();
    check(s.generation!=old && !s.exclusive && s.floatingPoint && s.rate==48000,"new mixed format");
    otherProducer.finish();consumer.close();
    std::string path=std::string(dir)+"/yogieq-input-v1";unlink(path.c_str());rmdir(dir);
}
