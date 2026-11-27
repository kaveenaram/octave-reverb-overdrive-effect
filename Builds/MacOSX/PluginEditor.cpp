#include "PluginProcessor.h"
#include "PluginEditor.h"

#if JUCE_MAC
 #include <dlfcn.h>
#endif

namespace
{
    const juce::Colour cream (0xfff7e6d3), brown (0xff45382a), green (0xff62a035);

    // first installed font from a wish list, otherwise the system default
    juce::String pickFont (const juce::StringArray& wish, const juce::String& fallback)
    {
        auto have = juce::Font::findAllTypefaceNames();
        for (auto& w : wish)
            if (have.contains (w)) return w;
        return fallback;
    }

    juce::Font fnt (float h)
    {
        static const juce::String name = pickFont ({ "Avenir Next", "Avenir", "Gill Sans", "Segoe UI", "Trebuchet MS" },
                                                   juce::Font::getDefaultSansSerifFontName());
        return juce::Font (name, h, juce::Font::plain);
    }

    juce::Font titleFnt (float h)
    {
        return juce::Font ("Georgia", h, juce::Font::plain);
    }

    void softShadow (juce::Graphics& g, juce::Rectangle<float> r, float corner)
    {
        juce::Path p;
        p.addRoundedRectangle (r, corner);
        juce::DropShadow (brown.withAlpha (0.28f), 5, { 0, 2 }).drawForPath (g, p);
    }

    // dark text on a strong white halo so it reads on the background image
    void haloText (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> r,
                   juce::Justification j, const juce::Font& f, float alpha = 1.0f)
    {
        g.setFont (f);
        g.setColour (juce::Colours::white.withAlpha (0.8f * alpha));
        for (int dx = -2; dx <= 2; ++dx)
            for (int dy = -2; dy <= 2; ++dy)
                if ((dx != 0 || dy != 0) && dx * dx + dy * dy <= 5)
                    g.drawFittedText (t, r.translated (dx, dy), j, 1);
        g.setColour (brown.withAlpha (alpha));
        g.drawFittedText (t, r, j, 1);
    }

    // shared section state: lowered opacity when deselected so options are still hinted
    constexpr float offAlpha = 0.3f;

    juce::Image loadBackgroundImage()
    {
        // a plugin runs inside the host process, so currentexecutablefile is
        // the host executable. resolve this source module instead, then walk
        // from contents/macos to the plugin bundle's contents/resources.
       #if JUCE_MAC
        Dl_info moduleInfo {};
        if (dladdr (reinterpret_cast<void*> (&loadBackgroundImage), &moduleInfo) != 0
            && moduleInfo.dli_fname != nullptr)
        {
            auto moduleFile = juce::File (moduleInfo.dli_fname);
            auto bundleImage = moduleFile.getParentDirectory().getParentDirectory()
                                         .getChildFile ("Resources").getChildFile ("background.png");
            auto image = juce::ImageFileFormat::loadFrom (bundleImage);
            if (image.isValid())
                return image;
        }
       #endif

        // recommended location: documents/reverbplugin/resources/background.png
        auto documents = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        auto imageFile = documents.getChildFile ("ReverbPlugin")
                                  .getChildFile ("Resources")
                                  .getChildFile ("background.png");

        // keep compatibility with the original desktop/resources location.
        if (! imageFile.existsAsFile())
            imageFile = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                            .getChildFile ("Resources")
                            .getChildFile ("background.png");

        return juce::ImageFileFormat::loadFrom (imageFile);
    }
}

