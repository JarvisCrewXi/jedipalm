#include "../ui/Readable.h"
#include "../ui/UserDataPaths.h"
#include "Editor.h"
#include "RevenantArt.h"
using namespace revenant;
namespace L=revenant::layout;
namespace {
const juce::Colour white(0xffe2eeea),muted(0xff8aa3a4),ink(0xff071214),lime(0xffc3f276),teal(0xff63d2d6);
// Pedals in Layout.h's board order, and the footswitch each one follows.
constexpr std::array<const char*,6> pedalSwitch{"chorusOn","flangerOn","delayOn","velvetOn","tremOn","wraithOn"};
constexpr int chorusPedal=0,flangerPedal=1,delayPedal=2,velvetPedal=3,tremoloPedal=4,wraithPedal=5;
// Board labels are Oxanium SemiBold at a CSS pixel size with letter-spacing in
// pixels; JUCE wants the spacing as a fraction of the font's height.
juce::Font font(float points,float spacing=0){
 static auto face=juce::Typeface::createSystemTypefaceFor(RevenantArt::oxaniumsemibold_ttf,RevenantArt::oxaniumsemibold_ttfSize);
 const juce::Font f(juce::FontOptions(face).withPointHeight(jedipalm::readableSize(points)));
 return f.withExtraKerningFactor(spacing/f.getHeight());
}
int parameterIndex(const char* id){for(int i=0;i<Count;++i)if(juce::String(parameters[size_t(i)].id)==id)return i;jassertfalse;return 0;}
juce::String valueText(int i,double value){
 const auto& info=parameters[size_t(i)];const auto unit=juce::String::fromUTF8(info.unit);
 if(unit==" Hz"&&value>=1000)return juce::String(value/1000.,value>=10000?0:1)+" kHz";
 const int precision=(i==ChorusRate||i==FlangerRate||i==FlangerManual)&&value<1?2:i==WraithDecay?1:info.step<1?1:0;
 return juce::String(value,precision)+unit;
}
juce::Rectangle<float> box(const L::Box& b){return {b.x,b.y,b.w,b.h};}

// Seven-segment digits: the same polygons as segPolys in board.html, so a
// lit segment lands exactly on the ghost one printed in the plate.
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
}

RevenantLook::RevenantLook(){
 setColour(juce::PopupMenu::backgroundColourId,ink);setColour(juce::PopupMenu::textColourId,white);setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff214742));
 setColour(juce::ComboBox::textColourId,lime);setColour(juce::ComboBox::backgroundColourId,juce::Colours::transparentBlack);setColour(juce::ComboBox::outlineColourId,juce::Colours::transparentBlack);
 setColour(juce::TooltipWindow::backgroundColourId,juce::Colour(0xff173035));setColour(juce::TooltipWindow::textColourId,white);
 setColour(juce::TextEditor::backgroundColourId,ink);setColour(juce::TextEditor::textColourId,white);setColour(juce::TextEditor::highlightColourId,teal.withAlpha(.35f));
}
// The lit pointer and value arc over the knob printed in the plate. These are
// the strokes of knobArc and knobPointer in board.html; a bypassed pedal's
// knobs dim with it.
void RevenantLook::drawRotarySlider(juce::Graphics& g,int,int,int,int,float pos,float,float,juce::Slider& s){
 if(s.getProperties().contains("syncedPosition"))pos=float(s.getProperties()["syncedPosition"]);
 const auto c=s.getLocalBounds().toFloat().getCentre();const float r=float(s.getProperties()["radius"]),glow=float(s.getProperties().getWithDefault("lit",1.f));
 const auto accent=s.findColour(juce::Slider::rotarySliderFillColourId);
 const float start=juce::degreesToRadians(L::arcStart),angle=juce::degreesToRadians(L::arcStart+(L::arcEnd-L::arcStart)*pos);
 const juce::PathStrokeType::JointStyle curved=juce::PathStrokeType::curved;const auto round=juce::PathStrokeType::rounded;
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
// Mode switches: only the thumb is live, at the exact legend it selects.
void RevenantLook::drawLinearSlider(juce::Graphics& g,int,int,int,int,float,float,float,juce::Slider::SliderStyle,juce::Slider& s){
 const int index=juce::jlimit(0,2,juce::roundToInt(s.getValue()));
 const float x=float(s.getProperties()["x"+juce::String(index)]),y=float(s.getProperties()["trackY"]);
 g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
 g.drawImage(thumb,juce::Rectangle<float>(x-L::thumb.x,y-L::thumb.y,L::thumb.w,L::thumb.h));
}
// Footswitches, lamps and SYNC caps are the metal printed in the plate; the
// editor lights them. Only the header's bypass draws itself.
void RevenantLook::drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour&,bool hover,bool){
 if(hover&&bool(b.getProperties().getWithDefault("lamp",false))){g.setColour(juce::Colours::white.withAlpha(.05f));g.fillRoundedRectangle(b.getLocalBounds().toFloat().reduced(2),4);}
}
juce::Font RevenantLook::getComboBoxFont(juce::ComboBox&){return font(15,2);}
void RevenantLook::positionComboBoxText(juce::ComboBox& box,juce::Label& label){label.setBounds(box.getLocalBounds());label.setFont(getComboBoxFont(box));label.setJustificationType(juce::Justification::centred);}

