#include "ToneBrowser.h"

#include "BinaryData.h"

namespace
{
using septic::colours::bile;
using septic::colours::bone;
using septic::colours::dim;
using septic::colours::edge;
using Slot = RigProcessor::Slot;
namespace t3k = septic::t3k;

juce::Font font (float size, bool bold = false)
{
    return bold ? septic::SepticLookAndFeel::labelFont (size) : juce::Font (juce::FontOptions (size));
}

void styleLabel (juce::Label& label, float size, juce::Colour colour, bool bold = false,
                 juce::Justification justification = juce::Justification::centredLeft)
{
    label.setFont (font (size, bold));
    label.setColour (juce::Label::textColourId, colour);
    label.setJustificationType (justification);
    label.setInterceptsMouseClicks (false, false);
}

/// The gear filter buttons: what each searches for.
struct GearChoice
{
    const char* label;
    const char* gears;  ///< for search (underscore-separated)
    const char* format; ///< for search
};

const GearChoice gearChoices[] = {
    { "ALL", "", "" },
    { "AMPS & RIGS", "amp_amp-cab", "nam" },
    { "PEDALS", "pedal", "nam" },
    { "CAB IRs", "", "ir" },
};

const char* tabNames[] = { "SEARCH", "FAVORITES", "DOWNLOADED", "CREATED", "TRENDING", "LATEST" };

juce::String slotName (Slot slot)
{
    switch (slot)
    {
        case Slot::amp: return "the amp";
        case Slot::pedal: return "the Rot pedal";
        case Slot::cab: return "the cab";
    }
    return {};
}

bool matchesGear (const t3k::Tone& tone, int choice)
{
    switch (choice)
    {
        case 1: return tone.format == "nam" && (tone.gear == "amp" || tone.gear == "amp-cab" || tone.gear == "full-rig");
        case 2: return tone.format == "nam" && (tone.gear == "pedal" || tone.gear == "outboard");
        case 3: return tone.format == "ir";
        default: return true;
    }
}

juce::String shortCount (int n)
{
    if (n >= 1000000) return juce::String (n / 1000000.0, 1) + "M";
    if (n >= 1000) return juce::String (n / 1000.0, 1) + "k";
    return juce::String (n);
}
} // namespace

// ---------------------------------------------------------------- RemoteImage

RemoteImage::RemoteImage (Tone3000Service& s, bool isRound) : service (s), round (isRound) {}

void RemoteImage::setUrl (const juce::String& newUrl)
{
    if (newUrl == url)
        return;
    url = newUrl;
    image = service.cachedImage (url);
    repaint();
    if (url.isEmpty() || image.isValid())
        return;

    auto* svc = &service;
    service.pool.addJob ([svc, address = url, safe = juce::Component::SafePointer<RemoteImage> (this)] {
        const auto data = svc->client.fetchImage (address);
        auto decoded = data.isEmpty() ? juce::Image() : juce::ImageFileFormat::loadFrom (data.getData(), data.getSize());
        if (decoded.isValid())
        {
            // Keep thumbnails small: they are drawn at a few hundred pixels.
            const int longest = std::max (decoded.getWidth(), decoded.getHeight());
            if (longest > 600)
                decoded = decoded.rescaled (decoded.getWidth() * 600 / longest, decoded.getHeight() * 600 / longest);
            svc->storeImage (address, decoded);
        }
        juce::MessageManager::callAsync ([safe, address, decoded] {
            if (safe != nullptr && safe->url == address)
            {
                safe->image = decoded;
                safe->repaint();
            }
        });
    });
}

void RemoteImage::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    juce::Path shape;
    if (round)
        shape.addEllipse (area);
    else
        shape.addRoundedRectangle (area, 4.0f);
    g.saveState();
    g.reduceClipRegion (shape);
    if (image.isValid())
    {
        g.drawImage (image, area, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
    }
    else
    {
        g.setColour (septic::colours::panel);
        g.fillPath (shape);
        g.drawImageAt (septic::SepticLookAndFeel::grime (getWidth(), getHeight(), 5), 0, 0);
        if (! round && getWidth() > 40)
        {
            g.setColour (dim.withAlpha (0.6f));
            g.setFont (font (std::min (14.0f, area.getHeight() * 0.18f), true));
            g.drawText (url.isEmpty() ? "NO IMAGE" : "...", area, juce::Justification::centred);
        }
    }
    g.restoreState();
    g.setColour (edge);
    if (round)
        g.drawEllipse (area.reduced (0.5f), 1.0f);
    else
        g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);
}

// ---------------------------------------------------------------- cards

class ToneBrowser::StyleChip : public juce::TextButton
{
public:
    explicit StyleChip (const t3k::StyleShortcut& s) : juce::TextButton (s.label.toUpperCase()), shortcut (s) {}
    t3k::StyleShortcut shortcut;
};

/// One tone in a list: picture, title, gear, format and creator.
class ToneBrowser::Card : public juce::Component
{
public:
    Card (ToneBrowser& owner, const t3k::Tone& t, bool discover)
        : browser (owner), tone (t), discoverMore (discover), picture (owner.service), avatar (owner.service, true)
    {
        if (! discoverMore)
        {
            addAndMakeVisible (picture);
            addAndMakeVisible (avatar);
            picture.setUrl (tone.imageUrl());
            avatar.setUrl (tone.creator.avatarUrl);
            picture.setInterceptsMouseClicks (false, false);
            avatar.setInterceptsMouseClicks (false, false);
        }
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (discoverMore ? juce::String ("Discover more on TONE3000") : tone.title);
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (isMouseOver() ? septic::colours::panelLight.brighter (0.06f) : septic::colours::panelLight);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (isMouseOver() ? bile : edge);
        g.drawRoundedRectangle (area, 6.0f, 1.2f);

        if (discoverMore)
        {
            g.drawImage (browser.logo, area.withSizeKeepingCentre (std::min (200.0f, area.getWidth() - 30.0f), 30.0f),
                         juce::RectanglePlacement::centred);
            g.setColour (bile);
            g.setFont (font (14.0f, true));
            g.drawText ("Discover more on TONE3000  >", area.withTrimmedTop (area.getHeight() * 0.6f), juce::Justification::centred);
            return;
        }

        auto text = getLocalBounds().reduced (10, 8);
        text.removeFromLeft (getHeight() - 16 + 10);
        g.setColour (bone);
        g.setFont (font (15.0f, true));
        g.drawFittedText (tone.title, text.removeFromTop (38), juce::Justification::topLeft, 2, 0.9f);
        g.setColour (dim);
        g.setFont (font (12.5f));
        g.drawText (t3k::gearLabel (tone.gear) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + t3k::formatLabel (tone.format)
                        + (tone.models > 1 ? juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + juce::String (tone.models) + " models" : juce::String()),
                    text.removeFromTop (18), juce::Justification::centredLeft);
        auto creatorRow = text.removeFromTop (20);
        creatorRow.removeFromLeft (22);
        g.setColour (bile);
        g.setFont (font (13.0f, true));
        g.drawText ("@" + tone.creator.username + (tone.creator.verified ? "  (verified)" : ""), creatorRow, juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (12.0f));
        g.drawText (shortCount (tone.downloads) + " downloads" + (tone.isFavorite ? juce::String (juce::CharPointer_UTF8 ("   \xc2\xb7   in your favorites")) : ""),
                    text.removeFromTop (18), juce::Justification::centredLeft);

        if (t3k::destinationFor (tone) == t3k::Destination::unsupported)
        {
            g.setColour (septic::colours::blood.withAlpha (0.9f));
            g.setFont (font (11.5f, true));
            g.drawText (t3k::formatLabel (tone.format) + ": not playable in Septic Rig", getLocalBounds().reduced (10, 6),
                        juce::Justification::bottomRight);
        }
    }