pluginLook::pluginLook()
{
    setColour (juce::Slider::textBoxTextColourId, brown);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::white.withAlpha (0.9f));
    setColour (juce::Slider::textBoxOutlineColourId, brown);
    setColour (juce::TextButton::textColourOffId, brown);
    setColour (juce::TextButton::textColourOnId, brown);
    setColour (juce::ComboBox::textColourId, brown);
    setColour (juce::PopupMenu::backgroundColourId, cream);
    setColour (juce::PopupMenu::textColourId, brown);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, green);
    setColour (juce::PopupMenu::highlightedTextColourId, brown);
    setColour (juce::TooltipWindow::backgroundColourId, brown);
    setColour (juce::TooltipWindow::textColourId, juce::Colours::white);
    setColour (juce::TooltipWindow::outlineColourId, brown);
    // value bubble shown while turning a rotary: white text on dark brown
    setColour (juce::BubbleComponent::backgroundColourId, brown);
    setColour (juce::BubbleComponent::outlineColourId, brown);
}

void pluginLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                  float startAngle, float endAngle, juce::Slider& s)
{
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    float d = juce::jmin (b.getWidth(), b.getHeight());
    float thumbD = d * 0.18f;
    float rc = (d - thumbD) * 0.5f;
    auto c = b.getCentre();

    auto face = juce::Rectangle<float> (rc * 2.0f, rc * 2.0f).withCentre (c);
    softShadow (g, face, rc);
    // one fixed, fully opaque cream face for every rotary so they all match when on
    g.setColour (cream);
    g.fillEllipse (face);

    float a = startAngle + pos * (endAngle - startAngle);
    auto tp = juce::Point<float> (c.x + rc * std::sin (a), c.y - rc * std::cos (a));
    auto thumb = juce::Rectangle<float> (thumbD, thumbD).withCentre (tp);
    g.setColour (green);
    g.fillEllipse (thumb);

    juce::Path arc;
    arc.addCentredArc (c.x, c.y, rc * 0.88f, rc * 0.88f, 0.0f,
                       startAngle, startAngle + pos * (endAngle - startAngle), true);
    g.setColour (green.withAlpha (0.8f));
    g.strokePath (arc, juce::PathStrokeType (juce::jmax (5.0f, d * 0.08f)));

    juce::ignoreUnused (s);
}

void pluginLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                  float, float, juce::Slider::SliderStyle, juce::Slider&)
{
    auto track = juce::Rectangle<float> ((float) x, y + h * 0.5f - 4.5f, (float) w, 9.0f);
    g.setColour (cream.withAlpha (0.7f));
    g.fillRoundedRectangle (track, 4.5f);
    g.setColour (brown.withAlpha (0.6f));
    g.drawRoundedRectangle (track, 4.5f, 0.9f);
    g.setColour (green);
    g.fillRoundedRectangle (track.withRight (pos), 4.5f);

    auto thumb = juce::Rectangle<float> (27.0f, 27.0f).withCentre ({ pos, track.getCentreY() });
    g.setColour (green);
    g.fillEllipse (thumb);
    g.setColour (brown);
    g.drawEllipse (thumb, 1.5f);
}

void pluginLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& btn, bool, bool)
{
    auto b = btn.getLocalBounds().toFloat();
    bool isOn = btn.getToggleState();
    auto style = btn.getProperties()["style"].toString();

    if (style == "tab")
    {
        auto rect = b.reduced (3.0f, 8.0f);
        softShadow (g, rect, 14.0f);
        g.setColour ((isOn ? green : cream).withAlpha (0.82f));
        g.fillRoundedRectangle (rect, 14.0f);
        g.setColour (brown.withAlpha (0.75f));
        g.drawRoundedRectangle (rect, 14.0f, 1.5f);

        g.setFont (fnt (rect.getHeight() * 0.46f));
        g.setColour (brown);
        g.drawFittedText (btn.getButtonText(), rect.toNearestInt(), juce::Justification::centred, 1);
        return;
    }

    if (style == "circle")
    {
        const float diameter = juce::jmin (b.getWidth(), b.getHeight()) * 0.78f;
        auto circle = juce::Rectangle<float> (diameter, diameter).withCentre (b.getCentre());
        softShadow (g, circle, diameter * 0.5f);
        g.setColour ((isOn ? green : cream).withAlpha (0.75f));
        g.fillEllipse (circle);
        g.setColour (brown.withAlpha (0.8f));
        g.drawEllipse (circle, 1.4f);

        const bool q = btn.getButtonText() == "?";
        g.setFont (fnt (diameter * (q ? 0.50f : 0.17f)));
        g.setColour (brown);
        g.drawFittedText (btn.getButtonText(), circle.reduced (8.0f).toNearestInt(),
                          juce::Justification::centred, 1);
        return;
    }

    auto box = b.reduced (4.0f);
    softShadow (g, box, 12.0f);
    g.setColour (cream.withAlpha (0.75f));
    g.fillRoundedRectangle (box, 12.0f);
    g.setColour (brown);
    g.drawRoundedRectangle (box, 12.0f, 1.2f);

    auto track = juce::Rectangle<float> (b.getWidth() * 0.34f, b.getHeight() * 0.34f).withCentre (b.getCentre());
    g.setColour (isOn ? green : juce::Colour (0xff9aa88a));
    g.fillRoundedRectangle (track, track.getHeight() * 0.5f);

    float d = track.getHeight() * 1.3f;
    float kx = isOn ? track.getRight() - d * 0.8f : track.getX() - d * 0.2f;
    auto knob = juce::Rectangle<float> (kx, track.getCentreY() - d * 0.5f, d, d);
    g.setColour (juce::Colours::white);
    g.fillEllipse (knob);
    g.setColour (brown.withAlpha (0.6f));
    g.drawEllipse (knob, 1.0f);

    g.setFont (fnt (b.getHeight() * 0.32f));
    g.setColour (brown);
    g.drawFittedText (btn.getProperties()["l"].toString(), b.removeFromLeft (b.getWidth() * 0.3f).toNearestInt(), juce::Justification::centred, 1);
    g.drawFittedText (btn.getProperties()["r"].toString(), b.removeFromRight (b.getWidth() * 0.3f / 0.7f).toNearestInt(), juce::Justification::centred, 1);
}

void pluginLook::drawButtonBackground (juce::Graphics& g, juce::Button& btn, const juce::Colour&, bool hover, bool down)
{
    juce::ignoreUnused (hover, down);
    auto b = btn.getLocalBounds().toFloat().reduced (4.0f);
    bool sel = btn.getToggleState();
    bool round = btn.getProperties().contains ("round");

    const bool choice = btn.getProperties().contains ("choice");
    softShadow (g, b, round ? b.getWidth() * 0.5f : choice ? 14.0f : 7.0f);
    g.setColour ((sel ? green : cream).withAlpha (0.75f));

    if (round)
    {
        g.fillEllipse (b);
        g.setColour (brown.withAlpha (0.75f));
        g.drawEllipse (b, 1.2f);
        return;
    }

    g.fillRoundedRectangle (b, choice ? 14.0f : 7.0f);
    g.setColour (brown.withAlpha (sel ? 0.95f : 0.7f));
    g.drawRoundedRectangle (b, choice ? 14.0f : 7.0f, sel ? 1.8f : 1.1f);
}

void pluginLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    auto b = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (4.0f);
    softShadow (g, b, 7.0f);
    g.setColour (cream.withAlpha (0.9f));
    g.fillRoundedRectangle (b, 7.0f);
    g.setColour (brown.withAlpha (0.7f));
    g.drawRoundedRectangle (b, 7.0f, 1.1f);

    float cx = w - 20.0f, cy = h * 0.5f;
    juce::Path p;
    p.startNewSubPath (cx - 6.0f, cy - 3.0f);
    p.lineTo (cx, cy + 3.0f);
    p.lineTo (cx + 6.0f, cy - 3.0f);
    g.strokePath (p, juce::PathStrokeType (2.0f));
}

