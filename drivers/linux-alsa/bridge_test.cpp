#include "bridge.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <sys/wait.h>
#include <vector>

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
    std::vector<unsigned char> bulk((capacityFrames+8)*8),back(bulk.size());
    for(std::size_t i=0;i<bulk.size();i++)bulk[i]=static_cast<unsigned char>(i*47+i/73);
    check(otherProducer.write(bulk.data(),capacityFrames+8)==capacityFrames,"bounded ring");
    check(otherProducer.write(bulk.data(),1)==0,"full ring never overwrites");
    check(consumer.read(back.data(),capacityFrames-3)==capacityFrames-3,"advance read cursor");
    check(otherProducer.write(bulk.data()+capacityFrames*8,8)==8,"write after wrapping");
    check(consumer.read(back.data()+(capacityFrames-3)*8,11)==11 && back==bulk,"preserve wrapped frame words");
    otherProducer.finish();
    int fds[2];check(pipe(fds)==0,"pipe");auto child=fork();check(child>=0,"fork");
    if(child==0){
        ::close(fds[0]);
        Writer crashed;
        if(!crashed.prepare({false,true,48000,16,16,false,0}))_exit(2);
        crashed.start();if(::write(fds[1],"x",1)!=1)_exit(3);
        _exit(0); // Sudden process exit intentionally skips Writer's destructor.
    }
    ::close(fds[1]);char token{};check(::read(fds[0],&token,1)==1,"crashed writer started");::close(fds[0]);
    int status=0;waitpid(child,&status,0);check(WIFEXITED(status)&&WEXITSTATUS(status)==0,"child exit");
    for(int i=0;i<33;i++)s=consumer.stream();
    check(!s.active,"stale producer recovered");
    check(producer.prepare({false,true,44100,16,16,false,0}),"reclaim crashed producer role");
    producer.finish();consumer.close();
    std::string path=std::string(dir)+"/yogieq-input-v1";unlink(path.c_str());rmdir(dir);
}
