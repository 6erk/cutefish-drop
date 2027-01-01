// Application state and control flows for Drop.
#pragma once

#include "base/event_loop.h"
#include "base/json.h"
#include "engine.h"
#include "icons.h"
#include "model.h"
#include "notifications.h"
#include "settings.h"
#include "ui/geometry.h"
#include "ui/theme.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace cutefish::base {
struct Subscription;
}

namespace cutefish::ui {
class AboutDialog;
class EventLoop;
class FileChooser;
class Menu;
class StatusItem;
class TextField;
class Toast;
class Window;
}

namespace drop {

class RootView;

struct FileDto
{
    std::string id;
    std::string fileName;
    uint64_t size = 0;
    std::string fileType = "other";
    std::string sha256;
    std::string preview;
    bool hasPreview = false;
};

struct Channel
{
    std::string host;
    uint16_t port = 53317;
    std::string protocol = "http";
    std::string outbound = "untested";
};

struct Device
{
    std::string alias;
    std::string version;
    std::string deviceModel;
    std::string deviceType;
    std::string fingerprint;
    bool download = true;
    std::vector<Channel> channels;
    bool favorite = false;
    bool offline = false; // favorite that discovery has not seen
};

struct SelectedFile
{
    std::string id;
    std::string path;
    std::string name;     // shown name ("folder/relative" for folders)
    std::string fileName; // offered name (uuid.txt for messages)
    uint64_t size = 0;
    std::string fileType = "other";
    bool isMessage = false;
    std::string messageText;
    std::string preview;
    bool hasPreview = false;
    std::string sha256;
    bool hashed = false;
    double hashProgress = 0;
};

enum class TransferStatus {
    Queue,
    Sending,
    Finished,
    Failed,
    Skipped,
};

struct SendFileState
{
    SelectedFile file;
    std::string token;
    bool hasToken = false;
    TransferStatus status = TransferStatus::Queue;
    double progress = 0;
    std::string error;
};

enum class SendStatus {
    Preparing, // hashing checksums
    Waiting,   // waiting for the recipient, PIN prompt
    Sending,
    Finished,
    FinishedWithErrors,
    Declined,
    RecipientBusy,
    TooManyAttempts,
    CanceledBySender,
    CanceledByReceiver,
    Failed,
};

struct SendSession
{
    std::string id;
    std::string requestId; // engine request that created the session
    Device target;
    Channel channel;
    std::vector<SendFileState> files;
    SendStatus status = SendStatus::Preparing;
    bool background = false;
    bool pinTried = false;
    std::string pin;
    std::string error;
    std::string remoteSessionId;
    uint64_t startedAt = 0;
    uint64_t endedAt = 0;
    int hashIndex = -1;
    int uploadIndex = -1;
    double totalSent = 0;
    double lastSampleTime = 0;
    double lastSampleSent = 0;
    double speed = 0;
    bool cancelRequested = false;
    std::string awaitingRequestId;
    bool preparePending = false;
};

struct ReceiveFileState
{
    FileDto dto;
    bool accepted = false;
    TransferStatus status = TransferStatus::Queue;
    double progress = 0;
    std::string path;
    std::string desiredName;
    std::string error;
};

enum class RecvStatus {
    Waiting,
    Sending,
    Finished,
    FinishedWithErrors,
    CanceledBySender,
};

struct ReceiveSession
{
    std::string id;
    std::string ip;
    uint16_t senderPort = 0;
    std::string senderProtocol = "http";
    std::string alias;
    std::string fingerprint;
    std::vector<ReceiveFileState> files;
    RecvStatus status = RecvStatus::Waiting;
    bool messageRequest = false;
    std::string message;
    bool quickSave = false;
    bool webUpload = false;
    std::string destination;
};

enum class Page {
    Receive,
    Send,
    Settings,
};

enum class Overlay {
    None,
    ReceiveRequest,
    ReceiveProgress,
    SendProgress,
    WebShare,
    WebReceive,
    History,
};

struct WebPendingRequest
{
    std::string sessionId;
    std::string ip;
    std::string userAgent;
};

struct WebServedRequest
{
    std::string ip;
    std::string userAgent;
    uint64_t time = 0;
};

struct DropApp
{
public:
    explicit DropApp(cutefish::ui::Window& window);
    ~DropApp();

    void initialize();

    // --- basic accessors -------------------------------------------------
    cutefish::ui::Window& window() { return window_; }
    cutefish::base::EventLoop& loop();
    RootView* root() { return root_; }
    Settings& settings() { return settings_; }
    const Settings& settings() const { return settings_; }
    Page page() const { return page_; }
    Overlay overlay() const { return overlay_; }
    bool isSendHome() const { return page_ == Page::Send && overlay_ == Overlay::None; }
    // Drops work on the main pages and over the history / link-share views.
    bool canAcceptDrop() const
    {
        return overlay_ == Overlay::None || overlay_ == Overlay::History || overlay_ == Overlay::WebShare;
    }
    double scrollOffset() const { return scroll_; }
    void setScroll(double value);
    double maxScroll() const { return maxScroll_; }