    void resized() override
    {
        const int side = getHeight() - 16;
        picture.setBounds (8, 8, side, side);
        avatar.setBounds (side + 18, 8 + 38 + 18 + 1, 18, 18);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked())
            return;
        if (discoverMore)
            browser.startBrowserSignIn (true);
        else
            browser.showTone (tone);
    }

private:
    ToneBrowser& browser;
    t3k::Tone tone;
    bool discoverMore;
    RemoteImage picture, avatar;
};

// ---------------------------------------------------------------- browser

ToneBrowser::ToneBrowser (RigProcessor& p)
    : processor (p), service (*p.tone3000), avatar (service, true), detailImage (service), creatorAvatar (service, true)
{
    logo = juce::ImageCache::getFromMemory (BinaryData::TONE3000logo_png, BinaryData::TONE3000logo_pngSize);
    mark = juce::ImageCache::getFromMemory (BinaryData::T3Klogo_png, BinaryData::T3Klogo_pngSize);
    setWantsKeyboardFocus (false);

    for (auto* b : { &closeButton, &signOutButton, &continueButton, &codeButton, &cancelButton, &openActivateButton,
                     &searchButton, &browseButton, &loadMoreButton, &backButton, &loadButton, &favoriteButton, &webButton })
        addChildComponent (b);
    for (auto* c : std::initializer_list<juce::Component*> { &avatar, &userName, &splashText, &signInText, &codeText, &searchBox,
                                                             &results, &emptyText, &detailImage, &creatorAvatar, &detailTitle,
                                                             &detailMeta, &detailCreator, &detailLicense, &modelLabel, &modelBox,
                                                             &description, &status })
        addChildComponent (c);
    closeButton.setVisible (true);
    status.setVisible (true);

    styleLabel (userName, 14.0f, bone, true, juce::Justification::centredRight);
    styleLabel (splashText, 19.0f, bone, false, juce::Justification::centred);
    splashText.setText ("Septic Rig has partnered with TONE3000 to give you access to a massive library of Neural Amp Modeler (NAM) "
                        "captures and IRs of real analog gear, created by a global community of musicians.",
                        juce::dontSendNotification);
    styleLabel (signInText, 18.0f, bone, false, juce::Justification::centred);
    styleLabel (codeText, 48.0f, septic::colours::toxic, true, juce::Justification::centred);
    styleLabel (emptyText, 16.0f, dim, false, juce::Justification::centred);
    styleLabel (detailTitle, 28.0f, bone, true, juce::Justification::topLeft);
    styleLabel (detailMeta, 15.0f, dim);
    styleLabel (detailCreator, 16.0f, bile, true);
    styleLabel (detailLicense, 13.0f, dim);
    styleLabel (modelLabel, 13.0f, dim, true);
    modelLabel.setText ("MODEL", juce::dontSendNotification);
    styleLabel (status, 14.0f, dim);

    description.setMultiLine (true, true);
    description.setReadOnly (true);
    description.setScrollbarsShown (true);
    description.setCaretVisible (false);
    description.setFont (font (14.5f));
    description.setColour (juce::TextEditor::backgroundColourId, septic::colours::panel);
    description.setColour (juce::TextEditor::outlineColourId, edge);

    searchBox.setTextToShowWhenEmpty ("Search amps, pedals, cabs, bands, players...", dim);
    searchBox.setFont (font (16.0f));
    searchBox.setIndents (10, 7);
    searchBox.onReturnKey = [this] {
        for (auto* chip : chips)
            chip->setToggleState (false, juce::dontSendNotification);
        selectTab (Tab::search);
    };
    searchButton.onClick = searchBox.onReturnKey;

    for (const auto& shortcut : t3k::styleShortcuts())
    {
        auto* chip = chips.add (new StyleChip (shortcut));
        chip->setClickingTogglesState (false);
        chip->onClick = [this, chip] {
            const bool on = ! chip->getToggleState();
            for (auto* other : chips)
                other->setToggleState (false, juce::dontSendNotification);
            chip->setToggleState (on, juce::dontSendNotification);
            searchBox.setText (on ? chip->shortcut.query.text : juce::String(), false);
            currentPage = 1;
            selectTab (Tab::search);
        };
        addChildComponent (chip);
    }
    for (int i = 0; i < static_cast<int> (std::size (gearChoices)); ++i)
    {
        auto* button = gearButtons.add (new juce::TextButton (gearChoices[i].label));
        button->onClick = [this, i] {
            gearChoice = i;
            for (int k = 0; k < gearButtons.size(); ++k)
                gearButtons[k]->setToggleState (k == gearChoice, juce::dontSendNotification);
            selectTab (tab);
        };
        addChildComponent (button);
    }
    for (int i = 0; i < static_cast<int> (std::size (tabNames)); ++i)
    {
        auto* button = tabButtons.add (new juce::TextButton (tabNames[i]));
        button->onClick = [this, i] { selectTab (static_cast<Tab> (i)); };
        addChildComponent (button);
    }

    results.setViewedComponent (&resultsContent, false);
    results.setScrollBarsShown (true, false);

    closeButton.onClick = [this] { close(); };
    signOutButton.onClick = [this] { signOut(); };
    continueButton.onClick = [this] { startBrowserSignIn (false); };
    codeButton.onClick = [this] { startDeviceSignIn(); };
    cancelButton.onClick = [this] {
        receiver.stop();
        stopTimer();
        show (View::splash);
    };
    openActivateButton.onClick = [this] { juce::URL (deviceCode.verificationUriComplete).launchInDefaultBrowser(); };
    browseButton.onClick = [this] { startBrowserSignIn (true); };
    loadMoreButton.onClick = [this] {
        ++currentPage;
        if (tab == Tab::search)
            runSearch (true);
        else
            selectTab (tab);
    };
    backButton.onClick = [this] { show (View::list); };
    loadButton.onClick = [this] { loadSelectedModel(); };
    favoriteButton.onClick = [this] { toggleFavorite(); };
    webButton.onClick = [this] { juce::URL (selectedTone.url.isNotEmpty() ? selectedTone.url : t3k::siteUrl()).launchInDefaultBrowser(); };
    detailImage.setInterceptsMouseClicks (false, false);

    show (! service.client.hasClientId() ? View::unconfigured : service.client.isSignedIn() ? View::list : View::splash);
}

