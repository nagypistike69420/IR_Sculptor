#include "PluginEditor.h"

namespace
{
const juce::Colour kBgColor        { 0xff07090e };
const juce::Colour kPanelColor     { 0xff0d121d };
const juce::Colour kHeaderColor    { 0xff0a0d14 };
const juce::Colour kBorderColor    { 0xff1e293b };
const juce::Colour kTextColor      { 0xfff1f5f9 };
const juce::Colour kMutedTextColor { 0xff94a3b8 };
const juce::Colour kCyanAccent     { 0xff22d3ee };

const std::array<juce::Colour, IrEngine::kNumSlots> kSlotAccents = {
    juce::Colour(0xff22d3ee), // Cyan
    juce::Colour(0xfff59e0b), // Amber
    juce::Colour(0xff10b981), // Emerald
    juce::Colour(0xffa78bfa)  // Violet
};
} // namespace

CabinetIRSculptorAudioProcessorEditor::CabinetIRSculptorAudioProcessorEditor(
    CabinetIRSculptorAudioProcessor& processorRef)
    : AudioProcessorEditor(&processorRef),
      audioProcessor(processorRef)
{
    auto& apvts = audioProcessor.getAPVTS();

    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        auto& s = slots[i];
        s.accent = kSlotAccents[i];

        s.titleLabel.setText("IR " + juce::String(i + 1), juce::dontSendNotification);
        s.titleLabel.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        s.titleLabel.setColour(juce::Label::textColourId, s.accent);
        addAndMakeVisible(s.titleLabel);

        s.fileLabel.setText("Empty - drop WAV", juce::dontSendNotification);
        s.fileLabel.setFont(juce::FontOptions(11.5f));
        s.fileLabel.setColour(juce::Label::textColourId, kMutedTextColor);
        s.fileLabel.setJustificationType(juce::Justification::centredLeft);
        s.fileLabel.setMinimumHorizontalScale(0.75f);
        addAndMakeVisible(s.fileLabel);

        s.loadButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff162032));
        s.loadButton.setColour(juce::TextButton::textColourOffId, kTextColor);
        s.loadButton.onClick = [this, i] { openFileChooserForSlot(i); };
        addAndMakeVisible(s.loadButton);

        s.clearButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff162032));
        s.clearButton.setColour(juce::TextButton::textColourOffId, kMutedTextColor);
        s.clearButton.setTooltip("Clear IR slot");
        s.clearButton.onClick = [this, i]
        {
            audioProcessor.clearIrSlot(i);
            refreshSlotLabels();
            statusLabel.setText("Cleared IR " + juce::String(i + 1), juce::dontSendNotification);
            statusLabel.setColour(juce::Label::textColourId, kMutedTextColor);
        };
        addAndMakeVisible(s.clearButton);

        s.gainSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        s.gainSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 20);
        s.gainSlider.setColour(juce::Slider::trackColourId, s.accent);
        s.gainSlider.setColour(juce::Slider::thumbColourId, s.accent);
        s.gainSlider.setColour(juce::Slider::backgroundColourId, juce::Colour(0xff1e293b));
        s.gainSlider.setColour(juce::Slider::textBoxTextColourId, kTextColor);
        s.gainSlider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.gainSlider.textFromValueFunction = [](double v)
        {
            return juce::String(juce::roundToInt(v * 100.0)) + "%";
        };
        s.gainSlider.valueFromTextFunction = [](const juce::String& text)
        {
            return text.trim().upToFirstOccurrenceOf("%", false, false).getDoubleValue() / 100.0;
        };
        addAndMakeVisible(s.gainSlider);

        auto configureToggle = [](juce::ToggleButton& btn, const juce::String& tip)
        {
            btn.setTooltip(tip);
            btn.setColour(juce::ToggleButton::textColourId, kTextColor);
            btn.setColour(juce::ToggleButton::tickColourId, kCyanAccent);
        };

        configureToggle(s.phaseButton, "Phase invert");
        configureToggle(s.soloButton, "Solo slot");
        configureToggle(s.muteButton, "Mute slot");

        addAndMakeVisible(s.phaseButton);
        addAndMakeVisible(s.soloButton);
        addAndMakeVisible(s.muteButton);

        s.gainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            apvts, CabinetIRSculptorAudioProcessor::slotGainId(i), s.gainSlider);
        s.phaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, CabinetIRSculptorAudioProcessor::slotPhaseId(i), s.phaseButton);
        s.soloAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, CabinetIRSculptorAudioProcessor::slotSoloId(i), s.soloButton);
        s.muteAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, CabinetIRSculptorAudioProcessor::slotMuteId(i), s.muteButton);
    }

    minPhaseButton.setColour(juce::ToggleButton::textColourId, kTextColor);
    minPhaseButton.setColour(juce::ToggleButton::tickColourId, kCyanAccent);
    addAndMakeVisible(minPhaseButton);

    trimLabel.setText("Trim", juce::dontSendNotification);
    trimLabel.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    trimLabel.setColour(juce::Label::textColourId, kMutedTextColor);
    trimLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(trimLabel);

    trimSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    trimSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 22);
    trimSlider.setTextValueSuffix(" dB");
    trimSlider.setColour(juce::Slider::trackColourId, kCyanAccent);
    trimSlider.setColour(juce::Slider::thumbColourId, kCyanAccent);
    trimSlider.setColour(juce::Slider::backgroundColourId, juce::Colour(0xff1e293b));
    trimSlider.setColour(juce::Slider::textBoxTextColourId, kTextColor);
    trimSlider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(trimSlider);

    bypassButton.setColour(juce::ToggleButton::textColourId, kTextColor);
    bypassButton.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xfff43f5e));
    addAndMakeVisible(bypassButton);

    statusLabel.setText("Load or drop WAV/AIFF/FLAC cabinet IRs into slots 1-4", juce::dontSendNotification);
    statusLabel.setFont(juce::FontOptions(11.0f));
    statusLabel.setColour(juce::Label::textColourId, kMutedTextColor);
    statusLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(statusLabel);

    minPhaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, CabinetIRSculptorAudioProcessor::kMinPhaseParamId, minPhaseButton);
    trimAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, CabinetIRSculptorAudioProcessor::kTrimDbParamId, trimSlider);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, CabinetIRSculptorAudioProcessor::kBypassParamId, bypassButton);

    refreshSlotLabels();
    setSize(720, 290);
    startTimerHz(4);
}