    void refresh();       // rebuild everything (layout) and repaint
    void refreshPaint();  // repaint only
    void setPage(Page page);
    void openOverlay(Overlay overlay);
    void closeOverlay();
    void goBack();

    void engineCall(const cutefish::base::json::Value& command);

    // --- selection & send page -------------------------------------------
    void addPaths(const std::vector<std::string>& paths);
    bool addPath(const std::string& path);
    void addUris(const std::vector<std::string>& uris);
    void dropUris(const std::vector<std::string>& uris);
    void addMessage(const std::string& text);
    void pasteClipboard();
    void removeSelection(size_t index);
    void clearSelection();
    void pickFiles();
    void pickFolder();
    void promptMessage();
    void promptManualSend();
    void setSendMode(int mode);
    void startScan();
    void onDeviceClicked(const std::string& fingerprint);
    void sendSelectedTargets();
    void toggleFavorite(const std::string& fingerprint);
    std::vector<Device> devicesForSend() const;
    bool isFavorite(const std::string& fingerprint) const;
    bool isMultiSelected(const std::string& fingerprint) const;
    std::string localIds() const;

    // --- transfer actions -------------------------------------------------
    void startSend(const Device& target);
    void cancelSend(const std::string& sessionId);
    void closeSendProgress();
    SendSession* activeSend();
    const SendSession* activeSend() const;
    void acceptReceive(bool reveal);
    void declineReceive();
    void cancelReceive();
    void closeReceive();
    void openReceiveResult();
    ReceiveSession* currentReceive();

    // --- web share --------------------------------------------------------
    void openWebShare(bool download);
    void closeWeb();
    void acceptWebPending(const std::string& sessionId, bool accept);
    void setWebAutoAccept(bool on);
    void setWebEncryption(bool on);
    void setWebPin(const std::string& pin);
    void promptWebPin();
    void restartWebServer();
    std::vector<std::string> webUrls() const;

    // --- settings ---------------------------------------------------------
    void applyAlias(const std::string& value);
    void applyPort(const std::string& value);
    void applyPin(const std::string& value);
    void setAlias(const std::string& value);
    void promptAlias();
    void promptReceivePin();
    void setThemeMode(const std::string& mode);
    void setColorMode(const std::string& mode);
    void setLocale(const std::string& locale);
    void setDeviceType(const std::string& type);
    void applyDeviceModel(const std::string& value);
    void applyDiscoveryTimeout(const std::string& value);
    void applyMulticast(const std::string& value);
    void setNetworkWhitelist(const std::string& address);
    void toggleHttpsSetting();
    void pickDestination();
    void resetDestination();
    void setQuickSave(QuickSaveMode mode);
    void setAdvancedSettings(bool on);
    void toggleSetting(int which);
    void startServices();
    void restartServices();
    void restartDiscovery();
    void stopServices();
    bool serverNeedsRestart() const;
    void toggleAutoStart();
    void setAutoStartHidden(bool hidden);
    void showAbout();
    void openDonation();
    void openPrivacy();
    void openChangelog();
    void showUrlZoom(const std::string& url);
    void showQrDialog(const std::string& url);
    void afterSelectionChanged();

    // --- history ----------------------------------------------------------
    void openHistoryEntry(size_t index);
    void openHistoryInFolder(size_t index);
    void deleteHistoryEntry(size_t index);
    void confirmClearHistory();
    void clearHistory();
    void showHistoryInfo(size_t index);

    // --- animation --------------------------------------------------------
    void setSpinAngles(double receiveDeg, double scanDeg, double spinnerDeg);
    double receiveSpinDegrees() const { return animReceiveDeg_; }
    double scanSpinDegrees() const { return animScanDeg_; }

    // --- helpers ----------------------------------------------------------
    void copyToClipboard(const std::string& text, const std::string& toastMessage = {});
    void openUri(const std::string& uri);
    void openPath(const std::string& path);
    void toast(const std::string& message, const std::string& actionText = {}, std::function<void()> action = {});
    std::string iconFilePath() const;

    // --- window, tray, single instance ------------------------------------
    void showMainWindow(const std::string& activationToken = {});
    void hideMainWindow();
    void toggleFromTray();
    void showTrayMenu();
    void quit();
    void handleArguments(const std::vector<std::string>& args);
    void activateExternalWindow(const std::string& token);

    // --- settings field access (settings page text fields) ----------------
    cutefish::ui::TextField* aliasField = nullptr;
    cutefish::ui::TextField* portField = nullptr;
    cutefish::ui::TextField* pinField = nullptr;
    cutefish::ui::TextField* modelField = nullptr;
    cutefish::ui::TextField* timeoutField = nullptr;
    cutefish::ui::TextField* multicastField = nullptr;