ToneBrowser::~ToneBrowser()
{
    receiver.stop();
}

template <typename Work, typename Done>
void ToneBrowser::inBackground (Work work, Done done)
{
    busy = true;
    service.pool.addJob ([work, done, safe = juce::WeakReference<ToneBrowser> (this)]() mutable {
        auto result = work();
        juce::MessageManager::callAsync ([done, result = std::move (result), safe]() mutable {
            if (auto* self = safe.get())
            {
                self->busy = false;
                done (*self, result);
            }
        });
    });
}

void ToneBrowser::openFor (Slot slot)
{
    target = slot;
    gearChoice = slot == Slot::amp ? 1 : slot == Slot::pedal ? 2 : 3;
    for (int k = 0; k < gearButtons.size(); ++k)
        gearButtons[k]->setToggleState (k == gearChoice, juce::dontSendNotification);
    setVisible (true);
    toFront (false);
    if (view == View::unconfigured)
        return;
    if (! service.client.isSignedIn())
    {
        show (View::splash);
        return;
    }
    // Land on something worth playing: a style shortcut that fits the slot.
    if (cards.isEmpty() || view != View::list || slot != lastOpenedFor)
    {
        lastOpenedFor = slot;
        const juce::String shortcut = slot == Slot::pedal ? "HM-2 / Swedish" : slot == Slot::amp ? "Death Metal" : "";
        for (auto* chip : chips)
            chip->setToggleState (chip->shortcut.label == shortcut, juce::dontSendNotification);
        searchBox.setText (slot == Slot::cab ? juce::String ("4x12") : juce::String(), false);
        if (auto* chip = activeChip())
            searchBox.setText (chip->shortcut.query.text, false);
        show (View::list);
        if (user.username.isEmpty())
            loadUser();
        selectTab (Tab::search);
    }
}

void ToneBrowser::openTone (int toneId, Slot slot)
{
    target = slot;
    setVisible (true);
    toFront (false);
    if (view == View::unconfigured)
        return;
    if (! service.client.isSignedIn())
    {
        show (View::splash);
        return;
    }
    if (user.username.isEmpty())
        loadUser();
    fetchToneAndShow (toneId, false);
}

void ToneBrowser::close()
{
    receiver.stop();
    stopTimer();
    setVisible (false);
}

void ToneBrowser::show (View newView)
{
    view = newView;
    for (auto* c : getChildren())
        c->setVisible (false);
    closeButton.setVisible (true);
    status.setVisible (true);

    const bool signedIn = service.client.isSignedIn();
    avatar.setVisible (signedIn && (view == View::list || view == View::detail));
    userName.setVisible (avatar.isVisible());
    signOutButton.setVisible (avatar.isVisible());

    switch (view)
    {
        case View::unconfigured:
            splashText.setText ("TONE3000 isn't set up in this build: it needs the TONE3000 publishable key (SEPTIC_T3K_CLIENT_ID).",
                                juce::dontSendNotification);
            splashText.setVisible (true);
            break;
        case View::splash:
            splashText.setVisible (true);
            continueButton.setVisible (true);
            break;
        case View::signingIn:
            signInText.setVisible (true);
            codeText.setVisible (deviceCode.userCode.isNotEmpty());
            openActivateButton.setVisible (deviceCode.userCode.isNotEmpty());
            codeButton.setVisible (deviceCode.userCode.isEmpty());
            cancelButton.setVisible (true);
            break;
        case View::list:
            for (auto* c : std::initializer_list<juce::Component*> { &searchBox, &searchButton, &browseButton, &results })
                c->setVisible (true);
            for (auto* chip : chips) chip->setVisible (true);
            for (auto* b : gearButtons) b->setVisible (true);
            for (auto* b : tabButtons) b->setVisible (true);
            loadMoreButton.setVisible (canLoadMore);
            emptyText.setVisible (cards.isEmpty());
            break;
        case View::detail:
            for (auto* c : std::initializer_list<juce::Component*> { &backButton, &loadButton, &favoriteButton, &webButton, &browseButton,
                                                                     &detailImage, &creatorAvatar, &detailTitle, &detailMeta,
                                                                     &detailCreator, &detailLicense, &modelLabel, &modelBox, &description })
                c->setVisible (true);
            break;
    }
    resized();
    repaint();
}

void ToneBrowser::setStatus (const juce::String& text, bool error)
{
    status.setText (text, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, error ? septic::colours::blood.brighter (0.6f) : dim);
}

// ---------------------------------------------------------------- sign-in

void ToneBrowser::startBrowserSignIn (bool selectTone)
{
    const auto pkce = t3k::Pkce::generate();
    pendingVerifier = pkce.verifier;
    pendingState = t3k::randomToken (24);
    deviceCode = {};
    const bool listening = receiver.start (t3k::loopbackPort, [safe = juce::WeakReference<ToneBrowser> (this)] (const juce::StringPairArray& p) {
        if (auto* self = safe.get())
            self->handleRedirect (p);
    });
    if (! listening)
    {
        // Something else holds the port: sign in with a code instead.
        startDeviceSignIn();
        return;
    }
    const juce::String gears = gearChoice == 1 ? "amp_amp-cab" : gearChoice == 2 ? "pedal" : juce::String();
    // select_tone signs in (if needed) and lets the user pick a tone with
    // audio previews; the pick comes back with the redirect.
    t3k::authorizeUrl (SEPTIC_T3K_CLIENT_ID, pkce, pendingState, "select_tone", gears).launchInDefaultBrowser();
    signInText.setText (selectTone ? "TONE3000 is open in your browser. Search, listen, and pick a tone:\nit loads here by itself."
                                   : "Finish signing in to TONE3000 in your browser.\nYou can pick a tone there too; this window updates by itself.",
                        juce::dontSendNotification);
    show (View::signingIn);
    setStatus ({});
}

