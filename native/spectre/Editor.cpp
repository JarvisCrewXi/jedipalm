#include "../ui/Readable.h"
#include "../ui/UserDataPaths.h"
#include "Editor.h"
#include "SpectreArt.h"
#include <complex>
using namespace spectre;
namespace L=spectre::layout;
namespace {
const juce::Colour white(0xffe2eeea),muted(0xff8aa3a4),ink(0xff071214),teal(0xff63d2d6),amber(0xfff6b45e);
constexpr std::array<const char*,3> pedalSwitch{"swellOn","shiftOn","filterOn"};
constexpr int bansheePedal=0,doppelPedal=1,phantomPedal=2;
// Board labels are Oxanium SemiBold at a CSS pixel size with letter-spacing in
// pixels; JUCE wants the spacing as a fraction of the font's height.
juce::Font font(float points,float spacing=0){
 static auto face=juce::Typeface::createSystemTypefaceFor(SpectreArt::oxaniumsemibold_ttf,SpectreArt::oxaniumsemibold_ttfSize);
 const juce::Font f(juce::FontOptions(face).withPointHeight(jedipalm::readableSize(points)));
 return f.withExtraKerningFactor(spacing/f.getHeight());
}
int parameterIndex(const char* id){for(int i=0;i<Count;++i)if(juce::String(parameters[size_t(i)].id)==id)return i;jassertfalse;return 0;}
juce::String valueText(int i,double value){
 const auto& info=parameters[size_t(i)];const auto unit=juce::String::fromUTF8(info.unit);
 if(i==Interval||i==Detune)return (value>0?"+":"")+juce::String(juce::roundToInt(value))+unit;
 return juce::String(value,info.step<1&&i!=SwellMix&&i!=SwellGlass&&i!=SwellMin&&i!=ShiftMix&&i!=ShiftTone?1:0)+unit;
}
juce::Rectangle<float> box(const L::Box& b){return {b.x,b.y,b.w,b.h};}
const juce::String dot=juce::String::fromUTF8(" \xc2\xb7 ");
// DOPPEL's interval as a player says it.
juce::String intervalName(int semitones){
 static const char* names[]={"UNISON","MINOR 2ND","WHOLE STEP","MINOR 3RD","MAJOR 3RD","FOURTH","TRITONE","FIFTH","MINOR 6TH","MAJOR 6TH","MINOR 7TH","MAJOR 7TH","OCTAVE"};
 const int a=std::abs(semitones);if(a==0)return names[0];
 const juce::String name=a==24?"TWO OCTAVES":a>12?juce::String(names[a-12])+" + OCT":juce::String(names[a]);
 return name+(semitones>0?" UP":" DOWN");
}

// Seven-segment digits: the same polygons as segPolys in board.html, so a
// lit segment lands exactly on the ghost one printed in the plate.
juce::Path segmentDigit(float x,float y,float w,float h,char ch,bool point){
 static const std::map<char,const char*> digits{{'0',"abcdef"},{'1',"bc"},{'2',"abdeg"},{'3',"abcdg"},{'4',"bcfg"},{'5',"acdfg"},{'6',"acdefg"},{'7',"abc"},{'8',"abcdefg"},{'9',"abcdfg"},{'-',"g"}};
 const float t=w*L::segThick,g=w*L::segGap;
 const auto at=[&](float px,float py){return juce::Point<float>(x+px+L::segSlant*(h-py),y+py);};
 const auto poly=[&](std::initializer_list<std::pair<float,float>> points){juce::Path p;bool first=true;for(auto [px,py]:points){if(first)p.startNewSubPath(at(px,py));else p.lineTo(at(px,py));first=false;}p.closeSubPath();return p;};
 const auto across=[&](float x0,float x1,float yy){return poly({{x0,yy},{x0+t/2,yy-t/2},{x1-t/2,yy-t/2},{x1,yy},{x1-t/2,yy+t/2},{x0+t/2,yy+t/2}});};
 const auto down=[&](float xx,float y0,float y1){return poly({{xx,y0},{xx+t/2,y0+t/2},{xx+t/2,y1-t/2},{xx,y1},{xx-t/2,y1-t/2},{xx-t/2,y0+t/2}});};
 juce::Path out;
 const auto it=digits.find(ch);const juce::String lit=it==digits.end()?"":it->second;
 if(lit.containsChar('a'))out.addPath(across(t/2+g,w-t/2-g,t/2));
 if(lit.containsChar('b'))out.addPath(down(w-t/2,t/2+g,h/2-g));
 if(lit.containsChar('c'))out.addPath(down(w-t/2,h/2+g,h-t/2-g));
 if(lit.containsChar('d'))out.addPath(across(t/2+g,w-t/2-g,h-t/2));
 if(lit.containsChar('e'))out.addPath(down(t/2,h/2+g,h-t/2-g));
 if(lit.containsChar('f'))out.addPath(down(t/2,t/2+g,h/2-g));
 if(lit.containsChar('g'))out.addPath(across(t/2+g,w-t/2-g,h/2));
 if(point)out.addEllipse(juce::Rectangle<float>(t*1.1f,t*1.1f).withCentre({x+w+t*.7f,y+h-t/2}));
 return out;
}
void glowFill(juce::Graphics& g,const juce::Path& all,float width,juce::Colour colour){
 g.setColour(colour.withAlpha(.16f));g.strokePath(all,juce::PathStrokeType(width*.16f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 g.setColour(colour.withAlpha(.28f));g.strokePath(all,juce::PathStrokeType(width*.07f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 g.setColour(colour);g.fillPath(all);
}
// A row of digits; a '.' lights the decimal point of the digit before it.
void segments(juce::Graphics& g,const L::Digits& d,float ox,float oy,const juce::String& text,juce::Colour colour){
 juce::Path all;int index=0;
 for(int k=0;k<text.length();++k){const auto ch=char(text[k]);if(ch=='.')continue;
  all.addPath(segmentDigit(ox+d.x+float(index)*d.step,oy+d.y,d.w,d.h,ch,k+1<text.length()&&text[k+1]=='.'));++index;}
 glowFill(g,all,d.w,colour);
}
// The sign cell beside the big digits: a bar for minus, a cross for plus (signMark in board.html).
void sign(juce::Graphics& g,float ox,float oy,int direction,juce::Colour colour){
 if(direction==0)return;
 const auto& c=L::signCell;const float t=L::bigDigits.w*L::segThick,cy=oy+c.y+c.h/2,x=ox+c.x+L::segSlant*c.h/2;
 juce::Path p;p.addRoundedRectangle(x,cy-t/2,c.w,t,t/2);
 if(direction>0)p.addRoundedRectangle(x+c.w/2-t/2,cy-c.w/2,t,c.w,t/2);
 glowFill(g,p,L::bigDigits.w,colour);
}
// A line of label text on a baseline, like an SVG <text>: anchor -1 start, 0 middle, 1 end.
void caption(juce::Graphics& g,const juce::String& text,float x,float baseline,float points,float spacing,juce::Colour colour,int anchor=-1){
 juce::GlyphArrangement glyphs;glyphs.addLineOfText(font(points,spacing),text,x,baseline);
 if(anchor>=0){const float width=glyphs.getBoundingBox(0,-1,true).getWidth()-spacing;glyphs.moveRangeOfGlyphs(0,-1,anchor==0?-width*.5f:-width,0);}
 g.setColour(colour);glyphs.draw(g);
}
}

SpectreLook::SpectreLook(){
 setColour(juce::PopupMenu::backgroundColourId,ink);setColour(juce::PopupMenu::textColourId,white);setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff214742));
 setColour(juce::TooltipWindow::backgroundColourId,juce::Colour(0xff173035));setColour(juce::TooltipWindow::textColourId,white);
 setColour(juce::TextEditor::backgroundColourId,ink);setColour(juce::TextEditor::textColourId,white);setColour(juce::TextEditor::highlightColourId,teal.withAlpha(.35f));
}
// The lit pointer and value arc over the knob printed in the plate (knobArc and
// knobPointer in board.html). The MODE dial has a pointer and no arc.
void SpectreLook::drawRotarySlider(juce::Graphics& g,int,int,int,int,float pos,float start,float end,juce::Slider& s){
 const auto c=s.getLocalBounds().toFloat().getCentre();const float r=float(s.getProperties()["radius"]),glow=float(s.getProperties().getWithDefault("lit",1.f));
 const auto accent=s.findColour(juce::Slider::rotarySliderFillColourId);
 const bool dial=s.getProperties().contains("dial");
 const float angle=start+(end-start)*pos;
 const juce::PathStrokeType::JointStyle curved=juce::PathStrokeType::curved;const auto round=juce::PathStrokeType::rounded;
 if(!dial&&pos>.004f){juce::Path arc;arc.addCentredArc(c.x,c.y,r+6,r+6,0,start,angle,true);
  g.setColour(accent.withAlpha(.12f*glow));g.strokePath(arc,{6.f,curved,round});
  g.setColour(accent.withAlpha(.24f*glow));g.strokePath(arc,{4.f,curved,round});
  g.setColour(accent.withAlpha(.35f+.65f*glow));g.strokePath(arc,{2.f,curved,round});}
 const juce::Point<float> u(std::sin(angle),-std::cos(angle));juce::Path pointer;pointer.startNewSubPath(c+u*(r*.16f));pointer.lineTo(c+u*(r*.64f));
 g.setColour(juce::Colours::black.withAlpha(.8f));g.strokePath(pointer,{r*.16f,curved,round});
 g.setColour(accent.withAlpha(.16f*glow));g.strokePath(pointer,{r*.32f,curved,round});
 g.setColour(accent.withAlpha(.3f*glow));g.strokePath(pointer,{r*.2f,curved,round});
 g.setColour(accent.withAlpha(.45f+.55f*glow));g.strokePath(pointer,{r*.085f,curved,round});
 g.setColour(juce::Colours::white.withAlpha(.55f*glow));g.strokePath(pointer,{r*.03f,curved,round});
}
// PHANTOM's slide switch: only the thumb is live, at the exact legend it selects.
void SpectreLook::drawLinearSlider(juce::Graphics& g,int,int,int,int,float,float,float,juce::Slider::SliderStyle,juce::Slider& s){
 const int index=juce::jlimit(0,2,juce::roundToInt(s.getValue()));
 const float x=float(s.getProperties()["x"+juce::String(index)]),y=float(s.getProperties()["trackY"]);
 g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
 g.drawImage(thumb,juce::Rectangle<float>(x-L::thumb.x,y-L::thumb.y,L::thumb.w,L::thumb.h));
}
// Footswitches and lamps are the metal printed in the plate; the editor lights them.
void SpectreLook::drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour&,bool hover,bool){
 if(hover&&bool(b.getProperties().getWithDefault("lamp",false))){g.setColour(juce::Colours::white.withAlpha(.05f));g.fillRoundedRectangle(b.getLocalBounds().toFloat().reduced(2),4);}
}

void SpectreEditor::Bypass::paintButton(juce::Graphics& g,bool over,bool down){
 jedipalm::presetFace(g,getLocalBounds().toFloat(),over,down);
 if(getToggleState()){g.setColour(amber.withAlpha(.16f));g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(1.5f),3);}
 g.setFont(juce::Font(juce::FontOptions(13)));g.setColour(getToggleState()?amber:juce::Colour(0xffd4e7e3));
 g.drawFittedText(getToggleState()?"BYPASSED":"BYPASS",getLocalBounds().reduced(6),juce::Justification::centred,1);
}

