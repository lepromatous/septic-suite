#include "PresetManager.h"

namespace septic
{
static const juce::Identifier presetProperty { "presetName" };
static const juce::String presetExtension { ".septic" };

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& state, std::vector<FactoryPreset> presets, juce::String folderName)
    : apvts (state), factory (std::move (presets)), folder (std::move (folderName))
{
    refreshUserList();
}

juce::File PresetManager::getUserFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Septic Suite")
        .getChildFile (folder);
}

void PresetManager::refreshUserList()
{
    userFiles.clear();
    const auto dir = getUserFolder();
    if (dir.isDirectory())
    {
        userFiles = dir.findChildFiles (juce::File::findFiles, false, "*" + presetExtension);
        std::sort (userFiles.begin(), userFiles.end(), [] (const juce::File& a, const juce::File& b) {
            return a.getFileNameWithoutExtension().compareIgnoreCase (b.getFileNameWithoutExtension()) < 0;
        });
    }
}

juce::StringArray PresetManager::getAllNames() const
{
    juce::StringArray names;
    for (const auto& p : factory)
        names.add (p.name);
    for (const auto& f : userFiles)
        names.add (f.getFileNameWithoutExtension());
    return names;
}

juce::String PresetManager::getCurrentName() const
{
    const auto names = getAllNames();
    return juce::isPositiveAndBelow (current, names.size()) ? names[current] : juce::String();
}

void PresetManager::loadFactory (const FactoryPreset& preset)
{
    for (auto* parameter : apvts.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            ranged->setValueNotifyingHost (ranged->getDefaultValue());

    for (const auto& [id, value] : preset.values)
    {
        auto* parameter = apvts.getParameter (id);
        jassert (parameter != nullptr);
        if (parameter != nullptr)
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    }
}

void PresetManager::load (int index)
{
    if (index < 0)
        return;

    if (index < getNumFactoryPresets())
    {
        loadFactory (factory[static_cast<size_t> (index)]);
    }
    else
    {
        const int userIndex = index - getNumFactoryPresets();
        if (! juce::isPositiveAndBelow (userIndex, userFiles.size()))
            return;
        if (auto xml = juce::XmlDocument::parse (userFiles[userIndex]))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.hasType (apvts.state.getType()))
            {
                for (auto* parameter : apvts.processor.getParameters())
                    if (auto* withID = dynamic_cast<juce::RangedAudioParameter*> (parameter))
                    {
                        const auto child = tree.getChildWithProperty ("id", withID->paramID);
                        const float value = child.isValid() ? static_cast<float> (child.getProperty ("value"))
                                                            : withID->convertFrom0to1 (withID->getDefaultValue());
                        withID->setValueNotifyingHost (withID->convertTo0to1 (value));
                    }
            }
        }
    }
    current = index;
    changed();
}

bool PresetManager::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty())
        return false;
    const auto dir = getUserFolder();
    if (! dir.createDirectory())
        return false;
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (xml == nullptr || ! xml->writeTo (dir.getChildFile (name + presetExtension)))
        return false;

    refreshUserList();
    current = getAllNames().indexOf (name);
    changed();
    return true;
}

bool PresetManager::deleteUserPreset (int index)
{
    const int userIndex = index - getNumFactoryPresets();
    if (! juce::isPositiveAndBelow (userIndex, userFiles.size()))
        return false;
    if (! userFiles[userIndex].deleteFile())
        return false;
    refreshUserList();
    current = 0;
    changed();
    return true;
}

void PresetManager::writeTo (juce::ValueTree& tree) const
{
    tree.setProperty (presetProperty, getCurrentName(), nullptr);
}

void PresetManager::readFrom (const juce::ValueTree& tree)
{
    refreshUserList();
    const auto index = getAllNames().indexOf (tree.getProperty (presetProperty).toString());
    current = index >= 0 ? index : 0;
    changed();
}

void PresetManager::changed()
{
    if (onChange == nullptr)
        return;
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr
        && juce::MessageManager::getInstance()->isThisTheMessageThread())
        onChange();
    else
        juce::MessageManager::callAsync ([callback = onChange] { if (callback) callback(); });
}
} // namespace septic
