#include "Tone3000Api.h"

#include <juce_cryptography/juce_cryptography.h>

#include <random>

#if JUCE_MAC || JUCE_LINUX
 #include <sys/stat.h>
#endif

namespace septic::t3k
{
namespace
{
const juce::String apiBase = "https://www.tone3000.com/api/v1";

juce::String str (const juce::var& v)
{
    return v.isVoid() || v.isUndefined() ? juce::String() : v.toString();
}

int integer (const juce::var& v)
{
    return v.isVoid() ? 0 : static_cast<int> (v);
}

juce::StringArray names (const juce::var& list)
{
    juce::StringArray out;
    if (auto* array = list.getArray())
        for (const auto& item : *array)
            out.add (item.isObject() ? str (item["name"]) : str (item));
    return out;
}

juce::String form (std::initializer_list<std::pair<const char*, juce::String>> fields)
{
    juce::StringArray parts;
    for (const auto& [key, value] : fields)
        parts.add (juce::String (key) + "=" + juce::URL::addEscapeChars (value, true));
    return parts.joinIntoString ("&");
}

juce::String base64Url (const void* data, size_t size)
{
    return juce::Base64::toBase64 (data, size).replaceCharacter ('+', '-').replaceCharacter ('/', '_').removeCharacters ("=");
}
} // namespace

// ------------------------------------------------------------ parsing

User parseUser (const juce::var& json)
{
    User user;
    user.id = integer (json["id"]);
    user.username = str (json["username"]);
    user.displayName = str (json["display_name"]);
    user.avatarUrl = str (json["avatar_url"]);
    user.url = str (json["url"]);
    user.verified = static_cast<bool> (json["is_verified"]);
    return user;
}

Tone parseTone (const juce::var& json)
{
    Tone tone;
    tone.id = integer (json["id"]);
    tone.title = str (json["title"]).trim();
    tone.description = str (json["description"]).trim();
    tone.gear = str (json["gear"]);
    tone.format = str (json["format"]);
    if (tone.format.isEmpty())
        tone.format = str (json["platform"]);
    tone.license = str (json["license"]);
    tone.url = str (json["url"]);
    tone.creator = parseUser (json["user"]);
    tone.images = names (json["images"]);
    tone.makes = names (json["makes"]);
    tone.tags = names (json["tags"]);
    tone.sizes = names (json["sizes"]);
    tone.downloads = integer (json["downloads_count"]);
    tone.favorites = integer (json["favorites_count"]);
    // models_count counts every architecture; the browser lists one.
    const int a1 = integer (json["a1_models_count"]), a2 = integer (json["a2_models_count"]);
    tone.models = a1 > 0 || a2 > 0 ? std::max (a1, a2) + integer (json["custom_models_count"]) + integer (json["irs_count"])
                                   : integer (json["models_count"]);
    tone.isFavorite = static_cast<bool> (json["is_favorite"]);
    return tone;
}

Model parseModel (const juce::var& json)
{
    Model model;
    model.id = integer (json["id"]);
    model.toneId = integer (json["tone_id"]);
    model.name = str (json["name"]).trim();
    model.size = str (json["size"]);
    model.url = str (json["model_url"]);
    model.architecture = str (json["architecture_version"]);
    return model;
}

TonePage parseTonePage (const juce::var& json)
{
    TonePage page;
    if (auto* data = json["data"].getArray())
        for (const auto& item : *data)
            page.tones.add (parseTone (item));
    page.page = json.hasProperty ("page") ? integer (json["page"]) : 1;
    page.totalPages = json.hasProperty ("total_pages") ? integer (json["total_pages"]) : 1;
    page.total = json.hasProperty ("total") ? integer (json["total"]) : page.tones.size();
    return page;
}

juce::Array<Model> parseModels (const juce::var& json)
{
    juce::Array<Model> models;
    if (auto* data = json["data"].getArray())
        for (const auto& item : *data)
            models.add (parseModel (item));
    return models;
}

Tokens parseTokens (const juce::var& json, juce::int64 nowMs)
{
    Tokens t;
    t.access = str (json["access_token"]);
    t.refresh = str (json["refresh_token"]);
    t.expiresAtMs = nowMs + static_cast<juce::int64> (integer (json["expires_in"])) * 1000;
    return t;
}

juce::String gearLabel (const juce::String& gear)
{
    if (gear == "amp") return "Amp";
    if (gear == "amp-cab" || gear == "full-rig") return "Amp + Cab";
    if (gear == "pedal") return "Pedal";
    if (gear == "cab" || gear == "ir") return "Cabinet";
    if (gear == "outboard") return "Outboard";
    if (gear == "space") return "Space";
    if (gear == "experimental") return "Experimental";
    return gear.isEmpty() ? juce::String ("Gear") : gear.substring (0, 1).toUpperCase() + gear.substring (1);
}

juce::String formatLabel (const juce::String& format)
{
    if (format == "nam") return "NAM";
    if (format == "ir") return "IR";
    return format.toUpperCase();
}

juce::String licenseLabel (const juce::String& license)
{
    if (license == "t3k") return "TONE3000 licence";
    if (license == "cco" || license == "cc0") return "CC0 (public domain)";
    if (license.startsWith ("cc-")) return license.toUpperCase().replace ("CC-", "CC ");
    return license;
}

Destination destinationFor (const Tone& tone)
{
    if (tone.format == "ir")
        return Destination::cabinetIR;
    if (tone.format != "nam" && tone.format.isNotEmpty())
        return Destination::unsupported;
    if (tone.gear == "pedal" || tone.gear == "outboard")
        return Destination::pedalCapture;
    if (tone.gear == "cab")
        return Destination::cabinetIR;
    return Destination::ampCapture;
}

// ------------------------------------------------------------ sign-in

juce::String randomToken (int bytes)
{
    std::random_device device;
    std::vector<unsigned char> data (static_cast<size_t> (bytes));
    for (auto& b : data)
        b = static_cast<unsigned char> (device() & 0xff);
    return base64Url (data.data(), data.size());
}

juce::String Pkce::challengeFor (const juce::String& verifier)
{
    const auto utf8 = verifier.toStdString();
    const juce::SHA256 hash (utf8.data(), utf8.size());
    const auto digest = hash.getRawData();
    return base64Url (digest.getData(), digest.getSize());
}

Pkce Pkce::generate()
{
    Pkce pkce;
    pkce.verifier = randomToken (48);
    pkce.challenge = challengeFor (pkce.verifier);
    return pkce;
}

juce::URL authorizeUrl (const juce::String& clientId, const Pkce& pkce, const juce::String& state,
                        const juce::String& prompt, const juce::String& gears)
{
    auto url = juce::URL (apiBase + "/oauth/authorize")
                   .withParameter ("client_id", clientId)
                   .withParameter ("redirect_uri", redirectUri())
                   .withParameter ("response_type", "code")
                   .withParameter ("code_challenge", pkce.challenge)
                   .withParameter ("code_challenge_method", "S256")
                   .withParameter ("state", state)
                   .withParameter ("menubar", "true");
    if (prompt.isNotEmpty())
        url = url.withParameter ("prompt", prompt);
    if (prompt == "select_tone")
        url = url.withParameter ("preview", "true");
    if (gears.isNotEmpty())
        url = url.withParameter ("gears", gears);
    return url;
}

// ------------------------------------------------------------ search

juce::String SearchQuery::toQueryString() const
{
    juce::StringArray parts;
    auto add = [&parts] (const char* key, const juce::String& value) {
        if (value.isNotEmpty())
            parts.add (juce::String (key) + "=" + juce::URL::addEscapeChars (value, true));
    };
    add ("query", text.trim());
    add ("page", juce::String (std::max (1, page)));
    add ("page_size", juce::String (juce::jlimit (1, 25, pageSize)));
    add ("sort", sort.isNotEmpty() ? sort : (text.trim().isNotEmpty() ? juce::String ("best-match") : juce::String ("trending")));
    add ("gears", gears);
    add ("tags", tags.joinIntoString ("_"));
    add ("makes", makes.joinIntoString ("_"));
    add ("format", format);
    return parts.joinIntoString ("&");
}

const juce::Array<StyleShortcut>& styleShortcuts()
{
    // Chosen against the live catalog: where TONE3000's own tags find the
    // style better than words do (words find "Orange Crush" for crust and
    // "Fortin Grind" for grind), search the tags and put the most
    // downloaded first.
    auto words = [] (const char* label, const char* text) {
        StyleShortcut s;
        s.label = label;
        s.query.text = text;
        s.query.sort = "best-match";
        return s;
    };
    auto tags = [] (const char* label, const char* tagList) {
        StyleShortcut s;
        s.label = label;
        s.query.tags = juce::StringArray::fromTokens (tagList, "|", {});
        s.query.sort = "downloads-all-time";
        return s;
    };
    static const juce::Array<StyleShortcut> shortcuts {
        words ("Death Metal", "death metal"),
        tags ("HM-2 / Swedish", "swedish death metal|hm2|boss hm-2|chainsaw"),
        tags ("Sludge", "sludge|sludge metal|sludge tones"),
        tags ("Doom & Stoner", "doom|doom metal|stoner doom|stoner|drone metal"),
        tags ("Hardcore & Crust", "hardcore|crust punk guitar|d-beat"),
        tags ("Black Metal", "black metal|blackened doom"),
        tags ("Fuzz", "fuzz|stoner fuzz|saturated fuzz|gated fuzz"),
        words ("5150 / 6505", "5150"),
        words ("Rectifier", "rectifier"),
        words ("Orange", "orange"),
        words ("Marshall", "jcm800"),
        tags ("Metal Bass", "bass metal|bass distortion|bass fuzz"),
    };
    return shortcuts;
}

// ------------------------------------------------------------ session store

SessionStore::SessionStore (juce::File f) : file (std::move (f)) {}

juce::File SessionStore::defaultFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Septic Suite").getChildFile ("TONE3000").getChildFile ("session.json");
}