// While AUTO moves the treadle a hand on it does nothing (choose PEDAL to play it).
juce::RangedAudioParameter* SpectreEditor::Treadle::parameter()const{return processor.state.getRawParameterValue("autoSource")->load()<.5f?processor.state.getParameter("treadle"):nullptr;}
void SpectreEditor::Treadle::set(float percent){if(auto* p=parameter())p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(0.f,100.f,percent)));}
void SpectreEditor::Treadle::mouseDown(const juce::MouseEvent&){startValue=processor.state.getRawParameterValue("treadle")->load();if(auto* p=parameter())p->beginChangeGesture();}
// The whole treadle's height is the whole travel, heel to toe.
void SpectreEditor::Treadle::mouseDrag(const juce::MouseEvent& e){if(parameter())set(startValue-float(e.getDistanceFromDragStartY())*100.f/float(getHeight())*(e.mods.isShiftDown()?.25f:1.f));}
void SpectreEditor::Treadle::mouseUp(const juce::MouseEvent&){if(auto* p=parameter())p->endChangeGesture();}
void SpectreEditor::Treadle::mouseDoubleClick(const juce::MouseEvent&){if(auto* p=parameter()){p->beginChangeGesture();set(0);p->endChangeGesture();}}
void SpectreEditor::Treadle::mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails& w){
 if(auto* p=parameter()){p->beginChangeGesture();set(processor.state.getRawParameterValue("treadle")->load()+w.deltaY*(w.isReversed?-40.f:40.f));p->endChangeGesture();}
}

