#include "AmpArtwork.h"
#include <iostream>
#include <vector>
#include <algorithm>
#include <stdexcept>
#include <cmath>
#include <limits>

int main() {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    try {
        const auto start=juce::Time::getMillisecondCounterHiRes();
        AmpArtwork first;
        const auto cold=juce::Time::getMillisecondCounterHiRes()-start;
        AmpArtwork second;
        check(first.sharedImageIdentity()==second.sharedImageIdentity(),"Editors did not share the atlas");
        first.setSize(440,360);
        const auto snapshot=[&]{return first.createComponentSnapshot(first.getLocalBounds());};
        const auto equal=[](const juce::Image& a,const juce::Image& b){
            juce::Image::BitmapData x(a,juce::Image::BitmapData::readOnly),y(b,juce::Image::BitmapData::readOnly);
            for(int row=0;row<a.getHeight();++row)
                for(int col=0;col<a.getWidth();++col)
                    if(x.getPixelColour(col,row)!=y.getPixelColour(col,row))return false;
            return true;
        };
        auto initial=snapshot();
        check(AmpArtwork::decodedImageBytes()<40*1024*1024,"Four-channel artwork cache exceeded 40 MiB");
        check(initial.getPixelAt(220,180).getAlpha()>0,"Rendered amp is missing");
        check(!first.getWantsKeyboardFocus(),"Still artwork should not take keyboard focus");
        first.repaint();juce::Timer::callPendingTimersSynchronously();
        check(equal(initial,snapshot()),"Still artwork changed between repaints");
        first.setHighGainChannel(true);auto pink=snapshot();
        check(!equal(initial,pink),"CH3 did not change the artwork");
        first.repaint();juce::Timer::callPendingTimersSynchronously();
        check(equal(pink,snapshot()),"CH3 artwork animates between repaints");
        check(!second.isHighGainChannel(),"Channel selection leaked into another editor");
        first.setHighGainChannel(false);check(equal(initial,snapshot()),"CH2 artwork was not restored exactly");
        first.setTubeLevels(0,0);
        check(equal(initial,snapshot()),"Zero settings removed or changed the baseline glow");
        first.setTubeLevels(1,0);
        check(first.tubeLevels()[0]>0 && first.tubeLevels()[0]<1,"Tube change did not smooth");
        const auto settle=[&](float drive,float boost){for(int i=0;i<40;++i)first.setTubeLevels(drive,boost);};
        settle(1,0);auto left=snapshot();
        settle(0,1);auto right=snapshot();
        settle(1,1);auto both=snapshot();
        const auto changedHalf=[&](const juce::Image& a,const juce::Image& b,bool rightHalf){
            int count=0;for(int y=0;y<a.getHeight();++y)
                for(int x=rightHalf?a.getWidth()/2:0;x<(rightHalf?a.getWidth():a.getWidth()/2);++x)
                    count+=a.getPixelAt(x,y)!=b.getPixelAt(x,y);
            return count;
        };
        check(changedHalf(initial,left,false)>100 && changedHalf(initial,left,true)==0,"Drive glow crossed into right pair");
        check(changedHalf(initial,right,true)>100 && changedHalf(initial,right,false)==0,"Boost glow crossed into left pair");
        check(changedHalf(left,both,false)==0 && changedHalf(right,both,true)==0,"Tube pairs interfered with each other");
        const auto warmth=[](const juce::Image& image,bool rightHalf){
            long total=0;for(int y=0;y<image.getHeight();++y)
                for(int x=rightHalf?image.getWidth()/2:0;x<(rightHalf?image.getWidth():image.getWidth()/2);++x) {
                    const auto pixel=image.getPixelAt(x,y);total+=int(pixel.getRed())-int(pixel.getBlue());
                }
            return total;
        };
        check(warmth(left,false)-warmth(initial,false)>30000,"Drive glow is too subtle at normal display size");
        check(warmth(right,true)-warmth(initial,true)>30000,"Boost glow is too subtle at normal display size");
        check(second.tubeLevels()[0]==0 && second.tubeLevels()[1]==0,"Glow leaked between editors");
        check(equal(both,snapshot()),"Settled tube glow is unstable");
        first.setHighGainChannel(true);auto hotPink=snapshot();
        settle(0,0);auto lowPink=snapshot();
        check(!equal(hotPink,lowPink),"CH3 tube glow did not respond");
        first.setHighGainChannel(false);
        check(equal(initial,snapshot()),"Baseline warmth did not return exactly");
        for(int channel:{2,3}){first.setChannel(channel);settle(0,0);auto low=snapshot();settle(1,1);check(!equal(low,snapshot()),"New channel tube glow did not respond");check(!equal(low,initial),"New channel colour did not change");}
        settle(-1,2);check(first.tubeLevels()[0]==0 && first.tubeLevels()[1]==1,"Glow bounds failed");
        settle(1,1); // Benchmark the maximum drawing workload.
        std::cout<<"Shared image MiB: "<<double(AmpArtwork::decodedImageBytes())/(1024*1024)
                 <<"; first decode ms: "<<cold<<"\n";
        for(const int width:{440,660}) {
            const int height=width*180/220;first.setSize(width,height);
            juce::Image target(juce::Image::ARGB,width,height,true,juce::SoftwareImageType());
            std::vector<double> samples;samples.reserve(600);
            for(int i=0;i<620;++i) {
                const auto t=juce::Time::getMillisecondCounterHiRes();
                {juce::Graphics g(target);g.fillAll(juce::Colour(0xff141a11));first.paint(g);}
                if(i>=20)samples.push_back(juce::Time::getMillisecondCounterHiRes()-t);
            }
            double sum=0;for(auto t:samples)sum+=t;std::sort(samples.begin(),samples.end());
            std::cout<<width<<" x "<<height<<" software draw: mean "<<sum/samples.size()
                     <<" ms; p95 "<<samples[570]<<" ms; max "<<samples.back()<<" ms\n";
        }
        std::cout<<"PASS: shared cache, independent smoothed tube glow, baseline warmth, both channels, stable repaints; software drawing benchmark complete\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<"\n";return 1;}
}