Tokens SessionStore::load() const
{
    const auto json = juce::JSON::parse (file);
    Tokens t;
    t.access = str (json["access_token"]);
    t.refresh = str (json["refresh_token"]);
    t.expiresAtMs = json.hasProperty ("expires_at_ms") ? static_cast<juce::int64> (json["expires_at_ms"]) : 0;
    return t;
}

void SessionStore::save (const Tokens& t) const
{
    file.getParentDirectory().createDirectory();
    auto* object = new juce::DynamicObject();
    object->setProperty ("access_token", t.access);
    object->setProperty ("refresh_token", t.refresh);
    object->setProperty ("expires_at_ms", t.expiresAtMs);
    file.replaceWithText (juce::JSON::toString (juce::var (object)));
   #if JUCE_MAC || JUCE_LINUX
    ::chmod (file.getFullPathName().toRawUTF8(), 0600);
   #endif
}

void SessionStore::clear() const
{
    file.deleteFile();
}

// ------------------------------------------------------------ the client

Client::Client (juce::String id, SessionStore s) : clientId (std::move (id)), store (std::move (s))
{
    tokens = store.load();
}

bool Client::isSignedIn() const
{
    const juce::ScopedLock scoped (lock);
    return tokens.valid();
}

void Client::signOut()
{
    const juce::ScopedLock scoped (lock);
    tokens = {};
    store.clear();
}