SpectreEditor::SpectreEditor(SpectreProcessor& p):AudioProcessorEditor(p),processor(p){
 if(jedipalm::SectionHeader::owners++==0)jedipalm::SectionHeader::heading=juce::Typeface::createSystemTypefaceFor(SpectreArt::anton_ttf,SpectreArt::anton_ttfSize);
 setLookAndFeel(&look);addAndMakeVisible(surface);surface.setInterceptsMouseClicks(false,true);surface.setBounds(0,0,int(L::width),int(L::height));
 plate=juce::ImageCache::getFromMemory(SpectreArt::plate_jpg,SpectreArt::plate_jpgSize);
 lit=juce::ImageCache::getFromMemory(SpectreArt::lit_png,SpectreArt::lit_pngSize);
 look.thumb=juce::ImageCache::getFromMemory(SpectreArt::thumb_png,SpectreArt::thumb_pngSize);
 for(size_t n=0;n<std::size(L::sprites);++n){const auto& c=L::sprites[n].cell;cells[n]=lit.getClippedImage({int(c.x),int(c.y),int(c.w),int(c.h)});}
 auto& state=p.state;

 // Knobs, each with a readout that shows while it is touched.
 for(const auto& k:L::knobs){
  const int i=parameterIndex(k.param);auto& knob=knobs[size_t(i)];auto& label=readouts[size_t(i)];const auto& info=parameters[size_t(i)];
  const juce::String pedal=k.pedal>=0?juce::String(L::pedals[k.pedal].name).toLowerCase():"";
  knob.setName((pedal.isEmpty()?juce::String():pedal.substring(0,1).toUpperCase()+pedal.substring(1)+" ")+info.name);knob.setComponentID(info.id);
  knob.setSliderStyle(juce::Slider::RotaryVerticalDrag);knob.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);
  knob.setRotaryParameters(juce::degreesToRadians(L::arcStart)+juce::MathConstants<float>::twoPi,juce::degreesToRadians(L::arcEnd)+juce::MathConstants<float>::twoPi,true);
  knob.setDoubleClickReturnValue(true,info.initial);knob.setMouseDragSensitivity(i==Interval?360:180);
  knob.setTooltip(knob.getName()+" / drag to adjust, double-click to reset");
  knob.setColour(juce::Slider::rotarySliderFillColourId,k.pedal>=0?juce::Colour(L::pedals[k.pedal].accent):teal);
  knob.getProperties().set("radius",k.r);
  knob.setBounds(juce::Rectangle<float>((k.r+9)*2,(k.r+9)*2).withCentre({k.x,k.y}).toNearestInt());
  surface.addAndMakeVisible(knob);sliders.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state,info.id,knob));
  label.setComponentID(juce::String(info.id)+".readout");
  label.setFont(font(10.5f,.6f));label.setColour(juce::Label::textColourId,white);label.setColour(juce::Label::backgroundColourId,juce::Colour(0xe0050b0c));label.setColour(juce::Label::outlineColourId,juce::Colour(0x5575dfda));label.setEditable(false,true,false);label.setJustificationType(juce::Justification::centred);
  label.onTextChange=[this,i]{auto& l=readouts[size_t(i)];if(l.getText().containsAnyOf("0123456789"))set(parameters[size_t(i)].id,float(l.getText().getDoubleValue()));};
  label.setBounds(juce::Rectangle<float>(92,18).withCentre({k.x,k.y-k.r-21}).toNearestInt());
  surface.addChildComponent(label);
 }
 knobs[SwellMix].setTooltip("Banshee Mix / how loud the ambience is. Zero is no ambience at all; your dry note is never turned down for it.");
 knobs[SwellDecay].setTooltip("Banshee Decay / how long the ambience rings, from a third of a second to ten. In BLOOM the treadle takes it from short to twice this.");
 knobs[SwellGlass].setTooltip("Banshee Glass / the ambience's colour: dark and warm down, bright and airy up. Brighter, never louder.");
 knobs[SwellMin].setTooltip("Banshee Min / where the heel sits. Zero is silence at the heel; up keeps some volume (or ambience) there, so the treadle swells from a floor.");
 knobs[Interval].setTooltip("Doppel Interval / the shifted voice, from two octaves down to two octaves up, in semitones.");
 knobs[ShiftMix].setTooltip("Doppel Mix / dry to shifted. Half is both at once, a harmony; full is the shifted voice alone.");
 knobs[Detune].setTooltip("Doppel Detune / nudges the shifted voice up to half a semitone either way. With the interval at 0 it is a doubler.");
 knobs[ShiftGlide].setTooltip("Doppel Glide / how long the voice takes to slide to the interval when you engage, change it or press RISE.");
 knobs[ShiftTone].setTooltip("Doppel Tone / darkens the shifted voice only; your dry note stays as it is.");
 knobs[FilterSens].setTooltip("Phantom Sens / how far your pick opens the filter. Zero holds it still; up, a lighter touch sweeps it all the way.");
 knobs[FilterPeak].setTooltip("Phantom Peak / the resonance: low is a soft sweep, high a vocal, quacking peak.");
 knobs[FilterResponse].setTooltip("Phantom Response / how quickly the filter closes again after each note.");
 knobs[FilterRange].setTooltip("Phantom Range / where the sweep sits: down for a deep, throaty filter, up for a bright, cutting one.");
 knobs[AutoSpeed].setTooltip("Auto Speed / with SYNC on, a note value from 2 bars to 1/32 (dotted and triplets between); off, a time from 3 s to 40 ms. In CYCLE it is one rock of the treadle; in PICK, one gesture; in SWELL, how long a note rings before it blooms; in FOLLOW, how fast it settles.");
 knobs[AutoDepth].setTooltip("Auto Depth / how far toward the toe AUTO takes the treadle.");
 knobs[AutoSens].setTooltip("Auto Sens / how light a pick AUTO hears. Turn up if soft notes are missed, down if it fires on notes still ringing. The PICK lamp on the screen lights for every pick it hears.");
 knobs[FilterMix].setTooltip("Phantom Mix / dry to filtered. Full is the classic envelope filter; lower keeps some of your plain tone under it.");

 // PHANTOM's LOW / BAND / HIGH slide switch and its DOWN button.
 for(size_t n=0;n<std::size(L::sliders);++n){
  const auto& d=L::sliders[n];auto& sl=modeSwitches[n];
  sl.setName("Phantom filter");sl.setComponentID(d.param);
  sl.setSliderStyle(juce::Slider::LinearHorizontal);sl.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);sl.setSliderSnapsToMousePosition(true);
  sl.setBounds(juce::Rectangle<float>(d.xs[0]-7,d.y-22,d.xs[d.count-1]-d.xs[0]+14,32).toNearestInt());
  sl.getProperties().set("trackY",d.y-float(sl.getY()));
  for(int j=0;j<d.count;++j)sl.getProperties().set("x"+juce::String(j),d.xs[j]-float(sl.getX()));
  sl.setMouseCursor(juce::MouseCursor::PointingHandCursor);sl.setTooltip("Filter / Low: a round, throaty sweep. Band: the vocal quack. High: thin and cutting.");
  surface.addAndMakeVisible(sl);sliders.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state,d.param,sl));
 }
 for(size_t n=0;n<std::size(L::buttons);++n){
  const auto& d=L::buttons[n];auto& b=pushes[n];b.setName("Phantom down");b.setComponentID(d.param);b.setClickingTogglesState(true);b.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  b.setTooltip("Down / turn the sweep round: the pick closes the filter and it opens as the note dies.");
  b.setBounds(juce::Rectangle<float>(d.r*2+8,d.r*2+8).withCentre({d.x,d.y}).toNearestInt());
  surface.addAndMakeVisible(b);buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,d.param,b));
 }

 // BANSHEE's MODE dial and its six lamps.
 dial.setName("Banshee mode");dial.setComponentID("swellMode");
 dial.setSliderStyle(juce::Slider::RotaryVerticalDrag);dial.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);
 dial.setRotaryParameters(juce::degreesToRadians(L::dialStart)+juce::MathConstants<float>::twoPi,juce::degreesToRadians(L::dialEnd)+juce::MathConstants<float>::twoPi,true);
 dial.setMouseDragSensitivity(240);dial.setColour(juce::Slider::rotarySliderFillColourId,juce::Colour(L::pedals[bansheePedal].accent));
 dial.getProperties().set("radius",L::dialR);dial.getProperties().set("dial",true);
 dial.setBounds(juce::Rectangle<float>((L::dialR+9)*2,(L::dialR+9)*2).withCentre({L::dialX,L::dialY}).toNearestInt());
 dial.setTooltip("Mode / what the treadle does. Volume: a volume pedal. Swell: a volume pedal whose swells bloom into a hall. Wash: the dry note stays, the treadle brings the hall in. Halo: Wash with an octave halo over it. Bloom: the treadle grows a cathedral from short to long. Freeze: rock to the toe to hold the sound. Click a lamp to pick it.");
 surface.addAndMakeVisible(dial);sliders.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state,"swellMode",dial));
 for(int i=0;i<modeCount;++i){
  auto& b=modeLamps[size_t(i)];b.getProperties().set("lamp",true);b.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  b.setName(juce::String("Banshee ")+modeTitles[size_t(i)]);b.setComponentID("swellMode."+juce::String(i));b.setTooltip(juce::String(L::modeTitles[i]).toLowerCase());
  b.setBounds(box(L::sprite("banshee.mode."+std::to_string(i))->at).toNearestInt());
  b.onClick=[this,i]{set("swellMode",float(i));};
  surface.addAndMakeVisible(b);
 }

 // Footswitches: ENGAGE and STEADY latch; RISE acts only while held.
 for(size_t n=0;n<std::size(L::stomps);++n){
  const auto& d=L::stomps[n];auto& b=stomps[n];const juce::String pedal=L::pedals[d.pedal].name;
  b.setBounds(juce::Rectangle<float>(d.r*2,d.r*2).withCentre({d.x,d.y}).toNearestInt());b.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  if(d.kind==0){b.setName(pedal.substring(0,1)+pedal.substring(1).toLowerCase()+" engage");b.setComponentID(pedalSwitch[size_t(d.pedal)]);b.setClickingTogglesState(true);
   buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,pedalSwitch[size_t(d.pedal)],b));}
  else if(d.kind==1){b.setName("Banshee steady");b.setComponentID("swellSteady");b.setClickingTogglesState(true);
   b.setTooltip("Steady / latch: Banshee stays at full, ignoring the treadle and AUTO (no swells, no cycling, no picks), its ambience set by MIX alone. Phantom's wah still follows the treadle. In FREEZE it keeps the ambience full and open; switch it off to freeze from the toe.");
   buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,"swellSteady",b));}
  else if(d.kind==3){b.setName("Phantom wah");b.setComponentID("filterWah");b.setClickingTogglesState(true);
   b.setTooltip("Wah / Banshee's treadle (or your expression pedal) moves the filter, a wah; your pick still pushes it as far as SENS allows.");
   buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,"filterWah",b));}
  else{b.setName("Doppel rise");b.setComponentID("doppelRise");b.setTooltip("Rise / hold to glide up to the interval with Doppel off, or back to unison with it on. GLIDE sets how fast.");
   b.onStateChange=[this,&b]{processor.riseHeld=b.isDown();};}
  surface.addAndMakeVisible(b);
 }

 // The treadle.
 treadle.setName("Banshee treadle");treadle.setComponentID("treadle");treadle.setBounds(box(L::treadle).toNearestInt());
 treadle.setHelpText("Drag up toward the toe; double-click for the heel");surface.addAndMakeVisible(treadle);

 // AUTO: SHAPE, the five sources, SYNC, TAP and EXP (click, then move a pedal: its CC becomes the treadle).
 {const auto& k=L::shapeKnob;
  shapeDial.setName("Auto shape");shapeDial.setComponentID("autoShape");
  shapeDial.setSliderStyle(juce::Slider::RotaryVerticalDrag);shapeDial.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);
  shapeDial.setRotaryParameters(juce::degreesToRadians(L::arcStart)+juce::MathConstants<float>::twoPi,juce::degreesToRadians(L::arcEnd)+juce::MathConstants<float>::twoPi,true);
  shapeDial.setMouseDragSensitivity(200);shapeDial.setColour(juce::Slider::rotarySliderFillColourId,teal);
  shapeDial.getProperties().set("radius",k.r);shapeDial.getProperties().set("dial",true);
  shapeDial.setBounds(juce::Rectangle<float>((k.r+9)*2,(k.r+9)*2).withCentre({k.x,k.y}).toNearestInt());
  shapeDial.setTooltip("Auto Shape / the gesture: Sine, Triangle, Ramp up, Ramp down, Square or Random (a new height every cycle or pick).");
  surface.addAndMakeVisible(shapeDial);sliders.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state,"autoShape",shapeDial));}
 static const char* sourceTips[]={"Pedal / the treadle is yours: drag it, or move an expression pedal (EXP learns its CC).",
  "Cycle / rocks the treadle heel to toe in time: on the host's beat while it plays, else at its tempo or TAP's. SPEED is how often.",
  "Pick / every pick fires one gesture, SPEED long: Ramp down is an envelope filter's quack, Sine a scoop and back, Square a stab.",
  "Swell / short notes stay dry; a note you hold past SPEED blooms toward the toe, and your next pick drops it back.",
  "Follow / the treadle follows how hard you play. It learns your level, so a light touch still moves it."};
 for(size_t n=0;n<std::size(L::keys);++n){
  const auto& d=L::keys[n];const juce::String id(d.id);
  auto& b=id=="exp"?expression:keys[n];
  b.getProperties().set("lamp",true);b.setMouseCursor(juce::MouseCursor::PointingHandCursor);b.setBounds(box(d.at).toNearestInt());
  if(id.startsWith("auto.")){const int source=id.getTrailingIntValue();b.setName(juce::String("Auto ")+autoNames[size_t(source)]);b.setComponentID(id);b.setTooltip(sourceTips[source]);b.onClick=[this,source]{set("autoSource",float(source));};}
  else if(id=="sync"){b.setName("Auto sync");b.setComponentID("autoSync");b.setClickingTogglesState(true);b.setTooltip("Sync / SPEED in note values on the beat (the host's, or TAP's in the standalone). Off: SPEED is a time.");
   buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,"autoSync",b));}
  else if(id=="tap"){b.setName("Tap tempo");b.setComponentID("tap");b.setTooltip("Tap / tap the beat to set the tempo when the host gives none. The lamp blinks on it.");b.onClick=[this]{processor.tap();tapLit=clock;};}
  else{b.setName("Expression pedal");b.setComponentID("expression");b.setTooltip("Exp / click, then move your expression pedal: its MIDI CC becomes the treadle (with AUTO on PEDAL). Click again to cancel.");
   b.onClick=[this]{processor.learning=!processor.learning.load();if(processor.learning.load())set("autoSource",0);};}
  surface.addAndMakeVisible(b);
 }

 // Header.
 refreshPresets();presets.refreshLibrary=[this]{refreshPresets();};
 presets.onChange=[this]{const int id=presets.getSelectedId();if(id==1000000){refreshPresets();presetFile(false);}else if(id>=100&&id<100+int(userPresets.size()))loadUserPreset(userPresets[size_t(id-100)]);else if(id>0&&id<=processor.getNumPrograms())processor.setCurrentProgram(id-1);};
 save.onClick=[this]{presetFile(true);};setupButton.onClick=[this]{if(chainSetup)chainSetup();};
 bypass.setClickingTogglesState(true);bypass.setName("Bypass");buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,"bypass",bypass));
 for(auto* c:std::array<juce::Component*,4>{&presets,&save,&setupButton,&bypass})surface.addAndMakeVisible(c);
 // The Chain shows no header strip: its toolbar has the preset, SAVE and AUDIO.
 setupButton.setVisible(false);bypass.setVisible(!processor.isHostedInChain());
 if(processor.isHostedInChain()){presets.setVisible(false);save.setVisible(false);}
 else jedipalm::SectionHeader::controls(presets,save,bypass);

 screenFit.initialise(*this,L::width/L::height,{int(L::width),int(L::height)},{600,716},{1500,1791},p.isHostedInChain());
 timerCallback();startTimerHz(30);
}
SpectreEditor::~SpectreEditor(){stopTimer();processor.riseHeld=false;processor.learning=false;setLookAndFeel(nullptr);if(--jedipalm::SectionHeader::owners==0)jedipalm::SectionHeader::heading=nullptr;}
void SpectreEditor::resized(){surface.setTransform(juce::AffineTransform::scale(float(getWidth())/L::width));}
void SpectreEditor::set(const char* id,float v){if(auto* p=processor.state.getParameter(id)){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(v));p->endChangeGesture();}}
bool SpectreEditor::on(const char* id)const{return processor.state.getRawParameterValue(id)->load()>.5f;}
int SpectreEditor::choice(const char* id)const{return juce::roundToInt(processor.state.getRawParameterValue(id)->load());}
float SpectreEditor::value(const char* id)const{return processor.state.getRawParameterValue(id)->load();}
bool SpectreEditor::powered(int pedal)const{return !on("bypass")&&(on(pedalSwitch[size_t(pedal)])||(pedal==doppelPedal&&processor.doppelActive.load()));}
void SpectreEditor::repaintSurface(juce::Rectangle<float> r){repaint(r.transformedBy(surface.getTransform()).getSmallestIntegerContainer().expanded(2));}