void RevenantEditor::Bypass::paintButton(juce::Graphics& g,bool over,bool down){
 jedipalm::presetFace(g,getLocalBounds().toFloat(),over,down);
 if(getToggleState()){g.setColour(juce::Colour(0xfff6b45e).withAlpha(.16f));g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(1.5f),3);}
 g.setFont(juce::Font(juce::FontOptions(13)));g.setColour(getToggleState()?juce::Colour(0xfff6b45e):juce::Colour(0xffd4e7e3));
 g.drawFittedText(getToggleState()?"BYPASSED":"BYPASS",getLocalBounds().reduced(6),juce::Justification::centred,1);
}

RevenantEditor::RevenantEditor(RevenantProcessor& p):AudioProcessorEditor(p),processor(p){
 if(jedipalm::SectionHeader::owners++==0)jedipalm::SectionHeader::heading=juce::Typeface::createSystemTypefaceFor(RevenantArt::anton_ttf,RevenantArt::anton_ttfSize);
 setLookAndFeel(&look);addAndMakeVisible(surface);surface.setInterceptsMouseClicks(false,true);surface.setBounds(0,0,int(L::width),int(L::height));
 plate=juce::ImageCache::getFromMemory(RevenantArt::plate_jpg,RevenantArt::plate_jpgSize);
 lit=juce::ImageCache::getFromMemory(RevenantArt::lit_png,RevenantArt::lit_pngSize);
 for(size_t n=0;n<std::size(L::sprites);++n){const auto& c=L::sprites[n].cell;cells[n]=lit.getClippedImage({int(c.x),int(c.y),int(c.w),int(c.h)});}
 look.thumb=juce::ImageCache::getFromMemory(RevenantArt::thumb_png,RevenantArt::thumb_pngSize);
 auto& state=p.state;

 // Knobs, each with a readout that shows while it is touched.
 for(const auto& k:L::knobs){
  const int i=parameterIndex(k.param);auto& knob=knobs[size_t(i)];auto& label=readouts[size_t(i)];const auto& info=parameters[size_t(i)];
  const juce::String pedal=k.pedal>=0?juce::String(L::pedals[k.pedal].name).toLowerCase():"";
  knob.setName((pedal.isEmpty()?juce::String():pedal.substring(0,1).toUpperCase()+pedal.substring(1)+" ")+info.name);knob.setComponentID(info.id);
  knob.setSliderStyle(juce::Slider::RotaryVerticalDrag);knob.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);
  knob.setRotaryParameters(juce::degreesToRadians(L::arcStart)+juce::MathConstants<float>::twoPi,juce::degreesToRadians(L::arcEnd)+juce::MathConstants<float>::twoPi,true);
  knob.setDoubleClickReturnValue(true,info.initial);knob.setMouseDragSensitivity(180);
  knob.setTooltip(knob.getName()+" / drag to adjust, double-click to reset");
  knob.setColour(juce::Slider::rotarySliderFillColourId,k.pedal>=0?juce::Colour(L::pedals[k.pedal].accent):teal);
  knob.getProperties().set("radius",k.r);
  knob.setBounds(juce::Rectangle<float>((k.r+9)*2,(k.r+9)*2).withCentre({k.x,k.y}).toNearestInt());
  surface.addAndMakeVisible(knob);sliders.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state,info.id,knob));
  label.setComponentID(juce::String(info.id)+".readout");
  label.setFont(font(10.5f,.6f));label.setColour(juce::Label::textColourId,white);label.setColour(juce::Label::backgroundColourId,juce::Colour(0xe0050b0c));label.setColour(juce::Label::outlineColourId,juce::Colour(0x5575dfda));label.setEditable(false,true,false);label.setJustificationType(juce::Justification::centred);
  label.onTextChange=[this,i]{auto& l=readouts[size_t(i)];if(l.getText().containsAnyOf("0123456789"))set(parameters[size_t(i)].id,float(l.getText().getDoubleValue()*(l.getText().containsIgnoreCase("khz")?1000.:1.)));};
  label.setBounds(juce::Rectangle<float>(92,18).withCentre({k.x,k.y-k.r-21}).toNearestInt());
  surface.addChildComponent(label);
 }
 knobs[TremDepth].setTooltip("Volume modulation depth. At 100%, Optical and Bias reach silence; Harmonic alternates bass and treble.");
 knobs[TremShape].setTooltip("Turn up for a sharper chop; turn down for a smooth pulse.");
 knobs[TremSpread].setTooltip("0 degrees: both speakers dip together. Turn up for alternating stereo movement.");
 knobs[VelvetDrive].setTooltip("Velvet Drive / from a light overdrive to a saturated wall. Two analog-style gain stages: pick softly and it cleans up.");
 knobs[VelvetBody].setTooltip("Velvet Scoop / at 0 the mids push forward; turn up to scoop them out around 600 Hz for a heavier, wider metal tone. The level stays put.");
 knobs[VelvetSmooth].setTooltip("Velvet Smooth / rolls off the fizz, like a speaker: turn up for darker, down for more bite.");
 knobs[VelvetMix].setTooltip("Velvet Mix / blend the distortion with your original sound. Zero is exactly dry."); 
 knobs[WraithMix].setTooltip("Wraith Mix / how much reverb is added: the selected room, Plate, Hall or Cathedral. Zero is no reverb at all, the centre is the room at its natural level, full is 12 dB louder. Your playing always stays exactly as played.");
 knobs[WraithDecay].setTooltip("Wraith Decay / how long the tail lasts, from a short room to ten seconds. It always fades; FREEZE holds it.");
 knobs[WraithBloom].setTooltip("Wraith Bloom / the reverb swells up after each note and blooms into a bigger, longer room, even at the shortest Decay, while the pick itself stays dry and clear. Zero is an immediate reverb.");
 knobs[WraithShimmer].setTooltip("Wraith Shimmer / a halo an octave above and below your notes, a few cents wide so it moves like a choir, gathering into an ambient pad that rings on even over a short room. It stays out of the high end, so it glows instead of whistling.");
 knobs[WraithGlass].setTooltip("Wraith Glass / dark to glassy. The centre is the room as it is; down warms and darkens the reverb, up brings its highs out like glass and lets them ring longer, without making it louder.");

 // Mode slide switches: clicking a legend moves the thumb there.
 for(size_t n=0;n<std::size(L::sliders);++n){
  const auto& d=L::sliders[n];auto& s=modeSwitches[n];
  s.setName(juce::String(L::pedals[d.pedal].name).toLowerCase()+" voicing");s.setComponentID(d.param);
  s.setSliderStyle(juce::Slider::LinearHorizontal);s.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);s.setSliderSnapsToMousePosition(true);
  s.setBounds(juce::Rectangle<float>(d.xs[0]-7,d.y-22,d.xs[d.count-1]-d.xs[0]+14,32).toNearestInt());
  s.getProperties().set("trackY",d.y-float(s.getY()));
  for(int j=0;j<d.count;++j)s.getProperties().set("x"+juce::String(j),d.xs[j]-float(s.getX()));
  s.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  surface.addAndMakeVisible(s);sliders.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state,d.param,s));
 }
 tremDiv.setTooltip("Tremolo rate when SYNC is on, in beats");delayDiv.setTooltip("Delay time when SYNC is on, in beats");

 // Footswitches. Only ENGAGE switches are pedals; TAP and FREEZE are extra
 // stomps on the two wide pedals.
 for(size_t n=0;n<std::size(L::stomps);++n){
  const auto& d=L::stomps[n];auto& b=stomps[n];const juce::String pedal=L::pedals[d.pedal].name;
  b.setBounds(juce::Rectangle<float>(d.r*2,d.r*2).withCentre({d.x,d.y}).toNearestInt());b.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  if(d.kind==0){b.setName(pedal.substring(0,1)+pedal.substring(1).toLowerCase()+" engage");b.setComponentID(pedalSwitch[size_t(d.pedal)]);b.setClickingTogglesState(true);b.getProperties().set("foot",true);
   buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,pedalSwitch[size_t(d.pedal)],b));}
  else if(d.kind==1){b.setName("Tap tempo");b.setComponentID("delayTap");b.setTooltip("Tap the tempo: two taps set it, every tap after refines it. Tapping turns the delay's SYNC on; a host's tempo takes over when it sends one.");b.getProperties().set("stomp",true);b.setTriggeredOnMouseDown(true);b.onClick=[this]{processor.tap();tapOrigin=clock;if(const auto* s=L::sprite("delay.jewel.tap"))repaintSurface(box(s->at));};}
  else{b.setName("Wraith freeze");b.setComponentID("wraithFreeze");b.setTooltip("Freeze / hold the tail. Play over it; press again to let it go.");b.setClickingTogglesState(true);b.getProperties().set("stomp",true);
   buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,"wraithFreeze",b));}
  surface.addAndMakeVisible(b);
 }
 // Wraith's mode lamps and DUCK.
 for(size_t n=0;n<std::size(L::lamps);++n){
  const auto& d=L::lamps[n];auto& b=lamps[n];b.getProperties().set("lamp",true);b.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  b.setBounds(box(L::sprite(d.index>=0?"wraith.mode."+std::to_string(d.index):std::string("wraith.lamp"))->at).reduced(2,1).toNearestInt());
  if(d.index>=0){b.setName(juce::String("Wraith ")+wraithModes[size_t(d.index)]);b.setComponentID("wraithMode."+juce::String(d.index));b.onClick=[this,index=d.index]{set("wraithMode",float(index));};}
  else{b.setName("Wraith duck");b.setComponentID(d.param);b.setTooltip("Duck / the tail steps back while you play and comes back when you stop.");b.setClickingTogglesState(true);
   buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,d.param,b));}
  surface.addAndMakeVisible(b);
 }
 lamps[0].setTooltip("Plate / a classic studio plate: dense, bright and close.");
 lamps[1].setTooltip("Hall / a larger room that builds a little before it decays.");
 lamps[2].setTooltip("Cathedral / a huge stone space: slow to build, dark and wide.");
 for(size_t n=0;n<std::size(L::buttons);++n){
  const auto& d=L::buttons[n];auto& b=syncs[n];b.setName(juce::String(L::pedals[d.pedal].name).toLowerCase()+" sync");b.setComponentID(d.param);b.setClickingTogglesState(true);b.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  b.setTooltip("SYNC / follow the tempo: the host's while it plays, otherwise the tapped one");
  b.setBounds(juce::Rectangle<float>(d.r*2+8,d.r*2+8).withCentre({d.x,d.y}).toNearestInt());
  surface.addAndMakeVisible(b);buttons.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state,d.param,b));
 }
 // Footer: the two sync divisions live in their windows.
 juce::StringArray beats;for(auto* d:divisionNames)beats.add(d);
 for(auto [combo,id,where]:{std::tuple<juce::ComboBox*,const char*,L::Box>{&tremDiv,"tremDiv",L::tremDiv},{&delayDiv,"delayDiv",L::delayDiv}}){
  combo->addItemList(beats,1);combo->setName(id);combo->setComponentID(id);combo->setJustificationType(juce::Justification::centred);
  combo->setBounds(box(where).toNearestInt());combo->setMouseCursor(juce::MouseCursor::PointingHandCursor);
  surface.addAndMakeVisible(*combo);choices.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state,id,*combo));
 }
 // TEMPO between them: the board's own when no host sends one, tapped,
 // dragged or typed, as Lifeblood's is, and independent of it.
 tempo.setName("Tempo");tempo.setComponentID("tempo");tempo.setBounds(box(L::tempo).toNearestInt());tempo.setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
 tempo.setTooltip("TEMPO / for the delay and tremolo when SYNC is on. Click in time to tap it, drag or scroll to set it, or right-click to type it; setting it turns the delay's SYNC on. A host's tempo takes over when it sends one.");
 tempo.lowest=40;tempo.highest=260;tempo.colour(lime);
 tempo.canSet=[this]{return !processor.tempoFromHost.load();};
 tempo.current=[this]{return processor.state.getRawParameterValue("tapBpm")->load();};
 tempo.onTap=[this]{processor.tap();tapOrigin=clock;if(const auto* s=L::sprite("delay.jewel.tap"))repaintSurface(box(s->at));};
 tempo.onBegin=[this]{if(auto* q=processor.state.getParameter("tapBpm"))q->beginChangeGesture();};
 tempo.onMove=[this](float delta){if(processor.tempoFromHost.load())return;
  if(auto* q=processor.state.getParameter("tapBpm"))q->setValueNotifyingHost(q->convertTo0to1(juce::jlimit(40.f,260.f,processor.state.getRawParameterValue("tapBpm")->load()+delta)));};
 tempo.onEnd=[this]{if(auto* q=processor.state.getParameter("tapBpm"))q->endChangeGesture();if(!processor.tempoFromHost.load())processor.syncDelay();};
 tempo.onType=[this](float bpm){processor.setTempo(bpm);};
 surface.addAndMakeVisible(tempo);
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

 // Motes for Wraith's screen, scattered like the board's cloud.
 for(auto& m:motes)spawn(m,false);
 processor.analysis.active=true;
 screenFit.initialise(*this,L::width/L::height,{int(L::width),int(L::height)},{600,716},{1500,1791},p.isHostedInChain());
 timerCallback();startTimerHz(30);
}
RevenantEditor::~RevenantEditor(){stopTimer();processor.analysis.active=false;setLookAndFeel(nullptr);if(--jedipalm::SectionHeader::owners==0)jedipalm::SectionHeader::heading=nullptr;}
void RevenantEditor::resized(){surface.setTransform(juce::AffineTransform::scale(float(getWidth())/L::width));}
void RevenantEditor::set(const char* id,float v){if(auto* p=processor.state.getParameter(id)){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(v));p->endChangeGesture();}}
bool RevenantEditor::on(const char* id)const{return processor.state.getRawParameterValue(id)->load()>.5f;}
int RevenantEditor::choice(const char* id)const{return juce::roundToInt(processor.state.getRawParameterValue(id)->load());}
bool RevenantEditor::powered(int pedal)const{return !on("bypass")&&on(pedalSwitch[size_t(pedal)]);}
void RevenantEditor::repaintSurface(juce::Rectangle<float> r){repaint(r.transformedBy(surface.getTransform()).getSmallestIntegerContainer().expanded(2));}

