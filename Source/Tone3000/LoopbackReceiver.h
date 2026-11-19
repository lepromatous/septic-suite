#pragma once

#include <juce_core/juce_core.h>

#include <functional>

namespace septic::t3k
{
/// Receives the browser's OAuth redirect on 127.0.0.1, so signing in (and
/// picking a tone in TONE3000's own browser) lands straight back in the
/// plugin. Listens for one request, answers with a "you can close this
/// tab" page, then stops.
class LoopbackReceiver : private juce::Thread
{
public:
    using Callback = std::function<void (const juce::StringPairArray& parameters)>;

    LoopbackReceiver();
    ~LoopbackReceiver() override;

    /// Starts listening. Returns false if the port is taken. The callback
    /// runs on the message thread.
    bool start (int port, Callback onRedirect, int timeoutSeconds = 600);
    void stop();
    bool isListening() const { return isThreadRunning(); }

    /// "GET /callback?code=abc&state=xyz HTTP/1.1" -> {code: abc, state: xyz}
    static juce::StringPairArray parseRequestLine (const juce::String& requestLine);
    static juce::String responsePage (bool succeeded);

private:
    void run() override;

    juce::StreamingSocket socket;
    Callback callback;
    juce::int64 deadline = 0;
};
} // namespace septic::t3k