CabinetIRSculptorAudioProcessorEditor::~CabinetIRSculptorAudioProcessorEditor()
{
    stopTimer();
}

void CabinetIRSculptorAudioProcessorEditor::timerCallback()
{
    refreshSlotLabels();
}

void CabinetIRSculptorAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBgColor);

    // Header strip
    g.setColour(kHeaderColor);
    g.fillRect(0, 0, getWidth(), 44);
    g.setColour(kBorderColor);
    g.drawHorizontalLine(44, 0.0f, static_cast<float>(getWidth()));

    g.setColour(kTextColor);
    g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    g.drawText("Cabinet IR Sculptor", 16, 0, 220, 44, juce::Justification::centredLeft);

    g.setColour(kCyanAccent);
    g.setFont(juce::FontOptions(12.0f));
    g.drawText("by stab", 190, 2, 100, 44, juce::Justification::centredLeft);

    // Slot cards
    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        const auto& s = slots[i];
        const auto card = s.bounds.toFloat();

        g.setColour(kPanelColor);
        g.fillRoundedRectangle(card, 8.0f);

        g.setColour(i == dragOverSlot ? s.accent : kBorderColor);
        g.drawRoundedRectangle(card, 8.0f, i == dragOverSlot ? 2.0f : 1.0f);

        // Top accent bar
        g.setColour(s.accent);
        g.fillRoundedRectangle(card.getX() + 1.0f, card.getY() + 1.0f, card.getWidth() - 2.0f, 3.0f, 2.0f);
    }

    // Footer divider
    const int footerTop = getHeight() - 52;
    g.setColour(kHeaderColor);
    g.fillRect(0, footerTop, getWidth(), 52);
    g.setColour(kBorderColor);
    g.drawHorizontalLine(footerTop, 0.0f, static_cast<float>(getWidth()));
}

void CabinetIRSculptorAudioProcessorEditor::resized()
{
    const int margin = 12;
    const int gap = 10;
    const int topY = 56;
    const int footerHeight = 52;
    const int cardHeight = getHeight() - topY - footerHeight - margin;
    const int cardWidth = (getWidth() - margin * 2 - gap * (IrEngine::kNumSlots - 1)) / IrEngine::kNumSlots;

    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        auto& s = slots[i];
        s.bounds = juce::Rectangle<int>(margin + i * (cardWidth + gap), topY, cardWidth, cardHeight);

        auto inner = s.bounds.reduced(10, 12);
        auto topRow = inner.removeFromTop(24);
        s.titleLabel.setBounds(topRow.removeFromLeft(40));
        s.clearButton.setBounds(topRow.removeFromRight(24));
        topRow.removeFromRight(4);
        s.loadButton.setBounds(topRow.removeFromRight(46));

        inner.removeFromTop(10);
        s.fileLabel.setBounds(inner.removeFromTop(30));

        inner.removeFromTop(14);
        s.gainSlider.setBounds(inner.removeFromTop(26));

        inner.removeFromTop(12);
        auto toggleRow = inner.removeFromTop(24);
        const int toggleWidth = toggleRow.getWidth() / 3;
        s.phaseButton.setBounds(toggleRow.removeFromLeft(toggleWidth));
        s.soloButton.setBounds(toggleRow.removeFromLeft(toggleWidth));
        s.muteButton.setBounds(toggleRow);
    }

    auto footer = juce::Rectangle<int>(0, getHeight() - footerHeight, getWidth(), footerHeight).reduced(14, 12);
    minPhaseButton.setBounds(footer.removeFromLeft(98));
    footer.removeFromLeft(10);
    trimLabel.setBounds(footer.removeFromLeft(38));
    footer.removeFromLeft(6);
    trimSlider.setBounds(footer.removeFromLeft(180));
    footer.removeFromLeft(14);
    bypassButton.setBounds(footer.removeFromLeft(76));
    footer.removeFromLeft(10);
    statusLabel.setBounds(footer);
}