void ToneBrowser::handleRedirect (const juce::StringPairArray& parameters)
{
    receiver.stop();
    if (parameters["state"] != pendingState)
    {
        setStatus ("That sign-in didn't match this window. Try again.", true);
        show (service.client.isSignedIn() ? View::list : View::splash);
        return;
    }
    const auto code = parameters["code"];
    const int toneId = parameters["tone_id"].getIntValue();
    if (code.isEmpty())
    {
        setStatus ("Sign-in was cancelled.");
        show (service.client.isSignedIn() ? View::list : View::splash);
        return;
    }
    setStatus ("Signing in...");
    auto* client = &service.client;
    const auto verifier = pendingVerifier;
    inBackground ([client, code, verifier] { return client->exchangeCode (code, verifier); },
                  [toneId] (ToneBrowser& self, const t3k::Response& response) {
                      if (! response.ok())
                      {
                          self.setStatus (response.error, true);
                          self.show (View::splash);
                          return;
                      }
                      self.signedIn();
                      if (toneId > 0)
                          self.fetchToneAndShow (toneId, true);
                  });
}

void ToneBrowser::startDeviceSignIn()
{
    receiver.stop();
    auto* client = &service.client;
    setStatus ("Asking TONE3000 for a sign-in code...");
    inBackground ([client] {
                      t3k::Client::DeviceCode code;
                      const auto response = client->startDeviceSignIn (code);
                      return std::make_pair (response, code);
                  },
                  [] (ToneBrowser& self, const std::pair<t3k::Response, t3k::Client::DeviceCode>& result) {
                      if (! result.first.ok())
                      {
                          self.setStatus (result.first.error, true);
                          return;
                      }
                      self.deviceCode = result.second;
                      self.pollInterval = self.deviceCode.interval;
                      self.nextPoll = juce::Time::currentTimeMillis() + self.pollInterval * 1000;
                      self.codeText.setText (self.deviceCode.userCode, juce::dontSendNotification);
                      self.signInText.setText ("Open TONE3000, sign in, and confirm this code:", juce::dontSendNotification);
                      juce::URL (self.deviceCode.verificationUriComplete).launchInDefaultBrowser();
                      self.show (View::signingIn);
                      self.setStatus ("Waiting for you to confirm the code in your browser...");
                      self.startTimer (500);
                  });
}

void ToneBrowser::timerCallback()
{
    if (deviceCode.deviceCode.isEmpty() || busy || juce::Time::currentTimeMillis() < nextPoll)
        return;
    auto* client = &service.client;
    const auto code = deviceCode;
    inBackground ([client, code] { return client->pollDeviceSignIn (code); },
                  [] (ToneBrowser& self, const juce::String& result) {
                      if (result == "approved")
                      {
                          self.stopTimer();
                          self.deviceCode = {};
                          self.signedIn();
                          return;
                      }
                      if (result == "slow_down")
                          self.pollInterval += 5;
                      if (result == "pending" || result == "slow_down" || result == "network")
                      {
                          self.nextPoll = juce::Time::currentTimeMillis() + self.pollInterval * 1000;
                          return;
                      }
                      self.stopTimer();
                      self.deviceCode = {};
                      self.setStatus (result == "expired_token" ? "The code expired. Click Continue to get a new one."
                                                                : "Sign-in stopped (" + result + ").",
                                      true);
                      self.show (View::splash);
                  });
}

void ToneBrowser::signedIn()
{
    setStatus ("Signed in.");
    loadUser();
    show (View::list);
    if (cards.isEmpty())
        openFor (target);
}

void ToneBrowser::loadUser()
{
    auto* client = &service.client;
    inBackground ([client] { return client->user(); },
                  [] (ToneBrowser& self, const t3k::Response& response) {
                      if (! response.ok())
                          return;
                      self.user = t3k::parseUser (response.json);
                      self.userName.setText ("@" + self.user.username, juce::dontSendNotification);
                      self.avatar.setUrl (self.user.avatarUrl);
                      self.show (self.view); // lays the header out for the name
                  });
}

void ToneBrowser::signOut()
{
    service.client.signOut();
    user = {};
    cards.clear();
    searchCache.clear();
    setStatus ("Signed out of TONE3000.");
    show (View::splash);
}

// ---------------------------------------------------------------- lists

juce::String ToneBrowser::gearFilter() const { return gearChoices[gearChoice].gears; }
juce::String ToneBrowser::formatFilter() const { return gearChoices[gearChoice].format; }

void ToneBrowser::selectTab (Tab newTab)
{
    if (newTab != tab)
        currentPage = 1;
    const bool sameTabMore = newTab == tab && currentPage > 1;
    tab = newTab;
    for (int k = 0; k < tabButtons.size(); ++k)
        tabButtons[k]->setToggleState (k == static_cast<int> (tab), juce::dontSendNotification);
    if (! sameTabMore)
        currentPage = 1;
    show (View::list);

    if (tab == Tab::search)
    {
        runSearch (sameTabMore);
        return;
    }

    auto* client = &service.client;
    const int page = currentPage;
    const auto text = searchBox.getText();
    const int choice = gearChoice;
    // The list endpoints filter by one gear type at a time.
    const juce::String gear = choice == 2 ? "pedal" : choice == 3 ? "cab" : juce::String();
    const Tab which = tab;
    setStatus ("Loading...");
    inBackground ([client, page, text, gear, which] {
                      switch (which)
                      {
                          case Tab::favorites: return client->list ("favorited", page, text, gear);
                          case Tab::downloaded: return client->list ("downloaded", page, text, gear);
                          case Tab::created: return client->list ("created", page, text, gear);
                          case Tab::trending: return client->trending (gear);
                          case Tab::latest: return client->latest();
                          case Tab::search: break;
                      }
                      return t3k::Response {};
                  },
                  [which, choice, page] (ToneBrowser& self, const t3k::Response& response) {
                      if (self.tab != which)
                          return;
                      if (! response.ok())
                      {
                          self.setStatus (response.error, true);
                          if (response.status == 401)
                              self.show (View::splash);
                          return;
                      }
                      auto result = t3k::parseTonePage (response.json);
                      juce::Array<t3k::Tone> kept;
                      for (const auto& tone : result.tones)
                          if (matchesGear (tone, choice))
                              kept.add (tone);
                      result.tones = kept;
                      const bool partial = which == Tab::trending || which == Tab::latest;
                      self.showResults (result, page > 1, partial);
                  });
}

