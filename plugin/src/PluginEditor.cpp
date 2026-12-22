// Plugsalot - GPL-3.0-or-later
#include "PluginEditor.h"

namespace plugsalot
{

namespace
{
using vintage::designHeight;
using vintage::designWidth;

// Where things sit in the design space.
constexpr int margin = 12;                                              // the wooden frame, all round
constexpr int headerX = 22, headerY = margin, headerW = designWidth - 2 * headerX, headerH = 60;
constexpr int rackX = headerX + 12, rackY = headerY + headerH + 14;
constexpr int rackW = 2 * RackPanel::pad + RackPanel::maxSlots * RackPanel::cardWidth + (RackPanel::maxSlots - 1) * RackPanel::gap;
constexpr int rackH = 2 * RackPanel::pad + RackPanel::cardHeight;
constexpr int barY = rackY + rackH + 6, barH = 28;
constexpr int chatX = rackX + rackW + 10, chatY = rackY, chatW = designWidth - headerX - 10 - chatX, chatH = rackH + 6 + barH;
static_assert(barY + barH + 6 <= designHeight - margin, "the rack and its bar must fit the design height");
}

// ---------------------------------------------------------------------------
// Stage
// ---------------------------------------------------------------------------

void PlugsalotEditor::Stage::paint(juce::Graphics& g)
{
    vintage::drawWood(g, getLocalBounds());

    // As in the design: the wood is only the case frame;
    // everything inside sits on the dark enamel panel.
    const auto panel = juce::Rectangle<float>((float) headerX, (float) headerY,
                                              (float) (designWidth - 2 * headerX), (float) (designHeight - 2 * headerY));
    g.setColour(juce::Colour(0xff1a130c));
    g.drawRoundedRectangle(panel.expanded(1.0f), 5.5f, 2.0f);
    g.setColour(juce::Colour::fromFloatRGBA(1.0f, 0.86f, 0.67f, 0.15f));
    g.drawRoundedRectangle(panel.expanded(2.5f), 6.5f, 1.0f);
    g.setColour(vintage::col::enamel);
    g.fillRoundedRectangle(panel, 5.0f);
    g.setColour(juce::Colour(0x14ffffff));
    g.drawHorizontalLine((int) panel.getY(), panel.getX() + 5.0f, panel.getRight() - 5.0f);
}

void PlugsalotEditor::TapeLayer::paint(juce::Graphics& g)
{
    // Masking-tape labels that sit across panel edges.
    const auto chain = vintage::marker(11.0f);
    const float cw = vintage::textWidth(chain, "YOUR CHAIN: SIGNAL FLOWS LEFT TO RIGHT") + 24.0f;
    vintage::drawTape(g, { (float) rackX + 14.0f, (float) rackY - 9.0f, cw, 19.0f }, "YOUR CHAIN: SIGNAL FLOWS LEFT TO RIGHT", 11.0f, -1.0f);
}

// ---------------------------------------------------------------------------
// Bottom bar
// ---------------------------------------------------------------------------

PlugsalotEditor::BottomBar::BottomBar(PlugsalotEditor& e) : owner(e)
{
    for (auto* b : { &undo, &clear })
    {
        b->getProperties().set("fontSize", 12.5f);
        addAndMakeVisible(*b);
    }
    undo.onClick = [this] { owner.proc.undo(); };
    clear.onClick = [this] { owner.proc.clearChain(); };
}

void PlugsalotEditor::BottomBar::resized()
{
    auto r = getLocalBounds().withSizeKeepingCentre(getWidth(), 26);
    undo.setBounds(r.removeFromLeft(54));
    r.removeFromLeft(6);
    clear.setBounds(r.removeFromLeft(54));
    r.removeFromLeft(10);
    statusArea = r;
}

void PlugsalotEditor::BottomBar::paint(juce::Graphics& g)
{
    const bool busy = owner.proc.isAiBusy() || owner.rack.busyText().isNotEmpty();
    const float cy = (float) getHeight() * 0.5f;
    const float lx = (float) statusArea.getX() + 5.0f;
    vintage::drawLed(g, { lx, cy }, 8.0f, true, busy ? (owner.blinkOn ? vintage::col::ledBusy : vintage::col::ledBusy.withAlpha(0.2f)) : vintage::col::ledOn);
    g.setColour(vintage::col::textMid);
    g.setFont(vintage::body(12.0f));
    const auto text = owner.statusLine();
    g.drawText(text, (int) lx + 11, 0, 230, getHeight(), juce::Justification::centredLeft);

    // knob colour legend, right-aligned
    struct Item { const char* label; const char* colour; };
    const Item items[] = { { "TONE", "blue" }, { "DYNAMICS", "red" }, { "LEVEL", "grey" }, { "SPACE", "cream" }, { "FILTER", "black" } };
    const auto font = vintage::condensed(11.0f, false).withExtraKerningFactor(0.05f);
    float x = (float) getWidth();
    for (int i = 4; i >= 0; --i)
    {
        const float tw = vintage::textWidth(font, items[i].label);
        x -= tw;
        g.setColour(vintage::col::textMid);
        g.setFont(font);
        g.drawText(items[i].label, juce::Rectangle<float>(x, 0.0f, tw + 2.0f, (float) getHeight()), juce::Justification::centredLeft);
        x -= 13.0f;
        const auto kc = vintage::knobColour(items[i].colour);
        const auto dot = juce::Rectangle<float>(9.0f, 9.0f).withCentre({ x + 4.5f, cy });
        g.setColour(juce::Colour(0x99000000));
        g.fillEllipse(dot.translated(0.0f, 1.0f));
        g.setGradientFill(juce::ColourGradient(kc.hi, dot.getX() + 4.0f, dot.getY() + 3.6f, kc.cap, dot.getX() + 4.0f + 7.8f, dot.getY() + 3.6f, true));
        g.fillEllipse(dot);
        x -= 9.0f;
    }
}

// ---------------------------------------------------------------------------
// Editor
// ---------------------------------------------------------------------------

PlugsalotEditor::PlugsalotEditor(PlugsalotProcessor& p)
    : AudioProcessorEditor(p), proc(p), contextBar(p), rack(p), bottom(*this), moduleEditor(p), chatPanel(p)
{
    setLookAndFeel(&lnf);
    addAndMakeVisible(stage);
    stage.addAndMakeVisible(contextBar);
    stage.addAndMakeVisible(rack);
    stage.addAndMakeVisible(bottom);
    stage.addAndMakeVisible(chatPanel);
    stage.addAndMakeVisible(tapes);

    rack.onOpenSettings = [this](int slot) { showModuleSettings(slot); };
    rack.onStatusChanged = [this] { bottom.repaint(); };
    // TONE3000 browsing stays built in but hidden (no handler, so the button never shows) until NAM captures are offered again.
    // moduleEditor.onBrowseTone3000 = [this](int, std::function<void(const juce::String&)> done) { showTone3000(std::move(done)); };
    contextBar.settingsButton.onClick = [this] { showSettings(); };
    proc.onNeedsApiKey = [this]
    {
        showSettings();
        settings->showMessage("Add your API key here first: paste it into the API key box (it saves straight away), then Close and send your message again.");
    };
    proc.addChangeListener(this);

    stage.setBounds(0, 0, designWidth, designHeight);
    tapes.setBounds(stage.getLocalBounds());
    contextBar.setBounds(headerX, headerY, headerW, headerH);
    rack.setBounds(rackX, rackY, rackW, rackH);
    bottom.setBounds(rackX, barY, rackW, barH);
    chatPanel.setBounds(chatX, chatY, chatW, chatH);

    // Any shape is allowed: COSMIC tiles windows, and a host may size its window freely. resized()
    // fits the rack into whatever it is given.
    constrainer.setSizeLimits(designWidth / 2, designHeight / 2, designWidth * 3, designHeight * 3);
    setConstrainer(&constrainer);
    setResizable(true, true);
    {
        // Reopen at the size it was left at, but never larger than the screen.
        double scale = proc.editorScale > 0.0f ? (double) proc.editorScale : 1.0;
        if (auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            scale = juce::jmin(scale, (screen->userArea.getWidth() - 40) / (double) designWidth,
                               (screen->userArea.getHeight() - 80) / (double) designHeight);
        scale = juce::jlimit(0.5, 3.0, scale);
        setSize(juce::roundToInt(designWidth * scale), juce::roundToInt(designHeight * scale));
    }
    bottom.undo.setEnabled(proc.canUndo());
    bottom.clear.setEnabled(! proc.getChain().isEmpty());
    refreshStatus();
    startTimerHz(30);

    if (! proc.hasApiKey() && juce::SystemStats::getEnvironmentVariable("PLUGSALOT_DEMO", {}).isEmpty())
        juce::MessageManager::callAsync([sp = juce::Component::SafePointer<PlugsalotEditor>(this)]
                                        { if (sp != nullptr) sp->showSettings(); });
}

PlugsalotEditor::~PlugsalotEditor()
{
    stopTimer();
    overlay.reset();
    proc.onNeedsApiKey = nullptr;
    proc.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

void PlugsalotEditor::timerCallback()
{
    contextBar.pushLevel(proc.takeOutputPeak());
    if (++blinkTicks >= 10)
    {
        blinkTicks = 0;
        blinkOn = ! blinkOn;
        if (proc.isAiBusy() || rack.busyText().isNotEmpty())
            bottom.repaint();
    }
}

juce::String PlugsalotEditor::statusLine() const
{
    if (rack.busyText().isNotEmpty())
        return rack.busyText();
    if (proc.isAiBusy())
        return "Choosing modules...";
    const int n = (int) proc.getChain().slots.size();
    return juce::String(n) + (n == 1 ? " module" : " modules") + "  |  " + juce::String(proc.chainCpuPoints())
           + " CPU pts  |  " + juce::String(juce::roundToInt(proc.latencyMs())) + " ms latency";
}

void PlugsalotEditor::showSettings()
{
    settings = std::make_unique<SettingsDialog>(proc);
    juce::Component::SafePointer<PlugsalotEditor> safeThis(this);
    settings->onClose = [safeThis]
    {
        juce::MessageManager::callAsync([sp = safeThis]
        {
            if (sp == nullptr) return;
            sp->settings.reset();
            sp->refreshStatus();
        });
    };
    stage.addAndMakeVisible(*settings);
    settings->setBounds(stage.getLocalBounds());
}

void PlugsalotEditor::showModuleSettings(int slot)
{
    if (slot < 0 || slot >= (int) proc.getChain().slots.size())
        return;
    closeModuleSettings();
    moduleEditor.showSlot(slot);
    overlay = std::make_unique<ModuleOverlay>(proc, moduleEditor, slot);
    juce::Component::SafePointer<PlugsalotEditor> safeThis(this);
    overlay->onClose = [safeThis]
    {
        juce::MessageManager::callAsync([sp = safeThis] { if (sp != nullptr) sp->closeModuleSettings(); });
    };
    stage.addAndMakeVisible(*overlay);
    overlay->setBounds(stage.getLocalBounds());
    overlay->toFront(true);
    if (settings != nullptr) settings->toFront(false);
    if (tone3000Dialog != nullptr) tone3000Dialog->toFront(false);
}

void PlugsalotEditor::closeModuleSettings()
{
    overlay.reset();
}

void PlugsalotEditor::showTone3000(std::function<void(const juce::String&)> picked)
{
    tone3000Dialog = std::make_unique<Tone3000Dialog>(proc);
    juce::Component::SafePointer<PlugsalotEditor> safeThis(this);
    tone3000Dialog->onPicked = std::move(picked);
    tone3000Dialog->onClose = [safeThis]
    {
        juce::MessageManager::callAsync([sp = safeThis] { if (sp != nullptr) sp->tone3000Dialog.reset(); });
    };
    stage.addAndMakeVisible(*tone3000Dialog);
    tone3000Dialog->setBounds(stage.getLocalBounds());
}

void PlugsalotEditor::refreshStatus()
{
    auto s = proc.loadProviderSettings();
    juce::String text;
    if (s.apiKey.isEmpty())
        text = "AI not set up";
    else
        text = juce::String(s.provider == ProviderSettings::Provider::Claude ? "Claude" : "Gemini")
             + (proc.lastModel().isNotEmpty() ? " | " + proc.lastModel() : juce::String());
    contextBar.status.setText(text, juce::dontSendNotification);
}

void PlugsalotEditor::changeListenerCallback(juce::ChangeBroadcaster*)
{
    contextBar.refresh();
    rack.refresh();
    if (overlay != nullptr)
    {
        if (overlay->slotIndex() >= (int) proc.getChain().slots.size())
            closeModuleSettings();
        else
            moduleEditor.showSlot(overlay->slotIndex());
    }
    bottom.undo.setEnabled(proc.canUndo());
    bottom.clear.setEnabled(! proc.getChain().isEmpty());
    bottom.repaint();
    chatPanel.refresh();
    refreshStatus();
}

void PlugsalotEditor::resized()
{
    // Fit the whole stage inside whatever size the host gives us, centred, so nothing is clipped.
    const float scale = juce::jmin((float) getWidth() / (float) designWidth, (float) getHeight() / (float) designHeight);
    if (scale <= 0.0f)
        return;
    const float dx = ((float) getWidth() - scale * (float) designWidth) * 0.5f;
    const float dy = ((float) getHeight() - scale * (float) designHeight) * 0.5f;
    stage.setTransform(juce::AffineTransform::scale(scale).translated(dx, dy));
    proc.editorScale = scale;

    // When a host enlarges the window, JUCE repaints before the X11 window has its new size, and the
    // added area stays black. Draw everything once more when it has.
    for (int ms : { 1, 150 })
        juce::Timer::callAfterDelay(ms, [safe = juce::Component::SafePointer<PlugsalotEditor>(this)]
        {
            if (safe != nullptr)
                safe->getTopLevelComponent()->repaint();
        });
}

void PlugsalotEditor::paint(juce::Graphics& g)
{
    vintage::drawWood(g, getLocalBounds());   // shows beside the stage when the window has another shape
}

} // namespace plugsalot
