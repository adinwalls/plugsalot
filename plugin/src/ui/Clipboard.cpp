// Plugsalot - GPL-3.0-or-later
#include "Clipboard.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <deque>
#include <mutex>
#include <poll.h>
#include <sys/eventfd.h>
#include <thread>
#include <unistd.h>

namespace plugsalot
{

class Clipboard::Worker final
{
public:
    using Callback = std::function<void(const juce::String&)>;

    Worker() : wake(eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)), thread([this] { run(); }) {}

    ~Worker()
    {
        {
            const std::lock_guard<std::mutex> l(lock);
            quit = true;
        }
        poke();
        thread.join();
        close(wake);
    }

    void copy(const juce::String& text)
    {
        {
            const std::lock_guard<std::mutex> l(lock);
            jobs.push_back({ true, text.toStdString(), {} });
        }
        poke();
    }

    void paste(Callback done)
    {
        {
            const std::lock_guard<std::mutex> l(lock);
            jobs.push_back({ false, {}, std::move(done) });
        }
        poke();
    }

private:
    struct Job { bool isCopy; std::string text; Callback done; };

    // How long another program may take to hand over its text before the paste is given up.
    static constexpr int answerMs = 2000;
    // Longer text would need X's piecewise transfer; nothing typed here comes near it.
    static constexpr size_t maxBytes = 200000;

    void poke()
    {
        const uint64_t one = 1;
        juce::ignoreUnused(write(wake, &one, sizeof one));
    }

    static void deliver(Callback& done, const std::string& text)
    {
        if (done)
            juce::MessageManager::callAsync([cb = std::move(done), s = juce::String::fromUTF8(text.data(), (int) text.size())] { cb(s); });
        done = nullptr;
    }

    // Everything below runs on the worker thread, the only user of this display connection.

    void run()
    {
        display = XOpenDisplay(nullptr);
        if (display != nullptr)
        {
            window = XCreateSimpleWindow(display, DefaultRootWindow(display), -10, -10, 1, 1, 0, 0, 0);
            clipboard = XInternAtom(display, "CLIPBOARD", False);
            targets = XInternAtom(display, "TARGETS", False);
            utf8 = XInternAtom(display, "UTF8_STRING", False);
            mimeUtf8 = XInternAtom(display, "text/plain;charset=utf-8", False);
            mimePlain = XInternAtom(display, "text/plain", False);
            answer = XInternAtom(display, "PLUGSALOT_PASTE", False);
        }

        for (;;)
        {
            {
                std::unique_lock<std::mutex> l(lock);
                if (quit)
                    break;
                // One paste at a time; copies queued behind it wait their turn, so order is kept.
                while (! waiting && ! jobs.empty())
                {
                    auto job = std::move(jobs.front());
                    jobs.pop_front();
                    l.unlock();
                    start(job);
                    l.lock();
                }
            }
            if (display != nullptr)
                while (XPending(display) > 0)
                {
                    XEvent e;
                    XNextEvent(display, &e);
                    handle(e);
                }
            if (waiting && juce::Time::getMillisecondCounter() >= deadline)
                finish({});
            {
                const std::lock_guard<std::mutex> l(lock);
                if (quit)
                    break;
                if (! waiting && ! jobs.empty())
                    continue;
            }

            pollfd fds[2] = { { wake, POLLIN, 0 }, { display != nullptr ? ConnectionNumber(display) : -1, POLLIN, 0 } };
            const int left = waiting ? juce::jmax(1, (int) (deadline - juce::Time::getMillisecondCounter())) : -1;
            poll(fds, 2, left);
            if ((fds[1].revents & (POLLHUP | POLLERR | POLLNVAL)) != 0)
                break;   // the display went away: stop quietly rather than let Xlib end the program
            uint64_t n;
            juce::ignoreUnused(read(wake, &n, sizeof n));
        }

        if (display != nullptr)
        {
            XDestroyWindow(display, window);
            XCloseDisplay(display);
        }
    }

