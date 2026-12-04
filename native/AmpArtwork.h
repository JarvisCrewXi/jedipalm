#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Shared offline renders; tube warmth follows parameters on the UI timer only.
class AmpArtwork final : public juce::Component {
public:
    AmpArtwork();
    ~AmpArtwork() override;
    void paint(juce::Graphics&) override;
    void setHighGainChannel(bool);
    void setChannel(int);
    void setTubeLevels(float drive, float boost);
    std::array<float,2> tubeLevels() const noexcept { return glow; }
    bool isHighGainChannel() const noexcept { return highGainChannel; }
    const void* sharedImageIdentity() const noexcept;
    static size_t decodedImageBytes() noexcept;
private:
    struct Picture;
    std::unique_ptr<Picture> picture;
    int selectedChannel=0;
    bool highGainChannel=false, glowInitialised=false;
    std::array<float,2> glow{};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AmpArtwork)
};