void pluginLook::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                                    bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                                    bool hasSubMenu, const juce::String& text,
                                    const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (isSeparator)
    {
        g.setColour (brown.withAlpha (0.25f));
        g.fillRect (area.reduced (10, area.getHeight() / 2 - 1).withHeight (1));
        return;
    }

    auto r = area.reduced (8, 3);
    if (isHighlighted)
    {
        g.setColour (green.withAlpha (0.33f));
        g.fillRoundedRectangle (r.toFloat(), 7.0f);
    }

    if (isTicked)
    {
        auto marker = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ (float) r.getX() + 8.0f, (float) r.getCentreY() });
        g.setColour (green.withAlpha (0.95f));
        g.fillEllipse (marker);
    }

    g.setColour ((isActive ? brown : brown.withAlpha (0.45f)));
    g.setFont (fnt (22.0f));
    g.drawFittedText (text, r.withTrimmedLeft (22), juce::Justification::centredLeft, 1);

    if (hasSubMenu)
    {
        juce::Path arrow;
        auto x = (float) r.getRight() - 10.0f;
        auto y = (float) r.getCentreY();
        arrow.startNewSubPath (x - 4.0f, y - 4.0f);
        arrow.lineTo (x, y);
        arrow.lineTo (x - 4.0f, y + 4.0f);
        g.strokePath (arrow, juce::PathStrokeType (1.6f));
    }
}

void pluginLook::drawLabel (juce::Graphics& g, juce::Label& l)
{
    if (! l.getProperties().contains ("halo"))
    {
        LookAndFeel_V4::drawLabel (g, l);
        return;
    }
    haloText (g, l.getText(), l.getLocalBounds(), l.getJustificationType(), l.getFont());
}

juce::Font pluginLook::getComboBoxFont (juce::ComboBox&) { return fnt (22.0f); }
juce::Font pluginLook::getTextButtonFont (juce::TextButton&, int) { return fnt (22.0f); }
juce::Font pluginLook::getPopupMenuFont() { return fnt (22.0f); }

Boxes::Boxes (juce::RangedAudioParameter& p, const juce::StringArray& names, std::function<bool (int)> allow)
    : att (p, [this] (float v)
           {
               int idx = juce::roundToInt (v);
               for (int i = 0; i < btns.size(); ++i)
                   btns[i]->setToggleState (i == idx, juce::dontSendNotification);
           })
{
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = btns.add (new juce::TextButton (names[i]));
        b->getProperties().set ("choice", true);
        b->onClick = [this, i, allow]
        {
            if (allow && ! allow (i)) return;
            att.setValueAsCompleteGesture ((float) i);
        };
        addAndMakeVisible (b);
    }
    att.sendInitialUpdate();
}

void Boxes::resized()
{
    int n = btns.size();
    if (n == 0) return;
    const int gap = 6;
    int w = (getWidth() - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i)
        btns[i]->setBounds (i * (w + gap), 0, w, getHeight());
}

