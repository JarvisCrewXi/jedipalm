#include "../ui/Readable.h"
#include "../ui/UserDataPaths.h"
#include "Editor.h"
#include "LifebloodArt.h"
#include <map>
using namespace lifeblood;
namespace L=lifeblood::layout;
using Cmd=Looper::Cmd;
namespace {
const juce::Colour white(0xffe2eeea),muted(0xff8aa3a4),ink(0xff071214),lime(0xffc3f276),teal(0xff63d2d6),green(0xff9cf26b),red(0xffff5b57),amber(0xfff6b45e);
// Pedals in Layout.h's board order, and the footswitch each one follows. The
// looper has no engage switch: it is always ready, bypassed or not.
constexpr std::array<const char*,4> pedalSwitch{"tunerOn","preOn","compOn","eqOn"};
constexpr int tunerPedal=0,dynamicsPedal=2,eqPedal=3,looperPedal=4;
// Board labels are Oxanium SemiBold at a CSS pixel size with letter-spacing in
// pixels; JUCE wants the spacing as a fraction of the font's height.
juce::Font font(float points,float spacing=0){
 static auto face=juce::Typeface::createSystemTypefaceFor(LifebloodArt::oxaniumsemibold_ttf,LifebloodArt::oxaniumsemibold_ttfSize);
 const juce::Font f(juce::FontOptions(face).withPointHeight(jedipalm::readableSize(points)));
 return f.withExtraKerningFactor(spacing/f.getHeight());
}
int parameterIndex(const char* id){for(int i=0;i<Count;++i)if(juce::String(parameters[size_t(i)].id)==id)return i;jassertfalse;return 0;}
// The equalizer's three knobs turn whichever band is selected.
int bandParameter(const char* knob,int band){const juce::String id(knob);return id=="eqBandFreq"?Freq1+band:id=="eqBandGain"?eqGains[size_t(band)]:Q1+band;}
juce::String valueText(int i,double value){
 const auto& info=parameters[size_t(i)];const auto unit=juce::String::fromUTF8(info.unit);
 if(unit==" Hz"&&value>=1000)return juce::String(value/1000.,value>=10000?1:2)+" kHz";
 const int precision=i>=Q1&&i<=Q5?2:info.step>=1||unit=="%"?0:1;
 return juce::String(unit==" dB"&&value>0?"+":"")+juce::String(value,precision)+unit;
}
juce::Rectangle<float> box(const L::Box& b){return {b.x,b.y,b.w,b.h};}
juce::String barsText(int n){return juce::String(n)+(n==1?" BAR":" BARS");}
float dB(float v){return juce::Decibels::gainToDecibels(v,-100.f);}

// Seven-segment digits: the same polygons as segPolys in parts.js, so a lit
// segment lands exactly on the ghost one printed in the plate.
juce::Path segmentDigit(float x,float y,float w,float h,char ch,bool dot){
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
 if(dot)out.addEllipse(juce::Rectangle<float>(t*1.1f,t*1.1f).withCentre({x+w+t*.7f,y+h-t/2}));
 return out;
}
// A row of digits; a '.' lights the decimal point of the digit before it.
void segments(juce::Graphics& g,const L::Digits& d,float ox,float oy,const juce::String& text,juce::Colour colour){
 juce::Path all;int index=0;
 for(int k=0;k<text.length();++k){const auto ch=char(text[k]);if(ch=='.')continue;
  all.addPath(segmentDigit(ox+d.x+float(index)*d.step,oy+d.y,d.w,d.h,ch,k+1<text.length()&&text[k+1]=='.'));++index;}
 g.setColour(colour.withAlpha(.16f));g.strokePath(all,juce::PathStrokeType(d.w*.16f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 g.setColour(colour.withAlpha(.28f));g.strokePath(all,juce::PathStrokeType(d.w*.07f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 g.setColour(colour);g.fillPath(all);
}
// A line of label text on a baseline, like an SVG <text>: anchor -1 start, 0 middle, 1 end.
void caption(juce::Graphics& g,const juce::String& text,float x,float baseline,float points,float spacing,juce::Colour colour,int anchor=-1){
 juce::GlyphArrangement glyphs;glyphs.addLineOfText(font(points,spacing),text,x,baseline);
 if(anchor>=0){const float width=glyphs.getBoundingBox(0,-1,true).getWidth()-spacing;glyphs.moveRangeOfGlyphs(0,-1,anchor==0?-width*.5f:-width,0);}
 g.setColour(colour);glyphs.draw(g);
}
// Where the overlays sit on the surface.
const juce::Rectangle<float> eqPanel{40,180,920,620},setupBounds{230,300,540,420};
}

// ── Keys ─────────────────────────────────────────────────────────────────
bool LooperKeys::pressed(LifebloodProcessor& p,const juce::KeyPress& key){
 const auto mods=key.getModifiers();if(mods.isCommandDown()||mods.isCtrlDown()||mods.isAltDown())return false;
 const int code=key.getKeyCode();Cmd cmd=Cmd::RecPlay;int loop=0;
 // In a DAW the space bar is the transport's: taken here, every press of play
 // with the window in front would also start the loops.
 if(code==juce::KeyPress::spaceKey)return false;
 if(code==juce::KeyPress::rightKey||code==juce::KeyPress::pageDownKey||code==juce::KeyPress::downKey)cmd=Cmd::RecPlay;
 else if(code==juce::KeyPress::leftKey||code==juce::KeyPress::pageUpKey||code==juce::KeyPress::upKey)cmd=Cmd::Stop;
 else if(code==juce::KeyPress::backspaceKey)cmd=Cmd::Undo;
 else if(code>='1'&&code<='4'){cmd=Cmd::Pad;loop=code-'1';}
 else return false;
 if(std::find(held.begin(),held.end(),code)!=held.end())return true;
 held.push_back(code);p.loop(cmd,loop);return true;
}
void LooperKeys::released(){held.erase(std::remove_if(held.begin(),held.end(),[](int code){return !juce::KeyPress::isKeyCurrentlyDown(code);}),held.end());}

// ── Look ─────────────────────────────────────────────────────────────────
LifebloodLook::LifebloodLook(){
 setColour(juce::PopupMenu::backgroundColourId,ink);setColour(juce::PopupMenu::textColourId,white);setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff214742));
 setColour(juce::ComboBox::textColourId,green);setColour(juce::ComboBox::backgroundColourId,juce::Colours::transparentBlack);setColour(juce::ComboBox::outlineColourId,juce::Colours::transparentBlack);
 setColour(juce::TooltipWindow::backgroundColourId,juce::Colour(0xff173035));setColour(juce::TooltipWindow::textColourId,white);
 setColour(juce::TextEditor::backgroundColourId,ink);setColour(juce::TextEditor::textColourId,white);setColour(juce::TextEditor::highlightColourId,teal.withAlpha(.35f));
 setColour(juce::ToggleButton::textColourId,white);setColour(juce::ToggleButton::tickColourId,lime);setColour(juce::ToggleButton::tickDisabledColourId,muted);
 setColour(juce::Slider::trackColourId,teal);setColour(juce::Slider::thumbColourId,lime);setColour(juce::Slider::backgroundColourId,juce::Colour(0xff1a2c2e));
 setColour(juce::Slider::textBoxTextColourId,white);setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);setColour(juce::Slider::textBoxBackgroundColourId,juce::Colour(0xff0b1a1c));
 setColour(juce::TextButton::buttonColourId,juce::Colour(0xff162b2e));setColour(juce::TextButton::textColourOffId,white);
}
// The lit pointer and value arc over the knob printed in the plate: the
// strokes of knobArc and knobPointer in parts.js. A bypassed pedal's knobs dim.
void LifebloodLook::drawRotarySlider(juce::Graphics& g,int,int,int,int,float pos,float,float,juce::Slider& s){
 const auto c=s.getLocalBounds().toFloat().getCentre();const float r=float(s.getProperties()["radius"]),glow=float(s.getProperties().getWithDefault("lit",1.f));
 const auto accent=s.findColour(juce::Slider::rotarySliderFillColourId);
 const float start=juce::degreesToRadians(L::arcStart),angle=juce::degreesToRadians(L::arcStart+(L::arcEnd-L::arcStart)*pos);
 const auto curved=juce::PathStrokeType::curved;const auto round=juce::PathStrokeType::rounded;
 if(pos>.004f){juce::Path arc;arc.addCentredArc(c.x,c.y,r+6,r+6,0,start,angle,true);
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
// Slide switches: only the thumb is live, at the legend it selects. Any other
// linear slider (SETUP's) is drawn as an ordinary one.
void LifebloodLook::drawLinearSlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float minPos,float maxPos,juce::Slider::SliderStyle style,juce::Slider& s){
 if(!s.getProperties().contains("trackY")){LookAndFeel_V4::drawLinearSlider(g,x,y,w,h,pos,minPos,maxPos,style,s);return;}
 const int index=juce::jlimit(0,1,juce::roundToInt(s.getValue()));
 const float tx=float(s.getProperties()["x"+juce::String(index)]),ty=float(s.getProperties()["trackY"]);
 g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
 g.drawImage(thumb,juce::Rectangle<float>(tx-L::thumb.x,ty-L::thumb.y,L::thumb.w,L::thumb.h));
}
// Footswitches, pads, lamps and push buttons are the metal printed in the
// plate; the editor lights them. Only SETUP's own buttons draw themselves.
void LifebloodLook::drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour& c,bool hover,bool down){
 if(bool(b.getProperties().getWithDefault("plain",false))){LookAndFeel_V4::drawButtonBackground(g,b,c,hover,down);return;}
 if(hover&&bool(b.getProperties().getWithDefault("lamp",false))){g.setColour(juce::Colours::white.withAlpha(.05f));g.fillRoundedRectangle(b.getLocalBounds().toFloat().reduced(2),4);}
}
void LifebloodLook::drawButtonText(juce::Graphics& g,juce::TextButton& b,bool hover,bool down){
 if(bool(b.getProperties().getWithDefault("plain",false)))LookAndFeel_V4::drawButtonText(g,b,hover,down);
}
juce::Font LifebloodLook::getComboBoxFont(juce::ComboBox&){return font(15,2);}
void LifebloodLook::positionComboBoxText(juce::ComboBox& box,juce::Label& label){label.setBounds(box.getLocalBounds());label.setFont(getComboBoxFont(box));label.setJustificationType(juce::Justification::centred);}

void LifebloodEditor::SetupPanel::paint(juce::Graphics& g){
 const auto r=getLocalBounds().toFloat();
 g.setColour(ink);g.fillRoundedRectangle(r,12);g.setColour(teal.withAlpha(.4f));g.drawRoundedRectangle(r.reduced(.5f),12,1);
 caption(g,"SETUP",24,40,15,3,white);
 caption(g,"SUSTAIN FLOOR",24,84,8.6f,1.6f,muted);
 const char* help[]={"Sustain lifts a fading note only above the floor, so never the hiss.",
  "Peak guard holds the board's sample peaks under full scale.",
  "","KEYS AND PAGE TURNERS",
  "RIGHT, DOWN or PAGE DOWN    REC / PLAY",
  "LEFT, UP or PAGE UP    STOP",
  "BACKSPACE    UNDO          1 TO 4    THE LOOP PADS"};
 float y=262;for(auto* line:help){caption(g,line,24,y,juce::String(line).startsWith("KEYS")?8.6f:10,juce::String(line).startsWith("KEYS")?1.6f:.4f,juce::String(line).startsWith("KEYS")?muted:white.withAlpha(.85f));y+=21;}
}

// ── The editor ───────────────────────────────────────────────────────────
LifebloodEditor::LifebloodEditor(LifebloodProcessor& p):AudioProcessorEditor(p),processor(p),eqDisplay(p,spectrum),expandedEq(p,spectrum){
 if(jedipalm::SectionHeader::owners++==0)jedipalm::SectionHeader::heading=juce::Typeface::createSystemTypefaceFor(LifebloodArt::anton_ttf,LifebloodArt::anton_ttfSize);
 setLookAndFeel(&look);addAndMakeVisible(surface);surface.setInterceptsMouseClicks(false,true);surface.setBounds(0,0,int(L::width),int(L::height));
 plate=juce::ImageCache::getFromMemory(LifebloodArt::plate_jpg,LifebloodArt::plate_jpgSize);
 lit=juce::ImageCache::getFromMemory(LifebloodArt::lit_png,LifebloodArt::lit_pngSize);
 for(size_t n=0;n<std::size(L::sprites);++n){const auto& c=L::sprites[n].cell;cells[n]=lit.getClippedImage({int(c.x),int(c.y),int(c.w),int(c.h)});}
 look.thumb=juce::ImageCache::getFromMemory(LifebloodArt::thumb_png,LifebloodArt::thumb_pngSize);
 auto& state=p.state;

 // Knobs, each with a readout that shows while it is touched.
 for(size_t n=0;n<std::size(L::knobs);++n){
  const auto& k=L::knobs[n];auto& knob=knobs[n];auto& label=readouts[n];
  knob.setSliderStyle(juce::Slider::RotaryVerticalDrag);knob.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);
  knob.setRotaryParameters(juce::degreesToRadians(L::arcStart)+juce::MathConstants<float>::twoPi,juce::degreesToRadians(L::arcEnd)+juce::MathConstants<float>::twoPi,true);
  knob.setMouseDragSensitivity(180);
  knob.setColour(juce::Slider::rotarySliderFillColourId,k.pedal>=0?juce::Colour(L::pedals[k.pedal].accent):juce::String(k.param)=="loopClick"?green:teal);
  knob.getProperties().set("radius",k.r);
  knob.setBounds(juce::Rectangle<float>((k.r+9)*2,(k.r+9)*2).withCentre({k.x,k.y}).toNearestInt());
  surface.addAndMakeVisible(knob);
  label.setFont(font(10.5f,.6f));label.setColour(juce::Label::textColourId,white);label.setColour(juce::Label::backgroundColourId,juce::Colour(0xe0050b0c));label.setColour(juce::Label::outlineColourId,juce::Colour(0x5575dfda));label.setEditable(false,true,false);label.setJustificationType(juce::Justification::centred);
  label.getProperties().set("readout",true);
  label.onTextChange=[this,n]{auto& l=readouts[n];if(l.getText().containsAnyOf("0123456789"))set(parameters[size_t(knobParameter[n])].id,float(l.getText().getDoubleValue()*(l.getText().containsIgnoreCase("khz")?1000.:1.)));};
  label.onEditorHide=[this]{if(isShowing())grabKeyboardFocus();};
  label.setBounds(juce::Rectangle<float>(92,18).withCentre({k.x,k.y-k.r-21}).toNearestInt());
  surface.addChildComponent(label);
  const bool band=juce::String(k.param).startsWith("eqBand");
  attachKnob(n,band?bandParameter(k.param,selectedBand):parameterIndex(k.param));
 }