Response Client::request (const juce::String& method, const juce::String& path, const juce::String& query,
                          const juce::String& formBody, bool authorised)
{
    Response response;
    juce::String headers = "Accept: application/json\r\n";
    if (authorised)
    {
        if (! refreshIfNeeded())
        {
            response.status = 401;
            response.error = "Not signed in to TONE3000.";
            return response;
        }
        const juce::ScopedLock scoped (lock);
        headers << "Authorization: Bearer " << tokens.access << "\r\n";
    }

    auto url = juce::URL (apiBase + path + (query.isNotEmpty() ? "?" + query : juce::String()));
    auto handling = juce::URL::ParameterHandling::inAddress;
    if (formBody.isNotEmpty())
    {
        url = url.withPOSTData (formBody);
        headers << "Content-Type: application/x-www-form-urlencoded\r\n";
        handling = juce::URL::ParameterHandling::inPostData;
    }

    auto options = juce::URL::InputStreamOptions (handling)
                       .withExtraHeaders (headers)
                       .withConnectionTimeoutMs (20000)
                       .withStatusCode (&response.status)
                       .withResponseHeaders (&response.headers)
                       .withHttpRequestCmd (method);
    auto stream = url.createInputStream (options);
    if (stream == nullptr)
    {
        response.error = "Couldn't reach TONE3000. Check the internet connection.";
        return response;
    }
    const auto body = stream->readEntireStreamAsString();
    response.json = juce::JSON::parse (body);
    if (! response.ok())
    {
        const auto message = str (response.json["error_description"]).isNotEmpty() ? str (response.json["error_description"])
                                                                                     : str (response.json["error"]);
        if (response.rateLimited())
            response.error = "TONE3000 is limiting how often the plugin can search. Try again in a minute, or use Browse TONE3000.";
        else if (response.status == 401)
            response.error = "Your TONE3000 sign-in has expired. Sign in again.";
        else
            response.error = message.isNotEmpty() ? message : "TONE3000 answered with error " + juce::String (response.status) + ".";
    }
    return response;
}