    // --- state (read by RootView) -----------------------------------------
    Settings settings_;
    std::unique_ptr<Engine> engine_;
    cutefish::ui::Window& window_;
    RootView* root_ = nullptr;

    Page page_ = Page::Receive;
    Overlay overlay_ = Overlay::None;
    double scroll_ = 0;
    double maxScroll_ = 0;

    bool serverRunning_ = false;
    bool serverStarting_ = false;
    uint16_t serverPort_ = 0;
    std::string serverError_;
    std::string runningAlias_;
    uint16_t runningPort_ = 53317;
    bool runningHttps_ = true;
    std::string localIps_; // "#31 #47"
    bool discoveryStarted_ = false;
    bool scanning_ = false;
    bool discoveryMulticastFailed_ = false;
    std::vector<Device> discovered_;

    bool dropActive_ = false;

    int sendMode_ = 0; // 0 single, 1 multiple, 2 link
    std::vector<SelectedFile> selection_;
    std::vector<std::string> multiTargets_;
    std::map<std::string, SendSession> sends_;
    std::string activeSendId_;

    bool hasReceive_ = false;
    ReceiveSession receive_;

    // Web share state.
    int sendModeBeforeLink_ = 0;
    bool webActive_ = false; // the server currently runs in a web mode
    bool webRunning_ = false;
    bool webStarting_ = false;
    bool webHttps_ = false;
    std::string webMode_; // "download" or "upload"
    std::string webError_;
    std::vector<std::string> webFileIds_;
    std::map<std::string, std::string> webFiles_; // file id -> path
    std::string webPin_;
    std::set<std::string> webAccepted_;
    std::vector<WebPendingRequest> webPending_;
    std::vector<WebServedRequest> webServed_;
    int webNotice_ = 0; // used to force repaint of toasts etc.

    // Window state.
    bool windowShown_ = false;
    bool quitting_ = false;

    // Settings page state.
    bool autoStart_ = false;
    bool applyingTheme_ = false;
    cutefish::ui::Theme systemTheme_{};
    int animTimer_ = 0;
    uint64_t animStartMs_ = 0;
    double animReceiveDeg_ = 0;
    double animScanDeg_ = 0;
    double animSpinnerDeg_ = 0;
    bool animating_ = false;
    int autoFinishTimer_ = 0;

    // Helper functions for building a send payload (also used by RootView).
    std::string fileDisplayName(const SelectedFile& file) const;
    std::string selectionSummaryFiles() const;
    std::string selectionSummarySize() const;

private:
    void setupStatusItem();
    void startDiscoveryCmd();
    void sendDiscover();
    void onEngineEvent(const cutefish::base::json::Value& event);
    void onServerEvent(const cutefish::base::json::Value& event);
    void onSecurityContext(const cutefish::base::json::Value& event);
    void startServer(const std::string& webMode, const std::string& webPin, bool https);
    void sendPrepare(const std::string& sessionId);
    void beginHashing(const std::string& sessionId);
    void requestNextHash(const std::string& sessionId);
    void startUploadLoop(const std::string& sessionId);
    void finishSend(const std::string& sessionId);
    void failSend(const std::string& sessionId, SendStatus status, const std::string& error);
    void handleSendEvent(const cutefish::base::json::Value& event);
    SendSession* findSendByRequest(const std::string& requestId);
    void promptPin(const std::string& sessionId);
    void handlePrepareUpload(const cutefish::base::json::Value& event);
    void handleFileUpload(const cutefish::base::json::Value& event);
    void handleFileUploadResult(const cutefish::base::json::Value& event);
    void handleSessionEnd(const std::string& sessionId, const std::string& reason);
    void closeReceiveState();
    void maybeFinishReceive();
    void onQuickSaveFinished();
    void showIncomingNotification();
    void dismissIncomingNotification();
    void reportOutbound(const SendSession& session, const std::string& error, bool failed);
    void updateSelectionPreviews();
    bool materializeMessage(SelectedFile& file);
    void afterServerStartedForWeb();
    Device favoriteAsDevice(const FavoriteDevice& favorite) const;
    void syncMultiTargets();
    void tickAnimation();
    void applyThemeMode();
    void writeAutoStartFile();

    std::unique_ptr<cutefish::ui::Toast> toast_;
    std::unique_ptr<cutefish::ui::StatusItem> statusItem_;
    std::unique_ptr<cutefish::ui::FileChooser> chooser_;
    std::unique_ptr<cutefish::ui::AboutDialog> aboutDialog_;
    std::unique_ptr<cutefish::ui::Menu> trayMenu_;
    std::unique_ptr<cutefish::base::Subscription> themeSubscription_;
    std::unique_ptr<cutefish::base::Subscription> languageSubscription_;
    std::unique_ptr<IncomingNotification> notification_;
    std::string notificationSession_;
    std::string pendingPinSession_;
};

} // namespace drop