 // The tuner's MUTE / THRU switch: MUTE is the parameter's on.
 {const auto& d=L::sliders[0];auto& s=muteSwitch;
  s.setName("Tuner mute while tuning");s.setComponentID(d.param);s.setSliderStyle(juce::Slider::LinearHorizontal);s.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);
  s.setRange(0,1,1);s.setSliderSnapsToMousePosition(true);s.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  s.setBounds(juce::Rectangle<float>(d.xs[0]-7,d.y-22,d.xs[d.count-1]-d.xs[0]+14,32).toNearestInt());
  s.getProperties().set("trackY",d.y-float(s.getY()));for(int j=0;j<d.count;++j)s.getProperties().set("x"+juce::String(j),d.xs[j]-float(s.getX()));
  s.setTooltip("MUTE silences the board while the tuner is on. THRU lets you keep playing through it.");
  s.setValue(on("tunerMute")?0:1,juce::dontSendNotification);
  s.onValueChange=[this]{set("tunerMute",muteSwitch.getValue()<.5?1.f:0.f);};
  surface.addAndMakeVisible(s);}

 // Footswitches: four engage switches, and the looper's REC / PLAY and STOP,
 // which act the moment they are pressed, as a stomp does.
 for(size_t n=0;n<std::size(L::stomps);++n){
  const auto& d=L::stomps[n];auto& b=stomps[n];const juce::String pedal=L::pedals[d.pedal].name;
  b.setBounds(juce::Rectangle<float>(d.r*2,d.r*2).withCentre({d.x,d.y}).toNearestInt());b.setMouseCursor(juce::MouseCursor::PointingHandCursor);b.getProperties().set("foot",true);
  if(d.kind==0){b.setName(pedal.substring(0,1)+pedal.substring(1).toLowerCase()+" engage");b.setComponentID(pedalSwitch[size_t(d.pedal)]);b.setClickingTogglesState(true);
   b.setTooltip(pedal.substring(0,1)+pedal.substring(1).toLowerCase()+" / engage or bypass");
   toggles.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,pedalSwitch[size_t(d.pedal)],b));}
  else if(d.kind==1){b.setName("Looper REC / PLAY");b.setComponentID("loopRecPlay");b.setTriggeredOnMouseDown(true);b.onClick=[this]{processor.loop(Cmd::RecPlay);};
   b.setTooltip(juce::String("REC / PLAY / records the next empty loop, counted in on the first. Stopped, it plays the loops again from the top. ")+"Keys: RIGHT or PAGE DOWN.");}
  else{b.setName("Looper STOP");b.setComponentID("loopStop");b.setTriggeredOnMouseDown(true);b.onClick=[this]{processor.loop(Cmd::Stop);};
   b.setTooltip("STOP / stops the loops. A loop recording keeps what it has; one still waiting is dropped. Keys: LEFT or PAGE UP.");}
  surface.addAndMakeVisible(b);
 }
 // Lamps: the equalizer's band selection, and the looper's PRE / POST.
 for(size_t n=0;n<std::size(L::lamps);++n){
  const auto& d=L::lamps[n];auto& b=lamps[n];const std::string id=std::string(L::pedals[d.pedal].id)+".mode."+std::to_string(d.index);
  b.getProperties().set("lamp",true);b.setMouseCursor(juce::MouseCursor::PointingHandCursor);b.setBounds(box(L::sprite(id)->at).reduced(2,1).toNearestInt());
  if(d.pedal==eqPedal){b.setName("Equalizer band "+juce::String(d.index+1));b.setComponentID("eqBand."+juce::String(d.index));b.setTooltip("Band "+juce::String(d.index+1)+" / the three knobs below turn this band");b.onClick=[this,i=d.index]{selectBand(i);};}
  else{b.setName(d.index==0?"Loop before the amp":"Loop after the amp");b.setComponentID("loopPoint."+juce::String(d.index));
   b.setTooltip(!p.isHostedInChain()?"PRE / POST / where the loops sit in the Complete Chain: before the amp, or after it. Lifeblood alone has no amp, and loops what it plays.":
    d.index==0?"PRE / record and play the loops before the amp: they play through Monolith, Revenant and Aftermath as you hear them. Set while there are no loops.":"POST / record and play the loops at the very end of the Complete Chain, exactly as you heard them. Set while there are no loops.");
   if(!p.isHostedInChain())b.setMouseCursor(juce::MouseCursor::NormalCursor);
   b.onClick=[this,i=d.index]{if(processor.isHostedInChain()&&!processor.holdingLoops())set("loopPoint",float(i));};}
  surface.addAndMakeVisible(b);
 }
 // EXPAND, UNDO, CLEAR, the click's ON and EXPORT.
 for(size_t n=0;n<std::size(L::buttons);++n){
  const auto& d=L::buttons[n];auto& b=buttons[n];const juce::String id(d.param);
  b.setComponentID(id);b.getProperties().set("lamp",true);b.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  b.setBounds(juce::Rectangle<float>(d.r*2+10,d.r*2+10).withCentre({d.x,d.y}).toNearestInt());
  if(id=="eqExpand"){b.setName("Expand the equalizer");b.setTooltip("EXPAND / the equalizer full size, with its spectrum");b.onClick=[this]{showEq(true);};}
  else if(id=="loopUndo"){b.setName("Looper UNDO");b.setTooltip("UNDO / removes the newest loop. Key: BACKSPACE.");b.onClick=[this]{processor.loop(Cmd::Undo);};}
  else if(id=="loopClickOn"){b.setName("Click switch");b.setTooltip("ON / the click. Until you press it, it is on while there are no loops, to count in and play through the first, and off once a loop plays. Press it to turn the click on or off yourself; CLEAR puts it back.");
   b.onClick=[this]{set("loopClickOn",processor.looper().clickOn.load()?2.f:1.f);};}
  else if(id=="loopExport"){b.setName("Export the loops");b.setTooltip("EXPORT / saves what the loops play, mixed at their levels, as a WAV that loops seamlessly in a DAW, tagged with its tempo");b.onClick=[this]{exportLoops();};}
  else{b.setName("Looper CLEAR");b.setTooltip("CLEAR / removes every loop and frees the tempo");b.onClick=[this]{processor.loop(Cmd::Clear);};}
  surface.addAndMakeVisible(b);
 }
 for(size_t n=0;n<std::size(L::pads);++n){
  const auto& d=L::pads[n];auto& pad=pads[n];
  pad.setName("Loop "+juce::String(d.loop+1));pad.setComponentID("loopPad."+juce::String(d.loop));pad.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  pad.setBounds(juce::Rectangle<float>(d.r*2,d.r*2).withCentre({d.x,d.y}).toNearestInt());
  pad.setTooltip("Loop "+juce::String(d.loop+1)+" / click to record it from the top of the loop, once round. Click while it records to stop there and keep it; after that, to mute or unmute it. Hold, or right-click, to clear it. Key: "+juce::String(d.loop+1)+".");
  pad.onPress=[this,k=d.loop]{processor.loop(Cmd::Pad,k);};pad.onClear=[this,k=d.loop]{processor.loop(Cmd::ClearLoop,k);};
  surface.addAndMakeVisible(pad);
 }
 // Footer: count-in and loop length live in their windows; TEMPO taps and drags.
 countIn.addItemList({"4 BEATS","8 BEATS"},1);loopLength.addItemList({"1 BAR","2 BARS","4 BARS","8 BARS","16 BARS"},1);
 loopLength.addItem(barsText(choice("loopBarsCustom")),LoopBarsCustom+1);loopLength.popup=[this]{loopLengthMenu();};
 for(auto [combo,id,where,tip]:{std::tuple<juce::ComboBox*,const char*,L::Box,const char*>{&countIn,"loopCount",L::loopCount,"COUNT IN / the clicks before the first loop records"},{&loopLength,"loopBars",L::loopBars,"LOOP LENGTH / the bars each new loop records; it stops recording and plays by itself. CUSTOM sets any length from 1 to 16 bars."}}){
  combo->setName(id);combo->setComponentID(id);combo->setTooltip(tip);combo->setJustificationType(juce::Justification::centred);
  combo->setBounds(box(where).toNearestInt());combo->setMouseCursor(juce::MouseCursor::PointingHandCursor);
  surface.addAndMakeVisible(*combo);choices.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state,id,*combo));
 }
 tempo.setName("Loop tempo");tempo.setComponentID("loopTempo");tempo.setBounds(box(L::tempo).toNearestInt());tempo.setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
 tempo.setTooltip("TEMPO / click in time to tap it, drag or scroll to set it, or right-click to type it. A host's tempo takes over when it sends one, and the loops keep theirs while they play.");
 tempo.lowest=40;tempo.highest=240;tempo.colour(green);
 tempo.canSet=[this]{return !processor.holdingLoops()&&!processor.loopTempoFromHost.load();};
 tempo.current=[this]{return processor.state.getRawParameterValue("loopTempo")->load();};
 tempo.onType=[this](float bpm){if(auto* q=processor.state.getParameter("loopTempo")){q->beginChangeGesture();q->setValueNotifyingHost(q->convertTo0to1(bpm));q->endChangeGesture();}};
 tempo.onTap=[this]{processor.tapLoopTempo();};
 tempo.onBegin=[this]{if(auto* q=processor.state.getParameter("loopTempo"))q->beginChangeGesture();};
 tempo.onEnd=[this]{if(auto* q=processor.state.getParameter("loopTempo"))q->endChangeGesture();};
 tempo.onMove=[this](float delta){if(processor.holdingLoops()||processor.loopTempoFromHost.load())return;
  if(auto* q=processor.state.getParameter("loopTempo"))q->setValueNotifyingHost(q->convertTo0to1(juce::jlimit(40.f,240.f,processor.state.getRawParameterValue("loopTempo")->load()+delta)));};
 surface.addAndMakeVisible(tempo);

 // The equalizer's screen, and its full-size view.
 eqDisplay.glass=true;eqDisplay.face=juce::Typeface::createSystemTypefaceFor(LifebloodArt::oxaniumsemibold_ttf,LifebloodArt::oxaniumsemibold_ttfSize);
 eqDisplay.setBounds(box(L::pedals[eqPedal].screen).toNearestInt());eqDisplay.setWantsKeyboardFocus(false);eqDisplay.onSelection=[this](int i){selectBand(i);};
 surface.addAndMakeVisible(eqDisplay);
 expandedEq.large=true;expandedEq.setBounds(eqPanel.reduced(20).withTrimmedTop(32).withTrimmedBottom(46).toNearestInt());expandedEq.onSelection=[this](int i){selectBand(i);};
 surface.addChildComponent(expandedEq);
 closeEq.getProperties().set("plain",true);closeEq.setBounds(juce::Rectangle<float>(eqPanel.getRight()-140,eqPanel.getBottom()-52,120,34).toNearestInt());
 closeEq.setTooltip("Close the full-size equalizer. Escape, too.");closeEq.onClick=[this]{showEq(false);};surface.addChildComponent(closeEq);
 selectBand(selectedBand);

 // SETUP.
 setupPanel.setBounds(setupBounds.toNearestInt());surface.addChildComponent(setupPanel);
 {auto& s=setupPanel;
  s.floor.setSliderStyle(juce::Slider::LinearHorizontal);s.floor.setTextBoxStyle(juce::Slider::TextBoxRight,false,90,26);s.floor.setTextValueSuffix(" dB");s.floor.setBounds(24,94,492,28);s.addAndMakeVisible(s.floor);
  floorAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state,"floor",s.floor);
  s.guard.setBounds(20,138,200,28);s.addAndMakeVisible(s.guard);toggles.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,"guardOn",s.guard));
  s.bypass.setBounds(250,138,240,28);s.addChildComponent(s.bypass);s.bypass.setVisible(!p.isHostedInChain());toggles.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,"bypass",s.bypass));
  s.audio.setBounds(24,186,150,34);s.addChildComponent(s.audio);s.audio.onClick=[this]{if(chainSetup)chainSetup();else if(processor.audioSettings)processor.audioSettings();};
  s.close.setBounds(406,186,110,34);s.addAndMakeVisible(s.close);s.close.onClick=[this]{showSetup(false);};}

 // Header.
 refreshPresets();presets.refreshLibrary=[this]{refreshPresets();};
 presets.onChange=[this]{const int id=presets.getSelectedId();if(id==1000000){refreshPresets();presetFile(false);}else if(id>=100&&id<100+int(userPresets.size()))loadUserPreset(userPresets[size_t(id-100)]);else if(id>0&&id<=processor.getNumPrograms())processor.setCurrentProgram(id-1);};
 save.onClick=[this]{presetFile(true);};setupButton.onClick=[this]{showSetup(!setup);};
 setupButton.setTooltip("Sustain floor, peak guard, the audio device and the looper's keys");
 for(auto* c:std::array<juce::Component*,3>{&presets,&save,&setupButton})surface.addAndMakeVisible(c);
 // The Chain shows no header strip: its toolbar has the preset and SAVE, and
 // SETUP (FLOOR, PEAK GUARD, the audio device) sits beside DYNAMICS' switch.
 if(processor.isHostedInChain()){presets.setVisible(false);save.setVisible(false);setupButton.setBounds(836,474,100,30);setupButton.getProperties().set("steel",true);}
 else jedipalm::SectionHeader::controls(presets,save,setupButton);

 // Keys go to the board, never to a button or a list it last clicked: a list
 // with the focus would take LEFT and RIGHT from a page turner.
 setWantsKeyboardFocus(true);
 for(auto* child:surface.getChildren())if(child!=&expandedEq)child->setWantsKeyboardFocus(false);
 for(auto* child:setupPanel.getChildren())child->setWantsKeyboardFocus(false);

 AnalysisFrame stale;while(processor.analysis.pop(stale)){}
 for(auto* a:{&processor.analysis.input,&processor.analysis.output,&processor.analysis.dynOutput,&processor.analysis.gr,&processor.analysis.sustain,&processor.analysis.guard})a->store(0);
 processor.analysis.active=true;
 screenFit.initialise(*this,L::width/L::height,{int(L::width),int(L::height)},{600,716},{1500,1791},p.isHostedInChain());
 timerCallback();startTimerHz(30);
}
LifebloodEditor::~LifebloodEditor(){stopTimer();processor.analysis.active=false;setLookAndFeel(nullptr);if(--jedipalm::SectionHeader::owners==0)jedipalm::SectionHeader::heading=nullptr;}
void LifebloodEditor::resized(){surface.setTransform(juce::AffineTransform::scale(float(getWidth())/L::width));}
void LifebloodEditor::set(const char* id,float v){if(auto* q=processor.state.getParameter(id)){q->beginChangeGesture();q->setValueNotifyingHost(q->convertTo0to1(v));q->endChangeGesture();}}
bool LifebloodEditor::on(const char* id)const{return processor.state.getRawParameterValue(id)->load()>.5f;}
int LifebloodEditor::choice(const char* id)const{return juce::roundToInt(processor.state.getRawParameterValue(id)->load());}
bool LifebloodEditor::powered(int pedal)const{return pedal==looperPedal||(!on("bypass")&&on(pedalSwitch[size_t(pedal)]));}
// Outside the Complete Chain there is no amp: the loops are Lifeblood's output.
bool LifebloodEditor::loopPointAfter()const{return processor.isHostedInChain()&&(processor.holdingLoops()?processor.looperAfterAmp():on("loopPoint"));}
void LifebloodEditor::repaintSurface(juce::Rectangle<float> r){repaint(r.transformedBy(surface.getTransform()).getSmallestIntegerContainer().expanded(2));}