void RevenantEditor::sprite(juce::Graphics& g,std::string_view id,float alpha)const{
 const auto* s=L::sprite(id);if(s==nullptr||alpha<=.001f)return;
 g.setOpacity(juce::jlimit(0.f,1.f,alpha));
 g.drawImageTransformed(cells[size_t(s-L::sprites)],juce::AffineTransform::scale(s->at.w/s->cell.w,s->at.h/s->cell.h).translated(s->at.x,s->at.y));
 g.setOpacity(1);
}

void RevenantEditor::paint(juce::Graphics& g){
 // The plate, resampled once per size so the board itself is a straight copy.
 const float physical=g.getInternalContext().getPhysicalPixelScaleFactor();
 const int w=juce::roundToInt(float(getWidth())*physical),h=juce::roundToInt(float(getHeight())*physical);
 if(scaledPlate.getWidth()!=w||scaledPlate.getHeight()!=h)scaledPlate=plate.rescaled(juce::jmax(1,w),juce::jmax(1,h),juce::Graphics::highResamplingQuality);
 g.drawImage(scaledPlate,getLocalBounds().toFloat());
 g.addTransform(surface.getTransform());g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
 for(int pedal=0;pedal<6;++pedal){
  const juce::String id=L::pedals[pedal].id;const bool engaged=on(pedalSwitch[size_t(pedal)]),live=powered(pedal);
  // Mode legends and lamps keep showing the selection when a pedal is off, dimmed.
  const float shown=live?1.f:.42f;
  for(const auto& d:L::sliders)if(d.pedal==pedal)sprite(g,(id+".mode."+juce::String(choice(d.param))).toStdString(),shown);
  if(pedal==wraithPedal){sprite(g,"wraith.mode."+std::to_string(juce::jlimit(0,2,choice("wraithMode"))),shown);if(on("wraithDuck"))sprite(g,"wraith.lamp",shown);}
  for(const auto& d:L::buttons)if(d.pedal==pedal&&on(d.param))sprite(g,(id+".button").toStdString(),shown);
  if(!engaged)continue;
  // A bypassed board still shows which pedals are engaged, at standby, so a
  // footswitch never seems dead; its screens and glyphs stay dark.
  const float light=live?1.f:.3f;
  sprite(g,(id+".bar.top").toStdString(),light);sprite(g,(id+".bar.bottom").toStdString(),light);sprite(g,(id+".ring").toStdString(),light);sprite(g,(id+".jewel.engage").toStdString(),light);
  if(!live)continue;
  // The glyph breathes with what the pedal is doing.
  const float breathe=pedal==chorusPedal?.72f+.28f*(.5f+.5f*chorusLfo):pedal==flangerPedal?.72f+.28f*(.5f+.5f*flangeLfo):pedal==tremoloPedal?.35f+.65f*trem
                     :pedal==delayPedal?.8f+.2f*juce::jmin(1.f,echo*6):pedal==velvetPedal?.85f+.15f*velvet:.75f+.25f*juce::jmin(1.f,shownWraith*4);
  sprite(g,(id+".glyph").toStdString(),breathe);
 }
 if(powered(delayPedal)){
  sprite(g,"delay.units");
  // TAP blinks on every repeat, as a tap-tempo LED does, counted from the last tap.
  const double period=juce::jmax(.05,double(processor.liveDelayMs.load())*.001);
  sprite(g,"delay.jewel.tap",std::fmod(juce::jmax(0.,clock-tapOrigin),period)<juce::jmin(.09,period*.4)?1.f:.12f);
  paintDelayScreen(g);
 }
 if(powered(wraithPedal)&&on("wraithFreeze")){sprite(g,"wraith.freezeRing");sprite(g,"wraith.jewel.freeze");}
 // Trails keep sounding after the switch lifts, so the screen fades with the
 // tail; a bypassed board sounds dry, so its screen goes dark at once.
 if(powered(wraithPedal)||(!on("bypass")&&shownWraith>1e-4f))paintWraithScreen(g);
 paintFooter(g);
 if(!processor.isHostedInChain())jedipalm::SectionHeader::paint(g,"REVENANT",processor.inPeak.load(),processor.outPeak.load(),L::width,L::header);
 // A test build says so outside the Complete Chain; in it, the status bar does.
}

