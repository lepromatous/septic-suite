#include "LoopbackReceiver.h"

#include <juce_events/juce_events.h>

namespace septic::t3k
{
LoopbackReceiver::LoopbackReceiver() : juce::Thread ("TONE3000 sign-in") {}

LoopbackReceiver::~LoopbackReceiver()
{
    stop();
}

bool LoopbackReceiver::start (int port, Callback onRedirect, int timeoutSeconds)
{
    stop();
    if (! socket.createListener (port, "127.0.0.1"))
        return false;
    callback = std::move (onRedirect);
    deadline = juce::Time::currentTimeMillis() + timeoutSeconds * 1000LL;
    startThread();
    return true;
}

void LoopbackReceiver::stop()
{
    signalThreadShouldExit();
    socket.close();
    stopThread (2000);
}

juce::StringPairArray LoopbackReceiver::parseRequestLine (const juce::String& requestLine)
{
    juce::StringPairArray parameters;
    const auto target = requestLine.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
    const auto query = target.fromFirstOccurrenceOf ("?", false, false);
    for (const auto& pair : juce::StringArray::fromTokens (query, "&", {}))
    {
        if (pair.isEmpty())
            continue;
        const auto key = juce::URL::removeEscapeChars (pair.upToFirstOccurrenceOf ("=", false, false).replaceCharacter ('+', ' '));
        const auto value = juce::URL::removeEscapeChars (pair.fromFirstOccurrenceOf ("=", false, false).replaceCharacter ('+', ' '));
        parameters.set (key, value);
    }
    return parameters;
}

juce::String LoopbackReceiver::responsePage (bool succeeded)
{
    const juce::String message = succeeded ? "You're connected. Go back to <b>Septic Rig</b>; you can close this tab."
                                           : "Nothing was selected. Go back to <b>Septic Rig</b>; you can close this tab.";
    return "<!doctype html><html><head><meta charset=\"utf-8\"><title>Septic Rig</title><style>"
           "body{margin:0;height:100vh;display:flex;align-items:center;justify-content:center;background:#0a0b08;"
           "font-family:-apple-system,Helvetica,sans-serif;color:#ddd3b6}"
           ".card{padding:40px 48px;border:1px solid #3b2a18;border-radius:10px;background:#15160f;text-align:center}"
           "h1{margin:0 0 12px;font-size:40px;letter-spacing:2px;color:#cde64e}p{font-size:17px;margin:0}"
           "small{display:block;margin-top:18px;color:#8a8470}"
           "</style></head><body><div class=\"card\"><h1>SEPTIC RIG</h1><p>" + message +
           "</p><small>Powered by TONE3000</small></div></body></html>";
}

void LoopbackReceiver::run()
{
    while (! threadShouldExit() && juce::Time::currentTimeMillis() < deadline)
    {
        if (socket.waitUntilReady (true, 250) != 1)
            continue;
        std::unique_ptr<juce::StreamingSocket> connection (socket.waitForNextConnection());
        if (connection == nullptr)
            continue;

        // Read up to the end of the request headers.
        juce::MemoryBlock request;
        char buffer[2048];
        for (int i = 0; i < 20 && request.getSize() < 16384; ++i)
        {
            if (connection->waitUntilReady (true, 1000) != 1)
                break;
            const int n = connection->read (buffer, sizeof (buffer), false);
            if (n <= 0)
                break;
            request.append (buffer, static_cast<size_t> (n));
            if (request.toString().contains ("\r\n\r\n"))
                break;
        }
        const auto firstLine = request.toString().upToFirstOccurrenceOf ("\r\n", false, false);
        if (! firstLine.startsWith ("GET /callback"))
        {
            const juce::String notFound = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            connection->write (notFound.toRawUTF8(), static_cast<int> (notFound.getNumBytesAsUTF8()));
            continue;
        }

        const auto parameters = parseRequestLine (firstLine);
        const bool succeeded = parameters.containsKey ("code") && parameters["canceled"] != "true";
        const auto body = responsePage (succeeded);
        const juce::String reply = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: "
                                   + juce::String (static_cast<int> (body.getNumBytesAsUTF8()))
                                   + "\r\nConnection: close\r\n\r\n" + body;
        connection->write (reply.toRawUTF8(), static_cast<int> (reply.getNumBytesAsUTF8()));
        connection->close();

        auto handler = callback;
        juce::MessageManager::callAsync ([handler, parameters] {
            if (handler)
                handler (parameters);
        });
        break;
    }
    socket.close();
}
} // namespace septic::t3k