void CabinetIRSculptorAudioProcessorEditor::openFileChooserForSlot(int slotIndex)
{
    activeChooser = std::make_unique<juce::FileChooser>(
        "Select Cabinet IR for Slot " + juce::String(slotIndex + 1),
        juce::File(),
        "*.wav;*.aif;*.aiff;*.flac");

    const auto flags = juce::FileBrowserComponent::openMode
                       | juce::FileBrowserComponent::canSelectFiles;

    activeChooser->launchAsync(flags, [this, slotIndex](const juce::FileChooser& chooser)
    {
        const juce::File selected = chooser.getResult();
        if (!selected.existsAsFile())
            return;

        juce::String error;
        if (audioProcessor.loadIrFile(slotIndex, selected, error))
        {
            refreshSlotLabels();
            statusLabel.setText("Loaded IR " + juce::String(slotIndex + 1) + ": " + selected.getFileName(),
                                juce::dontSendNotification);
            statusLabel.setColour(juce::Label::textColourId, kCyanAccent);
        }
        else
        {
            statusLabel.setText("IR " + juce::String(slotIndex + 1) + " error: " + error,
                                juce::dontSendNotification);
            statusLabel.setColour(juce::Label::textColourId, juce::Colour(0xfff43f5e));
        }
    });
}

void CabinetIRSculptorAudioProcessorEditor::refreshSlotLabels()
{
    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        const auto info = audioProcessor.getSlotInfo(i);
        const juce::String targetText = info.loaded ? info.name : "Empty - drop WAV";
        if (slots[i].fileLabel.getText() != targetText)
        {
            slots[i].fileLabel.setText(targetText, juce::dontSendNotification);
            slots[i].fileLabel.setColour(juce::Label::textColourId,
                                         info.loaded ? kTextColor : kMutedTextColor);
        }
    }
}

bool CabinetIRSculptorAudioProcessorEditor::isSupportedAudioFile(const juce::String& path)
{
    const juce::String lower = path.toLowerCase();
    return lower.endsWith(".wav")
           || lower.endsWith(".aif")
           || lower.endsWith(".aiff")
           || lower.endsWith(".flac");
}

int CabinetIRSculptorAudioProcessorEditor::findSlotIndexAt(int x, int y) const noexcept
{
    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        if (slots[i].bounds.contains(x, y))
            return i;
    }
    return -1;
}

bool CabinetIRSculptorAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        if (isSupportedAudioFile(f))
            return true;
    }
    return false;
}

void CabinetIRSculptorAudioProcessorEditor::fileDragMove(const juce::StringArray&, int x, int y)
{
    const int hit = findSlotIndexAt(x, y);
    if (hit != dragOverSlot)
    {
        dragOverSlot = hit;
        repaint();
    }
}

void CabinetIRSculptorAudioProcessorEditor::fileDragExit(const juce::StringArray&)
{
    if (dragOverSlot != -1)
    {
        dragOverSlot = -1;
        repaint();
    }
}

void CabinetIRSculptorAudioProcessorEditor::filesDropped(const juce::StringArray& files, int x, int y)
{
    dragOverSlot = -1;
    repaint();

    int startSlot = findSlotIndexAt(x, y);
    if (startSlot < 0)
        startSlot = 0;

    int loadedCount = 0;
    juce::String lastError;

    for (const auto& path : files)
    {
        if (!isSupportedAudioFile(path))
            continue;

        const int targetSlot = startSlot + loadedCount;
        if (targetSlot >= IrEngine::kNumSlots)
            break;

        juce::String error;
        if (audioProcessor.loadIrFile(targetSlot, juce::File(path), error))
            ++loadedCount;
        else
            lastError = error;
    }

    refreshSlotLabels();

    if (loadedCount > 0)
    {
        statusLabel.setText("Loaded " + juce::String(loadedCount) + " IR file(s)",
                            juce::dontSendNotification);
        statusLabel.setColour(juce::Label::textColourId, kCyanAccent);
    }
    else if (lastError.isNotEmpty())
    {
        statusLabel.setText("Drop failed: " + lastError, juce::dontSendNotification);
        statusLabel.setColour(juce::Label::textColourId, juce::Colour(0xfff43f5e));
    }
}