void RevenantEditor::paintDelayScreen(juce::Graphics& g)const{
 const auto& p=L::pedals[delayPedal];const auto sx=p.screen.x,sy=p.screen.y;const juce::Colour accent(p.accent);
 const int ms=juce::roundToInt(processor.liveDelayMs.load());const float bpm=processor.liveBpm.load();
 segments(g,L::delayDigits,sx,sy,juce::String(juce::jlimit(0,9999,ms)).paddedLeft(' ',4),accent);
 segments(g,L::bpmDigits,sx,sy,juce::String(juce::jlimit(0.f,999.9f,bpm),1).paddedLeft(' ',5),accent);
 const juce::String voicing=juce::StringArray{"ANALOG","TAPE","DIGITAL"}[juce::jlimit(0,2,choice("delayMode"))];
 caption(g,voicing+juce::String::fromUTF8(" \xc2\xb7 ")+(on("delaySync")?juce::String("SYNC ")+divisionNames[size_t(juce::jlimit(0,5,choice("delayDiv")))]:juce::String("FREE")),sx+22,sy+24,8.5f,1.6f,accent.withAlpha(.8f));
 // Repeat bars: each one as loud, relative to the last, as FEEDBACK makes it.
 const float feedback=juce::jlimit(0.f,1.f,processor.state.getRawParameterValue("delayFeedback")->load()*.01f),activity=.45f+.55f*juce::jmin(1.f,echo*5);
 const auto& b=L::repeatBars;float level=1;
 for(int i=0;i<b.count;++i){const float height=juce::jmax(2.f,b.max*level);
  g.setColour(accent.withAlpha((1.f-float(i)*.1f)*activity));g.fillRoundedRectangle(sx+b.x+float(i)*b.step,sy+b.y-height,b.w,height,1.5f);level*=feedback;}
}