ToneBrowser::StyleChip* ToneBrowser::activeChip() const
{
    for (auto* chip : chips)
        if (chip->getToggleState())
            return chip;
    return nullptr;
}

void ToneBrowser::runSearch (bool append)
{
    // A lit style shortcut searches TONE3000's tags; otherwise the words typed.
    t3k::SearchQuery query;
    if (auto* chip = activeChip())
        query = chip->shortcut.query;
    query.text = searchBox.getText();
    query.gears = gearFilter();
    query.format = formatFilter();
    query.page = append ? currentPage : 1;
    if (! append)
        currentPage = 1;
    const auto key = query.toQueryString();
    if (const auto found = searchCache.find (key); found != searchCache.end())
    {
        showResults (found->second, append, false);
        return;
    }
    auto* client = &service.client;
    setStatus (activeChip() != nullptr ? "Finding " + activeChip()->shortcut.label + " tones on TONE3000..."
               : query.text.trim().isEmpty() ? juce::String ("Loading what's trending...")
                                             : "Searching TONE3000 for \"" + query.text.trim() + "\"...");
    inBackground ([client, query] { return client->search (query); },
                  [key, append] (ToneBrowser& self, const t3k::Response& response) {
                      if (self.tab != Tab::search)
                          return;
                      if (! response.ok())
                      {
                          self.setStatus (response.error, true);
                          if (response.status == 401)
                              self.show (View::splash);
                          return;
                      }
                      const auto page = t3k::parseTonePage (response.json);
                      self.searchCache[key] = page;
                      self.showResults (page, append, false);
                  });
}

void ToneBrowser::showResults (const t3k::TonePage& page, bool append, bool partial)
{
    if (! append)
    {
        cards.clear();
        results.setViewPosition (0, 0);
    }
    for (const auto& tone : page.tones)
        resultsContent.addAndMakeVisible (cards.add (new Card (*this, tone, false)));
    if (partial || ! page.hasMore())
        resultsContent.addAndMakeVisible (cards.add (new Card (*this, {}, true)));
    canLoadMore = ! partial && page.hasMore();
    emptyText.setText (tab == Tab::favorites ? "No favorites yet. Tap FAVORITE on any tone to keep it here."
                                             : "Nothing found. Try another word, a different gear filter, or BROWSE TONE3000.",
                       juce::dontSendNotification);
    setStatus (page.tones.isEmpty() && ! append ? juce::String()
                                                : juce::String (page.total) + " tones" + (canLoadMore ? ", showing " + juce::String (cards.size() - (canLoadMore ? 0 : 1)) : juce::String()));
    show (View::list);
}

// ---------------------------------------------------------------- detail

void ToneBrowser::fetchToneAndShow (int toneId, bool autoLoad)
{
    auto* client = &service.client;
    setStatus ("Opening tone...");
    inBackground ([client, toneId] { return client->tone (toneId); },
                  [autoLoad] (ToneBrowser& self, const t3k::Response& response) {
                      if (! response.ok())
                      {
                          self.setStatus (response.error, true);
                          return;
                      }
                      self.autoLoadNext = autoLoad;
                      self.showTone (t3k::parseTone (response.json));
                  });
}

void ToneBrowser::fillDetail (const t3k::Tone& tone)
{
    selectedTone = tone;
    selectedModels.clear();
    modelBox.clear (juce::dontSendNotification);
    modelBox.setTextWhenNothingSelected ("Loading models...");
    detailImage.setUrl (tone.imageUrl());
    creatorAvatar.setUrl (tone.creator.avatarUrl);
    detailTitle.setText (tone.title, juce::dontSendNotification);
    detailMeta.setText (t3k::gearLabel (tone.gear) + juce::String (juce::CharPointer_UTF8 ("   \xc2\xb7   ")) + t3k::formatLabel (tone.format) + juce::String (juce::CharPointer_UTF8 ("   \xc2\xb7   "))
                            + shortCount (tone.downloads) + juce::String (juce::CharPointer_UTF8 (" downloads   \xc2\xb7   ")) + shortCount (tone.favorites) + " favorites",
                        juce::dontSendNotification);
    detailCreator.setText ("@" + tone.creator.username + (tone.creator.displayName.isNotEmpty() ? "  (" + tone.creator.displayName + ")" : juce::String()),
                           juce::dontSendNotification);
    detailLicense.setText ("License: " + t3k::licenseLabel (tone.license) + juce::String (juce::CharPointer_UTF8 ("   \xc2\xb7   Made by its creator and shared on TONE3000")),
                           juce::dontSendNotification);
    description.setText (tone.description.isNotEmpty() ? tone.description : "No description.", false);
    favoriteButton.setButtonText (tone.isFavorite ? "FAVORITED" : "FAVORITE");
    favoriteButton.setToggleState (tone.isFavorite, juce::dontSendNotification);

    const auto destination = t3k::destinationFor (tone);
    const auto slot = destination == t3k::Destination::pedalCapture ? Slot::pedal
                    : destination == t3k::Destination::cabinetIR    ? Slot::cab
                                                                    : Slot::amp;
    loadButton.setButtonText (destination == t3k::Destination::unsupported ? "NOT PLAYABLE HERE" : "LOAD INTO " + slotName (slot).fromFirstOccurrenceOf ("the ", false, false).toUpperCase());
    loadButton.setEnabled (false);
    show (View::detail);
    setStatus (destination == t3k::Destination::unsupported ? "Septic Rig plays NAM captures and IRs; this tone is " + t3k::formatLabel (tone.format) + "." : juce::String());
}

