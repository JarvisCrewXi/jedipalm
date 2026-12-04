#include "EqDisplay.h"
#include "../ui/Readable.h"
using namespace lifeblood;
namespace {const juce::Colour teal(0xff4de1c7),lime(0xffc8fa6b),grey(0xff758d93),white(0xffe2eeea);const std::array<juce::Colour,5> colours{juce::Colour(0xffc9ef73),juce::Colour(0xffe2c971),juce::Colour(0xff49dfb1),juce::Colour(0xff62c6e5),juce::Colour(0xffc3acf4)};}
LifebloodEqDisplay::LifebloodEqDisplay(LifebloodProcessor& p,LifebloodSpectrum& s):processor(p),spectrum(s){setName("Five band parametric equalizer");setWantsKeyboardFocus(true);setTooltip("Drag a numbered band: left/right = frequency, up/down = gain. Wheel = Q (slope on outer shelves). Shift = fine. Double-click = reset band. Arrow keys adjust selected band. Grey is EQ input, teal is EQ output, amber is removed energy. Stereo power spectrum, dBFS; curve uses dB gain.");}
float LifebloodEqDisplay::value(int i)const{return processor.state.getRawParameterValue(parameters[size_t(i)].id)->load();}
juce::Rectangle<float> LifebloodEqDisplay::plot()const{return getLocalBounds().toFloat().reduced(large?44.f:glass?12.f:13.f,large?42.f:glass?9.f:21.f);}
juce::Point<float> LifebloodEqDisplay::node(int i)const{auto r=plot();return {r.getX()+float(std::log(value(Freq1+i)/20.)/std::log(1000.))*r.getWidth(),r.getCentreY()-value(eqGains[size_t(i)])*r.getHeight()/36};}
float LifebloodEqDisplay::gainAt(double hz)const{if(processor.state.getRawParameterValue("eqOn")->load()<.5f)return 0;double magnitude=1;for(int i=0;i<5;++i){EqBand b;b.setParametric(i==0?0:i==4?2:1,spectrum.rate,value(Freq1+i),value(eqGains[size_t(i)]),value(Q1+i));magnitude*=b.magnitude(hz,spectrum.rate);}return float(20*std::log10(std::max(magnitude,1e-8)));}
void LifebloodEqDisplay::paint(juce::Graphics& g){
 if(glass&&!large){paintGlass(g);return;}
 if(processor.state.getRawParameterValue("eqOn")->load()<.5f||processor.state.getRawParameterValue("bypass")->load()>.5f){g.setColour(juce::Colours::black);g.fillRoundedRectangle(getLocalBounds().toFloat(),4);return;}
auto r=plot();g.setColour(juce::Colour(0xff061014));g.fillRoundedRectangle(getLocalBounds().toFloat(),4);g.setFont(juce::FontOptions(large?13.f:9.f));
 for(float hz:{20.f,50.f,100.f,200.f,500.f,1000.f,2000.f,5000.f,10000.f,20000.f}){float x=r.getX()+std::log(hz/20.f)/std::log(1000.f)*r.getWidth();g.setColour(grey.withAlpha(.15f));g.drawVerticalLine(int(x),r.getY(),r.getBottom());if(large||int(hz)==100||int(hz)==1000||int(hz)==10000){g.setColour(grey);g.drawText(hz>=1000?juce::String(int(hz/1000))+"k":juce::String(int(hz)),int(x)-20,int(r.getBottom()+3),40,15,juce::Justification::centred);}}
 for(int db:{-12,-6,0,6,12}){float y=r.getCentreY()-db*r.getHeight()/36;g.setColour(grey.withAlpha(db==0?.32f:.12f));g.drawHorizontalLine(int(y),r.getX(),r.getRight());if(large){g.setColour(grey);g.drawText(juce::String(db),0,int(y)-8,37,16,juce::Justification::centredRight);}}
 // Both spectra use the same fixed dBFS scale. Removed energy is the area between them.
 juce::Path input,output,response;const int pixels=std::max(2,int(r.getWidth()));std::vector<juce::Point<float>> inPoints,outPoints;inPoints.reserve(size_t(pixels+1));outPoints.reserve(size_t(pixels+1));
 std::array<EqBand,5> displayBands;for(int i=0;i<5;++i)displayBands[size_t(i)].setParametric(i==0?0:i==4?2:1,spectrum.rate,value(Freq1+i),value(eqGains[size_t(i)]),value(Q1+i));const bool enabled=processor.state.getRawParameterValue("eqOn")->load()>.5f;
 for(int x=0;x<=pixels;++x){double hz=20*std::pow(1000.,double(x)/pixels);float px=r.getX()+float(x)*r.getWidth()/pixels;float a=r.getBottom()-juce::jlimit(0.f,1.f,(spectrum.dbAt(hz,false)+90)/90)*r.getHeight(),b=r.getBottom()-juce::jlimit(0.f,1.f,(spectrum.dbAt(hz,true)+90)/90)*r.getHeight();inPoints.push_back({px,a});outPoints.push_back({px,b});double responseGain=1;if(enabled)for(const auto& band:displayBands)responseGain*=band.magnitude(hz,spectrum.rate);float y=juce::jlimit(r.getY(),r.getBottom(),r.getCentreY()-float(20*std::log10(std::max(responseGain,1e-8)))*r.getHeight()/36);if(x==0)response.startNewSubPath(px,y);else response.lineTo(px,y);}
 const auto fill=[&](juce::Path& path,const std::vector<juce::Point<float>>& pts,juce::Colour colour){path.startNewSubPath(r.getX(),r.getBottom());for(auto point:pts)path.lineTo(point);path.lineTo(r.getRight(),r.getBottom());path.closeSubPath();g.setColour(colour);g.fillPath(path);};
 fill(input,inPoints,grey.withAlpha(.27f));fill(output,outPoints,teal.withAlpha(.20f));
 for(int x=1;x<=pixels;++x)if(outPoints[size_t(x)].y>inPoints[size_t(x)].y){juce::Path cut;cut.startNewSubPath(inPoints[size_t(x-1)]);cut.lineTo(inPoints[size_t(x)]);cut.lineTo(outPoints[size_t(x)]);cut.lineTo(outPoints[size_t(x-1)]);cut.closeSubPath();g.setColour(juce::Colour(0xffe2b56d).withAlpha(.48f));g.fillPath(cut);}
 g.setColour(teal.withAlpha(.65f));juce::Path trace;for(size_t i=0;i<outPoints.size();++i)if(i==0)trace.startNewSubPath(outPoints[i]);else trace.lineTo(outPoints[i]);g.strokePath(trace,juce::PathStrokeType(1));
 g.setColour(lime);g.strokePath(response,juce::PathStrokeType(large?2.f:1.4f));
 for(int i=0;i<5;++i){auto n=node(i);float radius=large?9.f:6.f;g.setColour(colours[size_t(i)].withAlpha(i==selected?.20f:.07f));g.fillEllipse(n.x-radius-5,n.y-radius-5,(radius+5)*2,(radius+5)*2);g.setColour(colours[size_t(i)]);g.fillEllipse(n.x-radius,n.y-radius,radius*2,radius*2);g.setColour(juce::Colour(0xff061014));g.setFont(juce::FontOptions(large?12.f:9.f));g.drawText(juce::String(i+1),int(n.x-radius),int(n.y-radius),int(radius*2),int(radius*2),juce::Justification::centred);}
 g.setColour(grey);g.setFont(juce::FontOptions(large?13.f:9.f));if(processor.state.getRawParameterValue("eqOn")->load()<.5f)g.drawText("EQ BYPASSED",8,2,getWidth()-16,17,juce::Justification::centredLeft);else {const float cell=large?90.f:57.f;for(int i=0;i<3;++i){g.setColour(i==0?grey:i==1?teal:juce::Colour(0xffe2b56d));g.fillEllipse(9+cell*i,8,4,4);g.drawText(i==0?"INPUT":i==1?"OUTPUT":"CUT",int(18+cell*i),2,int(cell-15),17,juce::Justification::centredLeft);}}

 if(large){g.setColour(grey);g.drawText("EQ dB",0,24,62,15,juce::Justification::centred);for(int db:{0,-30,-60,-90}){float y=r.getY()-db*r.getHeight()/90;g.drawText(juce::String(db),int(r.getRight()+4),int(y)-8,36,16,juce::Justification::centredLeft);}g.drawText("SPECTRUM   0 to -90 dBFS",getWidth()-280,4,264,20,juce::Justification::centredRight);g.setColour(white);g.drawText("Band "+juce::String(selected+1)+"   "+juce::String(value(Freq1+selected),0)+" Hz   "+juce::String(value(eqGains[size_t(selected)]),1)+" dB   "+(selected==0||selected==4?"Slope ":"Q ")+juce::String(value(Q1+selected),2),8,getHeight()-22,getWidth()-16,20,juce::Justification::centred);}
}
// The screen version: the board's glass is the background, and only the curve,
// the bands and a quiet spectrum are lit, the way the screen is printed.
void LifebloodEqDisplay::paintGlass(juce::Graphics& g){
 if(processor.state.getRawParameterValue("eqOn")->load()<.5f||processor.state.getRawParameterValue("bypass")->load()>.5f)return;
 const juce::Colour accent(0xffc3f276),dark(0xff081110),amber(0xfff6b45e);
 const auto r=plot();const auto x=[&](double hz){return r.getX()+float(std::log(hz/20.)/std::log(1000.))*r.getWidth();};
 for(double hz:{50.,100.,200.,500.,1000.,2000.,5000.,10000.}){const bool decade=hz==100.||hz==1000.||hz==10000.;g.setColour(accent.withAlpha(decade?.09f:.04f));g.drawVerticalLine(juce::roundToInt(x(hz)),r.getY(),r.getBottom());}
 g.setColour(accent.withAlpha(.16f));g.drawHorizontalLine(juce::roundToInt(r.getCentreY()),r.getX(),r.getRight());
 // What arrives, what leaves, and what the cuts take away, kept faint.
 const int pixels=std::max(2,int(r.getWidth()));juce::Path input,output,response;std::vector<juce::Point<float>> before,after;before.reserve(size_t(pixels+1));after.reserve(size_t(pixels+1));
 std::array<EqBand,5> bands;for(int i=0;i<5;++i)bands[size_t(i)].setParametric(i==0?0:i==4?2:1,spectrum.rate,value(Freq1+i),value(eqGains[size_t(i)]),value(Q1+i));
 for(int i=0;i<=pixels;++i){const double hz=20*std::pow(1000.,double(i)/pixels);const float px=r.getX()+float(i)*r.getWidth()/float(pixels);
  before.push_back({px,r.getBottom()-juce::jlimit(0.f,1.f,(spectrum.dbAt(hz,false)+90)/90)*r.getHeight()});after.push_back({px,r.getBottom()-juce::jlimit(0.f,1.f,(spectrum.dbAt(hz,true)+90)/90)*r.getHeight()});
  double gain=1;for(const auto& b:bands)gain*=b.magnitude(hz,spectrum.rate);
  const float y=juce::jlimit(r.getY(),r.getBottom(),r.getCentreY()-float(20*std::log10(std::max(gain,1e-8)))*r.getHeight()/36);if(i==0)response.startNewSubPath(px,y);else response.lineTo(px,y);}
 const auto fill=[&](juce::Path& path,const std::vector<juce::Point<float>>& points,juce::Colour colour){path.startNewSubPath(r.getX(),r.getBottom());for(auto p:points)path.lineTo(p);path.lineTo(r.getRight(),r.getBottom());path.closeSubPath();g.setColour(colour);g.fillPath(path);};
 fill(input,before,juce::Colour(0xff9fb3ae).withAlpha(.13f));fill(output,after,accent.withAlpha(.09f));
 for(size_t i=1;i<after.size();++i)if(after[i].y>before[i].y){juce::Path cut;cut.startNewSubPath(before[i-1]);cut.lineTo(before[i]);cut.lineTo(after[i]);cut.lineTo(after[i-1]);cut.closeSubPath();g.setColour(amber.withAlpha(.3f));g.fillPath(cut);}
 g.setColour(accent.withAlpha(.3f));g.strokePath(response,juce::PathStrokeType(4.f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 g.setColour(accent);g.strokePath(response,juce::PathStrokeType(1.6f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 const auto font=jedipalm::readable(face?juce::Font(juce::FontOptions(face).withPointHeight(6.4f)):juce::Font(juce::FontOptions(7.f)));
 for(int i=0;i<5;++i){const auto n=node(i);const bool chosen=i==selected;const float radius=chosen?8.5f:6.5f;   // room for the band number at its 3.6 size
  if(chosen){g.setColour(accent.withAlpha(.18f));g.fillEllipse(juce::Rectangle<float>(radius*2+8,radius*2+8).withCentre(n));}
  g.setColour(chosen?accent:dark);g.fillEllipse(juce::Rectangle<float>(radius*2,radius*2).withCentre(n));
  g.setColour(accent);g.drawEllipse(juce::Rectangle<float>(radius*2,radius*2).withCentre(n),1.2f);
  g.setColour(chosen?dark:accent);g.setFont(font);g.drawText(juce::String(i+1),juce::Rectangle<float>(radius*2,radius*2).withCentre(n.translated(0,.3f)),juce::Justification::centred,false);}
}
void LifebloodEqDisplay::select(int i){finish();selected=juce::jlimit(0,4,i);if(onSelection)onSelection(selected);repaint();}
void LifebloodEqDisplay::set(int i,float v,bool gesture){auto* p=processor.state.getParameter(parameters[size_t(i)].id);if(gesture)p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(parameters[size_t(i)].lo,parameters[size_t(i)].hi,v)));if(gesture)p->endChangeGesture();}
void LifebloodEqDisplay::mouseDown(const juce::MouseEvent& e){float best=1e9f;int closest=selected;for(int i=0;i<5;++i){float d=node(i).getDistanceFrom(e.position);if(d<best){best=d;closest=i;}}select(closest);if(best>(large?32:22))return;dragging=true;startMouse=e.position;startHz=value(Freq1+selected);startGain=value(eqGains[size_t(selected)]);for(int id:{Freq1+selected,eqGains[size_t(selected)]})processor.state.getParameter(parameters[size_t(id)].id)->beginChangeGesture();}
void LifebloodEqDisplay::mouseDrag(const juce::MouseEvent& e){if(!dragging)return;auto r=plot();auto d=e.position-startMouse;float fine=e.mods.isShiftDown()?.15f:1.f;set(Freq1+selected,startHz*std::pow(1000.f,d.x* fine/r.getWidth()));set(eqGains[size_t(selected)],startGain-d.y*fine*36/r.getHeight());repaint();}
void LifebloodEqDisplay::finish(){if(dragging){for(int id:{Freq1+selected,eqGains[size_t(selected)]})processor.state.getParameter(parameters[size_t(id)].id)->endChangeGesture();dragging=false;}}
void LifebloodEqDisplay::mouseUp(const juce::MouseEvent&){finish();}
void LifebloodEqDisplay::mouseDoubleClick(const juce::MouseEvent&){finish();for(int id:{Freq1+selected,eqGains[size_t(selected)],Q1+selected})set(id,parameters[size_t(id)].initial,true);repaint();}
void LifebloodEqDisplay::mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails& d){set(Q1+selected,value(Q1+selected)*std::pow(2.f,d.deltaY),true);repaint();}
bool LifebloodEqDisplay::keyPressed(const juce::KeyPress& k){const int key=k.getKeyCode();if(key==juce::KeyPress::leftKey||key==juce::KeyPress::rightKey){set(Freq1+selected,value(Freq1+selected)*(key==juce::KeyPress::leftKey?.97f:1.03f),true);return true;}if(key==juce::KeyPress::upKey||key==juce::KeyPress::downKey){set(eqGains[size_t(selected)],value(eqGains[size_t(selected)])+(key==juce::KeyPress::upKey?.1f:-.1f),true);return true;}return false;}