void SpectreEditor::sprite(juce::Graphics& g,std::string_view id,float alpha)const{
 const auto* s=L::sprite(id);if(s==nullptr||alpha<=.001f)return;
 g.setOpacity(juce::jlimit(0.f,1.f,alpha));
 g.drawImageTransformed(cells[size_t(s-L::sprites)],juce::AffineTransform::scale(s->at.w/s->cell.w,s->at.h/s->cell.h).translated(s->at.x,s->at.y));
 g.setOpacity(1);
}

void SpectreEditor::paint(juce::Graphics& g){
 // The plate, resampled once per size so the board itself is a straight copy.
 const float physical=g.getInternalContext().getPhysicalPixelScaleFactor();
 const int w=juce::roundToInt(float(getWidth())*physical),h=juce::roundToInt(float(getHeight())*physical);
 if(scaledPlate.getWidth()!=w||scaledPlate.getHeight()!=h)scaledPlate=plate.rescaled(juce::jmax(1,w),juce::jmax(1,h),juce::Graphics::highResamplingQuality);
 g.drawImage(scaledPlate,getLocalBounds().toFloat());
 g.addTransform(surface.getTransform());g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
 for(int pedal=0;pedal<3;++pedal){
  const std::string id=L::pedals[pedal].id;const bool engaged=on(pedalSwitch[size_t(pedal)]),live=powered(pedal);
  if(!engaged&&!live)continue;
  // A bypassed board still shows which pedals are engaged, at standby.
  const float light=live?1.f:.3f;
  if(engaged){sprite(g,id+".bar.top",light);sprite(g,id+".bar.bottom",light);sprite(g,id+".ring",light);sprite(g,id+".jewel.engage",light);}
  if(live)sprite(g,id+".glyph",pedal==phantomPedal?.7f+.3f*processor.filterSweep.load():.8f+.2f*float(std::abs(pedal==0?processor.ambiencePeak.load()*8.f+processor.swellAmount.load():processor.doppelShift.load())>.02f));
 }
 paintBanshee(g);paintDoppel(g);paintPhantom(g);paintFooter(g);
 if(!processor.isHostedInChain())jedipalm::SectionHeader::paint(g,"SPECTRE",processor.inPeak.load(),processor.outPeak.load(),L::width,L::header);
 // A test build says so outside the Complete Chain; in it, the status bar does.
}

