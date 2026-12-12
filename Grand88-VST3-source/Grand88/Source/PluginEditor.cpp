#include "PluginEditor.h"

namespace
{
    const juce::Colour bodyTop   (0xff1d1d21);
    const juce::Colour bodyBot   (0xff0c0c0e);
    const juce::Colour felt      (0xffb3242b);
    const juce::Colour feltDark  (0xff7d1419);
    const juce::Colour gold      (0xffd9b46a);
    const juce::Colour ivory     (0xfffbf8f0);
    const juce::Colour textDim   (0xffb9b9c1);
    const juce::Colour control   (0xff1f1f24);
    const juce::Colour outline   (0xff34343c);

    juce::Font font (float h, int style = juce::Font::plain)
    {
        return juce::Font (juce::FontOptions (h, style));
    }

    struct KnobInfo { const char* id; const char* label; };
    const KnobInfo knobInfo[] = {
        { "vol", "Volume" }, { "tone", "Tone" }, { "rev", "Reverb" }, { "width", "Width" },
        { "rel", "Release" }, { "touch", "Touch" }, { "tune", "Tuning" },
    };
}

//==============================================================================
Grand88LookAndFeel::Grand88LookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, gold);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, textDim);
    setColour (juce::ComboBox::backgroundColourId, control);
    setColour (juce::ComboBox::outlineColourId, outline);
    setColour (juce::ComboBox::textColourId, juce::Colours::white);
    setColour (juce::ComboBox::arrowColourId, gold);
    setColour (juce::PopupMenu::backgroundColourId, control);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, felt);
    setColour (juce::TextButton::buttonColourId, control);
    setColour (juce::TextButton::buttonOnColourId, felt);
    setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
}

void Grand88LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float startAngle, float endAngle, juce::Slider&)
{
    auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
    const float r  = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float cx = bounds.getCentreX(), cy = bounds.getCentreY();
    const float angle = startAngle + sliderPos * (endAngle - startAngle);
    const float arcR = r - 3.0f;

    // knob body
    g.setColour (juce::Colours::black);
    g.fillEllipse (cx - r * 0.78f, cy - r * 0.78f + 2.0f, r * 1.56f, r * 1.56f);
    juce::ColourGradient body (juce::Colour (0xff2a2a30), cx, cy - r, juce::Colour (0xff131316), cx, cy + r, false);
    g.setGradientFill (body);
    g.fillEllipse (cx - r * 0.76f, cy - r * 0.76f, r * 1.52f, r * 1.52f);

    // track and value arcs
    const juce::PathStrokeType stroke (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path track;
    track.addCentredArc (cx, cy, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colour (0xff3a3a42));
    g.strokePath (track, stroke);

    if (sliderPos > 0.005f)
    {
        juce::Path value;
        value.addCentredArc (cx, cy, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (gold);
        g.strokePath (value, stroke);
    }

    // needle
    juce::Path needle;
    needle.addRoundedRectangle (-1.5f, -r * 0.72f, 3.0f, r * 0.5f, 1.5f);
    g.setColour (ivory);
    g.fillPath (needle, juce::AffineTransform::rotation (angle).translated (cx, cy));
}

//==============================================================================
Grand88AudioProcessorEditor::Grand88AudioProcessorEditor (Grand88AudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);

    for (int i = 0; i < numKnobs; ++i)
    {
        auto& k = knobs[(size_t) i];
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 18);
        k.setMouseDragSensitivity (180);
        addAndMakeVisible (k);
        attachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            proc.apvts, knobInfo[i].id, k));
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (knobInfo[i].id)))
            k.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));

        auto& l = labels[(size_t) i];
        l.setText (knobInfo[i].label, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (font (14.0f));
        addAndMakeVisible (l);
    }

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setTextWhenNothingSelected ("Preset");
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0) proc.setCurrentProgram (id - 1);
    };
    addAndMakeVisible (presetBox);

    sustainButton.setClickingTogglesState (true);
    sustainButton.setToggleState (proc.uiSustain.load(), juce::dontSendNotification);
    sustainButton.onClick = [this] { proc.uiSustain.store (sustainButton.getToggleState()); };
    addAndMakeVisible (sustainButton);

    keyboard.setAvailableRange (grand88::kLowNote, grand88::kHighNote);
    keyboard.setLowestVisibleKey (grand88::kLowNote);
    keyboard.setScrollButtonsVisible (false);
    keyboard.setKeyPressBaseOctave (5);       // A key = middle C (60)
    keyboard.setVelocity (0.8f, true);       // click lower on a key to play louder
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, ivory);
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff111113));
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff2b2b2b));
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, felt.withAlpha (0.75f));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, gold.withAlpha (0.18f));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::black.withAlpha (0.4f));
    addAndMakeVisible (keyboard);

    setResizable (true, true);
    setResizeLimits (720, 360, 1800, 640);
    setSize (980, 420);
    startTimerHz (30);
}

