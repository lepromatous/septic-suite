#pragma once

#include <juce_core/juce_core.h>

#include <functional>

/// The TONE3000 API (https://www.tone3000.com/api): sign-in, browsing,
/// search and model downloads. Everything here blocks; call it from a
/// background thread.
namespace septic::t3k
{
/// The redirect the plugin listens on after a browser sign-in.
constexpr int loopbackPort = 47823;
inline juce::String redirectUri() { return "http://127.0.0.1:" + juce::String (loopbackPort) + "/callback"; }
inline juce::String siteUrl() { return "https://www.tone3000.com"; }

struct User
{
    int id = 0;
    juce::String username, displayName, avatarUrl, url;
    bool verified = false;

    /// display_name is only set for verified creators.
    juce::String shownName() const { return displayName.isNotEmpty() ? displayName : username; }
};

struct Tone
{
    int id = 0;
    juce::String title, description, gear, format, license, url;
    User creator;
    juce::StringArray images, makes, tags, sizes;
    int downloads = 0, favorites = 0, models = 0;
    bool isFavorite = false;

    juce::String imageUrl() const { return images.isEmpty() ? juce::String() : images[0]; }
};

struct Model
{
    int id = 0, toneId = 0;
    juce::String name, size, url, architecture;
};

struct TonePage
{
    juce::Array<Tone> tones;
    int page = 1, totalPages = 1, total = 0;
    bool hasMore() const { return page < totalPages; }
};

struct Tokens
{
    juce::String access, refresh;
    juce::int64 expiresAtMs = 0;

    bool valid() const { return access.isNotEmpty(); }
    bool expiringSoon() const { return juce::Time::currentTimeMillis() > expiresAtMs - 60'000; }
};

// ------------------------------------------------------------ parsing

User parseUser (const juce::var& json);
Tone parseTone (const juce::var& json);
Model parseModel (const juce::var& json);
TonePage parseTonePage (const juce::var& json);
juce::Array<Model> parseModels (const juce::var& json);
Tokens parseTokens (const juce::var& json, juce::int64 nowMs);

/// "amp-cab" -> "Amp + Cab", and so on, as TONE3000 shows them.
juce::String gearLabel (const juce::String& gear);
juce::String formatLabel (const juce::String& format);
juce::String licenseLabel (const juce::String& license);

/// Where a tone of this gear type belongs in Septic Rig.
enum class Destination { ampCapture, pedalCapture, cabinetIR, unsupported };
Destination destinationFor (const Tone& tone);

// ------------------------------------------------------------ sign-in

/// OAuth PKCE pair (RFC 7636): a random verifier and its S256 challenge.
struct Pkce
{
    juce::String verifier, challenge;
    static Pkce generate();
    static juce::String challengeFor (const juce::String& verifier);
};

juce::String randomToken (int bytes);

/// The browser URL that signs the user in and, with prompt "select_tone",
/// lets them pick a tone in TONE3000's own catalog (with audio previews).
juce::URL authorizeUrl (const juce::String& clientId, const Pkce& pkce, const juce::String& state,
                        const juce::String& prompt, const juce::String& gears);

// ------------------------------------------------------------ search

/// What the search box, style shortcuts and gear filter ask for.
struct SearchQuery
{
    juce::String text;
    juce::StringArray tags, makes;
    juce::String gears;  ///< "amp_amp-cab", "pedal", ... or empty for all
    juce::String format; ///< "nam", "ir" or empty
    juce::String sort;   ///< "best-match", "trending", "downloads-all-time"
    int page = 1;
    int pageSize = 24;

    juce::String toQueryString() const;
};

/// A one-tap shortcut on the browser's style row.
struct StyleShortcut
{
    juce::String label;
    SearchQuery query;
};

const juce::Array<StyleShortcut>& styleShortcuts();

// ------------------------------------------------------------ the client

/// Keeps the user's tokens on disk (readable only by them) between runs.
class SessionStore
{
public:
    explicit SessionStore (juce::File file);
    static juce::File defaultFile();

    Tokens load() const;
    void save (const Tokens&) const;
    void clear() const;

private:
    juce::File file;
};

struct Response
{
    int status = 0;
    juce::var json;
    juce::String error;
    juce::StringPairArray headers;

    bool ok() const { return status >= 200 && status < 300; }
    bool rateLimited() const { return status == 429; }
};

class Client
{
public:
    Client (juce::String clientId, SessionStore store);

    bool hasClientId() const { return clientId.isNotEmpty(); }
    bool isSignedIn() const;
    void signOut();

    // Browser sign-in: exchange the code the redirect delivered.
    Response exchangeCode (const juce::String& code, const juce::String& verifier);

    // Device sign-in, for when the browser redirect can't reach the plugin.
    struct DeviceCode
    {
        juce::String deviceCode, userCode, verificationUri, verificationUriComplete;
        int interval = 5, expiresIn = 600;
    };
    Response startDeviceSignIn (DeviceCode& out);
    /// "approved", "pending", "slow_down", or an error code.
    juce::String pollDeviceSignIn (const DeviceCode& code);

    Response user();
    Response search (const SearchQuery& query);
    Response list (const juce::String& which, int page, const juce::String& query, const juce::String& gear);
    Response trending (const juce::String& gear);
    Response latest();
    Response tone (int toneId);
    Response models (int toneId, const juce::String& architecture = {});
    Response setFavorite (int toneId, bool favorite);

    /// Downloads a model file the user asked for.
    bool download (const Model& model, const juce::File& destination, juce::String& error);
    /// Public images (tone pictures, avatars). No auth.
    juce::MemoryBlock fetchImage (const juce::String& url);

private:
    Response request (const juce::String& method, const juce::String& path, const juce::String& query,
                      const juce::String& formBody, bool authorised);
    bool refreshIfNeeded();
    Response tokenRequest (const juce::String& formBody);

    juce::String clientId;
    SessionStore store;
    juce::CriticalSection lock;
    Tokens tokens;
};
} // namespace septic::t3k
