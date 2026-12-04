#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
namespace revenant {
struct AnalysisFrame {float in=0,out=0,chorus=0,flange=0,trem=1,echo=0,velvet=0,wraith=0;};
// Single audio producer / single editor consumer. Overflow drops visuals, never audio.
struct Analysis {
 static constexpr int capacity=16384;
 juce::AbstractFifo fifo{capacity};std::array<AnalysisFrame,capacity> frames{};
 std::atomic<bool> active{false};std::atomic<double> rate{48000};
 std::atomic<float> input{0},output{0},echo{0};
 std::atomic<float> delayMs{420},tremHz{4.6f};std::atomic<bool> synced{false};
 static void peak(std::atomic<float>& target,float v) noexcept {auto old=target.load(std::memory_order_relaxed);while(v>old&&!target.compare_exchange_weak(old,v,std::memory_order_relaxed)){} }
 void push(const AnalysisFrame& f) noexcept {if(!active.load(std::memory_order_relaxed))return;int a,n,b,m;fifo.prepareToWrite(1,a,n,b,m);if(n){frames[size_t(a)]=f;fifo.finishedWrite(1);}}
 bool pop(AnalysisFrame& f) noexcept {int a,n,b,m;fifo.prepareToRead(1,a,n,b,m);if(!n)return false;f=frames[size_t(a)];fifo.finishedRead(1);return true;}
};
}