void SpectreEditor::paintBanshee(juce::Graphics& g)const{
 const auto& p=L::pedals[bansheePedal];const juce::Colour accent(p.accent);const bool live=powered(bansheePedal);
 const int mode=juce::jlimit(0,modeCount-1,choice("swellMode"));
 const float t=juce::jlimit(0.f,1.f,processor.treadleNow.load());
 // The mode lamp keeps showing the selection when the pedal is off, dimmed.
 sprite(g,"banshee.mode."+std::to_string(mode),live?1.f:.42f);
 // STEADY keeps showing when the pedal is off, dimmed, like a latched switch.
 if(on("swellSteady")){sprite(g,"banshee.holdRing",live?1.f:.3f);sprite(g,"banshee.jewel.toe",live?1.f:.3f);}
 // The ladder shows the treadle whether or not the pedal is on.
 const int litCells=juce::roundToInt(t*float(L::ladder.count));
 for(int i=0;i<litCells;++i)sprite(g,"banshee.ladder."+std::to_string(i),live?1.f:.3f);
 // The LED row in the treadle's steel band fills with it too.
 int stripCount=0;while(L::sprite("banshee.strip."+std::to_string(stripCount))!=nullptr)++stripCount;
 for(int i=0;i<juce::roundToInt(t*float(stripCount));++i)sprite(g,"banshee.strip."+std::to_string(i),live?1.f:.3f);
 // The treadle rocks: the end pressed down falls into shade, the raised end catches the light.
 {const auto r=box(L::treadle).reduced(18,30).withTrimmedBottom(48);
  juce::Graphics::ScopedSaveState saved(g);juce::Path pad;pad.addRoundedRectangle(r,9);g.reduceClipRegion(pad);
  juce::ColourGradient rock(juce::Colours::black.withAlpha(.5f*t),r.getX(),r.getY(),juce::Colours::black.withAlpha(.5f*(1-t)),r.getX(),r.getBottom(),false);
  rock.addColour(.5,juce::Colours::transparentBlack);g.setGradientFill(rock);g.fillRect(r);
  // A band of light where the raised end catches it.
  const float raised=1-t;const auto band=r.withHeight(r.getHeight()*.16f).translated(0,raised>.5f?0:r.getHeight()*.84f);
  g.setColour(juce::Colours::white.withAlpha(.08f*std::abs(raised-.5f)*2));g.fillRect(band);}
 if(!live)return;
 const auto sx=p.screen.x,sy=p.screen.y;
 sprite(g,"banshee.units");
 // The swell in percent (the treadle from MIN), DECAY in seconds, the mode
 // and its room; the wedge is the ambience ringing now.
 const float amount=juce::jlimit(0.f,1.f,processor.swellAmount.load());
 segments(g,L::bigDigits,sx,sy,juce::String(juce::roundToInt(amount*100)).paddedLeft(' ',3),accent);
 const float decay=processor.decayNow.load();   // BLOOM's grows and shrinks with the treadle
 segments(g,L::smallDigits,sx,sy,juce::String(juce::jlimit(.3f,20.f,decay),1).paddedLeft(' ',4),accent);
 static const char* rooms[]={"","HALL","HALL","HALL + OCTAVE","CATHEDRAL","HALL"};
 const bool frozen=processor.frozen.load();
 caption(g,juce::String(L::modeTitles[mode])+(mode>0?dot+rooms[mode]:juce::String())+(frozen?dot+"FROZEN":on("swellSteady")?dot+"STEADY":juce::String()),sx+20,sy+24,8.5f,1.6f,accent.withAlpha(.85f));
 if(mode>0)caption(g,"MIX "+juce::String(juce::roundToInt(value("swellMix")))+"%",sx+372,sy+96,8.5f,1.6f,accent.withAlpha(.7f),1);
 const auto& b=L::wedge;
 const float wet=processor.ambiencePeak.load(),level=wet>1e-5f?juce::jlimit(0.f,1.f,(20.f*std::log10(wet)+54.f)/48.f):0.f;
 const int bars=mode==Volume?juce::roundToInt(amount*float(b.count)):juce::roundToInt(level*float(b.count));
 for(int i=0;i<bars;++i){const float hh=b.max*(.25f+.75f*float(i+1)/float(b.count));
  g.setColour(accent.withAlpha(.55f+.45f*float(i)/float(b.count)));g.fillRoundedRectangle(sx+b.x+float(i)*b.step,sy+b.y-hh,b.w,hh,1.5f);}
}