void ToneBrowser::showTone (const t3k::Tone& tone)
{
    fillDetail (tone);
    const auto destination = t3k::destinationFor (tone);
    auto* client = &service.client;
    const int toneId = tone.id;
    const bool nam = tone.format == "nam";
    const bool autoLoad = std::exchange (autoLoadNext, false);
    if (autoLoad)
        setStatus ("Loading your pick from TONE3000...");
    inBackground ([client, toneId, nam] {
                      auto response = client->models (toneId);
                      if (response.ok() && nam && t3k::parseModels (response.json).isEmpty())
                          response = client->models (toneId, "2");
                      return response;
                  },
                  [toneId, destination, autoLoad] (ToneBrowser& self, const t3k::Response& response) {
                      if (self.selectedTone.id != toneId)
                          return;
                      if (! response.ok())
                      {
                          self.setStatus (response.error, true);
                          return;
                      }
                      self.selectedModels = t3k::parseModels (response.json);
                      for (int i = 0; i < self.selectedModels.size(); ++i)
                      {
                          const auto& m = self.selectedModels.getReference (i);
                          self.modelBox.addItem (m.name + (m.size.isNotEmpty() ? "   (" + m.size + ")" : juce::String()), i + 1);
                      }
                      self.modelBox.setSelectedItemIndex (0, juce::dontSendNotification);
                      self.modelBox.setTextWhenNothingSelected (self.selectedModels.isEmpty() ? "No downloadable models" : "");
                      self.loadButton.setEnabled (destination != t3k::Destination::unsupported && ! self.selectedModels.isEmpty());
                      if (autoLoad && self.loadButton.isEnabled())
                          self.loadSelectedModel();
                  });
}

void ToneBrowser::loadSelectedModel()
{
    const int index = modelBox.getSelectedItemIndex();
    if (! juce::isPositiveAndBelow (index, selectedModels.size()))
        return;
    const auto model = selectedModels[index];
    const auto tone = selectedTone;
    const auto destination = t3k::destinationFor (tone);
    if (destination == t3k::Destination::unsupported)
        return;
    const auto slot = destination == t3k::Destination::pedalCapture ? Slot::pedal
                    : destination == t3k::Destination::cabinetIR    ? Slot::cab
                                                                    : Slot::amp;

    RigProcessor::SlotSource source;
    source.title = tone.title;
    source.gear = t3k::gearLabel (tone.gear);
    source.format = t3k::formatLabel (tone.format);
    source.creator = tone.creator.username;
    source.license = t3k::licenseLabel (tone.license);
    source.modelName = model.name;
    source.imageUrl = tone.imageUrl();
    source.toneUrl = tone.url;
    source.toneId = tone.id;
    source.modelId = model.id;

    loadButton.setEnabled (false);
    loadButton.setButtonText ("LOADING...");
    setStatus ("Downloading \"" + model.name + "\"...");

    auto* client = &service.client;
    auto& rig = processor;
    const auto rawGear = tone.gear;
    rig.runInBackground ([client, &rig, model, tone, slot, source, rawGear,
                          browserRef = juce::WeakReference<ToneBrowser> (this), rigRef = juce::WeakReference<RigProcessor> (&processor)] {
        const auto file = Tone3000Service::modelFile (tone.id, model.id, tone.format);
        juce::String error;
        bool ok = file.existsAsFile() || client->download (model, file, error);
        if (ok)
            ok = rig.loadSlot (slot, file, source, error);
        juce::MessageManager::callAsync ([ok, error, slot, rawGear, source, browserRef, rigRef] {
            if (auto* p = rigRef.get(); p != nullptr && ok)
            {
                auto set = [p] (const char* id, float value) {
                    if (auto* parameter = p->apvts.getParameter (id))
                        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
                };
                switch (slot)
                {
                    case Slot::amp:
                        set ("channel", static_cast<float> (RigProcessor::captureChannel));
                        // A full-rig capture already has its cabinet.
                        if (rawGear == "amp-cab" || rawGear == "full-rig")
                            set ("cabOn", 0.0f);
                        else if (rawGear == "amp")
                            set ("cabOn", 1.0f);
                        break;
                    case Slot::pedal:
                        set ("rotMode", static_cast<float> (RigProcessor::captureRotMode));
                        break;
                    case Slot::cab:
                        set ("cab", 4.0f);
                        set ("cabOn", 1.0f);
                        break;
                }
            }
            if (auto* self = browserRef.get())
            {
                self->loadButton.setEnabled (true);
                self->loadButton.setButtonText ("LOAD INTO " + slotName (slot).fromFirstOccurrenceOf ("the ", false, false).toUpperCase());
                if (ok)
                    self->setStatus ("Loaded \"" + source.title + "\" (" + source.modelName + ") into " + slotName (slot)
                                     + (slot == Slot::amp && (rawGear == "amp-cab" || rawGear == "full-rig") ? ". The cab is off: this capture has its own." : "."));
                else
                    self->setStatus (error, true);
            }
        });
    });
}

void ToneBrowser::redownload (Slot slot)
{
    const auto source = processor.getSource (slot);
    if (! source.fromTone3000())
        return;
    if (! service.client.isSignedIn())
    {
        openFor (slot);
        return;
    }
    target = slot;
    setVisible (true);
    toFront (false);
    fetchToneAndShow (source.toneId, false);
    setStatus ("This tone's file is missing on this Mac. Choose the model and LOAD to download it again.");
}

void ToneBrowser::toggleFavorite()
{
    auto* client = &service.client;
    const int toneId = selectedTone.id;
    const bool want = ! selectedTone.isFavorite;
    inBackground ([client, toneId, want] { return client->setFavorite (toneId, want); },
                  [toneId, want] (ToneBrowser& self, const t3k::Response& response) {
                      if (! response.ok())
                      {
                          self.setStatus (response.error, true);
                          return;
                      }
                      if (self.selectedTone.id == toneId)
                      {
                          self.selectedTone.isFavorite = want;
                          self.favoriteButton.setButtonText (want ? "FAVORITED" : "FAVORITE");
                          self.favoriteButton.setToggleState (want, juce::dontSendNotification);
                      }
                      self.setStatus (want ? "Added to your TONE3000 favorites." : "Removed from your favorites.");
                  });
}

#if SEPTIC_TESTS
void ToneBrowser::showSample (const t3k::TonePage& page, const t3k::Tone* detail, const juce::Array<t3k::Model>& models)
{
    setVisible (true);
    tab = Tab::search;
    for (int k = 0; k < tabButtons.size(); ++k)
        tabButtons[k]->setToggleState (k == 0, juce::dontSendNotification);
    gearChoice = 1;
    for (int k = 0; k < gearButtons.size(); ++k)
        gearButtons[k]->setToggleState (k == gearChoice, juce::dontSendNotification);
    chips[0]->setToggleState (true, juce::dontSendNotification);
    searchBox.setText (chips[0]->shortcut.query.text, false);
    showResults (page, false, false);
    if (detail != nullptr)
    {
        fillDetail (*detail);
        selectedModels = models;
        for (int i = 0; i < models.size(); ++i)
            modelBox.addItem (models[i].name + "   (" + models[i].size + ")", i + 1);
        modelBox.setSelectedItemIndex (0, juce::dontSendNotification);
        loadButton.setEnabled (true);
    }
    userName.setText ("@you", juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &avatar, &userName, &signOutButton })
        c->setVisible (true);
}
#endif