Response Client::tokenRequest (const juce::String& formBody)
{
    return request ("POST", "/oauth/token", {}, formBody, false);
}

bool Client::refreshIfNeeded()
{
    juce::String refresh;
    {
        const juce::ScopedLock scoped (lock);
        if (! tokens.valid())
            return false;
        if (! tokens.expiringSoon())
            return true;
        refresh = tokens.refresh;
    }
    const auto response = tokenRequest (form ({ { "grant_type", "refresh_token" }, { "refresh_token", refresh }, { "client_id", clientId } }));
    const juce::ScopedLock scoped (lock);
    if (! response.ok())
    {
        if (str (response.json["error"]) == "invalid_grant")
        {
            tokens = {};
            store.clear();
        }
        return false;
    }
    tokens = parseTokens (response.json, juce::Time::currentTimeMillis());
    store.save (tokens);
    return true;
}

Response Client::exchangeCode (const juce::String& code, const juce::String& verifier)
{
    auto response = tokenRequest (form ({ { "grant_type", "authorization_code" }, { "code", code }, { "code_verifier", verifier },
                                          { "redirect_uri", redirectUri() }, { "client_id", clientId } }));
    if (response.ok())
    {
        const juce::ScopedLock scoped (lock);
        tokens = parseTokens (response.json, juce::Time::currentTimeMillis());
        store.save (tokens);
    }
    return response;
}

Response Client::startDeviceSignIn (DeviceCode& out)
{
    auto response = request ("POST", "/oauth/device_authorization", {}, form ({ { "client_id", clientId } }), false);
    if (response.ok())
    {
        out.deviceCode = str (response.json["device_code"]);
        out.userCode = str (response.json["user_code"]);
        out.verificationUri = str (response.json["verification_uri"]);
        out.verificationUriComplete = str (response.json["verification_uri_complete"]);
        out.interval = std::max (1, integer (response.json["interval"]));
        out.expiresIn = integer (response.json["expires_in"]);
    }
    return response;
}

juce::String Client::pollDeviceSignIn (const DeviceCode& code)
{
    const auto response = tokenRequest (form ({ { "grant_type", "urn:ietf:params:oauth:grant-type:device_code" },
                                                { "device_code", code.deviceCode }, { "client_id", clientId } }));
    if (response.ok())
    {
        const juce::ScopedLock scoped (lock);
        tokens = parseTokens (response.json, juce::Time::currentTimeMillis());
        store.save (tokens);
        return "approved";
    }
    const auto error = str (response.json["error"]);
    if (error == "authorization_pending")
        return "pending";
    return error.isNotEmpty() ? error : juce::String ("network");
}

Response Client::user() { return request ("GET", "/user", {}, {}, true); }

Response Client::search (const SearchQuery& query) { return request ("GET", "/tones/search", query.toQueryString(), {}, true); }