KaveenaRamkissoonAssignment3Editor::KaveenaRamkissoonAssignment3Editor (KaveenaRamkissoonAssignment3& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&look);
    bg = loadBackgroundImage();

    knob (wetS, "wet", "WET");
    knob (dryS, "dry", "DRY");
    toggle (odBtn, "overdrive", "tab", "ODON");
    toggle (rvBtn, "reverb", "tab", "RVON");
    toggle (ocBtn, "octave", "tab", "OCON");

    // octave needs a reverb in front of it
    ocBtn.onClick = [this] { if (ocBtn.getToggleState()) setParam ("RVON", 1.0f); };
    rvBtn.onClick = [this] { if (! rvBtn.getToggleState()) setParam ("OCON", 0.0f); };

    helpBtn.setButtonText ("?");
    helpBtn.getProperties().set ("style", "circle");
    helpBtn.setClickingTogglesState (false);
    helpBtn.onClick = [this]
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "How it works",
            "The signal runs left to right: overdrive -> reverb -> octave. Press a top button to switch that effect on. "
            "An arrow appears once two neighboring effects are connected. Sections that are off are dimmed and locked.\n\n"
            "Octave only works after a reverb, so switching octave on also switches reverb on, "
            "and switching reverb off also switches octave off.\n\n"
            "Dry and wet: dry is your untouched signal and wet is the reverb. They are separate, so you can mix them freely.\n\n"
            "Reverb types:\n"
            "- generic reverb: room size, damping, width, and freeze (holds the tail).\n"
            "- recorded reverb: pick a recorded room, or choose user response and use input file to load your own impulse response.\n"
            "- constructed reverb: generated impulse response. Length sets the ring time from 0.1 to 6 seconds.\n"
            "- delay reverb: eight delay lines. Feedback sets ring length and cutoff darkens repeats.\n\n"
            "Overdrive: level is output volume, gain is drive amount, tone moves from bass to treble. "
            "Symmetrical is crunchier, boost is cleaner, and asymmetrical is warmer.\n\n"
            "Octave: octave blends the shifted signal, reverb sets how much you hear, decay sets tail length, and direction picks one octave up or down.");
    };
    addAndMakeVisible (helpBtn);

    typeBox.addItemList ({ "generic reverb", "recorded reverb", "constructed reverb", "delay reverb" }, 1);
    typeBox.setJustificationType (juce::Justification::centred);
    typeBox.onChange = [this]
    {
        const int selected = typeBox.getSelectedItemIndex();
        if (selected >= 0)
        {
            setParam ("RVTYPE", (float) selected);
            panelSet();
            secRefresh();
        }
    };
    addAndMakeVisible (typeBox);

    loadBtn.setButtonText ("input file");
    loadBtn.onClick = [this] { irLoad(); };
    addAndMakeVisible (loadBtn);

    knob (jRoom, "room size", "JROOM");
    knob (jDamp, "damping", "JDAMP");
    knob (jWidth, "width", "JWIDTH");
    toggle (frzBtn, "", "switch", "JFREEZE", "off", "on");
    label (lblFrz, "freeze", 22.0f);

    juce::StringArray irNames;
    for (auto& ir : KaveenaRamkissoonAssignment3::irList) irNames.add (ir.name);
    irNames.add ("user response");
    irBoxes = std::make_unique<Boxes> (*audioProcessor.apvts.getParameter ("IRSEL"), irNames, [this] (int i)
    {
        if (i < KaveenaRamkissoonAssignment3::numIrs || userIrOk()) return true;
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "no file uploaded",
                                                "use the load file button to choose an impulse response first.");
        return false;
    });
    addAndMakeVisible (irBoxes.get());

    label (lblLen, "length (seconds)", 26.0f);
    conLen.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    conLen.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 130, 32);
    conLen.setColour (juce::Slider::textBoxBackgroundColourId, cream);
    conLen.setColour (juce::Slider::textBoxTextColourId, brown);
    conLen.setColour (juce::Slider::textBoxOutlineColourId, brown);
    addAndMakeVisible (conLen);
    sAtt.push_back (std::make_unique<SA> (audioProcessor.apvts, "CLEN", conLen));
    conLen.textFromValueFunction = [] (double v) { return juce::String (v, 2) + " s"; };
    conLen.updateText();

    knob (dlFb, "feedback", "DLFB");
    knob (dlCut, "cutoff", "DLCUT");

    label (lblOd, "overdrive", 34.0f, "title");
    knob (odLvl, "level", "ODLVL");
    knob (odGain, "gain", "ODGAIN");
    knob (odTone, "tone", "ODTONE");
    label (lblMode, "clipping mode", 26.0f);
    odBoxes = std::make_unique<Boxes> (*audioProcessor.apvts.getParameter ("ODMODE"),
                                       juce::StringArray { "symmetrical", "boost", "asymmetrical" });
    addAndMakeVisible (odBoxes.get());

    label (lblOc, "octave", 34.0f, "title");
    knob (ocOct, "octave", "OCOCT");
    knob (ocVerb, "reverb", "OCVERB");
    knob (ocDec, "decay", "OCDEC");
    toggle (dirBtn, "", "switch", "OCDIR", "up", "down");
    label (lblDir, "direction", 22.0f);

    odSec = { &odLvl, &odGain, &odTone, odBoxes.get(), &lblOd, &lblMode };
    ocSec = { &ocOct, &ocVerb, &ocDec, &dirBtn, &lblOc, &lblDir };
    rvSec = { &typeBox, &loadBtn, &jRoom, &jDamp, &jWidth, &frzBtn, &lblFrz,
              irBoxes.get(), &lblLen, &conLen, &dlFb, &dlCut };

    // set the size only after every component used by resized() exists.
    setSize (1300, 900);
    setResizable (false, false);

    watch ("RVTYPE", [this] (float v)
    {
        typeBox.setSelectedItemIndex (juce::roundToInt (v), juce::dontSendNotification);
        panelSet();
        secRefresh();
    });
    for (auto id : { "ODON", "RVON", "OCON" })
        watch (id, [this] (float) { secRefresh(); });

    for (auto* b : { &odBtn, &rvBtn, &ocBtn })
        b->onStateChange = [this] { secRefresh(); };

    secRefresh();
}