void RevenantEditor::paintWraithScreen(juce::Graphics& g)const{
 const auto& p=L::pedals[wraithPedal];const auto area=box(p.screen);const juce::Colour accent(p.accent);
 const bool live=powered(wraithPedal),frozen=live&&on("wraithFreeze");const int mode=juce::jlimit(0,2,choice("wraithMode"));
 // An engaged screen always idles faintly; the tail itself brightens it.
 const float level=juce::jlimit(0.f,1.f,(juce::Decibels::gainToDecibels(shownWraith,-90.f)+60.f)/30.f),intensity=juce::jmax(live?.55f:0.f,level);
 juce::Graphics::ScopedSaveState saved(g);juce::Path clip;clip.addRoundedRectangle(area,5);g.reduceClipRegion(clip);
 const juce::Point<float> centre(area.getCentreX(),area.getY()+area.getHeight()*.56f);
 {// The cloud's haze: an elliptical glow, a circle squashed to the screen's shape.
  juce::Graphics::ScopedSaveState haze(g);const float rx=area.getWidth()*.44f,ry=area.getHeight()*.34f;
  g.addTransform(juce::AffineTransform::scale(1,ry/rx,centre.x,centre.y));
  juce::ColourGradient glow(accent.withAlpha(.15f*intensity),centre,accent.withAlpha(0.f),centre.translated(rx,0),true);glow.addColour(.62,accent.withAlpha(.11f*intensity));
  g.setGradientFill(glow);
  g.fillEllipse(juce::Rectangle<float>(rx*2,rx*2).withCentre(centre));}
 const auto inside=area.withTrimmedLeft(8).withTrimmedRight(8).withTrimmedTop(26).withTrimmedBottom(6);
 for(const auto& m:motes){
  const juce::Point<float> at(area.getX()+m.x*area.getWidth(),area.getY()+m.y*area.getHeight());if(!inside.contains(at))continue;
  const float twinkle=.5f+.5f*std::sin(m.phase+float(clock)*m.speed*(frozen?.4f:1.7f));
  const float alpha=juce::jmin(1.f,(.3f+.7f*intensity)*(.55f+.45f*twinkle)*m.glow*1.2f*juce::jmin(1.f,intensity*4));if(alpha<.02f)continue;
  const auto colour=(m.bright||frozen?juce::Colour(0xffeffcff):accent).withAlpha(alpha);
  if(m.size>1.4f){const float halo=m.size*2.8f;g.setGradientFill(juce::ColourGradient(colour.withMultipliedAlpha(.4f),at,colour.withAlpha(0.f),at.translated(halo,0),true));g.fillEllipse(juce::Rectangle<float>(halo*2,halo*2).withCentre(at));}
  g.setColour(colour);g.fillEllipse(juce::Rectangle<float>(m.size*2,m.size*2).withCentre(at));
 }
 const juce::String name=juce::String(wraithModes[size_t(mode)]).toUpperCase(),dot=juce::String::fromUTF8(" \xc2\xb7 ");
 const float lettering=live?1.f:juce::jmin(1.f,level*1.5f);
 caption(g,frozen?name+dot+"FROZEN":name,area.getX()+16,area.getY()+21,8.5f,1.6f,accent.withAlpha(.9f*lettering));
 caption(g,"DECAY "+juce::String(processor.state.getRawParameterValue("wraithDecay")->load(),1)+" S",area.getRight()-16,area.getY()+21,8.5f,1.6f,accent.withAlpha(.65f*lettering),1);
}

