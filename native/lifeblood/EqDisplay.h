#pragma once
#include "Processor.h"
struct LifebloodSpectrum {
 static constexpr int size=2048,bins=1024;
 juce::dsp::FFT fft{11};juce::dsp::WindowingFunction<float> window{size,juce::dsp::WindowingFunction<float>::hann};
 std::array<std::array<float,size>,4> ring{};std::array<float,size*2> work{};
 std::array<float,bins> before{},after{};int position=0,received=0;double rate=48000;bool ready=false;
 LifebloodSpectrum(){before.fill(-100);after.fill(-100);}
 void push(const lifeblood::AnalysisFrame& f){ring[0][size_t(position)]=f.inL;ring[1][size_t(position)]=f.inR;ring[2][size_t(position)]=f.outL;ring[3][size_t(position)]=f.outR;position=(position+1)%size;++received;}
 void update(){if(received<size/2)return;received=0;std::array<float,bins> a{},b{};
  for(int c=0;c<4;++c){work.fill(0);for(int i=0;i<size;++i)work[size_t(i)]=ring[size_t(c)][size_t((position+i)%size)];window.multiplyWithWindowingTable(work.data(),size);fft.performFrequencyOnlyForwardTransform(work.data());for(int k=0;k<bins;++k){const float v=work[size_t(k)]*(4.f/size);(c<2?a:b)[size_t(k)]+=v*v*.5f;}}
  for(int k=0;k<bins;++k){float x=10*std::log10(std::max(a[size_t(k)],1e-10f)),y=10*std::log10(std::max(b[size_t(k)],1e-10f));before[size_t(k)]=x>before[size_t(k)]?x:before[size_t(k)]*.75f+x*.25f;after[size_t(k)]=y>after[size_t(k)]?y:after[size_t(k)]*.75f+y*.25f;}ready=true;
 }
 float dbAt(double hz,bool output)const{const float k=float(hz*size/rate);const int a=juce::jlimit(1,bins-2,int(k));const auto& v=output?after:before;return v[size_t(a)]+juce::jlimit(0.f,1.f,k-a)*(v[size_t(a+1)]-v[size_t(a)]);}
};
class LifebloodEqDisplay:public juce::Component,public juce::SettableTooltipClient{
public:
 LifebloodEqDisplay(LifebloodProcessor&,LifebloodSpectrum&);
 ~LifebloodEqDisplay()override{finish();}
 void paint(juce::Graphics&)override;void mouseDown(const juce::MouseEvent&)override;void mouseDrag(const juce::MouseEvent&)override;void mouseUp(const juce::MouseEvent&)override;void mouseDoubleClick(const juce::MouseEvent&)override;void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&)override;bool keyPressed(const juce::KeyPress&)override;
 std::function<void(int)> onSelection;int selected=2;bool large=false;
 // V3: drawn into the equalizer's screen, over the glass printed in the board.
 bool glass=false;juce::Typeface::Ptr face;
 juce::Rectangle<float> plot()const;juce::Point<float> node(int)const;void select(int);float gainAt(double)const;
private:LifebloodProcessor& processor;LifebloodSpectrum& spectrum;bool dragging=false;juce::Point<float> startMouse;float startHz=0,startGain=0;
 void set(int,float,bool gesture=false);float value(int)const;void finish();void paintGlass(juce::Graphics&);
};