void SpectreEditor::paintDoppel(juce::Graphics& g)const{
 const auto& p=L::pedals[doppelPedal];const juce::Colour accent(p.accent);
 if(!powered(doppelPedal))return;
 if(processor.riseHeld.load()){sprite(g,"doppel.holdRing");sprite(g,"doppel.jewel.rise");}
 const auto sx=p.screen.x,sy=p.screen.y;
 sprite(g,"doppel.units");
 // The interval it is at: the setting, or where a glide has got to.
 const int interval=juce::roundToInt(value("interval"));
 const float live=processor.doppelShift.load();const bool gliding=std::abs(live-float(interval)-value("detune")*.01f)>.3f;
 const int shown=gliding?juce::roundToInt(live):interval;
 sign(g,sx,sy,shown>0?1:shown<0?-1:0,accent);
 segments(g,L::bigDigits,sx,sy,juce::String(std::abs(shown)).paddedLeft(' ',2),accent);
 const int cents=juce::roundToInt(value("detune"));
 segments(g,L::smallDigits,sx,sy,(cents<0?"-":" ")+juce::String(std::abs(cents)).paddedLeft(' ',2),accent);
 const float mix=value("shiftMix");
 caption(g,juce::String(mix>=99.5f?"SHIFT":"HARMONY")+dot+intervalName(interval),sx+20,sy+24,8.5f,1.6f,accent.withAlpha(.85f));
 const float lag=lagShown;
 caption(g,"MIX "+juce::String(juce::roundToInt(mix))+"%"+(lag>.5f?dot+"LAG "+juce::String(juce::roundToInt(lag))+" MS":juce::String()),sx+372,sy+96,8.5f,1.6f,accent.withAlpha(.7f),1);
}

