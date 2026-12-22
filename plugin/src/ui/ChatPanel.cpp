// Plugsalot - GPL-3.0-or-later
#include "ChatPanel.h"

namespace plugsalot
{

static constexpr const char* placeholder = "e.g. warm, intimate vocal with a little space";

// ---------------------------------------------------------------------------
// Typing window
// ---------------------------------------------------------------------------

struct TypingWindow::Content final : public juce::Component
{
    Content(const juce::String& initial, std::function<void(const juce::String&)> send)
        : onSend(std::move(send))
    {
        label.setText("Type your message, then press Enter or click Send.", juce::dontSendNotification);
        label.setColour(juce::Label::textColourId, theme::muted);
        addAndMakeVisible(label);

        editor.setMultiLine(true, true);
        editor.setReturnKeyStartsNewLine(false);
        editor.setFont(juce::FontOptions(16.0f));
        editor.setText(initial, false);
        editor.setTextToShowWhenEmpty(placeholder, theme::muted);
        editor.setColour(juce::TextEditor::outlineColourId, theme::accent.withAlpha(0.6f));
        editor.onReturnKey = [this] { submit(); };
        addAndMakeVisible(editor);

        sendButton.setColour(juce::TextButton::buttonColourId, theme::accent.darker(0.3f));
        sendButton.onClick = [this] { submit(); };
        addAndMakeVisible(sendButton);
        setSize(560, 190);
    }

    void submit()
    {
        auto text = editor.getText();
        juce::MessageManager::callAsync([cb = onSend, text] { cb(text); });
    }

    void paint(juce::Graphics& g) override { g.fillAll(theme::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced(12);
        label.setBounds(r.removeFromTop(22));
        auto bottom = r.removeFromBottom(34);
        sendButton.setBounds(bottom.removeFromRight(100));
        r.removeFromBottom(8);
        editor.setBounds(r);
    }
    void visibilityChanged() override
    {
        if (isShowing())
            editor.grabKeyboardFocus();
    }

    std::function<void(const juce::String&)> onSend;
    juce::Label label;
    TextBox editor;
    juce::TextButton sendButton { "Send" };
};

TypingWindow::TypingWindow(const juce::String& initialText, std::function<void(const juce::String&)> onSend,
                           std::function<void(const juce::String&)> onClose, juce::Rectangle<int> over)
    : juce::DocumentWindow("Plugsalot: type your message", theme::panel, juce::DocumentWindow::closeButton),
      onCloseWithText(std::move(onClose))
{
    setUsingNativeTitleBar(true);
    setContentOwned(new Content(initialText, std::move(onSend)), true);
    setResizable(true, false);
    setAlwaysOnTop(true);
    if (over.getWidth() > 100 && over.getHeight() > 40)
        setBounds(over.withSizeKeepingCentre(juce::jmax(420, over.getWidth()), juce::jmax(170, over.getHeight() + 70)));
    else
        centreWithSize(getWidth(), getHeight());
    setVisible(true);
    toFront(true);
    if (auto* c = dynamic_cast<Content*>(getContentComponent()))
        c->editor.grabKeyboardFocus();
}

void TypingWindow::activeWindowStatusChanged()
{
    // The text box can only take the keyboard once the window is active, which
    // happens a moment after it opens; grabbing earlier is silently ignored.
    if (isActiveWindow())
        if (auto* c = dynamic_cast<Content*>(getContentComponent()))
            c->editor.grabKeyboardFocus();
}

void TypingWindow::closeButtonPressed()
{
    if (auto* c = dynamic_cast<Content*>(getContentComponent()))
        if (onCloseWithText)
            onCloseWithText(c->editor.getText());
    setVisible(false);
}

// ---------------------------------------------------------------------------
// Chat panel
// ---------------------------------------------------------------------------

ChatPanel::ChatPanel(PlugsalotProcessor& p) : proc(p)
{
    history.setMultiLine(true, true);
    history.setReadOnly(true);
    history.setCaretVisible(false);
    history.setScrollbarsShown(true);
    history.setColour(juce::TextEditor::backgroundColourId, vintage::col::transcript);
    history.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    history.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    history.setIndents(10, 10);
    addAndMakeVisible(history);

    // Multi-line so longer requests stay visible; Enter sends.
    input.setMultiLine(true, true);
    input.setReturnKeyStartsNewLine(false);
    input.setScrollbarsShown(true);
    input.setTextToShowWhenEmpty(placeholder, theme::muted);
    input.setFont(vintage::body(13.5f));
    input.setIndents(8, 8);
    input.setBorder(juce::BorderSize<int>(1));
    input.setColour(juce::TextEditor::backgroundColourId, vintage::col::inputBack);
    input.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff4a576b));
    input.setColour(juce::TextEditor::focusedOutlineColourId, vintage::col::note);
    input.setTooltip("Give Plugsalot as much detail as possible so it can dial in your settings. "
                     "Tell it how the instrument or voice was recorded, what's in the mix with it etc.");
    input.onReturnKey = [this]
    {
        // Enter on an empty box does nothing; the "Set up a chain" button is the way to ask for a starting chain.
        if (input.getText().trim().isNotEmpty())
            send(input.getText());
    };
    addAndMakeVisible(input);

