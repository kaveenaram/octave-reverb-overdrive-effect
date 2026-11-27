#pragma once

#include <JuceHeader.h>

class pluginLook : public juce::LookAndFeel_V4
{
public:
    pluginLook();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool,
                            bool, const juce::String&, const juce::String&, const juce::Drawable*,
                            const juce::Colour*) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    juce::Font getPopupMenuFont() override;
};

class Boxes : public juce::Component
{
public:
    Boxes (juce::RangedAudioParameter&, const juce::StringArray&, std::function<bool (int)> = {});
    void resized() override;

private:
    juce::OwnedArray<juce::TextButton> btns;
    juce::ParameterAttachment att;
};

class KaveenaRamkissoonAssignment3Editor : public juce::AudioProcessorEditor
{
public:
    explicit KaveenaRamkissoonAssignment3Editor (KaveenaRamkissoonAssignment3&);
    ~KaveenaRamkissoonAssignment3Editor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void knob (juce::Slider&, const juce::String&, const char*);
    void toggle (juce::ToggleButton&, const juce::String&, const juce::String&, const char*,
                 const juce::String& = {}, const juce::String& = {});
    void label (juce::Label&, const juce::String&, float, const juce::String& kind = {});
    void watch (const char*, std::function<void (float)>);
    void setParam (const char*, float);
    bool on (const char*) const;
    bool userIrOk() const;
    void secRefresh();
    void panelSet();
    void irLoad();

    KaveenaRamkissoonAssignment3& audioProcessor;
    pluginLook look;
    juce::Image bg;

    juce::Slider wetS, dryS, jRoom, jDamp, jWidth, conLen, dlFb, dlCut;
    juce::Slider odLvl, odGain, odTone, ocOct, ocVerb, ocDec;
    juce::ToggleButton odBtn, rvBtn, ocBtn, frzBtn, dirBtn, helpBtn;
    juce::ComboBox typeBox;
    juce::TextButton loadBtn;
    juce::Label lblFrz, lblLen, lblOd, lblMode, lblOc, lblDir;
    std::unique_ptr<Boxes> irBoxes, odBoxes;
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<std::unique_ptr<SA>> sAtt;
    std::vector<std::unique_ptr<BA>> bAtt;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> watchers;
    std::vector<juce::Component*> odSec, rvSec, ocSec;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaveenaRamkissoonAssignment3Editor)
};