void RevenantEditor::paintFooter(juce::Graphics& g)const{
 segments(g,L::tempoDigits,0,0,juce::String(juce::jlimit(0.f,999.9f,processor.liveBpm.load()),1).paddedLeft(' ',5),lime);
 caption(g,processor.tempoFromHost.load()?"HOST":"TAP",L::tempo.x+L::tempo.w-6,L::tempo.y+L::tempo.h-7,6.5f,.3f,lime.withAlpha(.7f),1);
}

void RevenantEditor::timerCallback(){
 const double now=juce::Time::getMillisecondCounterHiRes()*.001;const double dt=lastTick>0?juce::jlimit(0.,.2,now-lastTick):1./30;lastTick=now;clock+=dt;
 // Consume every analysis frame; the newest wins, the loudest echo is kept.
 AnalysisFrame f;float echoPeak=0,wraithPeak=0;bool any=false;
 while(processor.analysis.pop(f)){any=true;chorusLfo=f.chorus;flangeLfo=f.flange;trem=f.trem;velvet=f.velvet;echoPeak=std::max(echoPeak,f.echo);wraithPeak=std::max(wraithPeak,f.wraith);}
 if(any){echo=std::max(echoPeak,echo*.85f);wraith=wraithPeak;}else{echo*=.85f;wraith*=.85f;}
 shownWraith=std::max(wraith,shownWraith*.9f);if(shownWraith<1e-5f)shownWraith=0;
 // Motes: Plate rises briskly through the screen, Hall turns slowly about
 // the centre, Cathedral climbs slowly and fans out; FREEZE holds every one
 // where it is.
 const bool frozen=powered(wraithPedal)&&on("wraithFreeze");const int mode=juce::jlimit(0,2,choice("wraithMode"));
 if(!frozen)for(auto& m:motes){
  const float step=float(dt)*m.speed;
  if(mode==0){m.y-=.06f*step;m.x+=.01f*m.spin*step;if(m.y<.2f)spawn(m,true);}
  else if(mode==1){const float dx=(m.x-.5f)*3.6f,dy=m.y-.58f,a=.22f*step*(m.spin>0?1.f:-1.f);
   m.x=.5f+(dx*std::cos(a)-dy*std::sin(a))/3.6f;m.y=.58f+dx*std::sin(a)+dy*std::cos(a);}
  else{m.y-=.022f*step;m.x+=(m.x-.5f)*.05f*step;if(m.y<.2f||m.x<.03f||m.x>.97f)spawn(m,true);}
 }
 // Effective time and rate where sync overrides the knob, without touching
 // the saved parameters.
 for(int i=0;i<Count;++i){if(knobs[size_t(i)].getComponentID().isEmpty())continue;
  const bool synced=(i==DelayTime&&on("delaySync"))||(i==TremRate&&on("tremSync"));
  auto& knob=knobs[size_t(i)];auto& label=readouts[size_t(i)];
  const double value=synced?(i==DelayTime?processor.liveDelayMs.load():processor.liveTremHz.load()):knob.getValue();
  if(synced)knob.getProperties().set("syncedPosition",float(knob.valueToProportionOfLength(juce::jlimit(knob.getMinimum(),knob.getMaximum(),value))));
  else knob.getProperties().remove("syncedPosition");
  label.setEditable(false,!synced,false);
  if(!label.isBeingEdited())label.setText(valueText(i,value),juce::dontSendNotification);
  label.setVisible(knob.isMouseOverOrDragging()||label.isMouseOver()||label.isBeingEdited());
  if(i==DelayTime||i==TremRate)knob.repaint();
 }
 knobs[TremRate].setEnabled(!on("tremSync"));knobs[DelayTime].setEnabled(!on("delaySync"));
 tremDiv.setColour(juce::ComboBox::textColourId,lime.withAlpha(on("tremSync")?1.f:.35f));delayDiv.setColour(juce::ComboBox::textColourId,lime.withAlpha(on("delaySync")?1.f:.35f));
 for(size_t n=0;n<std::size(L::lamps);++n)if(L::lamps[n].index>=0)lamps[n].setToggleState(choice("wraithMode")==L::lamps[n].index,juce::dontSendNotification);
 if(lastProgram!=processor.getCurrentProgram()){lastProgram=processor.getCurrentProgram();presets.setSelectedId(lastProgram+1,juce::dontSendNotification);}
 if(processor.getUserPresetName().isNotEmpty())presets.setText(processor.getUserPresetName(),juce::dontSendNotification);
 // Repaint everything when a switch or mode changes; otherwise only what moves.
 juce::int64 signature=on("bypass")?1:0;
 for(auto* id:switches)signature=signature*2+(on(id)?1:0);
 for(auto* id:{"chorusMode","flangerMode","delayMode","tremMode","wraithMode","delayDiv","tremDiv"})signature=signature*7+choice(id);
 for(auto* id:{"delaySync","tremSync","wraithFreeze","wraithDuck"})signature=signature*2+(on(id)?1:0);
 if(signature!=lastState){
  lastState=signature;
  for(const auto& k:L::knobs){auto& knob=knobs[size_t(parameterIndex(k.param))];knob.getProperties().set("lit",k.pedal<0||powered(k.pedal)?1.f:.3f);knob.repaint();}
  repaint();return;
 }
 if(!processor.isHostedInChain())repaintSurface({0,0,L::width,L::header});repaintSurface(box(L::tempo));
 for(int pedal=0;pedal<6;++pedal)if(powered(pedal))if(const auto* s=L::sprite(std::string(L::pedals[pedal].id)+".glyph"))repaintSurface(box(s->at));
 if(powered(delayPedal)){repaintSurface(box(L::pedals[delayPedal].screen));if(const auto* s=L::sprite("delay.jewel.tap"))repaintSurface(box(s->at));}
 // Every frame, so the last of a fading tail is cleared too.
 repaintSurface(box(L::pedals[wraithPedal].screen));
}

