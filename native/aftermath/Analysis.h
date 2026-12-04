#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
namespace aftermath {
struct Frame {float inL=0,inR=0,eqL=0,eqR=0,outL=0,outR=0,densityL=0,densityR=0;};
struct Analysis {
 juce::AbstractFifo fifo{16384};std::array<Frame,16384> data{};
 std::atomic<bool> active{false};std::atomic<double> rate{48000};
 std::atomic<float> input{0},output{0},compIn{0},compOut{0},gr{0},limitGR{0},truePeak{0},lufs{-100},correlation{1},levelGain{0},matchGain{0};
 std::array<std::atomic<float>,10> dynamicGain{},bandWet{};
 void peak(std::atomic<float>& target,float value)noexcept{auto old=target.load(std::memory_order_relaxed);while(value>old&&!target.compare_exchange_weak(old,value,std::memory_order_relaxed)){} }
 void push(Frame f)noexcept{if(!active.load(std::memory_order_relaxed))return;int a,n,b,m;fifo.prepareToWrite(1,a,n,b,m);if(n){data[size_t(a)]=f;fifo.finishedWrite(1);}}
 bool pop(Frame& f)noexcept{int a,n,b,m;fifo.prepareToRead(1,a,n,b,m);if(!n)return false;f=data[size_t(a)];fifo.finishedRead(1);return true;}
};
}
