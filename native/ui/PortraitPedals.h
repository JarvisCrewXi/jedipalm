#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
namespace jedipalm {
// Reuse the registered artwork coordinates and real controls, including their
// perspective transforms. Audio parameters and their attachments are untouched.
class PortraitPedals {
public:
 explicit PortraitPedals(int firstRow,int total=5):topCount(firstRow),pedalCount(total){}
 juce::AffineTransform tile(int i) const {
  const bool top=i<topCount;const int count=top?topCount:pedalCount-topCount;
  const int column=top?i:i-topCount;
  const float x=(1000.f-(count*296.4f+(count-1)*22.f))*.5f+column*318.4f;
  return juce::AffineTransform::translation(-float(20+312*i),-205.f)
   .scaled(.95f).translated(x,top?150.f:635.f);
 }
 juce::AffineTransform header()const{return juce::AffineTransform::scale(1000.f/(40+312.f*pedalCount));}
 juce::AffineTransform footer()const{return header().translated(0,pedalCount==6?740:675);}
 juce::AffineTransform overlay()const{return header().translated(0,270);}
 void capture(juce::Component& surface){
  for(auto* c:surface.getChildren())items.push_back({c,c->getTransform(),c->getBounds()});
 }
 void apply(bool modal=false){
  for(auto& item:items){item.component->setBounds(item.bounds);auto p=item.bounds.toFloat().getCentre();
   auto t=modal?overlay():p.y<190?header():p.y<718&&p.x>=20&&p.x<float(20+312*pedalCount)?tile(juce::jlimit(0,pedalCount-1,int((p.x-20)/312))):footer();
   item.component->setTransform(item.original.followedBy(t));
  }
 }
 template<class Paint> void paint(juce::Graphics& g,Paint draw,const juce::Image& background,bool modal=false)const{
  g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);g.drawImage(background,juce::Rectangle<float>(0,0,1000,1194));
  if(modal){g.addTransform(overlay());draw(g,true);return;}
  auto region=[&](juce::Rectangle<float> source,juce::AffineTransform t,bool artwork=true){
   juce::Graphics::ScopedSaveState saved(g);
   g.reduceClipRegion(source.transformedBy(t).getSmallestIntegerContainer());
   g.addTransform(t);draw(g,artwork);
  };
  for(int i=0;i<pedalCount;++i)region({float(20+312*i),205,312,i<topCount?480.f:513.f},tile(i),false);
  region({0,pedalCount==5?703.f:718.f,float(40+312*pedalCount),pedalCount==5?137.f:122.f},footer(),false);
 }
 juce::Point<float> toSource(juce::Point<float> p)const{
  for(int i=0;i<pedalCount;++i){auto t=tile(i);auto source=p.transformedBy(t.inverted());if(juce::Rectangle<float>(float(20+312*i),205,312,513).contains(source))return source;}
  return p.transformedBy(header().inverted());
 }
private:
 struct Item{juce::Component* component;juce::AffineTransform original;juce::Rectangle<int> bounds;};
 std::vector<Item> items;int topCount,pedalCount;
};
}
