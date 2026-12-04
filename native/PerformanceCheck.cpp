#include "Engine.h"
#include "lifeblood/Engine.h"
#include "revenant/Engine.h"
#include "aftermath/Engine.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <vector>
#include <algorithm>
int main(int argc,char** argv) {
 if(argc<3)return 1;
 std::ofstream csv(argv[1]),pcm(argv[2],std::ios::binary);
 if(!csv||!pcm){std::cerr<<"Cannot open output files\n";return 3;}
 csv<<"rate,block,scenario,latency,mean_us,p99_us,max_us,deadline_us\n";
 for(double sr:{44100.,48000.})for(int bs:{96,128,256}){
  monolith::Engine amp;lifeblood::Engine pre;revenant::Engine post;aftermath::Engine finish;
  amp.prepare(sr,bs);pre.prepare(sr,bs);post.prepare(sr,bs);finish.prepare(sr,bs);
  juce::AudioBuffer<float> b(2,bs);
  for(int test=0;test<7;++test){
   monolith::Settings a;a.ampChannel=test<4?test:0;
   lifeblood::Settings l;revenant::Settings r;aftermath::Settings f;
   a.enabled=test!=4;l.bypass=r.bypass=f.bypass=test==4;
   // Test 5 isolates the amp; test 6 switches channels and automates tone.
   const int blocks=int(sr*.6/bs);std::vector<double> times;
   for(int block=0;block<blocks;++block){
    for(int i=0;i<bs;++i){double t=(block*bs+i)/sr;float x=float(.12*std::sin(2*3.141592653589793*113*t)+.03*std::sin(2*3.141592653589793*997*t));b.setSample(0,i,x);b.setSample(1,i,x*.83f);}
    if(test==6){a.ampChannel=(block/(std::max(1,blocks/4)))%4;a.value[monolith::Bass]=float(block%19)-9;}
    auto start=std::chrono::steady_clock::now();
    if(test!=5)pre.process(b,2,l);
    amp.process(b,2,a);
    if(test!=5){post.process(b,2,r);finish.process(b,2,f);}
    auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    if(block>blocks/2)times.push_back(us);
    for(int c=0;c<2;++c){for(int i=0;i<bs;++i)if(!std::isfinite(b.getSample(c,i)))return 2;pcm.write(reinterpret_cast<const char*>(b.getReadPointer(c)),bs*sizeof(float));}
   }
   std::sort(times.begin(),times.end());double sum=0;for(auto t:times)sum+=t;
   const int latency=amp.latency()+(test==5?0:pre.latency()+post.latency()+finish.latency());
   csv<<sr<<','<<bs<<','<<test<<','<<latency<<','<<sum/times.size()<<','<<times[size_t(times.size()*.99)]<<','<<times.back()<<','<<bs/sr*1e6<<std::endl;
  }
 }
 if(!csv||!pcm){std::cerr<<"Cannot write output files\n";return 3;}
 std::cout<<"PASS: finite output; benchmark and reference PCM written\n";
}
