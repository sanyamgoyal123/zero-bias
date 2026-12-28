#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

class ZeroBiasLookAndFeel : public juce::LookAndFeel_V4 {
public:
    ZeroBiasLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff0e1016));
    }

    // Sleek Pill Toggle Switches (Auto Match & Sync to DAW)
    void drawToggleButton (juce::Graphics& g,
                           juce::ToggleButton& button,
                           bool shouldDrawButtonAsHighlighted,
                           bool) override
    {
        const auto bounds = button.getLocalBounds().toFloat();
        const bool isOn   = button.getToggleState();
        const auto accent = button.findColour (juce::ToggleButton::tickColourId);

        const float pillW = 36.0f;
        const float pillH = 20.0f;
        const auto pillRect = juce::Rectangle<float> (
            bounds.getX(), bounds.getCentreY() - pillH * 0.5f, pillW, pillH);

        // Pill track
        g.setColour (isOn ? accent.withAlpha (0.9f) : juce::Colour (0xff262b38));
        g.fillRoundedRectangle (pillRect, pillH * 0.5f);

        // Subtle border
        g.setColour (shouldDrawButtonAsHighlighted ? juce::Colours::white.withAlpha (0.35f)
                                                   : juce::Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (pillRect, pillH * 0.5f, 1.0f);

        // White thumb
        const float thumbSize = 14.0f;
        const float thumbX = isOn ? (pillRect.getRight() - thumbSize - 3.0f)
                                  : (pillRect.getX() + 3.0f);
        const auto thumbRect = juce::Rectangle<float> (
            thumbX, pillRect.getCentreY() - thumbSize * 0.5f, thumbSize, thumbSize);

        g.setColour (juce::Colours::white);
        g.fillEllipse (thumbRect);

        // Label text
        g.setColour (isOn ? juce::Colours::white : juce::Colour (0xff9aa3b2));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawFittedText (button.getButtonText(),
                          bounds.withTrimmedLeft (pillW + 10.0f).toNearestInt(),
                          juce::Justification::centredLeft, 1);
    }

    // Custom Segmented A|B Switch & Machined "Load Track" Button
    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour&,
                               bool isHighlighted,
                               bool isDown) override
    {
        const auto bounds = button.getLocalBounds().toFloat();
        const bool enabled = button.isEnabled();

        if (button.getComponentID() == "ab_switch")
        {
            const bool isB = button.getToggleState();
            const bool isBlind   = static_cast<bool> (button.getProperties().getWithDefault ("blindMode", false));
            const bool isSwapped = static_cast<bool> (button.getProperties().getWithDefault ("blindSwapped", false));
            const bool isRightActive = isBlind ? (isSwapped ? ! isB : isB) : isB;

            // Outer recessed housing
            g.setColour (juce::Colour (0xff0b0d12));
            g.fillRoundedRectangle (bounds, 10.0f);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawRoundedRectangle (bounds.reduced (0.5f), 10.0f, 1.0f);

            auto inner = bounds.reduced (4.0f);
            auto leftHalf  = inner.removeFromLeft (inner.getWidth() * 0.5f).reduced (2.0f);
            auto rightHalf = inner.reduced (2.0f);

            const auto activeRect = isRightActive ? rightHalf : leftHalf;
            const auto topCol     = isBlind ? juce::Colour (0xff818cf8)
                                            : (isB ? juce::Colour (0xfff43f5e) : juce::Colour (0xff3b82f6));
            const auto botCol     = isBlind ? juce::Colour (0xff4f46e5)
                                            : (isB ? juce::Colour (0xffbe123c) : juce::Colour (0xff1d4ed8));

            if (enabled)
            {
                // Soft glow behind active side
                g.setColour (topCol.withAlpha (isHighlighted ? 0.28f : 0.18f));
                g.fillRoundedRectangle (activeRect.expanded (2.0f), 8.0f);

                // Active pill gradient
                juce::ColourGradient grad (topCol.brighter (isDown ? -0.1f : 0.05f),
                                           activeRect.getTopLeft(),
                                           botCol,
                                           activeRect.getBottomLeft(), false);
                g.setGradientFill (grad);
                g.fillRoundedRectangle (activeRect, 7.0f);

                // 1px machined top-edge highlight
                g.setColour (juce::Colours::white.withAlpha (0.30f));
                g.drawLine (activeRect.getX() + 8.0f, activeRect.getY() + 1.0f,
                            activeRect.getRight() - 8.0f, activeRect.getY() + 1.0f, 1.0f);
            }

            // Draw both A and B labels directly
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));

            g.setColour ((! isRightActive && enabled) ? juce::Colours::white : juce::Colour (0xff5c6575));
            g.drawFittedText (isBlind ? "X" : "A   MY MIX", leftHalf.toNearestInt(), juce::Justification::centred, 1);

            g.setColour ((isRightActive && enabled) ? juce::Colours::white : juce::Colour (0xff5c6575));
            g.drawFittedText (isBlind ? "Y" : "B   REFERENCE", rightHalf.toNearestInt(), juce::Justification::centred, 1);
            return;
        }

        if (button.getComponentID() == "remove_btn" || button.getComponentID() == "play_pause_btn")
        {
            if (isHighlighted || isDown)
            {
                g.setColour (juce::Colours::white.withAlpha (isDown ? 0.16f : 0.09f));
                g.fillRoundedRectangle (bounds, 4.0f);
            }

            const auto c = bounds.getCentre();
            if (button.getComponentID() == "remove_btn")
            {
                g.setColour (isHighlighted ? juce::Colour (0xfff43f5e) : juce::Colour (0xff7c8598));
                const float r = 4.0f;
                g.drawLine (c.x - r, c.y - r, c.x + r, c.y + r, 1.6f);
                g.drawLine (c.x + r, c.y - r, c.x - r, c.y + r, 1.6f);
            }
            else
            {
                const bool isPlaying = button.getToggleState();
                g.setColour (isHighlighted ? juce::Colours::white : juce::Colour (0xff9aa3b2));
                if (isPlaying) // Pause bars ||
                {
                    g.fillRect (c.x - 3.5f, c.y - 4.5f, 2.5f, 9.0f);
                    g.fillRect (c.x + 1.0f, c.y - 4.5f, 2.5f, 9.0f);
                }
                else // Play triangle |>
                {
                    juce::Path tri;
                    tri.addTriangle (c.x - 3.0f, c.y - 4.5f,
                                     c.x - 3.0f, c.y + 4.5f,
                                     c.x + 4.5f, c.y);
                    g.fillPath (tri);
                }
            }
            return;
        }

        if (button.getComponentID() == "add_slot_btn" || button.getComponentID() == "settings_btn")
        {
            auto bg = isDown ? juce::Colour (0xff2a3346)
                             : (isHighlighted ? juce::Colour (0xff202738) : juce::Colour (0xff151924));
            g.setColour (bg);
            g.fillRoundedRectangle (bounds, 6.0f);

            g.setColour (isHighlighted ? juce::Colour (0xff38bdf8).withAlpha (0.85f)
                                       : juce::Colours::white.withAlpha (0.14f));
            g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);

            const auto c = bounds.getCentre();
            g.setColour (isHighlighted ? juce::Colours::white : juce::Colour (0xff9aa3b2));
            // g.drawLine (c.x - 4.5f, c.y, c.x + 4.5f, c.y, 1.8f);
            // g.drawLine (c.x, c.y - 4.5f, c.x, c.y + 4.5f, 1.8f);

            if (button.getComponentID() == "add_slot_btn")
            {
                g.drawLine (c.x - 4.5f, c.y, c.x + 4.5f, c.y, 1.8f);
                g.drawLine (c.x, c.y - 4.5f, c.x, c.y + 4.5f, 1.8f);
            }
            else
            {
                const float rInner = 3.0f;
                const float rOuter = 5.4f;
                g.drawEllipse (c.x - rInner, c.y - rInner, rInner * 2.0f, rInner * 2.0f, 1.5f);
                for (int t = 0; t < 8; ++t)
                {
                    const float angle = static_cast<float> (t) * juce::MathConstants<float>::pi * 0.25f;
                    const float cosA = std::cos (angle);
                    const float sinA = std::sin (angle);
                    g.drawLine (c.x + cosA * 3.8f, c.y + sinA * 3.8f,
                                c.x + cosA * rOuter, c.y + sinA * rOuter, 1.6f);
                }
            }
            return;
        }

        if (button.getComponentID() == "blind_btn")
        {
            const bool isOn = button.getToggleState();
            if (isOn)
            {
                juce::ColourGradient grad (juce::Colour (0xff818cf8), bounds.getTopLeft(),
                                           juce::Colour (0xff4f46e5), bounds.getBottomLeft(), false);
                g.setGradientFill (grad);
                g.fillRoundedRectangle (bounds, 6.0f);
                g.setColour (juce::Colours::white.withAlpha (0.35f));
                g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
            }
            else
            {
                auto bg = isDown ? juce::Colour (0xff2a3346)
                                 : (isHighlighted ? juce::Colour (0xff202738) : juce::Colour (0xff151924));
                g.setColour (bg);
                g.fillRoundedRectangle (bounds, 6.0f);
                g.setColour (isHighlighted ? juce::Colour (0xff818cf8).withAlpha (0.85f)
                                           : juce::Colours::white.withAlpha (0.14f));
                g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
            }
            return;
        }

        if (button.getComponentID() == "hints_btn")
        {
            const bool hasIssues = button.getToggleState();
            if (hasIssues)
            {
                auto bg = isDown ? juce::Colour (0xfff59e0b).withAlpha (0.34f)
                                 : (isHighlighted ? juce::Colour (0xfff59e0b).withAlpha (0.26f)
                                                  : juce::Colour (0xfff59e0b).withAlpha (0.16f));
                g.setColour (bg);
                g.fillRoundedRectangle (bounds, 6.0f);
                g.setColour (juce::Colour (0xfff59e0b).withAlpha (0.85f));
                g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
            }
            else
            {
                auto bg = isDown ? juce::Colour (0xff2a3346)
                                 : (isHighlighted ? juce::Colour (0xff202738) : juce::Colour (0xff151924));
                g.setColour (bg);
                g.fillRoundedRectangle (bounds, 6.0f);
                g.setColour (isHighlighted ? juce::Colour (0xff38bdf8).withAlpha (0.85f)
                                           : juce::Colours::white.withAlpha (0.14f));
                g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
            }
            return;
        }

        if (button.getComponentID() == "reset_mon_btn")
        {
            auto bg = isDown ? juce::Colour (0xfff59e0b).withAlpha (0.35f)
                             : (isHighlighted ? juce::Colour (0xfff59e0b).withAlpha (0.25f)
                                              : juce::Colour (0xfff59e0b).withAlpha (0.14f));
            g.setColour (bg);
            g.fillRoundedRectangle (bounds, 4.0f);
            g.setColour (juce::Colour (0xfff59e0b).withAlpha (0.85f));
            g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);
            return;
        }

        if (button.getComponentID() == "band_solo_btn" || button.getComponentID() == "monitor_pill_btn")
        {
            const bool isOn = button.getToggleState();

            if (isOn)
            {
                g.setColour (juce::Colour (0xff38bdf8).withAlpha (isHighlighted ? 0.28f : 0.18f));
                g.fillRoundedRectangle (bounds.expanded (1.5f), 7.0f);

                juce::ColourGradient grad (juce::Colour (0xff38bdf8).brighter (isDown ? -0.1f : 0.05f),
                                           bounds.getTopLeft(),
                                           juce::Colour (0xff0284c7),
                                           bounds.getBottomLeft(), false);
                g.setGradientFill (grad);
                g.fillRoundedRectangle (bounds, 6.0f);

                g.setColour (juce::Colours::white.withAlpha (0.35f));
                g.drawLine (bounds.getX() + 6.0f, bounds.getY() + 1.0f,
                            bounds.getRight() - 6.0f, bounds.getY() + 1.0f, 1.0f);
            }
            else
            {
                auto bg = isDown ? juce::Colour (0xff262e40)
                                 : (isHighlighted ? juce::Colour (0xff1f2636) : juce::Colour (0xff151924));
                g.setColour (bg);
                g.fillRoundedRectangle (bounds, 6.0f);

                g.setColour (juce::Colours::white.withAlpha (isHighlighted ? 0.24f : 0.10f));
                g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
            }
            return;
        }

        // Standard machined button ("Load Track")
        auto bg = juce::Colour (0xff1c212d);
        if (isDown)        bg = juce::Colour (0xff2a3142);
        else if (isHighlighted) bg = juce::Colour (0xff242a38);

        g.setColour (bg);
        g.fillRoundedRectangle (bounds, 6.0f);

        g.setColour (juce::Colours::white.withAlpha (isHighlighted ? 0.28f : 0.12f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
    }

    void drawButtonText (juce::Graphics& g,
                         juce::TextButton& button,
                         bool isHighlighted,
                         bool) override
    {
        if (button.getComponentID() == "ab_switch"
            || button.getComponentID() == "remove_btn"
            || button.getComponentID() == "play_pause_btn"
            || button.getComponentID() == "add_slot_btn"
            || button.getComponentID() == "settings_btn")
            return;
        
        if (button.getComponentID() == "band_solo_btn" || button.getComponentID() == "monitor_pill_btn")
        {
            const bool isOn = button.getToggleState();
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.setColour (isOn ? juce::Colour (0xff06101a)
                              : (isHighlighted ? juce::Colours::white : juce::Colour (0xff94a3b8)));
            g.drawFittedText (button.getButtonText(), button.getLocalBounds(),
                              juce::Justification::centred, 1);
            return;
        }

        if (button.getComponentID() == "blind_btn")
        {
            const bool isOn = button.getToggleState();
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.setColour (isOn ? juce::Colours::white
                              : (button.isEnabled() ? (isHighlighted ? juce::Colours::white : juce::Colour (0xffcbd5e1))
                                                    : juce::Colour (0xff475569)));
            g.drawFittedText (button.getButtonText(), button.getLocalBounds(),
                              juce::Justification::centred, 1);
            return;
        }

        if (button.getComponentID() == "hints_btn")
        {
            const bool hasIssues = button.getToggleState();
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.setColour (hasIssues ? juce::Colour (0xfffbbf24)
                                   : (isHighlighted ? juce::Colours::white : juce::Colour (0xffcbd5e1)));
            g.drawFittedText (button.getButtonText(), button.getLocalBounds(),
                              juce::Justification::centred, 1);
            return;
        }

        if (button.getComponentID() == "reset_mon_btn")
        {
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.setColour (juce::Colour (0xfffbbf24));
            g.drawFittedText (button.getButtonText(), button.getLocalBounds(),
                              juce::Justification::centred, 1);
            return;
        }

        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.setColour (isHighlighted ? juce::Colours::white : juce::Colour (0xffd1d5db));
        g.drawFittedText (button.getButtonText(), button.getLocalBounds(),
                          juce::Justification::centred, 1);
    }
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float,
                           juce::Slider::SliderStyle, juce::Slider& slider) override
    {
        const float trackY = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
        const float trackH = 4.0f;
        auto track = juce::Rectangle<float> (static_cast<float> (x), trackY - trackH * 0.5f,
                                            static_cast<float> (width), trackH);
        g.setColour (juce::Colour (0xff222836));
        g.fillRoundedRectangle (track, 2.0f);
        // Center 0 dB tick
        const float centerX = track.getCentreX();
        g.setColour (juce::Colours::white.withAlpha (0.30f));
        g.drawLine (centerX, track.getY() - 3.0f, centerX, track.getBottom() + 3.0f, 1.0f);
        // Active fill from center to thumb
        const float fillX = std::min (centerX, sliderPos);
        const float fillW = std::abs (sliderPos - centerX);
        if (fillW > 1.0f)
        {
            g.setColour (juce::Colour (0xff38bdf8));
            g.fillRoundedRectangle (fillX, track.getY(), fillW, trackH, 2.0f);
        }
        // Thumb
        const float thumbR = slider.isMouseOverOrDragging() ? 6.0f : 5.0f;
        g.setColour (juce::Colours::white);
        g.fillEllipse (sliderPos - thumbR, trackY - thumbR, thumbR * 2.0f, thumbR * 2.0f);
    }
};