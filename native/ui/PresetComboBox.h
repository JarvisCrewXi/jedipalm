#pragma once
#include "PresetControls.h"
namespace jedipalm {
class PresetComboBox : public juce::ComboBox {
public:
 PresetComboBox(){setLookAndFeel(&look);}
 ~PresetComboBox()override{setLookAndFeel(nullptr);}
 std::function<void()> refreshLibrary;
 void showPopup() override { if(refreshLibrary)refreshLibrary();if(getNumItems()==0||getItemId(getNumItems()-1)!=1000000)addItem("Import preset...",1000000);juce::ComboBox::showPopup(); }
private: PresetLook look;
};
}