void LifebloodEditor::attachKnob(size_t n,int i){
 const auto& k=L::knobs[n];auto& knob=knobs[n];const auto& info=parameters[size_t(i)];
 knobAttachments[n].reset();knobParameter[n]=i;
 const juce::String pedal=k.pedal>=0?juce::String(L::pedals[k.pedal].name).toLowerCase():juce::String();
 const juce::String name=(pedal.isEmpty()?juce::String():pedal.substring(0,1).toUpperCase()+pedal.substring(1)+" ")+info.name;
 knob.setName(name);knob.setComponentID(info.id);readouts[n].setComponentID(juce::String(info.id)+".readout");
 knobAttachments[n]=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,info.id,knob);
 // Frequencies and Q turn on the scale the ear hears them on.
 if(i>=Freq1&&i<=Q5){juce::NormalisableRange<double> range(info.lo,info.hi,info.step);range.setSkewForCentre(i<=Freq5?1000.:i==Q1||i==Q5?.6:1.5);knob.setNormalisableRange(range);}
 knob.setDoubleClickReturnValue(true,info.initial);
 juce::String tip=name+" / drag to adjust, double-click to reset";
 if(i==Sustain)tip="Sustain / lifts a note's decay, up to 18 dB, while the string still rings above the floor (SETUP)";
 if(i==Compress)tip="Compression / a soft knee: more lowers the threshold and raises the ratio";
 if(i==CompMix)tip="Parallel / how much of the compressed sound is blended with your playing";
 if(i==TunerRef)tip="Reference / the A the tuner tunes to, 415 to 466 Hz";
 if(i>=LoopLevel1&&i<=LoopLevel4)tip="Loop "+juce::String(i-LoopLevel1+1)+" level / 100% is as it was played";
 if(i==LoopClick)tip="Click / the metronome's level. ON, beside it, says when it plays. It is never recorded.";
 if(i>=Q1&&i<=Q5&&(i==Q1||i==Q5))tip=name+" / the shelf's slope";
 knob.setTooltip(tip);
}
void LifebloodEditor::selectBand(int band){
 selectedBand=juce::jlimit(0,4,band);eqDisplay.selected=selectedBand;expandedEq.selected=selectedBand;
 for(size_t n=0;n<std::size(L::knobs);++n)if(juce::String(L::knobs[n].param).startsWith("eqBand"))attachKnob(n,bandParameter(L::knobs[n].param,selectedBand));
 for(size_t n=0;n<std::size(L::lamps);++n)if(L::lamps[n].pedal==eqPedal)lamps[n].setToggleState(L::lamps[n].index==selectedBand,juce::dontSendNotification);
 eqDisplay.repaint();expandedEq.repaint();repaint();
}
// The board, or one overlay over it with everything else on the board hidden.
void LifebloodEditor::showBoard(){
 for(auto* child:surface.getChildren()){
  if(child==&expandedEq||child==&closeEq)child->setVisible(eqLarge);
  else if(child==&setupPanel)child->setVisible(setup);
  else if(bool(child->getProperties().getWithDefault("readout",false)))child->setVisible(false);
  else child->setVisible(!eqLarge&&!setup);
 }
 setupPanel.audio.setVisible(chainSetup!=nullptr||processor.audioSettings!=nullptr);
 if(eqLarge)expandedEq.grabKeyboardFocus();else if(isShowing())grabKeyboardFocus();
 lastState=-1;repaint();
}
void LifebloodEditor::showEq(bool visible){eqLarge=visible;if(visible)setup=false;showBoard();}
void LifebloodEditor::showSetup(bool visible){setup=visible;if(visible)eqLarge=false;showBoard();}
bool LifebloodEditor::keyPressed(const juce::KeyPress& key){
 if(key==juce::KeyPress::escapeKey){if(eqLarge){showEq(false);return true;}if(setup){showSetup(false);return true;}return false;}
 return keys.pressed(processor,key);
}
bool LifebloodEditor::keyStateChanged(bool){keys.released();return false;}