KaveenaRamkissoonAssignment3Editor::~KaveenaRamkissoonAssignment3Editor()
{
    setLookAndFeel (nullptr);
}

void KaveenaRamkissoonAssignment3Editor::knob (juce::Slider& s, const juce::String& name, const char* id)
{
    s.setName (name);
    s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setPopupDisplayEnabled (true, true, this);
    addAndMakeVisible (s);
    sAtt.push_back (std::make_unique<SA> (audioProcessor.apvts, id, s));

    // set after the attachment so it replaces the parameter's own text
    if (juce::String (id) == "DLCUT")
        s.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " hz"; };
    else
        s.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; };
}

void KaveenaRamkissoonAssignment3Editor::toggle (juce::ToggleButton& b, const juce::String& text, const juce::String& style,
                                                 const char* id, const juce::String& l, const juce::String& r)
{
    b.setButtonText (text);
    b.getProperties().set ("style", style);
    b.getProperties().set ("l", l);
    b.getProperties().set ("r", r);
    addAndMakeVisible (b);
    bAtt.push_back (std::make_unique<BA> (audioProcessor.apvts, id, b));
}

void KaveenaRamkissoonAssignment3Editor::label (juce::Label& l, const juce::String& text, float size, const juce::String& kind)
{
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setFont (kind == "title" ? titleFnt (size) : fnt (size));
    l.getProperties().set ("halo", true);
    l.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (l);
}

void KaveenaRamkissoonAssignment3Editor::watch (const char* id, std::function<void (float)> fn)
{
    auto* parameter = audioProcessor.apvts.getParameter (id);
    if (parameter == nullptr)
        return;

    auto w = std::make_unique<juce::ParameterAttachment> (*parameter, std::move (fn));
    w->sendInitialUpdate();
    watchers.push_back (std::move (w));
}