// ---------------------------------------------------------------- layout

void ToneBrowser::paint (juce::Graphics& g)
{
    g.fillAll (septic::colours::background);
    g.drawImageAt (septic::SepticLookAndFeel::grime (getWidth(), getHeight(), 31), 0, 0);

    auto header = getLocalBounds().removeFromTop (64);
    g.setColour (septic::colours::panel);
    g.fillRect (header);
    g.setColour (septic::colours::rust.withAlpha (0.7f));
    g.fillRect (header.removeFromBottom (2));
    g.drawImage (logo, juce::Rectangle<float> (20.0f, 18.0f, 165.0f, 25.0f), juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid);

    if (view == View::splash || view == View::unconfigured || view == View::signingIn)
    {
        auto area = getLocalBounds().withTrimmedTop (64).reduced (120, 60);
        g.drawImage (logo, area.removeFromTop (110).toFloat().withSizeKeepingCentre (430.0f, 66.0f), juce::RectanglePlacement::centred);
    }

    g.setColour (dim);
    g.setFont (font (11.5f));
    g.drawText (juce::String (juce::CharPointer_UTF8 ("Powered by TONE3000  \xc2\xb7  tone3000.com")), getLocalBounds().removeFromBottom (24).reduced (16, 0), juce::Justification::centredRight);
}

void ToneBrowser::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (64).reduced (16, 14);
    closeButton.setBounds (header.removeFromRight (90));
    header.removeFromRight (16);
    signOutButton.setBounds (header.removeFromRight (90));
    header.removeFromRight (10);
    const int nameWidth = juce::jlimit (40, 220, juce::roundToInt (juce::GlyphArrangement::getStringWidth (userName.getFont(), userName.getText())) + 8);
    userName.setBounds (header.removeFromRight (nameWidth));
    header.removeFromRight (6);
    avatar.setBounds (header.removeFromRight (34).withSizeKeepingCentre (34, 34));

    status.setBounds (area.removeFromBottom (26).reduced (16, 0).withTrimmedRight (260));
    area.reduce (16, 10);

    switch (view)
    {
        case View::unconfigured:
        case View::splash:
        {
            auto centre = area.reduced (120, 40);
            centre.removeFromTop (120);
            splashText.setBounds (centre.removeFromTop (110));
            centre.removeFromTop (24);
            continueButton.setBounds (centre.removeFromTop (52).withSizeKeepingCentre (260, 52));
            break;
        }
        case View::signingIn:
        {
            auto centre = area.reduced (120, 40);
            centre.removeFromTop (120);
            signInText.setBounds (centre.removeFromTop (70));
            codeText.setBounds (centre.removeFromTop (codeText.isVisible() ? 80 : 0));
            centre.removeFromTop (12);
            auto row = centre.removeFromTop (46).withSizeKeepingCentre (560, 46);
            if (openActivateButton.isVisible())
                openActivateButton.setBounds (row.removeFromLeft (270));
            if (codeButton.isVisible())
                codeButton.setBounds (row.removeFromLeft (270));
            row.removeFromLeft (20);
            cancelButton.setBounds (row.removeFromLeft (270));
            break;
        }
        case View::list:
            layoutList (area);
            break;
        case View::detail:
            layoutDetail (area);
            break;
    }
}

void ToneBrowser::layoutList (juce::Rectangle<int> area)
{
    auto top = area.removeFromTop (40);
    browseButton.setBounds (top.removeFromRight (220));
    top.removeFromRight (12);
    searchButton.setBounds (top.removeFromRight (110));
    top.removeFromRight (8);
    searchBox.setBounds (top);
    area.removeFromTop (10);

    // Style shortcuts in two rows.
    auto chipArea = area.removeFromTop (70);
    const int perRow = (chips.size() + 1) / 2;
    for (int row = 0; row < 2; ++row)
    {
        auto line = chipArea.removeFromTop (32);
        chipArea.removeFromTop (6);
        const int w = (line.getWidth() - 6 * (perRow - 1)) / perRow;
        for (int i = row * perRow; i < std::min (chips.size(), (row + 1) * perRow); ++i)
        {
            chips[i]->setBounds (line.removeFromLeft (w));
            line.removeFromLeft (6);
        }
    }
    area.removeFromTop (6);

    auto filters = area.removeFromTop (32);
    for (auto* b : gearButtons)
    {
        b->setBounds (filters.removeFromLeft (130));
        filters.removeFromLeft (4);
    }
    filters.removeFromLeft (20);
    const int tabWidth = filters.getWidth() / std::max (1, tabButtons.size());
    for (auto* b : tabButtons)
        b->setBounds (filters.removeFromLeft (tabWidth).withTrimmedLeft (4));
    area.removeFromTop (10);

    if (canLoadMore)
        loadMoreButton.setBounds (area.removeFromBottom (36).withSizeKeepingCentre (220, 34));
    results.setBounds (area);
    emptyText.setBounds (area.withSizeKeepingCentre (area.getWidth(), 60));

    const int columns = 3;
    const int gap = 10;
    const int cardWidth = (area.getWidth() - results.getScrollBarThickness() - gap * (columns - 1)) / columns;
    const int cardHeight = 132;
    for (int i = 0; i < cards.size(); ++i)
        cards[i]->setBounds ((i % columns) * (cardWidth + gap), (i / columns) * (cardHeight + gap), cardWidth, cardHeight);
    resultsContent.setSize (area.getWidth() - results.getScrollBarThickness(),
                            ((cards.size() + columns - 1) / columns) * (cardHeight + gap));
}

void ToneBrowser::layoutDetail (juce::Rectangle<int> area)
{
    auto top = area.removeFromTop (40);
    backButton.setBounds (top.removeFromLeft (120));
    browseButton.setBounds (top.removeFromRight (220));
    area.removeFromTop (14);

    auto left = area.removeFromLeft (360);
    detailImage.setBounds (left.removeFromTop (360));
    area.removeFromLeft (28);

    detailTitle.setBounds (area.removeFromTop (60));
    detailMeta.setBounds (area.removeFromTop (24));
    area.removeFromTop (8);
    auto creatorRow = area.removeFromTop (34);
    creatorAvatar.setBounds (creatorRow.removeFromLeft (34));
    creatorRow.removeFromLeft (10);
    detailCreator.setBounds (creatorRow);
    detailLicense.setBounds (area.removeFromTop (22));
    area.removeFromTop (14);
    modelLabel.setBounds (area.removeFromTop (18));
    modelBox.setBounds (area.removeFromTop (34).withWidth (std::min (520, area.getWidth())));
    area.removeFromTop (14);
    auto buttons = area.removeFromTop (48);
    loadButton.setBounds (buttons.removeFromLeft (260));
    buttons.removeFromLeft (12);
    favoriteButton.setBounds (buttons.removeFromLeft (150));
    buttons.removeFromLeft (12);
    webButton.setBounds (buttons.removeFromLeft (200));
    area.removeFromTop (16);
    description.setBounds (area);
}