void LifebloodEditor::sprite(juce::Graphics& g,std::string_view id,float alpha)const{
 const auto* s=L::sprite(id);if(s==nullptr||alpha<=.001f)return;
 g.setOpacity(juce::jlimit(0.f,1.f,alpha));
 g.drawImageTransformed(cells[size_t(s-L::sprites)],juce::AffineTransform::scale(s->at.w/s->cell.w,s->at.h/s->cell.h).translated(s->at.x,s->at.y));
 g.setOpacity(1);
}

void LifebloodEditor::paint(juce::Graphics& g){
 // The plate, resampled once per size so the board itself is a straight copy.
 const float physical=g.getInternalContext().getPhysicalPixelScaleFactor();
 const int w=juce::roundToInt(float(getWidth())*physical),h=juce::roundToInt(float(getHeight())*physical);
 if(scaledPlate.getWidth()!=w||scaledPlate.getHeight()!=h)scaledPlate=plate.rescaled(juce::jmax(1,w),juce::jmax(1,h),juce::Graphics::highResamplingQuality);
 g.drawImage(scaledPlate,getLocalBounds().toFloat());
 g.addTransform(surface.getTransform());g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
 auto& tuner=processor.tuner();const bool inTune=tuner.note.load()>=0&&std::abs(tuner.cents.load())<3;
 for(int pedal=0;pedal<4;++pedal){
  const juce::String id=L::pedals[pedal].id;const bool engaged=on(pedalSwitch[size_t(pedal)]),live=powered(pedal);
  // Legends and lamps keep showing the selection when a pedal is off, dimmed.
  const float shown=live?1.f:.42f;
  if(pedal==tunerPedal)sprite(g,on("tunerMute")?"tuner.mode.0":"tuner.mode.1",shown);
  if(pedal==eqPedal)sprite(g,"equalizer.mode."+std::to_string(selectedBand),shown);
  if(!engaged)continue;
  // A bypassed board still shows which pedals are engaged, at standby.
  const float light=live?1.f:.3f;
  sprite(g,(id+".bar.top").toStdString(),light);sprite(g,(id+".bar.bottom").toStdString(),light);sprite(g,(id+".ring").toStdString(),light);
  if(!live)continue;
  const float breathe=pedal==tunerPedal?(inTune?1.f:.6f):pedal==1?.78f+.22f*juce::jlimit(0.f,1.f,(dB(in)+36)/36):pedal==dynamicsPedal?.75f+.25f*juce::jmin(1.f,gr/6):.9f;
  sprite(g,(id+".glyph").toStdString(),breathe);
 }
 if(buttons[0].isMouseOver())sprite(g,"equalizer.button");
 paintLooper(g);
 if(powered(tunerPedal))paintTuner(g);
 if(powered(dynamicsPedal))paintDynamics(g);
 paintLoopScreen(g);
 paintFooter(g);
 if(!processor.isHostedInChain())jedipalm::SectionHeader::paint(g,"LIFEBLOOD",in,out,L::width,L::header);
 if(eqLarge||setup)paintOverlay(g);
 // A test build says so outside the Complete Chain; in it, the status bar does.
}