void SpectreEditor::paintPhantom(juce::Graphics& g)const{
 const auto& p=L::pedals[phantomPedal];const juce::Colour accent(p.accent);const bool live=powered(phantomPedal);
 const int mode=juce::jlimit(0,2,choice("filterMode"));
 // The selected legend and DOWN keep showing when the pedal is off, dimmed.
 sprite(g,"phantom.mode."+std::to_string(mode),live?1.f:.42f);
 if(on("filterDown"))sprite(g,"phantom.button",live?1.f:.42f);
 if(on("filterWah")){sprite(g,"phantom.holdRing",live?1.f:.3f);sprite(g,"phantom.jewel.wah",live?1.f:.3f);}
 if(!live)return;
 // The filter's response where it is right now, the same curve the engine runs.
 const float sx=p.screen.x,sy=p.screen.y,fc=juce::jmax(20.f,processor.filterHz.load());
 const bool wah=on("filterWah");const float peak=value("filterPeak");
 const float q=wah?(1.6f+peak*.085f)*(.8f+.4f*processor.filterSweep.load()):.7f+peak*.113f,mix=value("filterMix")*.01f;
 const auto& G=L::graph;const float mid=sy+(G.top+G.bottom)*.5f,half=(G.bottom-G.top)*.5f;
 const auto xAt=[&](float f){return sx+G.x0+(std::log10(f)-std::log10(G.f0))/(std::log10(G.f1)-std::log10(G.f0))*(G.x1-G.x0);};
 juce::Path curve;
 for(int i=0;i<=160;++i){
  const float f=G.f0*std::pow(G.f1/G.f0,float(i)/160.f),r=f/fc;
  const std::complex<float> den(1-r*r,r/q);
  // The same outputs Phantom.h takes (before its level matching).
  std::complex<float> h=wah?(std::complex<float>(.2f,r/q))/den:mode==0?1.f/den:mode==2?-r*r/den:std::complex<float>(0,r/q)*std::sqrt(q)/den;
  h=1.f+mix*(h-1.f);   // what the MIX lets through: filtered and dry together
  const float db=juce::jlimit(-G.db,G.db,20.f*std::log10(std::max(1e-4f,std::abs(h))));
  const juce::Point<float> at(xAt(f),mid-db/G.db*half);
  if(i==0)curve.startNewSubPath(at);else curve.lineTo(at);
 }
 g.setColour(accent.withAlpha(.14f));g.strokePath(curve,juce::PathStrokeType(6.f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 g.setColour(accent.withAlpha(.3f));g.strokePath(curve,juce::PathStrokeType(3.f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 g.setColour(accent);g.strokePath(curve,juce::PathStrokeType(1.6f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 const float mx=xAt(juce::jlimit(G.f0,G.f1,fc));
 g.setColour(accent.withAlpha(.18f));g.drawLine(mx,sy+G.top,mx,sy+G.bottom,1.f);
 const juce::String freq=fc>=1000?juce::String(fc/1000.f,fc>=10000?0:1)+" KHZ":juce::String(juce::roundToInt(fc))+" HZ";
 caption(g,juce::String(filterModes[size_t(mode)])+dot+(on("filterDown")?"DOWN":"UP")+(on("filterWah")?dot+"WAH":juce::String()),sx+20,sy+24,8.5f,1.6f,accent.withAlpha(.85f));
 caption(g,freq,sx+372,sy+24,8.5f,1.6f,accent.withAlpha(.7f),1);
}

void SpectreEditor::paintFooter(juce::Graphics& g)const{
 const int source=juce::jlimit(0,autoCount-1,choice("autoSource"));
 sprite(g,"footer.auto."+std::to_string(source));
 if(on("autoSync"))sprite(g,"footer.sync");
 // TAP blinks on the beat it keeps; EXP blinks while it waits for a pedal.
 const double bpm=std::max(20.f,processor.tempoNow.load()),beat=std::fmod(clock*bpm/60.,1.);
 sprite(g,"footer.tap",clock-tapLit<.12?1.f:beat<.12?.55f:0.f);
 if(processor.learning.load())sprite(g,"footer.exp",std::fmod(clock,.8)<.5?1.f:.3f);
 paintAuto(g);
}

// AUTO's screen: the treadle's last three seconds, what moves it, how fast, and the beat.
void SpectreEditor::paintAuto(juce::Graphics& g)const{
 const auto scr=box(L::autoScreen),tr=box(L::autoTrace);
 const int source=juce::jlimit(0,autoCount-1,choice("autoSource")),shape=juce::jlimit(0,shapeCount-1,choice("autoShape"));
 const bool sync=on("autoSync");const float speed=value("autoSpeed");
 juce::Path line;
 for(size_t i=0;i<trace.size();++i){
  const float v=trace[(traceAt+i)%trace.size()];
  const juce::Point<float> at(tr.getX()+tr.getWidth()*float(i)/float(trace.size()-1),tr.getBottom()-v*tr.getHeight());
  if(i==0)line.startNewSubPath(at);else line.lineTo(at);
 }
 g.setColour(amber.withAlpha(.16f));g.strokePath(line,juce::PathStrokeType(5.f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 g.setColour(amber);g.strokePath(line,juce::PathStrokeType(1.6f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 // Whose picks the ears hear: the sidechain (the dry guitar) when the host sends one.
 if(processor.keyActive.load())caption(g,"EARS"+dot+"SIDECHAIN",tr.getX()+4,tr.getY()+8,6.4f,1.1f,amber.withAlpha(.7f));
 const float x=scr.getX()+186,right=scr.getRight()-12;
 const juce::String bpmText=juce::String(juce::roundToInt(processor.tempoNow.load()))+" BPM"+dot+(processor.tempoFromHost.load()?"HOST":"TAP");
 // The pick lamp: lights for each pick the ears hear, in every mode, so SENS
 // can be set by watching it.
 {const float lamp=clock-pickLit<.15?1.f:0.f;const juce::Point<float> c(x+3,scr.getY()+47.5f);
  g.setColour(amber.withAlpha(.12f+.3f*lamp));g.fillEllipse(juce::Rectangle<float>(12,12).withCentre(c));
  g.setColour(amber.withAlpha(.25f+.75f*lamp));g.fillEllipse(juce::Rectangle<float>(5,5).withCentre(c));
  caption(g,"PICK",x+11,scr.getY()+50,6.4f,.2f,amber.withAlpha(.45f+.4f*lamp));}
 if(source==Brain::Pedal){
  const int cc=processor.expressionCC.load(),last=processor.lastExpression.load();
  caption(g,"PEDAL"+dot+"EXPRESSION",x,scr.getY()+19,8.5f,1.6f,amber.withAlpha(.85f));
  if(processor.learning.load())caption(g,"MOVE PEDAL",x,scr.getY()+40,14,2,amber.withAlpha(std::fmod(clock,.8)<.5?1.f:.35f));
  else caption(g,cc<0?"NO CC":"CC "+juce::String(cc)+(last>=0?"  "+juce::String(last):juce::String()),x,scr.getY()+40,16,2,amber);
  caption(g,"DRAG TREADLE",right,scr.getY()+50,7.6f,.3f,amber.withAlpha(.6f),1);
  return;
 }
 caption(g,juce::String(autoNames[size_t(source)])+dot+shapeNames[size_t(shape)],x,scr.getY()+19,8.5f,1.6f,amber.withAlpha(.85f));
 const juce::String rate=sync?juce::String(divisionNames[size_t(division(speed))]):juce::String(juce::roundToInt(freeMilliseconds(speed)))+" MS";
 caption(g,rate,x,scr.getY()+40,16,2,amber);
 caption(g,sync?bpmText:juce::String("FREE"),right,scr.getY()+50,7.6f,.3f,amber.withAlpha(.7f),1);
}

void SpectreEditor::timerCallback(){
 const double now=juce::Time::getMillisecondCounterHiRes()*.001;const double dt=lastTick>0?juce::jlimit(0.,.2,now-lastTick):1./30;lastTick=now;clock+=dt;
 for(const auto& k:L::knobs){const int i=parameterIndex(k.param);auto& knob=knobs[size_t(i)];auto& label=readouts[size_t(i)];
  if(!label.isBeingEdited())label.setText(i==AutoSpeed?(on("autoSync")?juce::String(divisionNames[size_t(division(float(knob.getValue())))]):juce::String(juce::roundToInt(freeMilliseconds(float(knob.getValue()))))+" ms"):valueText(i,knob.getValue()),juce::dontSendNotification);
  label.setVisible(knob.isMouseOverOrDragging()||label.isMouseOver()||label.isBeingEdited());}
 trace[traceAt]=juce::jlimit(0.f,1.f,processor.treadleNow.load());traceAt=(traceAt+1)%trace.size();
 {const float lag=processor.lagMs.load();lagHistory[lagAt]=lag;lagAt=(lagAt+1)%lagHistory.size();
  float sum=0;int count=0;for(const float v:lagHistory)if(v>.5f){sum+=v;++count;}
  lagShown=lag>.5f&&count>0?sum/float(count):0.f;}
 if(const unsigned picks=processor.picks.load();picks!=lastPicks){lastPicks=picks;pickLit=clock;}
 if(lastProgram!=processor.getCurrentProgram()){lastProgram=processor.getCurrentProgram();presets.setSelectedId(lastProgram+1,juce::dontSendNotification);}
 if(processor.getUserPresetName().isNotEmpty())presets.setText(processor.getUserPresetName(),juce::dontSendNotification);
 // Repaint everything when a switch or mode changes; otherwise only what moves.
 juce::int64 signature=on("bypass")?1:0;
 for(auto* id:switches)signature=signature*2+(on(id)?1:0);
 signature=signature*16+choice("swellMode");signature=signature*2+(processor.frozen.load()?1:0);
 signature=signature*4+(on("swellSteady")?2:0)+(processor.riseHeld.load()?1:0);
 signature=signature*2+(processor.doppelActive.load()?1:0);
 signature=signature*4+choice("filterMode");signature=signature*4+(on("filterDown")?2:0)+(on("filterWah")?1:0);
 signature=signature*8+choice("autoSource");signature=signature*2+(on("autoSync")?1:0);
 if(signature!=lastState){
  lastState=signature;
  const bool autoOn=choice("autoSource")!=0;
  for(const auto& k:L::knobs){const int i=parameterIndex(k.param);auto& knob=knobs[size_t(i)];
   knob.getProperties().set("lit",k.pedal<0?(i==AutoSpeed||i==AutoDepth?(autoOn?1.f:.3f):1.f):powered(k.pedal)?1.f:.3f);knob.repaint();}
  shapeDial.getProperties().set("lit",autoOn?1.f:.3f);shapeDial.repaint();
  treadle.setMouseCursor(autoOn?juce::MouseCursor::NormalCursor:juce::MouseCursor::UpDownResizeCursor);
  treadle.setHelpText(autoOn?"AUTO is moving the treadle: choose PEDAL to play it by hand":"Drag up toward the toe; double-click for the heel");
  dial.getProperties().set("lit",powered(bansheePedal)?1.f:.3f);dial.repaint();
  repaint();return;
 }
 if(!processor.isHostedInChain())repaintSurface({0,0,L::width,L::header});
 for(const auto& pedal:L::pedals)repaintSurface(box(pedal.screen));
 repaintSurface(box(L::treadle));repaintSurface({L::ladder.x-10,L::ladder.y-10,L::ladder.w+20,L::ladder.step*float(L::ladder.count)+20});
 repaintSurface(box(L::autoScreen));for(const auto& k:L::keys)repaintSurface(box(k.at).expanded(8));
}

void SpectreEditor::refreshPresets(){
 presets.clear(juce::dontSendNotification);for(int i=0;i<processor.getNumPrograms();++i)presets.addItem(processor.getProgramName(i),i+1);
 auto files=jedipalm::userDataFolder("Spectre").getChildFile("Presets").findChildFiles(juce::File::findFiles,false,"*.jpspc");files.sort();userPresets.clear();if(!files.isEmpty())presets.addSectionHeading("Your presets");
 for(auto& file:files){presets.addItem(file.getFileNameWithoutExtension(),100+int(userPresets.size()));userPresets.push_back(file);}
 const auto name=processor.getUserPresetName();if(name.isEmpty())presets.setSelectedId(processor.getCurrentProgram()+1,juce::dontSendNotification);else presets.setText(name,juce::dontSendNotification);
}
void SpectreEditor::loadUserPreset(const juce::File& file){
 juce::MemoryBlock b;if(file.getSize()>1024*1024||!file.loadFileAsData(b))return;auto xml=juce::AudioProcessor::getXmlFromBinary(b.getData(),int(b.getSize()));if(!xml||!xml->hasTagName("SPECTRE"))return;
 processor.loadPresetState(b.getData(),int(b.getSize()));processor.setUserPresetName(file.getFileNameWithoutExtension());refreshPresets();
}
void SpectreEditor::presetFile(bool saving){
 auto folder=jedipalm::userDataFolder("Spectre").getChildFile("Presets");folder.createDirectory();
 chooser=std::make_unique<juce::FileChooser>(saving?"Save Spectre preset":"Load Spectre preset",folder.getChildFile("Spectre.jpspc"),"*.jpspc");
 const auto flags=saving?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting:juce::FileBrowserComponent::openMode;
 juce::Component::SafePointer<SpectreEditor> safe(this);
 chooser->launchAsync(flags|juce::FileBrowserComponent::canSelectFiles,[safe,saving,folder](const juce::FileChooser& c){
  if(!safe)return;auto file=c.getResult();if(file==juce::File{})return;
  const auto problem=[](const juce::String& detail){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Spectre preset",detail);};
  if(saving){file=jedipalm::withExtension(file,"jpspc");const auto previous=safe->processor.getUserPresetName();safe->processor.setUserPresetName(file.getFileNameWithoutExtension());juce::MemoryBlock b;safe->processor.getStateInformation(b);if(!file.replaceWithData(b.getData(),b.getSize())){safe->processor.setUserPresetName(previous);problem("Could not save here. Choose a writable folder and try again.");return;}}
  else {juce::MemoryBlock b;if(file.getSize()>1024*1024||!file.loadFileAsData(b)){problem("Could not read this preset.");return;}auto xml=juce::AudioProcessor::getXmlFromBinary(b.getData(),int(b.getSize()));if(!xml||!xml->hasTagName("SPECTRE")){problem("Choose a Spectre .jpspc preset. Your current settings have been kept.");return;}safe->processor.loadPresetState(b.getData(),int(b.getSize()));safe->processor.setUserPresetName(file.getFileNameWithoutExtension());}
  if(file.getParentDirectory()!=folder){auto target=folder.getNonexistentChildFile(file.getFileNameWithoutExtension(),".jpspc");if(!file.copyFileTo(target)){problem("Preset loaded, but could not add it to the preset library.");return;}}
  safe->refreshPresets();
 });
}