// ---------------------------------------------------------------- CaptureCard

CaptureCard::CaptureCard (RigProcessor& p, Slot s, std::function<void (Slot, int)> open, std::function<void (Slot)> again)
    : processor (p), slot (s), openBrowser (std::move (open)), redownload (std::move (again)), picture (*p.tone3000)
{
    mark = juce::ImageCache::getFromMemory (BinaryData::T3Klogo_png, BinaryData::T3Klogo_pngSize);
    addAndMakeVisible (picture);
    addAndMakeVisible (browseButton);
    addAndMakeVisible (fileButton);
    picture.setInterceptsMouseClicks (false, false);
    browseButton.onClick = [this] { openBrowser (slot, 0); };
    fileButton.onClick = [this] {
        const bool ir = slot == Slot::cab;
        chooser = std::make_unique<juce::FileChooser> (ir ? "Load a cabinet impulse response" : "Load a NAM capture", juce::File(),
                                                       ir ? "*.wav;*.aif;*.aiff" : "*.nam");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, ir, safe = juce::Component::SafePointer<CaptureCard> (this)] (const juce::FileChooser& fc) {
                                  if (safe == nullptr || ! fc.getResult().existsAsFile())
                                      return;
                                  const auto file = fc.getResult();
                                  RigProcessor::SlotSource local;
                                  local.title = file.getFileNameWithoutExtension();
                                  local.format = ir ? "IR" : "NAM";
                                  local.gear = ir ? "Cabinet" : slot == Slot::pedal ? "Pedal" : "Amp";
                                  auto& rig = processor;
                                  const auto target = slot;
                                  rig.runInBackground ([&rig, file, local, target, rigRef = juce::WeakReference<RigProcessor> (&processor)] {
                                      juce::String error;
                                      const bool ok = rig.loadSlot (target, file, local, error);
                                      juce::MessageManager::callAsync ([ok, error, target, rigRef] {
                                          auto* rigNow = rigRef.get();
                                          if (rigNow == nullptr)
                                              return;
                                          if (! ok)
                                          {
                                              juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't load that file", error);
                                              return;
                                          }
                                          const char* id = target == Slot::amp ? "channel" : target == Slot::pedal ? "rotMode" : "cab";
                                          const float value = target == Slot::amp ? RigProcessor::captureChannel
                                                            : target == Slot::pedal ? RigProcessor::captureRotMode : 4;
                                          if (auto* parameter = rigNow->apvts.getParameter (id))
                                              parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
                                      });
                                  });
                              });
    };
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    refresh();
}

void CaptureCard::refresh()
{
    source = processor.getSource (slot);
    picture.setUrl (source.imageUrl);
    picture.setVisible (source.fromTone3000());
    setTooltip (source.isEmpty() ? juce::String() : source.title + (source.creator.isNotEmpty() ? " by @" + source.creator : juce::String()));
    resized();
    repaint();
}

void CaptureCard::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (septic::colours::background.withAlpha (0.6f));
    g.fillRoundedRectangle (area, 5.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (area, 5.0f, 1.0f);

    auto text = getLocalBounds().reduced (8, 6);
    if (picture.isVisible())
    {
        text.removeFromLeft (getHeight() - 12 + 8);
        // The T3K mark tells you where this sound came from.
        const auto pic = picture.getBounds().toFloat();
        g.drawImage (mark, juce::Rectangle<float> (pic.getRight() - 30.0f, pic.getBottom() - 12.0f, 28.0f, 10.0f),
                     juce::RectanglePlacement::centred);
    }
    text.removeFromBottom (28);

    if (source.isEmpty())
    {
        g.setColour (dim);
        g.setFont (font (13.0f, true));
        g.drawFittedText (slot == Slot::cab ? "Using the built-in cab. Load an IR from TONE3000 or a WAV file."
                                            : "No capture loaded. Find one on TONE3000, or load a .nam file.",
                          text, juce::Justification::centredLeft, 3);
        return;
    }
    g.setColour (bone);
    g.setFont (font (14.0f, true));
    g.drawFittedText (source.title, text.removeFromTop (34), juce::Justification::topLeft, 2, 0.85f);
    g.setColour (dim);
    g.setFont (font (11.5f));
    juce::StringArray meta;
    if (source.gear.isNotEmpty()) meta.add (source.gear);
    if (source.format.isNotEmpty()) meta.add (source.format);
    if (source.modelName.isNotEmpty() && source.modelName != source.title) meta.add (source.modelName);
    g.drawText (meta.joinIntoString (juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  "))), text.removeFromTop (16), juce::Justification::centredLeft);
    if (source.fileMissing())
    {
        g.setColour (septic::colours::blood.brighter (0.6f));
        g.setFont (font (12.0f, true));
        g.drawText ("Missing on this Mac: click to download again", text.removeFromTop (16), juce::Justification::centredLeft);
    }
    else if (source.creator.isNotEmpty())
    {
        g.setColour (bile);
        g.setFont (font (12.0f, true));
        g.drawText ("@" + source.creator, text.removeFromTop (16), juce::Justification::centredLeft);
    }
}

void CaptureCard::resized()
{
    auto area = getLocalBounds().reduced (6);
    if (picture.isVisible())
        picture.setBounds (area.removeFromLeft (area.getHeight()).withSizeKeepingCentre (area.getHeight(), area.getHeight()));
    else
        picture.setBounds ({});
    area.removeFromLeft (picture.isVisible() ? 8 : 2);
    auto buttons = area.removeFromBottom (24);
    const int w = std::min (100, (buttons.getWidth() - 6) / 2);
    browseButton.setBounds (buttons.removeFromLeft (w));
    buttons.removeFromLeft (6);
    fileButton.setBounds (buttons.removeFromLeft (w));
}

void CaptureCard::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked())
        return;
    if (source.fileMissing() && source.fromTone3000())
        redownload (slot);
    else if (source.fromTone3000())
        openBrowser (slot, source.toneId);
    else
        openBrowser (slot, 0);
}