Grand88AudioProcessorEditor::~Grand88AudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void Grand88AudioProcessorEditor::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (bodyTop, 0, 0, bodyBot, 0, b.getHeight() * 0.7f, false));
    g.fillAll();

    // brand
    g.setColour (juce::Colours::white);
    g.setFont (font (26.0f, juce::Font::bold));
    g.drawText ("Grand 88", 22, 12, 160, 34, juce::Justification::centredLeft);
    g.setColour (gold);
    g.setFont (font (14.0f));
    g.drawText ("Modeled Piano", 152, 12, 140, 34, juce::Justification::centredLeft);

    // level meter
    auto m = meterArea.toFloat();
    g.setColour (juce::Colour (0xff26262c));
    g.fillRoundedRectangle (m, 4.0f);
    auto filled = m.withWidth (m.getWidth() * juce::jlimit (0.0f, 1.0f, meterLevel));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6fbf73), m.getX(), 0, felt, m.getRight(), 0, false));
    g.fillRoundedRectangle (filled, 4.0f);

    // felt strip
    auto f = feltArea.toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd0353c), 0, f.getY(), feltDark, 0, f.getBottom(), false));
    g.fillRect (f);

    // status
    g.setColour (juce::Colour (0xff0b0b0d));
    g.fillRect (statusArea);
    g.setColour (juce::Colour (0xffa6a6ae));
    g.setFont (font (13.0f));
    g.drawText (statusText, statusArea.reduced (22, 0), juce::Justification::centredLeft);
}

void Grand88AudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    auto top = area.removeFromTop (58).reduced (16, 10);
    meterArea = top.removeFromRight (90).withSizeKeepingCentre (90, 8);
    top.removeFromRight (12);
    sustainButton.setBounds (top.removeFromRight (100));
    top.removeFromRight (8);
    presetBox.setBounds (top.removeFromRight (170));

    statusArea = area.removeFromBottom (26);

    auto knobRow = area.removeFromTop (juce::jlimit (110, 150, getHeight() / 3)).reduced (12, 4);
    const int w = knobRow.getWidth() / numKnobs;
    for (int i = 0; i < numKnobs; ++i)
    {
        auto cell = knobRow.removeFromLeft (w);
        labels[(size_t) i].setBounds (cell.removeFromBottom (18));
        knobs[(size_t) i].setBounds (cell);
    }

    feltArea = area.removeFromTop (10);
    keyboard.setBounds (area);
    keyboard.setKeyWidth ((float) area.getWidth() / 52.0f);   // 52 white keys
    keyboard.setLowestVisibleKey (grand88::kLowNote);
}

void Grand88AudioProcessorEditor::timerCallback()
{
    if (! keyboardFocused && keyboard.isShowing()) { keyboard.grabKeyboardFocus(); keyboardFocused = true; }

    const float progress = proc.getRenderProgress();
    juce::String s = progress < 1.0f
        ? "Preparing sounds " + juce::String (juce::roundToInt (progress * 100)) + "%   "
        : juce::String ("Ready   ");
    s << "Voices " << proc.getActiveVoices() << " / " << grand88::kMaxVoices
      << (proc.isSustainDown() ? "   Pedal down" : "")
      << "   Computer keys: A W S E D F T G Y H U J K";
    const float lv = proc.getLevel();
    if (s != statusText || std::abs (lv - meterLevel) > 0.005f)
    {
        statusText = s;
        meterLevel = lv;
        repaint (meterArea.expanded (2));
        repaint (statusArea);
    }
}
