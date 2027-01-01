#include "settings.h"

#include "base/json.h"
#include "base/paths.h"
#include "model.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

using cutefish::base::json::Value;

namespace drop {

namespace {

std::string str(const Value& object, const char* key, const std::string& fallback = {})
{
    return object[key].toString(fallback);
}

bool boolean(const Value& object, const char* key, bool fallback)
{
    return object[key].isBool() ? object[key].toBool() : fallback;
}

uint64_t number(const Value& object, const char* key, uint64_t fallback)
{
    const Value& value = object[key];
    if (value.isNumber())
        return uint64_t(value.toInt(int64_t(fallback)));
    return fallback;
}

} // namespace

Settings Settings::load()
{
    Settings settings;
    settings.alias = randomAlias();
    settings.deviceModel = drop::deviceModel();
    settings.showToken = uuid();
    // DROP_CONFIG_DIR lets tests and portable setups keep settings elsewhere.
    if (const char* overrideDir = std::getenv("DROP_CONFIG_DIR"); overrideDir && *overrideDir)
        settings.path = std::string(overrideDir) + "/settings.json";
    else
        settings.path = cutefish::base::paths::configHome() + "/cutefish-drop/settings.json";

    std::string text;
    if (!readFile(settings.path, text))
        return settings;
    const auto parsed = Value::parse(text);
    if (!parsed || !parsed->isObject())
        return settings;
    const Value& root = *parsed;

    const std::string alias = str(root, "alias");
    if (!alias.empty())
        settings.alias = alias;
    const uint16_t port = uint16_t(number(root, "port", 53317));
    if (port > 0)
        settings.port = port;
    settings.deviceType = str(root, "deviceType", settings.deviceType);
    settings.deviceModel = str(root, "deviceModel", settings.deviceModel);
    settings.https = boolean(root, "https", settings.https);
    const std::string quickSave = str(root, "quickSave", "off");
    settings.quickSave = quickSave == "on" ? QuickSaveMode::On
        : quickSave == "favorites"            ? QuickSaveMode::Favorites
                                              : QuickSaveMode::Off;
    settings.receivePin = str(root, "receivePin");
    settings.destinationDir = str(root, "destinationDir");
    settings.saveToHistory = boolean(root, "saveToHistory", true);
    settings.verifyChecksums = boolean(root, "verifyChecksums", true);
    settings.createChecksums = boolean(root, "createChecksums", true);
    settings.shareViaLinkAutoAccept = boolean(root, "shareViaLinkAutoAccept", false);
    settings.receiveViaLinkAutoAccept = boolean(root, "receiveViaLinkAutoAccept", false);
    settings.minimizeToTray = boolean(root, "minimizeToTray", true);
    settings.theme = str(root, "theme", "system");
    settings.colorMode = str(root, "colorMode", "drop");
    settings.locale = str(root, "locale");
    settings.enableAnimations = boolean(root, "enableAnimations", true);
    settings.autoFinish = boolean(root, "autoFinish", false);
    settings.discoveryTimeout = int(std::clamp<uint64_t>(number(root, "discoveryTimeout", 500), 50, 60000));
    settings.multicastGroup = str(root, "multicastGroup", "224.0.0.167");
    for (const Value& item : root["networkWhitelist"].toArray()) {
        if (item.isString() && !item.toString().empty())
            settings.networkWhitelist.push_back(item.toString());
    }
    settings.advancedSettings = boolean(root, "advancedSettings", false);
    settings.softwareRendering = boolean(root, "softwareRendering", false);
    settings.autoStartLaunchHidden = boolean(root, "autoStartLaunchHidden", false);
    const std::string showToken = str(root, "showToken");
    if (!showToken.empty())
        settings.showToken = showToken;

    const Value& identity = root["identity"];
    if (identity.isObject()) {
        settings.identity.privateKey = str(identity, "privateKey");
        settings.identity.publicKey = str(identity, "publicKey");
        settings.identity.certificate = str(identity, "certificate");
        settings.identity.certificateHash = str(identity, "certificateHash");
    }

    for (const Value& item : root["favorites"].toArray()) {
        if (!item.isObject())
            continue;
        FavoriteDevice favorite;
        favorite.id = str(item, "id", uuid());
        favorite.fingerprint = str(item, "fingerprint");
        favorite.ip = str(item, "ip");
        favorite.port = uint16_t(number(item, "port", 53317));
        favorite.protocol = str(item, "protocol", "https");
        favorite.alias = str(item, "alias");
        favorite.customAlias = boolean(item, "customAlias", false);
        if (!favorite.fingerprint.empty())
            settings.favorites.push_back(favorite);
    }

    for (const Value& item : root["history"].toArray()) {
        if (!item.isObject())
            continue;
        HistoryEntry entry;
        entry.id = str(item, "id", uuid());
        entry.fileName = str(item, "fileName");
        entry.fileType = str(item, "fileType", "other");
        entry.path = str(item, "path");
        entry.senderAlias = str(item, "senderAlias");
        entry.fileSize = number(item, "fileSize", 0);
        entry.timestamp = number(item, "timestamp", 0);
        entry.isMessage = boolean(item, "isMessage", false);
        settings.history.push_back(entry);
    }
    return settings;
}

bool Settings::save() const
{
    Value root = Value::object();
    root.insert("alias", alias);
    root.insert("port", int(port));
    root.insert("deviceType", deviceType);
    root.insert("deviceModel", deviceModel);
    root.insert("https", https);
    root.insert("quickSave", quickSave == QuickSaveMode::On ? "on" : quickSave == QuickSaveMode::Favorites ? "favorites" : "off");
    root.insert("receivePin", receivePin);
    root.insert("destinationDir", destinationDir);
    root.insert("saveToHistory", saveToHistory);
    root.insert("verifyChecksums", verifyChecksums);
    root.insert("createChecksums", createChecksums);
    root.insert("shareViaLinkAutoAccept", shareViaLinkAutoAccept);
    root.insert("receiveViaLinkAutoAccept", receiveViaLinkAutoAccept);
    root.insert("minimizeToTray", minimizeToTray);
    root.insert("theme", theme);
    root.insert("colorMode", colorMode);
    root.insert("locale", locale);
    root.insert("enableAnimations", enableAnimations);
    root.insert("autoFinish", autoFinish);
    root.insert("discoveryTimeout", discoveryTimeout);
    root.insert("multicastGroup", multicastGroup);
    Value whitelistValue = Value::Array{};
    for (const std::string& item : networkWhitelist)
        whitelistValue.append(item);
    root.insert("networkWhitelist", whitelistValue);
    root.insert("advancedSettings", advancedSettings);
    root.insert("softwareRendering", softwareRendering);
    root.insert("autoStartLaunchHidden", autoStartLaunchHidden);
    root.insert("showToken", showToken);

    Value identityValue = Value::object();
    identityValue.insert("privateKey", identity.privateKey);
    identityValue.insert("publicKey", identity.publicKey);
    identityValue.insert("certificate", identity.certificate);
    identityValue.insert("certificateHash", identity.certificateHash);
    root.insert("identity", identityValue);

    Value favoritesValue = Value::Array{};
    for (const FavoriteDevice& favorite : favorites) {
        Value item = Value::object();
        item.insert("id", favorite.id);
        item.insert("fingerprint", favorite.fingerprint);
        item.insert("ip", favorite.ip);
        item.insert("port", int(favorite.port));
        item.insert("protocol", favorite.protocol);
        item.insert("alias", favorite.alias);
        item.insert("customAlias", favorite.customAlias);
        favoritesValue.append(item);
    }
    root.insert("favorites", favoritesValue);

    Value historyValue = Value::Array{};
    for (const HistoryEntry& entry : history) {
        Value item = Value::object();
        item.insert("id", entry.id);
        item.insert("fileName", entry.fileName);
        item.insert("fileType", entry.fileType);
        item.insert("path", entry.path);
        item.insert("senderAlias", entry.senderAlias);
        item.insert("fileSize", int64_t(entry.fileSize));
        item.insert("timestamp", int64_t(entry.timestamp));
        item.insert("isMessage", entry.isMessage);
        historyValue.append(item);
    }
    root.insert("history", historyValue);

    return atomicWriteFile(path, root.serialize(true));
}

const FavoriteDevice* Settings::favoriteByFingerprint(const std::string& fingerprint) const
{
    if (fingerprint.empty())
        return nullptr;
    for (const FavoriteDevice& favorite : favorites) {
        if (favorite.fingerprint == fingerprint)
            return &favorite;
    }
    return nullptr;
}

FavoriteDevice* Settings::favoriteByFingerprint(const std::string& fingerprint)
{
    for (FavoriteDevice& favorite : favorites) {
        if (favorite.fingerprint == fingerprint)
            return &favorite;
    }
    return nullptr;
}

void Settings::addFavorite(const FavoriteDevice& device)
{
    if (const FavoriteDevice* existing = favoriteByFingerprint(device.fingerprint)) {
        FavoriteDevice* editable = favoriteByFingerprint(device.fingerprint);
        editable->ip = device.ip;
        editable->port = device.port;
        if (!existing->customAlias)
            editable->alias = device.alias;
    } else {
        FavoriteDevice favorite = device;
        if (favorite.id.empty())
            favorite.id = uuid();
        favorites.push_back(favorite);
    }
    save();
}

void Settings::removeFavorite(const std::string& fingerprint)
{
    std::erase_if(favorites, [&](const FavoriteDevice& f) { return f.fingerprint == fingerprint; });
    save();
}

void Settings::addHistory(HistoryEntry entry)
{
    if (!saveToHistory)
        return;
    if (entry.id.empty())
        entry.id = uuid();
    history.insert(history.begin(), std::move(entry));
    if (history.size() > 30)
        history.resize(30);
    save();
}

void Settings::removeHistory(const std::string& id)
{
    std::erase_if(history, [&](const HistoryEntry& entry) { return entry.id == id; });
    save();
}

void Settings::clearHistory()
{
    history.clear();
    save();
}

std::string Settings::destination() const
{
    return destinationDir.empty() ? downloadsDir() : destinationDir;
}

} // namespace drop