    sendButton.onClick = [this] { send(input.getText()); };
    addAndMakeVisible(sendButton);

    // The typing-window fallback is for hosts that keep the keyboard; the
    // standalone app always receives keys, so it doesn't need it.
    typingWindowButton.getProperties().set("ghost", true);
    typingWindowButton.getProperties().set("fontSize", 11.5f);
    typingWindowButton.setTooltip("Some DAWs (for example Ardour) keep the keyboard for their own shortcuts. "
                                  "In Ardour you can also click the keyboard button at the top right of the plugin window.");
    typingWindowButton.onClick = [this] { openTypingWindow(); };
    addAndMakeVisible(typingWindowButton);
    // Hidden in the standalone app, which always gets typing.
    typingWindowButton.setVisible(proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone);

    for (auto label : { "Set up a chain", "Brighter", "Warmer", "Less muddy", "More punch", "More space", "Explain the chain" })
    {
        auto* b = quick.add(new juce::TextButton(label));
        b->getProperties().set("cap", true);
        b->getProperties().set("fontSize", 12.5f);
        b->onClick = [this, b]
        {
            const auto t = b->getButtonText();
            send(t == "Set up a chain" ? juce::String() : t, false);
        };
        addAndMakeVisible(b);
    }

    busy.setColour(juce::Label::textColourId, vintage::col::gold);
    busy.setFont(vintage::body(12.5f));
    busy.setJustificationType(juce::Justification::centredRight);
    busy.setBorderSize({});
    addAndMakeVisible(busy);
    refresh();
}

ChatPanel::~ChatPanel() = default;

void ChatPanel::openTypingWindow()
{
    if (typingWindow != nullptr && typingWindow->isVisible())
    {
        typingWindow->toFront(true);
        return;
    }
    juce::Component::SafePointer<ChatPanel> safeThis(this);
    typingWindow = std::make_unique<TypingWindow>(
        input.getText(),
        [safeThis](const juce::String& text)
        {
            if (safeThis == nullptr)
                return;
            if (text.trim().isEmpty())
                return;
            // If it could not be sent (no key yet, or still busy) the text goes back into the chat box.
            if (! safeThis->send(text))
                safeThis->input.setText(text, false);
            if (safeThis->typingWindow != nullptr)
                safeThis->typingWindow->setVisible(false);
        },
        [safeThis](const juce::String& text)
        {
            // Closed without sending: keep what was typed in the chat box.
            if (safeThis != nullptr)
                safeThis->input.setText(text, false);
        },
        input.getScreenBounds());
}

bool ChatPanel::send(const juce::String& text, bool typed)
{
    if (proc.isAiBusy())
    {
        // Keep what was typed rather than dropping it; it can be sent once the reply arrives.
        busy.setText("Still thinking...", juce::dontSendNotification);
        return false;
    }
    // Only clear the box when the message really went out (no API key => keep the text).
    if (! proc.askAi(text))
        return false;
    if (typed)   // a quick button leaves a half-written message alone
    {
        lastSent = text;
        input.clear();
    }
    refresh();
    return true;
}

void ChatPanel::timerCallback()
{
    if (! proc.isAiBusy())
    {
        stopTimer();
        busy.setText({}, juce::dontSendNotification);
        return;
    }
    dots = (dots + 1) % 4;
    busy.setText("Thinking" + juce::String::repeatedString(".", dots), juce::dontSendNotification);
}

void ChatPanel::refresh()
{
    // Called for every change to the chain too; the text is only rebuilt when the chat itself
    // changed, so a selection being copied survives.
    const auto& chat = proc.getChat();
    juce::String now;
    for (auto& m : chat)
        now << (int) m.from << m.text << "\n";
    if (now != shownChat)
    {
        shownChat = now;
        showChat();
    }

    const bool isBusy = proc.isAiBusy();
    if (! isBusy && lastSent.isNotEmpty())
    {
        // The message failed (AI busy, no connection...): put it back so it can be sent again.
        if (! chat.empty() && chat.back().from == ChatMessage::From::System && input.isEmpty())
        {
            input.setText(lastSent, false);
            input.moveCaretToEnd();
        }
        lastSent.clear();
    }
    sendButton.setEnabled(! isBusy);
    for (auto* b : quick)
        b->setEnabled(! isBusy);
    if (isBusy)
        startTimer(400);
    else
        busy.setText({}, juce::dontSendNotification);
}