    void start(Job& job)
    {
        if (job.isCopy)
        {
            held = job.text.substr(0, maxBytes);
            if (display != nullptr)
            {
                XSetSelectionOwner(display, clipboard, window, CurrentTime);
                XFlush(display);
            }
            return;
        }
        if (display == nullptr)
        {
            deliver(job.done, held);
            return;
        }
        const auto owner = XGetSelectionOwner(display, clipboard);
        if (owner == window || owner == 0)
        {
            deliver(job.done, owner == window ? held : std::string());
            return;
        }
        pending = std::move(job.done);
        waiting = true;
        ask(utf8);
    }

    void ask(Atom format)
    {
        asked = format;
        deadline = juce::Time::getMillisecondCounter() + (juce::uint32) answerMs;
        XDeleteProperty(display, window, answer);
        XConvertSelection(display, clipboard, format, answer, window, CurrentTime);
        XFlush(display);
    }

    void finish(const std::string& text)
    {
        waiting = false;
        deliver(pending, text);
    }

    void handle(XEvent& e)
    {
        if (e.type == SelectionRequest)
            give(e.xselectionrequest);
        else if (e.type == SelectionNotify && waiting && e.xselection.target == asked)
        {
            if (e.xselection.property != 0)
                finish(readAnswer());
            else if (asked == utf8)
                ask(XA_STRING);   // an old program that only knows plain Latin-1 text
            else
                finish({});
        }
    }

    std::string readAnswer()
    {
        Atom type = 0;
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        std::string text;
        if (XGetWindowProperty(display, window, answer, 0, (long) maxBytes, True, AnyPropertyType, &type, &format, &count, &left, &data) == 0
            && data != nullptr)
        {
            if (format == 8 && type == XA_STRING)   // Latin-1: every byte is one character
                for (unsigned long i = 0; i < count; ++i)
                    text += juce::String::charToString((juce::juce_wchar) data[i]).toStdString();
            else if (format == 8)
                text.assign((const char*) data, count);
            XFree(data);
        }
        return text;
    }

    // Another program (or the host this plugin runs in) wants the text.
    void give(const XSelectionRequestEvent& r)
    {
        XEvent reply {};
        reply.xselection.type = SelectionNotify;
        reply.xselection.requestor = r.requestor;
        reply.xselection.selection = r.selection;
        reply.xselection.target = r.target;
        reply.xselection.time = r.time;
        const Atom property = r.property != 0 ? r.property : r.target;
        if (r.selection == clipboard)
        {
            if (r.target == targets)
            {
                const Atom offered[] = { targets, utf8, mimeUtf8, mimePlain, XA_STRING };
                XChangeProperty(display, r.requestor, property, XA_ATOM, 32, PropModeReplace, (const unsigned char*) offered, 5);
                reply.xselection.property = property;
            }
            else if (r.target == utf8 || r.target == mimeUtf8 || r.target == mimePlain || r.target == XA_STRING)
            {
                std::string text = held;
                if (r.target == XA_STRING)   // Latin-1 only, by definition
                {
                    text.clear();
                    for (auto c : juce::String::fromUTF8(held.data(), (int) held.size()))
                        text += c < 256 ? (char) c : '?';
                }
                XChangeProperty(display, r.requestor, property, r.target, 8, PropModeReplace, (const unsigned char*) text.data(), (int) text.size());
                reply.xselection.property = property;
            }
        }
        XSendEvent(display, r.requestor, False, 0, &reply);
        XFlush(display);
    }

    Display* display = nullptr;
    Window window = 0;
    Atom clipboard = 0, targets = 0, utf8 = 0, mimeUtf8 = 0, mimePlain = 0, answer = 0, asked = 0;
    std::string held;          // what was last copied here
    Callback pending;          // the paste being waited for
    bool waiting = false;
    juce::uint32 deadline = 0;

    std::mutex lock;
    std::deque<Job> jobs;
    bool quit = false;
    int wake;
    std::thread thread;        // last: it uses everything above
};

Clipboard::Clipboard() = default;
Clipboard::~Clipboard() = default;

void Clipboard::copy(const juce::String& text)
{
    if (worker == nullptr)
        worker = std::make_unique<Worker>();
    worker->copy(text);
}

void Clipboard::paste(std::function<void(const juce::String&)> done)
{
    if (worker == nullptr)
        worker = std::make_unique<Worker>();
    worker->paste(std::move(done));
}

} // namespace plugsalot