void KaveenaRamkissoonAssignment3Editor::setParam (const char* id, float v)
{
    if (auto* p = audioProcessor.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
}

bool KaveenaRamkissoonAssignment3Editor::on (const char* id) const
{
    if (auto* p = audioProcessor.apvts.getParameter (id))
        return p->getValue() > 0.5f;

    return false;
}

bool KaveenaRamkissoonAssignment3Editor::userIrOk() const
{
    const juce::File file (audioProcessor.apvts.state.getProperty ("userIr").toString());
    if (! file.existsAsFile())
        return false;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    return reader != nullptr && reader->lengthInSamples > 0
        && reader->numChannels > 0 && reader->sampleRate > 0.0;
}

void KaveenaRamkissoonAssignment3Editor::secRefresh()
{
    const bool odOn = on ("ODON");
    const bool rvOn = on ("RVON");
    const bool ocOn = on ("OCON");

    // every section stays visible; deselected ones are dimmed to 30% and locked
    auto apply = [] (std::vector<juce::Component*>& v, bool isOn)
    {
        for (auto* c : v)
        {
            c->setAlpha (isOn ? 1.0f : offAlpha);
            c->setInterceptsMouseClicks (isOn, isOn);
        }
    };
    apply (odSec, odOn);
    apply (ocSec, ocOn);
    apply (rvSec, rvOn);
    panelSet();
    repaint();
}

void KaveenaRamkissoonAssignment3Editor::panelSet()
{
    int t = juce::roundToInt (audioProcessor.apvts.getRawParameterValue ("RVTYPE")->load());
    auto show = [] (std::initializer_list<juce::Component*> l, bool v) { for (auto* c : l) c->setVisible (v); };

    // only the panel for the chosen reverb type is shown (dimmed if reverb is off)
    show ({ &jRoom, &jDamp, &jWidth, &frzBtn, &lblFrz }, t == 0);
    show ({ irBoxes.get(), &loadBtn }, t == 1);
    show ({ &lblLen, &conLen }, t == 2);
    show ({ &dlFb, &dlCut }, t == 3);
}

void KaveenaRamkissoonAssignment3Editor::irLoad()
{
    chooser = std::make_unique<juce::FileChooser> ("select an impulse response",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
        "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (! audioProcessor.reverbIrUser (f))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "invalid impulse response",
                    "this file could not be decoded as supported audio. please choose a valid wav, aiff, flac, mp3, or ogg file.");
        });
}