// The looper's lights: green while loops play, red while one records or the
// count-in runs, amber for a loop waiting for its bar line.
void LifebloodEditor::paintLooper(juce::Graphics& g)const{
 const auto& v=processor.looper();
 std::array<int,4> state{};bool any=false,recording=false,armed=false;
 for(size_t k=0;k<4;++k){state[k]=v.loop[k].state.load();any|=state[k]!=Looper::Empty;recording|=state[k]==Looper::Recording;armed|=state[k]==Looper::Armed;}
 const bool running=v.running.load(),counting=v.counting.load(),blink=std::fmod(clock*2.,1.)<.55;
 const bool hot=recording||counting;
 const auto bars=[&](const char* suffix,float a){sprite(g,std::string("looper.bar.top")+suffix,a);sprite(g,std::string("looper.bar.bottom")+suffix,a);};
 if(hot)bars(".rec",1);else if(armed)bars(".rec",blink?.9f:.25f);else if(running&&any)bars("",1);
 for(size_t k=0;k<4;++k){const auto base="looper.pad."+std::to_string(k);
  switch(state[k]){
   case Looper::Armed:sprite(g,base+".arm",blink?1.f:.35f);break;
   case Looper::Recording:sprite(g,base+".rec");break;
   case Looper::Playing:sprite(g,base+".play",running?1.f:.45f);break;
   case Looper::Muted:sprite(g,base+".play",.22f);break;
   default:break;}}
 if(any){sprite(g,"looper.loopUndo",buttons[1].isMouseOver()?1.f:.6f);sprite(g,"looper.loopClear",buttons[2].isMouseOver()?1.f:.6f);}
 // PRE / POST: where the loops are; dim while they hold it, or outside the Chain.
 if(processor.isHostedInChain())sprite(g,loopPointAfter()?"looper.mode.1":"looper.mode.0",processor.holdingLoops()?.45f:1.f);
 if(hot){sprite(g,"looper.jewel.rec");sprite(g,"looper.ring.rec");}
 else if(armed)sprite(g,"looper.jewel.rec",blink?1.f:.25f);
 else if(running&&any){sprite(g,"looper.jewel.play");sprite(g,"looper.ring.play");}
 if(any&&!running)sprite(g,"looper.jewel.stop");
 if(running&&any)sprite(g,"looper.glyph",.75f+.25f*juce::jmin(1.f,v.loop[0].level.load()*4));
}

