#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace monofix::ui
{
/** A row/grid of radio buttons bound to a choice parameter. */
class SegmentedChoice final : public juce::Component
{
public:
    SegmentedChoice (juce::RangedAudioParameter& param, const juce::StringArray& labels,
                     juce::Colour accent, int numColumns)
        : columns (juce::jmax (1, numColumns)),
          attachment (param, [this] (float v) { setSelected ((int) std::lround (v)); }, nullptr)
    {
        for (int i = 0; i < labels.size(); ++i)
        {
            auto* b = buttons.add (new juce::TextButton (labels[i]));
            b->setColour (juce::TextButton::buttonOnColourId, accent);
            b->onClick = [this, i] { attachment.setValueAsCompleteGesture ((float) i); };
            addAndMakeVisible (b);
        }
        attachment.sendInitialUpdate();
    }

    void setButtonTooltip (int index, const juce::String& tip)
    {
        if (auto* b = buttons[index])
            b->setTooltip (tip);
    }

    void resized() override
    {
        const int n = buttons.size();
        const int rows = (n + columns - 1) / columns;
        const float gap = 6.0f;
        const auto area = getLocalBounds().toFloat();
        const float w = (area.getWidth()  - gap * (float) (columns - 1)) / (float) columns;
        const float h = (area.getHeight() - gap * (float) (rows - 1)) / (float) rows;

        for (int i = 0; i < n; ++i)
        {
            const int r = i / columns, c = i % columns;
            buttons[i]->setBounds (juce::Rectangle<float> ((w + gap) * (float) c, (h + gap) * (float) r, w, h).toNearestInt());
        }
    }

private:
    void setSelected (int index)
    {
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState (i == index, juce::dontSendNotification);
    }

    int columns;
    juce::OwnedArray<juce::TextButton> buttons;   // declared before the attachment (destroyed after it)
    juce::ParameterAttachment attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SegmentedChoice)
};
} // namespace monofix::ui