void KaveenaRamkissoonAssignment3Editor::paint (juce::Graphics& g)
{
    if (bg.isValid())
        g.drawImage (bg, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    else
        g.fillAll (juce::Colour (0xffb5c982));

    float s = getWidth() / 1576.0f;
    juce::Path separators;
    separators.addRoundedRectangle (28.0f * s, 300.0f * s, (float) getWidth() - 56.0f * s, 4.0f * s, 2.0f * s);
    separators.addRoundedRectangle (28.0f * s, 620.0f * s, (float) getWidth() - 56.0f * s, 4.0f * s, 2.0f * s);
    separators.addRoundedRectangle (getWidth() * 0.5f - 2.0f * s, 636.0f * s, 4.0f * s,
                                    (float) getHeight() - 668.0f * s, 2.0f * s);
    g.setColour (green.withAlpha (0.85f));
    g.fillPath (separators);

    haloText (g, "reverb effects + overdrive", juce::Rectangle<float> (330 * s, 15 * s, 916 * s, 100 * s).toNearestInt(),
              juce::Justification::centred, titleFnt (66.0f * s));

    const float odAlpha = on ("ODON") ? 1.0f : offAlpha;
    const float rvAlpha = on ("RVON") ? 1.0f : offAlpha;
    const float ocAlpha = on ("OCON") ? 1.0f : offAlpha;

    auto knobLabel = [&] (const juce::String& text, float x, float y, float w, float alpha)
    {
        auto r = juce::Rectangle<float> (x * s, y * s, w * s, 34.0f * s).toNearestInt();
        haloText (g, text, r, juce::Justification::centred, fnt (27.0f), alpha);
    };
    knobLabel ("wet", 70.0f, 268.0f, 220.0f, 1.0f);
    knobLabel ("dry", 1286.0f, 268.0f, 220.0f, 1.0f);

    const int rvType = juce::roundToInt (audioProcessor.apvts.getRawParameterValue ("RVTYPE")->load());
    if (rvType == 0)
    {
        knobLabel ("room", 430.0f, 552.0f, 170.0f, rvAlpha);
        knobLabel ("damp", 703.0f, 552.0f, 170.0f, rvAlpha);
        knobLabel ("width", 976.0f, 552.0f, 170.0f, rvAlpha);
    }
    else if (rvType == 3)
    {
        knobLabel ("feedback", 585.0f, 552.0f, 170.0f, rvAlpha);
        knobLabel ("cutoff", 915.0f, 552.0f, 170.0f, rvAlpha);
    }

    knobLabel ("level", 95.0f, 888.0f, 170.0f, odAlpha);
    knobLabel ("gain", 305.0f, 888.0f, 170.0f, odAlpha);
    knobLabel ("tone", 515.0f, 888.0f, 170.0f, odAlpha);
    knobLabel ("octave", 880.0f, 888.0f, 170.0f, ocAlpha);
    knobLabel ("reverb", 1088.0f, 888.0f, 170.0f, ocAlpha);
    knobLabel ("decay", 1296.0f, 888.0f, 170.0f, ocAlpha);

    // arrows centred in the gaps between neighbouring tabs (od 435-605, rv 703-873, oc 971-1141; centre y 219)
    g.setColour (brown.withAlpha (0.85f));
    if (on ("ODON") && on ("RVON"))
        g.drawArrow (juce::Line<float> (615 * s, 219 * s, 693 * s, 219 * s), 2.5f, 12.0f, 12.0f);
    if (on ("RVON") && on ("OCON"))
        g.drawArrow (juce::Line<float> (883 * s, 219 * s, 961 * s, 219 * s), 2.5f, 12.0f, 12.0f);
}

void KaveenaRamkissoonAssignment3Editor::resized()
{
    float s = getWidth() / 1576.0f;
    auto R = [s] (float x, float y, float w, float h)
    {
        return juce::Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt();
    };

    wetS.setBounds (R (70, 38, 220, 220));
    dryS.setBounds (R (1286, 38, 220, 220));
    odBtn.setBounds (R (435, 180, 170, 78));
    rvBtn.setBounds (R (703, 180, 170, 78));
    ocBtn.setBounds (R (971, 180, 170, 78));

    typeBox.setBounds (R (36, 340, 300, 72));
    loadBtn.setBounds (R (36, 432, 300, 68));
    jRoom.setBounds (R (430, 384, 170, 170));
    jDamp.setBounds (R (703, 384, 170, 170));
    jWidth.setBounds (R (976, 384, 170, 170));
    frzBtn.setBounds (R (1260, 390, 260, 76));
    lblFrz.setBounds (R (1260, 474, 260, 36));
    if (irBoxes != nullptr)
        irBoxes->setBounds (R (360, 390, 1160, 100));
    lblLen.setBounds (R (620, 340, 340, 40));
    conLen.setBounds (R (700, 400, 180, 200));
    dlFb.setBounds (R (585, 384, 170, 170));
    dlCut.setBounds (R (915, 384, 170, 170));

    lblOd.setBounds (R (220, 682, 340, 56));
    odLvl.setBounds (R (95, 752, 170, 130));
    odGain.setBounds (R (305, 752, 170, 130));
    odTone.setBounds (R (515, 752, 170, 130));
    lblMode.setBounds (R (95, 930, 590, 36));
    if (odBoxes != nullptr)
        odBoxes->setBounds (R (95, 972, 590, 62));

    lblOc.setBounds (R (1013, 682, 340, 56));
    ocOct.setBounds (R (880, 752, 170, 130));
    ocVerb.setBounds (R (1088, 752, 170, 130));
    ocDec.setBounds (R (1296, 752, 170, 130));
    dirBtn.setBounds (R (1040, 935, 320, 72));
    lblDir.setBounds (R (1040, 1012, 320, 36));

    helpBtn.setBounds (R (1460, 930, 90, 90));
}