void RevenantEditor::spawn(Mote& m,bool below){
 const auto spread=[this]{float t=0;for(int i=0;i<4;++i)t+=random.nextFloat();return (t-2)*.5f;};
 m.x=.5f+spread()*.46f;m.y=below?.96f+random.nextFloat()*.06f:.58f+spread()*.36f;
 // SHIMMER lights more of the motes, as its halo lights the tail.
 const float shimmer=processor.state.getRawParameterValue("wraithShimmer")->load()*.01f;
 m.size=.5f+random.nextFloat()*1.6f;m.glow=.2f+random.nextFloat()*.8f;m.bright=random.nextFloat()<=.12f+.5f*shimmer;
 m.phase=random.nextFloat()*juce::MathConstants<float>::twoPi;m.speed=.5f+random.nextFloat();m.spin=random.nextFloat()*2-1;
}
// Revenant saves .jprev; a Complete Chain save puts its Revenant section in
// the same library as .revenant. Both are the same state, so list both.
static constexpr const char* presetPattern="*.jprev;*.revenant";
void RevenantEditor::refreshPresets(){
 presets.clear(juce::dontSendNotification);for(int i=0;i<processor.getNumPrograms();++i)presets.addItem(processor.getProgramName(i),i+1);
 auto files=jedipalm::userDataFolder("Revenant").getChildFile("Presets").findChildFiles(juce::File::findFiles,false,presetPattern);files.sort();userPresets.clear();if(!files.isEmpty())presets.addSectionHeading("Your presets");
 for(auto& file:files){presets.addItem(file.getFileNameWithoutExtension(),100+int(userPresets.size()));userPresets.push_back(file);}
 const auto name=processor.getUserPresetName();if(name.isEmpty())presets.setSelectedId(processor.getCurrentProgram()+1,juce::dontSendNotification);else presets.setText(name,juce::dontSendNotification);
}
void RevenantEditor::loadUserPreset(const juce::File& file){
 juce::MemoryBlock b;if(file.getSize()>1024*1024||!file.loadFileAsData(b))return;auto xml=juce::AudioProcessor::getXmlFromBinary(b.getData(),int(b.getSize()));if(!xml||!xml->hasTagName("REVENANT"))return;
 processor.setStateInformation(b.getData(),int(b.getSize()));processor.setUserPresetName(file.getFileNameWithoutExtension());refreshPresets();
}
void RevenantEditor::presetFile(bool saving){
 auto folder=jedipalm::userDataFolder("Revenant").getChildFile("Presets");folder.createDirectory();
 chooser=std::make_unique<juce::FileChooser>(saving?"Save Revenant preset":"Load Revenant preset",folder.getChildFile("Revenant.jprev"),presetPattern);
 const auto flags=saving?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting:juce::FileBrowserComponent::openMode;
 juce::Component::SafePointer<RevenantEditor> safe(this);
 chooser->launchAsync(flags|juce::FileBrowserComponent::canSelectFiles,[safe,saving,folder](const juce::FileChooser& c){
  if(!safe)return;auto file=c.getResult();if(file==juce::File{})return;
  const auto problem=[](const juce::String& detail){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Revenant preset",detail);};
  if(saving){file=jedipalm::withExtension(file,"jprev");const auto previous=safe->processor.getUserPresetName();safe->processor.setUserPresetName(file.getFileNameWithoutExtension());juce::MemoryBlock b;safe->processor.getStateInformation(b);if(!file.replaceWithData(b.getData(),b.getSize())){safe->processor.setUserPresetName(previous);problem("Could not save here. Choose a writable folder and try again.");return;}}
  else {juce::MemoryBlock b;if(file.getSize()>1024*1024||!file.loadFileAsData(b)){problem("Could not read this preset.");return;}auto xml=juce::AudioProcessor::getXmlFromBinary(b.getData(),int(b.getSize()));if(!xml||!xml->hasTagName("REVENANT")){problem("Choose a Revenant preset (.jprev or .revenant). Your current settings have been kept.");return;}safe->processor.setStateInformation(b.getData(),int(b.getSize()));safe->processor.setUserPresetName(file.getFileNameWithoutExtension());}
  if(file.getParentDirectory()!=folder){auto target=folder.getNonexistentChildFile(file.getFileNameWithoutExtension(),".jprev");if(!file.copyFileTo(target)){problem("Preset loaded, but could not add it to the preset library.");return;}}
  safe->refreshPresets();
 });
}
