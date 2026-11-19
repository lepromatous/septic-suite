#pragma once

#include "Common/SepticLookAndFeel.h"
#include "RigProcessor.h"
#include "Tone3000/LoopbackReceiver.h"

/// A picture that loads from the web in the background, with a grimy
/// placeholder until it arrives (or if it never does).
class RemoteImage : public juce::Component
{
public:
    explicit RemoteImage (Tone3000Service& service, bool round = false);
    void setUrl (const juce::String& url);
    void paint (juce::Graphics&) override;
    std::function<void()> onClick;
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }

private:
    Tone3000Service& service;
    bool round;
    juce::String url;
    juce::Image image;
};

/// The TONE3000 library inside Septic Rig: sign-in, search with style
/// shortcuts, the user's lists, tone details and one-tap loading into the
/// amp, the Rot pedal or the cab.
class ToneBrowser : public juce::Component, private juce::Timer
{
public:
    explicit ToneBrowser (RigProcessor&);
    ~ToneBrowser() override;

    /// Opens the browser aimed at one slot (it filters to fitting gear).
    void openFor (RigProcessor::Slot slot);
    /// Opens a tone's page directly (from a loaded tone on the faceplate).
    void openTone (int toneId, RigProcessor::Slot slot);
    void close();

    /// Downloads a slot's model again when its file has gone missing.
    void redownload (RigProcessor::Slot slot);

    void paint (juce::Graphics&) override;
    void resized() override;

#if SEPTIC_TESTS
    /// Fills the browser with made-up results, for offscreen screenshots.
    void showSample (const septic::t3k::TonePage& page, const septic::t3k::Tone* detail,
                     const juce::Array<septic::t3k::Model>& models);
#endif

private:
    enum class View { splash, signingIn, list, detail, unconfigured };
    enum class Tab { search, favorites, downloaded, created, trending, latest };

    class Card;
    class StyleChip;

    void show (View view);
    void startBrowserSignIn (bool selectTone);
    void startDeviceSignIn();
    void handleRedirect (const juce::StringPairArray& parameters);
    void signedIn();
    void signOut();
    void loadUser();

    void runSearch (bool append);
    StyleChip* activeChip() const;
    void selectTab (Tab tab);
    void showResults (const septic::t3k::TonePage& page, bool append, bool partial);
    void showTone (const septic::t3k::Tone& tone);
    void fillDetail (const septic::t3k::Tone& tone);
    void fetchToneAndShow (int toneId, bool autoLoad);
    void loadSelectedModel();
    void toggleFavorite();
    void setStatus (const juce::String& text, bool error = false);

    juce::String gearFilter() const;
    juce::String formatFilter() const;
    void layoutList (juce::Rectangle<int> area);
    void layoutDetail (juce::Rectangle<int> area);
    void timerCallback() override;

    template <typename Work, typename Done>
    void inBackground (Work work, Done done);

    RigProcessor& processor;
    Tone3000Service& service;
    septic::t3k::LoopbackReceiver receiver;

    View view = View::splash;
    Tab tab = Tab::search;
    RigProcessor::Slot target = RigProcessor::Slot::amp, lastOpenedFor = RigProcessor::Slot::amp;
    int gearChoice = 0;
    juce::String pendingState, pendingVerifier;
    septic::t3k::Client::DeviceCode deviceCode;
    juce::int64 nextPoll = 0;
    int pollInterval = 5;
    septic::t3k::User user;
    std::map<juce::String, septic::t3k::TonePage> searchCache;
    int currentPage = 1;
    bool canLoadMore = false;
    septic::t3k::Tone selectedTone;
    juce::Array<septic::t3k::Model> selectedModels;
    bool busy = false, autoLoadNext = false;

    juce::Image logo, mark;

    // Header.
    juce::TextButton closeButton { "CLOSE" }, signOutButton { "Sign out" };
    RemoteImage avatar;
    juce::Label userName;

    // Splash, sign-in.
    juce::Label splashText, signInText, codeText;
    juce::TextButton continueButton { "CONTINUE" }, codeButton { "Use a code instead" }, cancelButton { "Cancel" },
        openActivateButton { "OPEN TONE3000" };

    // List.
    juce::TextEditor searchBox;
    juce::TextButton searchButton { "SEARCH" }, browseButton { "BROWSE TONE3000" }, loadMoreButton { "LOAD MORE" };
    juce::OwnedArray<StyleChip> chips;
    juce::OwnedArray<juce::TextButton> gearButtons, tabButtons;
    juce::Viewport results;
    juce::Component resultsContent;
    juce::OwnedArray<Card> cards;
    juce::Label emptyText;

    // Detail.
    juce::TextButton backButton { "< BACK" }, loadButton { "LOAD" }, favoriteButton { "FAVORITE" }, webButton { "VIEW ON TONE3000" };
    RemoteImage detailImage, creatorAvatar;
    juce::Label detailTitle, detailMeta, detailCreator, detailLicense, modelLabel;
    juce::ComboBox modelBox;
    juce::TextEditor description;

    juce::Label status;

    JUCE_DECLARE_WEAK_REFERENCEABLE (ToneBrowser)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToneBrowser)
};

/// What a slot holds, shown on the faceplate: the tone's picture with the
/// T3K mark, its name, gear, format and creator, or buttons to fill it.
class CaptureCard : public juce::Component, public juce::SettableTooltipClient
{
public:
    CaptureCard (RigProcessor&, RigProcessor::Slot, std::function<void (RigProcessor::Slot, int toneId)> openBrowser,
                 std::function<void (RigProcessor::Slot)> redownload);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    RigProcessor& processor;
    RigProcessor::Slot slot;
    std::function<void (RigProcessor::Slot, int)> openBrowser;
    std::function<void (RigProcessor::Slot)> redownload;
    RigProcessor::SlotSource source;
    RemoteImage picture;
    juce::Image mark;
    juce::TextButton browseButton { "TONE3000" }, fileButton { "FILE..." };
    std::unique_ptr<juce::FileChooser> chooser;
};