// A shallow arc of cents across the top of the screen, with a marker riding
// it, and the note large beneath: nothing crosses the note's name.
void LifebloodEditor::paintTuner(juce::Graphics& g)const{
 const auto& p=L::pedals[tunerPedal];const auto s=box(p.screen);const juce::Colour accent(p.accent);
 auto& t=processor.tuner();const int note=t.note.load();const float cents=t.cents.load();const bool reading=note>=0&&note<12,inTune=reading&&std::abs(cents)<3;
 // The arc's centre is below the screen; 50 cents either way is 30 degrees.
 const float cx=s.getCentreX(),cy=s.getBottom()+30,R=100,span=30,baseline=s.getY()+92;
 const auto at=[&](float degrees,float radius){const float a=juce::degreesToRadians(degrees);return juce::Point<float>(cx+std::sin(a)*radius,cy-std::cos(a)*radius);};
 for(int i=-10;i<=10;++i){const bool major=i%5==0;
  g.setColour(accent.withAlpha(i==0?.9f:major?.5f:.22f));g.drawLine(juce::Line<float>(at(float(i)*span/10,R-(major?9.f:5.f)),at(float(i)*span/10,R)),i==0?1.6f:1.f);}
 const float reference=processor.state.getRawParameterValue("tunerRef")->load();
 if(!reading){caption(g,"PLAY A STRING",cx,baseline-4,9,1.6f,accent.withAlpha(.6f),0);
  caption(g,"A "+juce::String(reference,1)+" HZ",s.getRight()-10,s.getY()+17,7.6f,1.3f,accent.withAlpha(.7f),1);return;}
 const auto colour=inTune?accent:amber;const float d=juce::jlimit(-50.f,50.f,cents)*span/50;
 juce::Path marker;marker.startNewSubPath(at(d,R-15));marker.lineTo(at(d,R+3));
 g.setColour(colour.withAlpha(.3f));g.strokePath(marker,juce::PathStrokeType(6,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 g.setColour(colour);g.strokePath(marker,juce::PathStrokeType(2.2f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 // Which way to turn: the arrow on the flat side lights when flat, and the
 // sharp side's when sharp; both, in tune.
 const auto arrow=[&](float x,bool pointsRight,bool lit){juce::Path a;const float y=baseline-11,w=6,h=5;
  if(pointsRight)a.addTriangle(x-w,y-h,x-w,y+h,x,y);else a.addTriangle(x+w,y-h,x+w,y+h,x,y);
  g.setColour((inTune?accent:amber).withAlpha(lit?.95f:.14f));g.fillPath(a);};
 arrow(cx-44,true,inTune||cents<0);arrow(cx+44,false,inTune||cents>0);
 const juce::String name=jedipalm::noteNames[size_t(note)];
 caption(g,name,cx,baseline,30,0,inTune?accent:white,0);
 caption(g,juce::String(t.octave.load()),cx+juce::GlyphArrangement::getStringWidth(font(30),name)*.5f+3,baseline,11,0,(inTune?accent:white).withAlpha(.75f));
 caption(g,(cents>=0?"+":"")+juce::String(juce::roundToInt(cents))+" CENTS",s.getX()+10,s.getY()+17,7.6f,1.3f,colour.withAlpha(.8f));
 caption(g,juce::String(t.frequency.load(),1)+" HZ",s.getRight()-10,s.getY()+17,7.6f,1.3f,accent.withAlpha(.7f),1);
}

void LifebloodEditor::paintDynamics(juce::Graphics& g)const{
 const auto& p=L::pedals[dynamicsPedal];const auto s=box(p.screen);const juce::Colour accent(p.accent);
 const auto ladder=[&](float x,float y,float w,float fraction,bool fromRight){const int n=36;const float step=w/float(n);
  for(int i=0;i<n;++i){const bool shown=fromRight?float(i)>=float(n)*(1-fraction):float(i)<float(n)*fraction,hotSegment=!fromRight&&float(i)>float(n)*.86f;
   g.setColour((hotSegment?red:fromRight?amber:accent).withAlpha(shown?.95f:.07f));g.fillRoundedRectangle(x+float(i)*step,y,step-1.6f,9,1);}};
 const std::array<std::tuple<const char*,float,bool>,3> rows{{{"IN",(dB(in)+48)/48,false},{"GR",gr/24,true},{"OUT",(dB(dynamics)+48)/48,false}}};
 for(size_t i=0;i<rows.size();++i){const auto [label,fraction,reduction]=rows[i];const float y=s.getY()+30+float(i)*24;
  caption(g,label,s.getX()+16,y+8,8,1.2f,accent.withAlpha(.75f));ladder(s.getX()+48,y,s.getWidth()-150,juce::jlimit(0.f,1.f,fraction),reduction);}
 caption(g,"LIFT",s.getRight()-16,s.getY()+21,8.5f,1.6f,accent.withAlpha(.7f),1);
 caption(g,(lift>=.05f?"+":"")+juce::String(lift,1),s.getRight()-16,s.getY()+56,22,0,accent,1);
 caption(g,"DB",s.getRight()-16,s.getY()+72,7.6f,1.4f,accent.withAlpha(.6f),1);
 caption(g,"GR "+juce::String(gr>=.05f?-gr:0.f,1),s.getRight()-16,s.getY()+96,8,1.3f,amber.withAlpha(.85f),1);
}

// Four lanes, one per loop, each its own length: the loop's waveform, lit to
// where its playhead has reached, under a line that says what the looper is doing.
void LifebloodEditor::paintLoopScreen(juce::Graphics& g)const{
 const auto& p=L::pedals[looperPedal];const auto s=box(p.screen);const auto& v=processor.looper();
 const bool running=v.running.load(),counting=v.counting.load(),locked=v.locked.load();
 std::array<int,4> state{};for(size_t k=0;k<4;++k)state[k]=v.loop[k].state.load();
 int recording=-1,armed=-1;bool any=false;for(int k=0;k<4;++k){if(state[size_t(k)]==Looper::Recording&&recording<0)recording=k;if(state[size_t(k)]==Looper::Armed&&armed<0)armed=k;any|=state[size_t(k)]!=Looper::Empty;}
 juce::String left;juce::Colour leftColour=green;
 if(counting){left="COUNT IN "+juce::String(v.beatsToGo.load());leftColour=red;}
 else if(recording>=0){left="REC LOOP "+juce::String(recording+1);leftColour=red;}
 else if(armed>=0){left="LOOP "+juce::String(armed+1)+" IN "+juce::String(juce::jmax(1,int(std::ceil(v.loop[size_t(armed)].startsIn.load()))));leftColour=amber;}
 else if(running&&any)left="PLAY";
 else if(any){left="STOPPED";leftColour=amber;}
 else left="READY";
 if(any&&!counting&&recording<0&&clock-exportedAt<2.5){left="EXPORTED";leftColour=amber;}
 caption(g,left,s.getX()+14,s.getY()+L::statusY,8.5f,1.6f,leftColour.withAlpha(any||counting?.95f:.55f));
 if(processor.isHostedInChain())caption(g,loopPointAfter()?"POST AMP":"PRE AMP",s.getCentreX(),s.getY()+L::statusY,8,1.4f,green.withAlpha(.55f),0);
 const juce::String right=running&&locked&&v.bar.load()>0?"BAR "+juce::String(v.bar.load())+" / "+juce::String(v.bars.load()):barsText(processor.loopBars());
 caption(g,right,s.getRight()-14,s.getY()+L::statusY,8.5f,1.6f,green.withAlpha(running?.85f:.5f),1);
 const auto& ln=L::lanes;
 for(size_t k=0;k<4;++k){
  const float lx=s.getX()+ln.x,ly=s.getY()+ln.y+float(k)*ln.step,mid=ly+ln.h*.5f;const int st=state[k];
  const juce::Colour c=st==Looper::Recording?red:st==Looper::Armed?amber:green;
  caption(g,juce::String(int(k)+1),s.getX()+14,mid+3,8,0,c.withAlpha(st==Looper::Empty?.25f:.85f));
  g.setColour(c.withAlpha(.05f));g.fillRoundedRectangle(lx,ly,ln.w,ln.h,2);
  if(st==Looper::Empty)continue;
  if(st==Looper::Armed){g.setColour(amber.withAlpha(std::fmod(clock*2.,1.)<.55?.5f:.18f));g.drawRoundedRectangle(lx+.5f,ly+.5f,ln.w-1,ln.h-1,2,1);continue;}
  const float phase=v.loop[k].phase.load(),dim=st==Looper::Muted?.22f:1.f;
  const int bins=Looper::overviewBins;const float step=ln.w/float(bins);
  for(int b=0;b<bins;++b){const float t=(float(b)+.5f)/float(bins);
   const float level=juce::jlimit(0.f,1.f,(dB(v.loop[k].overview[size_t(b)].load())+42)/42);if(level<=0)continue;
   const float half=juce::jmax(.6f,level*ln.h*.46f);
   g.setColour(c.withAlpha((st==Looper::Recording||t<=phase||!running?.85f:.5f)*dim));g.fillRoundedRectangle(lx+float(b)*step+.3f,mid-half,juce::jmax(1.f,step-.8f),half*2,.8f);}
  if(st==Looper::Recording||(running&&st!=Looper::Muted)){const float px=lx+ln.w*phase;
   g.setColour(juce::Colours::white.withAlpha(.22f));g.fillRect(px-1.5f,ly-2,3.f,ln.h+4);g.setColour(juce::Colours::white.withAlpha(.85f));g.fillRect(px-.5f,ly-2,1.f,ln.h+4);}
 }
 // The count-in, large, before the first loop.
 if(counting&&!locked)return;
 if(counting){const auto lanes=juce::Rectangle<float>(s.getX()+ln.x,s.getY()+ln.y,ln.w,ln.step*3+ln.h);
  g.setColour(juce::Colour(0xff050908).withAlpha(.72f));g.fillRoundedRectangle(lanes,3);
  caption(g,juce::String(v.beatsToGo.load()),lanes.getCentreX(),lanes.getCentreY()+16,44,0,red,0);}
}

void LifebloodEditor::paintFooter(juce::Graphics& g)const{
 // ON lights while the click would play; EXPORT lights under the pointer, and
 // for a moment after a loop is saved.
 const bool clickOn=processor.looper().clickOn.load();
 if(clickOn||buttons[3].isMouseOver())sprite(g,"footer.loopClickOn",clickOn?1.f:.35f);
 const bool flashing=clock-exportedAt<2.5;
 if(processor.holdingLoops()&&(buttons[4].isMouseOver()||flashing))sprite(g,"footer.loopExport",flashing?1.f:.7f);
 segments(g,L::tempoDigits,0,0,juce::String(juce::jlimit(0.f,999.9f,processor.looper().bpm.load()),1).paddedLeft(' ',5),green);
 const juce::String source=processor.holdingLoops()?"LOCKED":processor.loopTempoFromHost.load()?"HOST":"TAP";
 caption(g,source,L::tempo.x+L::tempo.w-6,L::tempo.y+L::tempo.h-7,6.5f,.3f,green.withAlpha(.7f),1);
}

void LifebloodEditor::paintOverlay(juce::Graphics& g)const{
 g.setColour(juce::Colours::black.withAlpha(.84f));g.fillRect(0.f,0.f,L::width,L::height);
 if(!eqLarge)return;
 g.setColour(ink);g.fillRoundedRectangle(eqPanel,12);g.setColour(teal.withAlpha(.4f));g.drawRoundedRectangle(eqPanel.reduced(.5f),12,1);
 caption(g,"EQUALIZER",eqPanel.getX()+24,eqPanel.getY()+36,15,3,white);
 caption(g,"DRAG A BAND TO SHAPE YOUR TONE",eqPanel.getRight()-24,eqPanel.getY()+34,8.6f,1.6f,muted,1);
}

void LifebloodEditor::updateMeters(){
 auto& a=processor.analysis;const float inNow=a.input.exchange(0),outNow=a.output.exchange(0),dynNow=a.dynOutput.exchange(0);
 in=std::max(inNow,in*.88f);out=std::max(outNow,out*.88f);dynamics=std::max(dynNow,dynamics*.88f);
 gr=std::max(a.gr.exchange(0),gr*.87f);lift=std::max(a.sustain.exchange(0),lift*.9f);a.guard.store(0);
 AnalysisFrame f;int read=0;while(a.pop(f)){spectrum.push(f);++read;}
 spectrum.rate=a.rate.load();if(read==0){if(++idleFrames>3){AnalysisFrame zero;for(int i=0;i<1024;++i)spectrum.push(zero);}}else idleFrames=0;spectrum.update();
}

void LifebloodEditor::timerCallback(){
 const double now=juce::Time::getMillisecondCounterHiRes()*.001;const double dt=lastTick>0?juce::jlimit(0.,.2,now-lastTick):1./30;lastTick=now;clock+=dt;
 updateMeters();
 // CUSTOM's window shows the custom length, wherever it was set from.
 if(const int custom=choice("loopBarsCustom");custom!=lastCustomBars){lastCustomBars=custom;loopLength.changeItemText(LoopBarsCustom+1,barsText(custom));
  // Asked from the parameter: once the item's text changes, the box no
  // longer reports it as selected.
  if(choice("loopBars")==LoopBarsCustom)loopLength.setSelectedId(LoopBarsCustom+1,juce::dontSendNotification);}
 // Keys work from the moment the board is shown, if its window already has
 // the focus. It never takes the focus from another window.
 if(auto* peer=getPeer();peer==nullptr||!peer->isFocused())keys.reset();
 else if(!focused&&isShowing()){focused=true;if(!hasKeyboardFocus(true))grabKeyboardFocus();}
 for(size_t n=0;n<std::size(L::knobs);++n){
  auto& knob=knobs[n];auto& label=readouts[n];
  if(!label.isBeingEdited())label.setText(valueText(knobParameter[n],knob.getValue()),juce::dontSendNotification);
  label.setVisible(!eqLarge&&!setup&&(knob.isMouseOverOrDragging()||label.isMouseOver()||label.isBeingEdited()));
 }
 muteSwitch.setValue(on("tunerMute")?0:1,juce::dontSendNotification);
 for(size_t n=0;n<std::size(L::lamps);++n)if(L::lamps[n].pedal==looperPedal)lamps[n].setToggleState(processor.isHostedInChain()&&L::lamps[n].index==(loopPointAfter()?1:0),juce::dontSendNotification);
 const auto program=processor.getCurrentProgram();const auto userName=processor.getUserPresetName();
 if(program!=lastProgram||userName!=lastUserPreset){lastProgram=program;lastUserPreset=userName;if(userName.isEmpty())presets.setSelectedId(program+1,juce::dontSendNotification);else presets.setText(userName,juce::dontSendNotification);}
 // Repaint everything when a switch or a state changes; otherwise only what moves.
 const auto& v=processor.looper();
 juce::int64 signature=on("bypass")?1:0;
 for(auto* id:{"tunerOn","preOn","compOn","eqOn","tunerMute"})signature=signature*2+(on(id)?1:0);
 signature=signature*5+selectedBand;signature=signature*2+(loopPointAfter()?1:0);signature=signature*2+(processor.holdingLoops()?1:0);
 for(size_t k=0;k<4;++k)signature=signature*5+v.loop[k].state.load();
 signature=signature*2+(v.running.load()?1:0);signature=signature*2+(eqLarge?1:0);signature=signature*2+(setup?1:0);
 for(auto& b:buttons)signature=signature*2+(b.isMouseOver()?1:0);
 signature=signature*2+(v.clickOn.load()?1:0);signature=signature*2+(clock-exportedAt<2.5?1:0);
 signature=signature*17+processor.loopBars();
 if(signature!=lastState){
  lastState=signature;
  for(size_t n=0;n<std::size(L::knobs);++n){const int pedal=L::knobs[n].pedal;knobs[n].getProperties().set("lit",pedal<0||powered(pedal)?1.f:.3f);knobs[n].repaint();}
  repaint();return;
 }
 if(!processor.isHostedInChain())repaintSurface({0,0,L::width,L::header});repaintSurface(box(L::tempo));
 for(int pedal:{tunerPedal,dynamicsPedal})if(powered(pedal))repaintSurface(box(L::pedals[pedal].screen));
 for(int pedal=0;pedal<4;++pedal)if(powered(pedal))if(const auto* s=L::sprite(std::string(L::pedals[pedal].id)+".glyph"))repaintSurface(box(s->at));
 if(powered(eqPedal))eqDisplay.repaint();if(eqLarge)expandedEq.repaint();
 // The looper moves whenever it holds loops or counts in.
 if(v.locked.load()||v.counting.load())repaintSurface(box(L::pedals[looperPedal].box));
}

void LifebloodEditor::refreshPresets(){
 presets.clear(juce::dontSendNotification);for(int i=0;i<processor.getNumPrograms();++i)presets.addItem(processor.getProgramName(i),i+1);
 auto files=jedipalm::userDataFolder("Lifeblood").getChildFile("Presets").findChildFiles(juce::File::findFiles,false,"*.lifeblood");files.sort();userPresets.clear();if(!files.isEmpty())presets.addSectionHeading("Your presets");
 for(auto& file:files){presets.addItem(file.getFileNameWithoutExtension(),100+int(userPresets.size()));userPresets.push_back(file);}
 const auto name=processor.getUserPresetName();if(name.isEmpty())presets.setSelectedId(processor.getCurrentProgram()+1,juce::dontSendNotification);else presets.setText(name,juce::dontSendNotification);
}
void LifebloodEditor::loadUserPreset(const juce::File& file){
 juce::MemoryBlock b;if(file.getSize()>1024*1024||!file.loadFileAsData(b))return;auto xml=juce::AudioProcessor::getXmlFromBinary(b.getData(),int(b.getSize()));if(!xml||!xml->hasTagName("LIFEBLOOD"))return;
 processor.setStateInformation(b.getData(),int(b.getSize()));processor.setUserPresetName(file.getFileNameWithoutExtension());refreshPresets();
}
void LifebloodEditor::presetFile(bool saving){
 auto folder=jedipalm::userDataFolder("Lifeblood").getChildFile("Presets");folder.createDirectory();
 chooser=std::make_unique<juce::FileChooser>(saving?"Save Lifeblood preset":"Load Lifeblood preset",folder.getChildFile("Lifeblood.lifeblood"),"*.lifeblood");
 const auto flags=saving?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting:juce::FileBrowserComponent::openMode;
 juce::Component::SafePointer<LifebloodEditor> safe(this);
 chooser->launchAsync(flags|juce::FileBrowserComponent::canSelectFiles,[safe,saving,folder](const juce::FileChooser& c){
  if(!safe)return;auto file=c.getResult();if(file==juce::File{})return;
  const auto problem=[](const juce::String& detail){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Lifeblood preset",detail);};
  if(saving){file=jedipalm::withExtension(file,"lifeblood");const auto previous=safe->processor.getUserPresetName();safe->processor.setUserPresetName(file.getFileNameWithoutExtension());juce::MemoryBlock b;safe->processor.getStateInformation(b);if(!file.replaceWithData(b.getData(),b.getSize())){safe->processor.setUserPresetName(previous);problem("Could not save here. Choose a writable folder and try again.");return;}}
  else {juce::MemoryBlock b;if(file.getSize()>1024*1024||!file.loadFileAsData(b)){problem("Could not read this preset.");return;}auto xml=juce::AudioProcessor::getXmlFromBinary(b.getData(),int(b.getSize()));if(!xml||!xml->hasTagName("LIFEBLOOD")){problem("Choose a Lifeblood .lifeblood preset. Your current settings have been kept.");return;}safe->processor.setStateInformation(b.getData(),int(b.getSize()));safe->processor.setUserPresetName(file.getFileNameWithoutExtension());}
  if(file.getParentDirectory()!=folder){auto target=folder.getNonexistentChildFile(file.getFileNameWithoutExtension(),".lifeblood");if(!file.copyFileTo(target)){problem("Preset loaded, but could not add it to the preset library.");return;}}
  safe->refreshPresets();
 });
}

// LOOP LENGTH's menu: the usual lengths, then CUSTOM with every length from 1
// to 16 bars. Choosing one there makes it the custom length and selects it.
// The box counts its menu as open until told otherwise, chosen or not, or it
// never opens again.
void LifebloodEditor::chooseLoopLength(int id){
 loopLength.hidePopup();
 if(id>100){set("loopBarsCustom",float(id-100));set("loopBars",float(LoopBarsCustom));}
 else if(id>0)set("loopBars",float(id-1));
}
void LifebloodEditor::loopLengthMenu(){
 const int selected=choice("loopBars"),custom=choice("loopBarsCustom");
 juce::PopupMenu menu,lengths;menu.setLookAndFeel(&look);
 for(int i=0;i<int(loopBarChoices.size());++i)menu.addItem(i+1,barsText(loopBarChoices[size_t(i)]),true,selected==i);
 for(int n=1;n<=customBarsMax;++n)lengths.addItem(100+n,barsText(n),true,selected==LoopBarsCustom&&custom==n);
 menu.addSeparator();menu.addSubMenu("CUSTOM",lengths,true,nullptr,selected==LoopBarsCustom);
 juce::Component::SafePointer<LifebloodEditor> safe(this);
 menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&loopLength).withMinimumWidth(loopLength.getWidth()),[safe](int id){
  if(safe)safe->chooseLoopLength(id);
 });
}
// EXPORT: a WAV of what the loops play, named by its tempo, in the user's
// Documents unless they choose elsewhere.
void LifebloodEditor::exportLoops(){
 const auto problem=[](const juce::String& detail){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Export the loops",detail);};
 if(!processor.holdingLoops()){problem("Record a loop first.");return;}
 auto folder=juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("JediPalm").getChildFile("Loops");folder.createDirectory();
 const juce::String name="Lifeblood loop "+juce::String(juce::roundToInt(processor.looper().bpm.load()))+" BPM";
 chooser=std::make_unique<juce::FileChooser>("Export the loops",folder.getNonexistentChildFile(name,".wav",false),"*.wav");
 juce::Component::SafePointer<LifebloodEditor> safe(this);
 chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe,problem](const juce::FileChooser& c){
  if(!safe)return;auto file=c.getResult();if(file==juce::File{})return;
  const auto result=safe->processor.exportLoops(jedipalm::withExtension(file,"wav"));
  if(result.failed()){problem(result.getErrorMessage());return;}
  safe->exportedAt=safe->clock;safe->repaint();
 });
}