void ChatPanel::showChat()
{
    history.clear();
    for (auto& m : proc.getChat())
    {
        const bool isUser = m.from == ChatMessage::From::User, isNote = m.from == ChatMessage::From::System;
        const juce::Colour who = isUser ? vintage::col::you : isNote ? vintage::col::note : vintage::col::plugsalot;
        history.setFont(vintage::condensed(11.5f).withExtraKerningFactor(0.12f));
        history.setColour(juce::TextEditor::textColourId, who);
        history.insertTextAtCaret(juce::String(isUser ? "YOU" : isNote ? "NOTE" : "PLUGSALOT") + "\n");
        history.setFont(vintage::body(13.0f));
        history.setColour(juce::TextEditor::textColourId, isNote ? vintage::col::note : vintage::col::textHi);
        history.insertTextAtCaret(m.text + "\n\n");
    }
    history.moveCaretToEnd();
}

void ChatPanel::LampButton::paintButton(juce::Graphics& g, bool over, bool down)
{
    // "SEND" plate, then the bezel with the lamp in it.
    const float w = (float) getWidth();
    juce::Rectangle<float> plate((w - 46.0f) * 0.5f, 0.0f, 46.0f, 15.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2a2a), 0.0f, plate.getY(), juce::Colour(0xff121212), 0.0f, plate.getBottom(), false));
    g.fillRoundedRectangle(plate, 1.0f);
    g.setColour(juce::Colour(0x1fffffff));
    g.drawLine(plate.getX(), plate.getY() + 0.5f, plate.getRight(), plate.getY() + 0.5f);
    g.setColour(juce::Colour(0xfff1ece2));
    g.setFont(vintage::condensed(11.0f, false).withExtraKerningFactor(0.16f));
    g.drawText("SEND", plate, juce::Justification::centred);

    const auto bezel = juce::Rectangle<float>(56.0f, 56.0f).withCentre({ w * 0.5f, 18.0f + 28.0f });
    vintage::drawBezel(g, bezel, 10.0f);
    const bool on = isEnabled();
    if (! on)
        g.beginTransparencyLayer(0.45f);
    vintage::drawLamp(g, bezel.reduced(5.0f), over && on, down && on);
    if (! on)
        g.endTransparencyLayer();
}

void ChatPanel::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour(vintage::col::assistant);
    g.fillRoundedRectangle(r, 4.0f);
    g.setColour(juce::Colour(0xff131820));
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
    g.setColour(vintage::col::textHi);
    g.setFont(vintage::condensed(13.5f).withExtraKerningFactor(0.14f));
    g.drawText("ASSISTANT", 10, 7, 200, 18, juce::Justification::centredLeft);
    // shadow at the top of the transcript, like a recessed window
    auto t = history.getBounds().toFloat();
    g.setGradientFill(juce::ColourGradient(juce::Colour(0x99000000), 0.0f, t.getY(), juce::Colours::transparentBlack, 0.0f, t.getY() + 8.0f, false));
    g.fillRect(t.withHeight(8.0f));
}

void ChatPanel::paintOverChildren(juce::Graphics& g)
{
    vintage::drawTape(g, tweakTape, "SMALL TWEAKS, NO REBUILD", 9.5f, -2.0f);
    vintage::drawTape(g, talkTape, "Talk to Plugsalot", 12.0f, -1.5f);
}

void ChatPanel::resized()
{
    auto r = getLocalBounds().reduced(10, 7);
    busy.setBounds(r.removeFromTop(18).removeFromRight(180));
    r.removeFromTop(5);

    // bottom up: typing-window helper, input row, tape label, quick buttons, then the transcript
    if (typingWindowButton.isVisible())
        typingWindowButton.setBounds(r.removeFromBottom(16).removeFromLeft(200));
    r.removeFromBottom(3);
    auto inputRow = r.removeFromBottom(78);
    sendButton.setBounds(inputRow.removeFromRight(60));
    inputRow.removeFromRight(6);
    input.setBounds(inputRow);

    const float tw = vintage::textWidth(vintage::marker(12.0f), "Talk to Plugsalot") + 22.0f;
    auto tapeRow = r.removeFromBottom(26);
    talkTape = tapeRow.withTrimmedTop(2).withTrimmedBottom(4).toFloat().withWidth(tw);

    juce::FlexBox fb;
    fb.flexWrap = juce::FlexBox::Wrap::wrap;
    fb.justifyContent = juce::FlexBox::JustifyContent::flexStart;
    fb.alignContent = juce::FlexBox::AlignContent::flexStart;
    const auto qFont = vintage::condensed(12.5f, false);
    for (auto* b : quick)
        fb.items.add(juce::FlexItem(*b).withWidth(vintage::textWidth(qFont, b->getButtonText()) + 18.0f).withHeight(25).withMargin({ 0, 4, 4, 0 }));
    fb.performLayout(r.removeFromBottom(2 * 29));
    r.removeFromBottom(18);   // the tape label sits below the transcript instead of over it
    history.setBounds(r);
    tweakTape = juce::Rectangle<float>(5.0f, (float) r.getBottom() - 1.0f, 160.0f, 18.0f);
}

} // namespace plugsalot
