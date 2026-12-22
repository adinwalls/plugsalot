// Plugsalot - GPL-3.0-or-later
#include "ContextBar.h"

namespace plugsalot
{

ContextBar::ContextBar(PlugsalotProcessor& p) : proc(p)
{
    const juce::StringArray sources { "Lead vocal", "Backing vocals", "Acoustic guitar", "Electric guitar (DI)",
                                      "Electric guitar (amp)", "Bass (DI)", "Bass (amp)", "Kick", "Snare", "Full kit",
                                      "Software drums", "Synth pad", "Synth lead", "Synth bass", "Keys", "Bus", "Master" };
    const juce::StringArray styles { "Pop", "Rock", "Hip-hop", "Electronic", "Folk", "Metal", "Jazz", "R&B", "Country", "Ambient", "Lo-fi" };
    const juce::StringArray characters { "Clean", "Warm", "Vintage", "Bright", "Aggressive" };

    addField(source, "Source", sources, sources, [this]() -> juce::String& { return proc.context().source; });
    addField(stage, "Stage", { "Tracking", "Mixing", "Mastering" }, { "tracking", "mixing", "mastering" },
             [this]() -> juce::String& { return proc.context().stage; });
    addField(style, "Style", styles, styles, [this]() -> juce::String& { return proc.context().style; });
    addField(character, "Character", characters, characters, [this]() -> juce::String& { return proc.context().character; });
    addField(cpu, "CPU", { "Light", "Normal", "High" }, { "light", "normal", "high" },
             [this]() -> juce::String& { return proc.context().cpuMode; });

    settingsButton.setButtonText("SETTINGS");
    settingsButton.getProperties().set("fontSize", 14.0f);
    addAndMakeVisible(settingsButton);
    status.setColour(juce::Label::textColourId, vintage::col::textLow);
    status.setJustificationType(juce::Justification::centredRight);
    status.setFont(vintage::body(11.0f));
    status.setBorderSize({});
    addAndMakeVisible(status);
    refresh();
}

void ContextBar::addField(Field& f, const juce::String& name, const juce::StringArray& items,
                          const juce::StringArray& values, std::function<juce::String&()> target)
{
    f.values = values;
    f.label.setText(name, juce::dontSendNotification);
    f.label.setText(name.toUpperCase(), juce::dontSendNotification);
    f.label.setFont(vintage::condensed(10.5f, false).withExtraKerningFactor(0.14f));
    f.label.setColour(juce::Label::textColourId, vintage::col::textLow);
    f.label.setBorderSize({});
    addAndMakeVisible(f.label);
    f.box.addItemList(items, 1);
    f.box.onChange = [&f, target]
    {
        const int i = f.box.getSelectedItemIndex();
        if (i >= 0)
            target() = f.values[i];
    };
    addAndMakeVisible(f.box);
}

void ContextBar::refresh()
{
    auto sync = [](Field& f, const juce::String& value)
    {
        const int i = f.values.indexOf(value);
        f.box.setSelectedItemIndex(juce::jmax(0, i), juce::dontSendNotification);
    };
    auto& c = proc.context();
    sync(source, c.source);
    sync(stage, c.stage);
    sync(style, c.style);
    sync(character, c.character);
    sync(cpu, c.cpuMode);
}

juce::Rectangle<int> ContextBar::vuBounds() const { return { getWidth() - 14 - 84 - 14 - 112, 8, 112, 46 }; }

void ContextBar::pushLevel(float peak)
{
    const float db = peak > 1.0e-5f ? 20.0f * std::log10(peak) : -60.0f;
    const float target = juce::jlimit(0.0f, 1.0f, (db + 20.0f) / 23.0f);
    needle += (target - needle) * (target > needle ? 0.45f : 0.10f);
    // Runs 30 times a second: only redraw when the needle has visibly moved.
    if (std::abs(needle - drawnNeedle) < 0.002f)
        return;
    drawnNeedle = needle;
    repaint(vuBounds().expanded(4));
}

void ContextBar::paint(juce::Graphics& g)
{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0x0dffffff), 0.0f, 0.0f, juce::Colour(0x1f000000), 0.0f, (float) getHeight(), false));
    g.fillAll();
    g.setColour(juce::Colour(0xff161c24));
    g.drawHorizontalLine(getHeight() - 1, 0.0f, (float) getWidth());

    g.setColour(vintage::col::cream);
    g.setFont(vintage::condensed(26.0f).withExtraKerningFactor(0.14f));
    g.drawText("PLUGSALOT", 16, 8, 170, 30, juce::Justification::centredLeft);
    g.setColour(vintage::col::textLow);
    g.setFont(vintage::condensedMedium(10.5f).withExtraKerningFactor(0.18f));
    g.drawText("BY ADIN WALLS", 17, 38, 170, 14, juce::Justification::centredLeft);

    vintage::drawVu(g, vuBounds().toFloat(), needle);
}

void ContextBar::resized()
{
    auto r = getLocalBounds().withTrimmedLeft(180).withTrimmedRight(14);
    auto right = r.removeFromRight(84);
    settingsButton.setBounds(right.getX(), 9, 84, 30);
    status.setBounds(right.getX() - 6, 43, 90, 12);
    const int widths[] = { 148, 90, 92, 98, 78 };
    Field* fields[] = { &source, &stage, &style, &character, &cpu };
    int x = r.getX();
    for (int i = 0; i < 5; ++i)
    {
        fields[i]->label.setBounds(x, 8, widths[i], 12);
        fields[i]->box.setBounds(x, 23, widths[i], 28);
        x += widths[i] + 6;
    }
}

} // namespace plugsalot