Response Client::list (const juce::String& which, int page, const juce::String& query, const juce::String& gear)
{
    juce::String q = "page=" + juce::String (page) + "&page_size=24";
    if (query.trim().isNotEmpty())
        q << "&query=" << juce::URL::addEscapeChars (query.trim(), true);
    if (gear.isNotEmpty() && ! gear.containsChar ('_'))
        q << "&gear=" << gear;
    return request ("GET", "/tones/" + which, q, {}, true);
}

Response Client::trending (const juce::String& gear)
{
    return request ("GET", "/tones/trending", gear.isNotEmpty() && ! gear.containsChar ('_') ? "gear=" + gear : juce::String(), {}, true);
}

Response Client::latest() { return request ("GET", "/tones/latest", {}, {}, true); }

Response Client::tone (int toneId) { return request ("GET", "/tones/" + juce::String (toneId), {}, {}, true); }

Response Client::models (int toneId, const juce::String& architecture)
{
    juce::String q = "tone_id=" + juce::String (toneId) + "&page_size=100";
    if (architecture.isNotEmpty())
        q << "&architecture=" << architecture;
    return request ("GET", "/models", q, {}, true);
}

Response Client::setFavorite (int toneId, bool favorite)
{
    return request (favorite ? "PUT" : "DELETE", "/tones/" + juce::String (toneId) + "/favorite", {}, {}, true);
}

bool Client::download (const Model& model, const juce::File& destination, juce::String& error)
{
    if (! refreshIfNeeded())
    {
        error = "Sign in to TONE3000 to download.";
        return false;
    }
    juce::String access;
    {
        const juce::ScopedLock scoped (lock);
        access = tokens.access;
    }

    // The model URL is on TONE3000 and wants the token. It may redirect to
    // storage elsewhere; follow that by hand so the token never leaves
    // TONE3000.
    juce::URL url (model.url);
    juce::String headers = "Authorization: Bearer " + access + "\r\n";
    for (int hop = 0; hop < 5; ++hop)
    {
        int status = 0;
        juce::StringPairArray responseHeaders;
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                           .withExtraHeaders (headers)
                           .withConnectionTimeoutMs (30000)
                           .withStatusCode (&status)
                           .withResponseHeaders (&responseHeaders)
                           .withNumRedirectsToFollow (0);
        auto stream = url.createInputStream (options);
        if (stream == nullptr)
        {
            error = "Couldn't reach TONE3000 to download the model.";
            return false;
        }
        if (status >= 300 && status < 400)
        {
            auto location = responseHeaders.getValue ("Location", responseHeaders.getValue ("location", {}));
            if (location.isEmpty())
                break;
            const auto next = location.startsWith ("http") ? juce::URL (location) : juce::URL (siteUrl() + location);
            if (next.getDomain() != juce::URL (siteUrl()).getDomain())
                headers = {};
            url = next;
            continue;
        }
        if (status < 200 || status >= 300)
        {
            error = "TONE3000 refused the download (error " + juce::String (status) + ").";
            return false;
        }
        destination.getParentDirectory().createDirectory();
        const auto temporary = destination.getSiblingFile (destination.getFileName() + ".part");
        {
            juce::FileOutputStream out (temporary);
            if (! out.openedOk())
            {
                error = "Couldn't save the model to " + destination.getParentDirectory().getFullPathName();
                return false;
            }
            out.setPosition (0);
            out.truncate();
            out.writeFromInputStream (*stream, -1);
        }
        if (temporary.getSize() == 0 || ! temporary.moveFileTo (destination))
        {
            temporary.deleteFile();
            error = "The download was empty.";
            return false;
        }
        return true;
    }
    error = "The download kept redirecting.";
    return false;
}

juce::MemoryBlock Client::fetchImage (const juce::String& address)
{
    juce::MemoryBlock data;
    if (address.isEmpty())
        return data;
    auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                       .withExtraHeaders ("Accept: image/png,image/jpeg,image/gif;q=0.9,*/*;q=0.1\r\n")
                       .withConnectionTimeoutMs (15000);
    if (auto stream = juce::URL (address).createInputStream (options))
        stream->readIntoMemoryBlock (data, 4 * 1024 * 1024);
    return data;
}
} // namespace septic::t3k
