// User settings, favorites and receive history, stored as JSON.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace drop {

struct SecurityIdentity
{
    std::string privateKey;
    std::string publicKey;
    std::string certificate;
    std::string certificateHash;

    bool isValid() const { return !privateKey.empty() && !certificate.empty() && !certificateHash.empty(); }
};

struct FavoriteDevice
{
    std::string id;
    std::string fingerprint;
    std::string ip;
    uint16_t port = 53317;
    std::string protocol = "https";
    std::string alias;
    bool customAlias = false;
};

struct HistoryEntry
{
    std::string id;
    std::string fileName; // message content when isMessage
    std::string fileType;
    std::string path;
    std::string senderAlias;
    uint64_t fileSize = 0;
    uint64_t timestamp = 0; // milliseconds since the epoch, UTC
    bool isMessage = false;
};

enum class QuickSaveMode {
    Off,
    Favorites,
    On,
};

struct Settings
{
    std::string alias;
    uint16_t port = 53317;
    std::string deviceType = "desktop";
    std::string deviceModel = "Linux";
    bool https = true;
    QuickSaveMode quickSave = QuickSaveMode::Off;
    std::string receivePin;
    std::string destinationDir;
    bool saveToHistory = true;
    bool verifyChecksums = true;
    bool createChecksums = true;
    bool shareViaLinkAutoAccept = false;
    bool receiveViaLinkAutoAccept = false;
    bool minimizeToTray = true;
    std::string theme = "system";    // system, light, dark
    std::string colorMode = "drop";  // system, drop, oled
    std::string locale;              // empty: follow the system language
    bool enableAnimations = true;
    bool autoFinish = false;
    int discoveryTimeout = 500;
    std::string multicastGroup = "224.0.0.167";
    std::vector<std::string> networkWhitelist; // empty: all interfaces
    bool advancedSettings = false;
    bool softwareRendering = false;
    bool autoStartLaunchHidden = false;

    std::string showToken;
    SecurityIdentity identity;
    std::vector<FavoriteDevice> favorites;
    std::vector<HistoryEntry> history;

    std::string path;

    static Settings load();
    bool save() const;

    const FavoriteDevice* favoriteByFingerprint(const std::string& fingerprint) const;
    FavoriteDevice* favoriteByFingerprint(const std::string& fingerprint);
    void addFavorite(const FavoriteDevice& device);
    void removeFavorite(const std::string& fingerprint);
    void addHistory(HistoryEntry entry);
    void removeHistory(const std::string& id);
    void clearHistory();

    std::string destination() const;
};

} // namespace drop
