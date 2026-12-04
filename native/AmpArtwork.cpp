#include "AmpArtwork.h"
#include "BinaryData.h"
#include "InteractiveAmpLayout.h"
#include <cmath>

namespace {
// Offline Blender render: native control locations use this exact camera.
constexpr int imageWidth=1800, imageHeight=900;
struct CachedAmpPicture {
    std::array<juce::Image,4> images;
    std::array<juce::Image,8> hotWindows;
    CachedAmpPicture() {
        const char* data[]={BinaryData::monolithstill_png,BinaryData::monolithch3_png,BinaryData::monolithch1_png,BinaryData::monolithch15_png};
        const int sizes[]={BinaryData::monolithstill_pngSize,BinaryData::monolithch3_pngSize,BinaryData::monolithch1_pngSize,BinaryData::monolithch15_pngSize};
        for(size_t i=0;i<images.size();++i) {
            auto source=juce::ImageFileFormat::loadFrom(data[i],sizes[i]);
            jassert(source.getWidth()==imageWidth && source.getHeight()==imageHeight);
            images[i]=juce::SoftwareImageType().convert(source)
                .createCopy();
        }
        const char* hotData[]={BinaryData::monolithtubesdrivech2_png,BinaryData::monolithtubesboostch2_png,
                              BinaryData::monolithtubesdrivech3_png,BinaryData::monolithtubesboostch3_png,BinaryData::monolithtubesdrivech1_png,BinaryData::monolithtubesboostch1_png,BinaryData::monolithtubesdrivech15_png,BinaryData::monolithtubesboostch15_png};
        const int hotSizes[]={BinaryData::monolithtubesdrivech2_pngSize,BinaryData::monolithtubesboostch2_pngSize,
                             BinaryData::monolithtubesdrivech3_pngSize,BinaryData::monolithtubesboostch3_pngSize,BinaryData::monolithtubesdrivech1_pngSize,BinaryData::monolithtubesboostch1_pngSize,BinaryData::monolithtubesdrivech15_pngSize,BinaryData::monolithtubesboostch15_pngSize};
        for(size_t i=0;i<hotWindows.size();++i) {
            hotWindows[i]=juce::SoftwareImageType().convert(juce::ImageFileFormat::loadFrom(hotData[i],hotSizes[i])).createCopy();
            const auto& region=monolith::ampTubeGlowRegions[i%2];
            jassert(hotWindows[i].getWidth()==region[2] && hotWindows[i].getHeight()==region[3]);
        }
    }
};
}
struct AmpArtwork::Picture { juce::SharedResourcePointer<CachedAmpPicture> cache; };
AmpArtwork::AmpArtwork():picture(std::make_unique<Picture>()) {
    setName("Monolith amplifier photograph");
    setInterceptsMouseClicks(false,false);
    setWantsKeyboardFocus(false);
}
AmpArtwork::~AmpArtwork()=default;
void AmpArtwork::paint(juce::Graphics& g) {
    const auto& image=picture->cache->images[selectedChannel];
    if(image.isNull())return;
    const auto target=juce::RectanglePlacement(juce::RectanglePlacement::centred)
        .appliedTo(image.getBounds().toFloat(),getLocalBounds().toFloat());
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImage(image,target);
    juce::Graphics::ScopedSaveState saved(g);
    for(size_t side=0;side<glow.size();++side) {
        if(glow[side]<=0.f)continue;
        const auto& region=monolith::ampTubeGlowRegions[side];
        const juce::Rectangle<float> window(target.getX()+target.getWidth()*region[0]/imageWidth,
            target.getY()+target.getHeight()*region[1]/imageHeight,
            target.getWidth()*region[2]/imageWidth,target.getHeight()*region[3]/imageHeight);
        g.setOpacity(glow[side]);
        g.drawImage(picture->cache->hotWindows[selectedChannel*2+side],window);
    }
}
void AmpArtwork::setHighGainChannel(bool highGain) {
    setChannel(highGain?1:0);
}
void AmpArtwork::setChannel(int channel) {
    channel=juce::jlimit(0,3,channel);if(selectedChannel==channel)return;
    selectedChannel=channel;highGainChannel=channel==1;repaint();
}
void AmpArtwork::setTubeLevels(float drive,float boost) {
    const std::array<float,2> target{{drive,boost}};
    bool changed=false;
    for(size_t i=0;i<glow.size();++i) {
        const float level=std::isfinite(target[i])?juce::jlimit(0.f,1.f,target[i]):0.f;
        const float next=!glowInitialised || std::abs(level-glow[i])<.0005f?level:glow[i]+.25f*(level-glow[i]);
        changed|=next!=glow[i];glow[i]=next;
    }
    glowInitialised=true;
    if(changed)repaint();
}
const void* AmpArtwork::sharedImageIdentity() const noexcept { return &picture->cache.get(); }
size_t AmpArtwork::decodedImageBytes() noexcept { size_t bytes=size_t(imageWidth)*imageHeight*4*4;
    for(const auto& region:monolith::ampTubeGlowRegions)bytes+=size_t(region[2])*region[3]*4*4;
    return bytes; }
