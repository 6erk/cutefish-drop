#include "drop_app.h"

#include "dialogs.h"
#include "i18n.h"
#include "root_view.h"
#include "theme.h"

#include "base/dbus.h"
#include "base/paths.h"
#include "base/process.h"
#include "base/signal.h"
#include "ui/about_dialog.h"
#include "ui/application.h"
#include "ui/dialog_window.h"
#include "ui/clipboard.h"
#include "ui/file_chooser.h"
#include "ui/menu.h"
#include "ui/status_item.h"
#include "ui/text_field.h"
#include "ui/toast.h"
#include "ui/window.h"

#include <algorithm>
#include <arpa/inet.h>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <unistd.h>

using cutefish::base::json::Value;
using namespace cutefish::ui;

namespace drop {

namespace {

constexpr const char* kAppVersion = "2.2";
constexpr uint16_t kDefaultPort = 53317;
constexpr int kDefaultDiscoveryTimeout = 500;
constexpr const char* kDefaultMulticast = "224.0.0.167";

std::string autostartPath()
{
    return cutefish::base::paths::configHome() + "/autostart/cutefish-drop.desktop";
}

uint64_t steadyMs()
{
    using namespace std::chrono;
    return uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

Value jsonObject()
{
    return Value::object();
}

Value jsonArray()
{
    return Value::Array{};
}

std::string eventString(const Value& object, const char* key, const std::string& fallback = {})
{
    return object[key].toString(fallback);
}

uint64_t eventUInt(const Value& object, const char* key, uint64_t fallback = 0)
{
    const Value& value = object[key];
    if (value.isNumber())
        return uint64_t(std::max<double>(0, value.toDouble(double(fallback))));
    return fallback;
}

int eventInt(const Value& object, const char* key, int fallback = 0)
{
    const Value& value = object[key];
    if (value.isNumber())
        return int(value.toDouble(double(fallback)));
    return fallback;
}

double eventDouble(const Value& object, const char* key, double fallback = 0)
{
    const Value& value = object[key];
    if (value.isNumber())
        return value.toDouble(fallback);
    return fallback;
}

// Reads camelCase or snake_case keys.
std::string firstString(const Value& object, std::initializer_list<const char*> keys)
{
    for (const char* key : keys) {
        const Value& value = object[key];
        if (value.isString())
            return value.toString();
    }
    return {};
}

Value fileDtoToJson(const SelectedFile& file)
{
    Value dto = jsonObject();
    dto.insert("id", file.id);
    dto.insert("fileName", file.fileName.empty() ? file.name : file.fileName);
    dto.insert("size", int64_t(file.size));
    dto.insert("fileType", file.fileType);
    if (file.hashed && !file.sha256.empty())
        dto.insert("sha256", file.sha256);
    if (file.hasPreview)
        dto.insert("preview", file.preview);
    return dto;
}

std::string flattenForNotification(const std::string& text, size_t limit = 140)
{
    std::string out;
    bool space = false;
    for (char c : text) {
        if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
            space = !out.empty();
            continue;
        }
        if (space) {
            out.push_back(' ');
            space = false;
        }
        out.push_back(c);
    }
    if (out.size() > limit) {
        out.resize(limit);
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80)
            out.pop_back();
        out += "…";
    }
    return out;
}

std::string sendStatusMessage(SendStatus status, const std::string& error)
{
    switch (status) {
    case SendStatus::Declined:
        return i18n::tr("sendPage.rejected");
    case SendStatus::RecipientBusy:
        return i18n::tr("sendPage.busy");
    case SendStatus::TooManyAttempts:
        return i18n::tr("sendPage.tooManyAttempts");
    case SendStatus::CanceledByReceiver:
        return i18n::tr("progressPage.total.title.canceledReceiver");
    case SendStatus::FinishedWithErrors:
        return i18n::tr("progressPage.total.title.finishedError");
    case SendStatus::Failed:
        return error.empty() ? i18n::tr("general.error") : error;
    default:
        return {};
    }
}

class TrayView final : public View
{
public:
    explicit TrayView(std::function<Color()> colorFor)
        : m_colorFor(std::move(colorFor))
    {
    }

    std::function<void(bool left)> onClick;

    bool acceptsPointer() const override { return true; }

protected:
    void pointerPress(const PointerEvent& event) override
    {
        if (event.button == MouseButton::Left) {
            if (onClick)
                onClick(true);
        } else if (event.button == MouseButton::Right) {
            if (onClick)
                onClick(false);
        }
    }

    void paint(Painter& painter) override
    {
        const RectF bounds = localRect();
        const double size = std::min(bounds.width, bounds.height) - 7;
        if (size <= 4)
            return;
        const RectF rect{(bounds.width - size) / 2, (bounds.height - size) / 2, size, size};
        drawOrbitMark(painter, rect, m_colorFor ? m_colorFor() : Color::rgb(0x323238));
    }

private:
    std::function<Color()> m_colorFor;
};

std::string baseName(const std::string& path)
{
    if (path.empty())
        return {};
    std::string trimmed = path;
    while (trimmed.size() > 1 && trimmed.back() == '/')
        trimmed.pop_back();
    const size_t slash = trimmed.find_last_of('/');
    return slash == std::string::npos ? trimmed : trimmed.substr(slash + 1);
}

std::string hostForUrl(const std::string& address)
{
    return address.find(':') != std::string::npos ? "[" + address + "]" : address;
}

} // namespace

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

DropApp::DropApp(Window& window)
    : settings_(Settings::load())
    , window_(window)
{
    gColorMode = settings_.colorMode;
    window_.setTitle("Drop");
    window_.resize({960, 680});
    window_.setMinimumSize({780, 580});
    window_.setRestoresSize("drop");
    window_.setBackgroundColor(ColorRecipe(palette().windowBg));
    window_.onCloseRequested = [this] {
        if (settings_.minimizeToTray) {
            hideMainWindow();
        } else {
            quit();
        }
    };
    window_.onActiveChanged = [this] { refreshPaint(); };

    toast_ = std::make_unique<Toast>(&window_);

    auto root = std::make_unique<RootView>(this);
    root_ = root.get();
    window_.setContentView(std::move(root));
}

DropApp::~DropApp()
{
    languageSubscription_.reset();
    themeSubscription_.reset();
    dismissIncomingNotification();
    notification_.reset();
    if (engine_) {
        engine_.reset();
        engine_ = nullptr;
    }
}

cutefish::base::EventLoop& DropApp::loop()
{
    return Application::instance()->loop();
}

void DropApp::initialize()
{
    engine_ = std::make_unique<Engine>(loop().handle(), [this](const Value& event) { onEngineEvent(event); });

    if (aliasField) {
        aliasField->onEditingFinished = [this] { applyAlias(aliasField->text()); };
        aliasField->onAccepted = [this] { applyAlias(aliasField->text()); };
    }
    if (portField) {
        portField->onEditingFinished = [this] { applyPort(portField->text()); };
        portField->onAccepted = [this] { applyPort(portField->text()); };
    }
    if (pinField) {
        pinField->onEditingFinished = [this] { applyPin(pinField->text()); };
        pinField->onAccepted = [this] { applyPin(pinField->text()); };
    }
    if (modelField) {
        modelField->onEditingFinished = [this] { applyDeviceModel(modelField->text()); };
        modelField->onAccepted = [this] { applyDeviceModel(modelField->text()); };
    }
    if (timeoutField) {
        timeoutField->onEditingFinished = [this] { applyDiscoveryTimeout(timeoutField->text()); };
        timeoutField->onAccepted = [this] { applyDiscoveryTimeout(timeoutField->text()); };
    }
    if (multicastField) {
        multicastField->onEditingFinished = [this] { applyMulticast(multicastField->text()); };
        multicastField->onAccepted = [this] { applyMulticast(multicastField->text()); };
    }

    // Follow the desktop: theme, accent, fonts, window controls and language.
    systemTheme_ = Theme::current();
    themeSubscription_ = std::make_unique<cutefish::base::Subscription>(
        Theme::changed().connect([this] {
            if (applyingTheme_)
                return;
            systemTheme_ = Theme::current();
            if (settings_.theme != "system") {
                applyThemeMode();
                refresh();
            }
            window_.setBackgroundColor(ColorRecipe(palette().windowBg));
            refreshPaint();
        }));
    if (Application* application = Application::instance()) {
        languageSubscription_ = std::make_unique<cutefish::base::Subscription>(
            application->languageChanged.connect([this] {
                if (!settings_.locale.empty())
                    return;
                if (root_)
                    root_->syncSettingsFields();
                refresh();
            }));
    }
    applyThemeMode();
    autoStart_ = pathIsFile(autostartPath());
    animStartMs_ = steadyMs();
    animTimer_ = loop().startTimer(std::chrono::milliseconds(33), true, [this] { tickAnimation(); });

    setupStatusItem();

    // Load the translated web page texts once.
    if (!settings_.identity.isValid()) {
        Value cmd = jsonObject();
        cmd.insert("command", "generate_security_context");
        engineCall(cmd);
    } else {
        Value cmd = jsonObject();
        cmd.insert("command", "set_identity");
        cmd.insert("private_key", settings_.identity.privateKey);
        cmd.insert("certificate", settings_.identity.certificate);
        cmd.insert("certificate_hash", settings_.identity.certificateHash);
        engineCall(cmd);
        startServices();
    }
    refresh();
}

void DropApp::setupStatusItem()
{
    if (!StatusItem::isSupported())
        return;
    statusItem_ = std::make_unique<StatusItem>();
    statusItem_->setIdentifier("drop");
    statusItem_->setWidth(26);
    auto tray = std::make_unique<TrayView>([this] {
        if (statusItem_ && statusItem_->darkAppearance())
            return Color::rgb(0xFFFFFF);
        return Color::rgb(0x323238);
    });
    TrayView* rawTray = tray.get();
    rawTray->onClick = [this](bool left) {
        if (left)
            toggleFromTray();
        else
            showTrayMenu();
    };
    statusItem_->setContentView(std::move(tray));
    statusItem_->onAppearanceChanged = [rawTray] { rawTray->requestPaint(); };
    statusItem_->onHighlightChanged = [rawTray] { rawTray->requestPaint(); };
    statusItem_->show();
}

void DropApp::refresh()
{
    if (root_)
        root_->refreshAll();
}

void DropApp::refreshPaint()
{
    if (root_)
        root_->refreshPaintOnly();
}

void DropApp::setScroll(double value)
{
    const double clamped = std::clamp(value, 0.0, std::max(0.0, maxScroll_));
    if (clamped == scroll_)
        return;
    scroll_ = clamped;
    if (root_)
        root_->stopScrolling();
    refresh();
}

void DropApp::setPage(Page page)
{
    page_ = page;
    overlay_ = Overlay::None;
    scroll_ = 0;
    if (root_) {
        root_->stopScrolling();
        root_->resetInfoPanel();
    }
    if (page == Page::Settings && root_)
        root_->syncSettingsFields();
    refresh();
    if (page == Page::Send && selection_.empty())
        startScan();
}

void DropApp::openOverlay(Overlay overlay)
{
    overlay_ = overlay;
    scroll_ = 0;
    if (root_) {
        root_->stopScrolling();
        root_->resetInfoPanel();
    }
    refresh();
}

void DropApp::closeOverlay()
{
    overlay_ = Overlay::None;
    scroll_ = 0;
    if (root_) {
        root_->stopScrolling();
        root_->resetInfoPanel();
    }
    refresh();
}

void DropApp::goBack()
{
    if (overlay_ == Overlay::WebShare || overlay_ == Overlay::WebReceive) {
        closeWeb();
        return;
    }
    if (overlay_ == Overlay::ReceiveRequest) {
        declineReceive();
        return;
    }
    if (overlay_ != Overlay::None) {
        overlay_ = Overlay::None;
        scroll_ = 0;
        refresh();
        return;
    }
    if (page_ != Page::Receive) {
        setPage(Page::Receive);
    }
}

void DropApp::engineCall(const Value& command)
{
    if (engine_)
        engine_->call(command);
}

// ---------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------

bool DropApp::addPath(const std::string& path)
{
    if (path.empty() || !pathExists(path))
        return false;
    const std::vector<SelectionInput> inputs = collectPath(path);
    if (inputs.empty())
        return false;
    bool changed = false;
    bool hadMessage = false;
    for (const SelectedFile& file : selection_)
        hadMessage = hadMessage || file.isMessage;
    if (hadMessage) {
        selection_.clear();
        changed = true;
    }
    for (const SelectionInput& input : inputs) {
        bool duplicate = false;
        for (const SelectedFile& file : selection_) {
            if (!file.isMessage && file.path == input.path && file.name == input.name) {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
            continue;
        SelectedFile file;
        file.id = uuid();
        file.path = input.path;
        file.name = input.name;
        file.fileName = input.name;
        file.size = input.size;
        file.fileType = input.type;
        selection_.push_back(std::move(file));
        changed = true;
    }
    if (changed) {
        updateSelectionPreviews();
        if (overlay_ == Overlay::None) {
            // Keep whatever page is open; the caller sets the page.
        }
    }
    return changed;
}

void DropApp::addPaths(const std::vector<std::string>& paths)
{
    bool changed = false;
    for (const std::string& path : paths)
        changed = addPath(path) || changed;
    if (changed) {
        afterSelectionChanged();
        refresh();
    }
}

void DropApp::afterSelectionChanged()
{
    if (sendMode_ == 2 && !selection_.empty()) {
        openWebShare(true);
    }
}

void DropApp::addUris(const std::vector<std::string>& uris)
{
    std::vector<std::string> paths;
    for (const std::string& uri : uris) {
        const std::string path = fileUrlToPath(uri);
        if (!path.empty() && pathExists(path))
            paths.push_back(path);
    }
    if (!paths.empty())
        addPaths(paths);
}

void DropApp::dropUris(const std::vector<std::string>& uris)
{
    std::vector<std::string> paths;
    for (const std::string& uri : uris) {
        const std::string path = fileUrlToPath(uri);
        if (!path.empty() && pathExists(path))
            paths.push_back(path);
    }
    if (paths.empty())
        return;
    // While sharing via link the drop joins the shared files in place.
    if (overlay_ == Overlay::WebShare) {
        addPaths(paths);
        return;
    }
    addPaths(paths);
    if (selection_.empty())
        return;
    page_ = Page::Send;
    if (overlay_ != Overlay::None && overlay_ != Overlay::WebShare)
        overlay_ = Overlay::None;
    scroll_ = 0;
    refresh();
}

void DropApp::updateSelectionPreviews()
{
    const bool single = selection_.size() == 1;
    for (SelectedFile& file : selection_) {
        file.hashed = false;
        file.sha256.clear();
        file.hashProgress = 0;
        if (file.isMessage) {
            materializeMessage(file);
            const bool small = file.size <= 16 * 1024 && file.messageText.size() <= 16 * 1024;
            file.hasPreview = small;
            file.preview = small ? file.messageText : std::string();
            continue;
        }
        file.hasPreview = false;
        file.preview.clear();
        if (single && file.fileType == "text") {
            const auto text = readTextPreview(file.path, 16 * 1024);
            if (text) {
                file.hasPreview = true;
                file.preview = *text;
            }
        }
    }
}

bool DropApp::materializeMessage(SelectedFile& file)
{
    if (!file.path.empty() && pathIsFile(file.path))
        return true;
    if (file.messageText.empty())
        return false;
    const std::string dir = runtimeSubdir() + "/messages";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (file.fileName.empty())
        file.fileName = file.id.empty() ? uuid() + ".txt" : file.id + ".txt";
    file.path = dir + "/" + file.fileName;
    if (!atomicWriteFile(file.path, file.messageText))
        return false;
    file.size = file.messageText.size();
    file.fileType = "text";
    return true;
}

void DropApp::addMessage(const std::string& text)
{
    if (trim(text).empty())
        return;
    SelectedFile file;
    file.id = uuid();
    file.isMessage = true;
    file.messageText = text;
    file.name = text;
    file.fileName = file.id + ".txt";
    file.fileType = "text";
    file.size = text.size();
    file.preview = text;
    file.hasPreview = text.size() <= 16 * 1024;
    materializeMessage(file);
    selection_.clear();
    selection_.push_back(file);
    page_ = Page::Send;
    if (overlay_ != Overlay::None && overlay_ != Overlay::WebShare)
        overlay_ = Overlay::None;
    scroll_ = 0;
    afterSelectionChanged();
    refresh();
}

void DropApp::pasteClipboard()
{
    Clipboard::requestText([this](std::string text) {
        if (trim(text).empty()) {
            toast(i18n::tr("general.noItemInClipboard"));
            return;
        }
        if (text.size() <= 16 * 1024) {
            addMessage(text);
            return;
        }
        // Long clipboard text becomes a plain text file.
        const std::string dir = runtimeSubdir() + "/messages";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        const std::string fileName = uuid() + ".txt";
        const std::string path = dir + "/" + fileName;
        if (!atomicWriteFile(path, text)) {
            toast(i18n::tr("general.error"));
            return;
        }
        SelectedFile file;
        file.id = uuid();
        file.path = path;
        file.name = "Pasted text.txt";
        file.fileName = file.name;
        file.size = text.size();
        file.fileType = "text";
        selection_.clear();
        selection_.push_back(file);
        updateSelectionPreviews();
        page_ = Page::Send;
        if (overlay_ != Overlay::None)
            overlay_ = Overlay::None;
        scroll_ = 0;
        afterSelectionChanged();
        refresh();
    });
}

void DropApp::removeSelection(size_t index)
{
    if (index >= selection_.size())
        return;
    selection_.erase(selection_.begin() + std::ptrdiff_t(index));
    updateSelectionPreviews();
    if (selection_.empty()) {
        if (overlay_ == Overlay::WebShare)
            overlay_ = Overlay::None;
        multiTargets_.clear();
    }
    refresh();
}

void DropApp::clearSelection()
{
    selection_.clear();
    multiTargets_.clear();
    if (overlay_ == Overlay::WebShare)
        overlay_ = Overlay::None;
    refresh();
}

std::string DropApp::fileDisplayName(const SelectedFile& file) const
{
    return file.isMessage ? file.messageText : file.name;
}

std::string DropApp::selectionSummaryFiles() const
{
    return std::to_string(selection_.size());
}

std::string DropApp::selectionSummarySize() const
{
    uint64_t total = 0;
    for (const SelectedFile& file : selection_)
        total += file.size;
    return formatSize(total);
}

void DropApp::pickFiles()
{
    auto chooser = std::make_unique<FileChooser>(&window_);
    chooser->setMode(FileChooser::Mode::OpenFiles);
    chooser->setTitle(i18n::tr("sendTab.picker.file"));
    chooser->setAcceptLabel(i18n::tr("general.add"));
    chooser->setModal(true);
    chooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
        addPaths(paths);
        loop().post([this] { chooser_.reset(); });
    };
    chooser->onRejected = [this] { loop().post([this] { chooser_.reset(); }); };
    chooser->open();
    chooser_ = std::move(chooser);
}

void DropApp::pickFolder()
{
    auto chooser = std::make_unique<FileChooser>(&window_);
    chooser->setMode(FileChooser::Mode::OpenFolder);
    chooser->setTitle(i18n::tr("sendTab.picker.folder"));
    chooser->setAcceptLabel(i18n::tr("general.add"));
    chooser->setModal(true);
    chooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
        addPaths(paths);
        loop().post([this] { chooser_.reset(); });
    };
    chooser->onRejected = [this] { loop().post([this] { chooser_.reset(); }); };
    chooser->open();
    chooser_ = std::move(chooser);
}

void DropApp::promptMessage()
{
    dialogs::promptMultiline(&window_, i18n::tr("sendTab.picker.text"), i18n::tr("sendTab.title"),
                             [this](bool accepted, const std::string& text) {
                                 if (accepted)
                                     addMessage(text);
                             });
}

void DropApp::promptManualSend()
{
    dialogs::promptText(&window_, i18n::tr("sendTab.manualSending"), std::string(), "IP",
                        i18n::tr("general.confirm"), false, std::string(),
                        [this](bool accepted, const std::string& text) {
                            if (!accepted)
                                return;
                            std::string value = trim(text);
                            if (value.empty())
                                return;
                            std::string host = value;
                            uint16_t port = settings_.port ? settings_.port : kDefaultPort;
                            const size_t colon = value.find_last_of(':');
                            if (colon != std::string::npos && value.find(':') == colon) {
                                try {
                                    const int parsed = std::stoi(value.substr(colon + 1));
                                    if (parsed > 0 && parsed <= 65535) {
                                        port = uint16_t(parsed);
                                        host = value.substr(0, colon);
                                    }
                                } catch (...) {
                                }
                            }
                            if (host.empty())
                                return;
                            Device device;
                            device.alias = host;
                            device.version = kAppVersion;
                            device.fingerprint = std::string();
                            Channel channel;
                            channel.host = host;
                            channel.port = port;
                            channel.protocol = settings_.https ? "https" : "http";
                            device.channels.push_back(channel);
                            startSend(device);
                        });
}

void DropApp::setSendMode(int mode)
{
    if (mode < 0 || mode > 2 || mode == sendMode_)
        return;
    if (mode == 2) {
        sendModeBeforeLink_ = sendMode_;
        sendMode_ = 2;
        multiTargets_.clear();
        if (!selection_.empty()) {
            openWebShare(true);
        } else {
            refresh();
        }
        return;
    }
    sendMode_ = mode;
    if (mode != 1)
        multiTargets_.clear();
    refresh();
}

void DropApp::startScan()
{
    if (scanning_)
        return;
    scanning_ = true;
    if (discoveryStarted_) {
        sendDiscover();
    } else if (settings_.identity.isValid()) {
        startDiscoveryCmd();
    }
    refresh();
}

void DropApp::sendDiscover()
{
    Value known = jsonArray();
    for (const Device& device : devicesForSend()) {
        for (const Channel& channel : device.channels) {
            if (channel.host.empty())
                continue;
            Value item = jsonObject();
            item.insert("host", channel.host);
            item.insert("port", int(channel.port));
            item.insert("protocol", channel.protocol);
            known.append(item);
        }
    }
    Value cmd = jsonObject();
    cmd.insert("command", "discover");
    cmd.insert("known", known);
    cmd.insert("grace_ms", 1500);
    engineCall(cmd);
}

Device DropApp::favoriteAsDevice(const FavoriteDevice& favorite) const
{
    Device device;
    device.alias = favorite.alias.empty() ? favorite.ip : favorite.alias;
    device.version = kAppVersion;
    device.fingerprint = favorite.fingerprint;
    device.favorite = true;
    device.offline = true;
    Channel channel;
    channel.host = favorite.ip;
    channel.port = favorite.port ? favorite.port : kDefaultPort;
    channel.protocol = favorite.protocol.empty() ? "https" : favorite.protocol;
    device.channels.push_back(channel);
    return device;
}

std::vector<Device> DropApp::devicesForSend() const
{
    std::map<std::string, Device> merged;
    for (const Device& device : discovered_) {
        if (device.fingerprint.empty() || device.fingerprint == settings_.identity.certificateHash)
            continue;
        merged[device.fingerprint] = device;
    }
    for (const FavoriteDevice& favorite : settings_.favorites) {
        if (favorite.fingerprint.empty())
            continue;
        auto it = merged.find(favorite.fingerprint);
        if (it != merged.end()) {
            it->second.favorite = true;
            it->second.offline = false;
            if (favorite.customAlias && !favorite.alias.empty())
                it->second.alias = favorite.alias;
        } else {
            merged[favorite.fingerprint] = favoriteAsDevice(favorite);
        }
    }
    std::vector<Device> devices;
    devices.reserve(merged.size());
    for (auto& [fingerprint, device] : merged) {
        device.favorite = settings_.favoriteByFingerprint(fingerprint) != nullptr;
        devices.push_back(std::move(device));
    }
    std::sort(devices.begin(), devices.end(), [](const Device& a, const Device& b) {
        if (a.favorite != b.favorite)
            return a.favorite;
        if (a.offline != b.offline)
            return !a.offline;
        return toLower(a.alias) < toLower(b.alias);
    });
    return devices;
}

bool DropApp::isFavorite(const std::string& fingerprint) const
{
    return settings_.favoriteByFingerprint(fingerprint) != nullptr;
}

bool DropApp::isMultiSelected(const std::string& fingerprint) const
{
    return std::find(multiTargets_.begin(), multiTargets_.end(), fingerprint) != multiTargets_.end();
}

std::string DropApp::localIds() const
{
    // At most two short visual IDs (the last IPv4 octet, like #31 #47);
    // the old app showed one per IPv4 address, and more looked cluttered.
    std::vector<std::string> ids;
    for (const std::string& address : localAddresses()) {
        const std::string id = visualId(address);
        if (id.find(':') != std::string::npos || id.empty())
            continue;
        if (std::find(ids.begin(), ids.end(), id) == ids.end())
            ids.push_back(id);
        if (ids.size() >= 2)
            break;
    }
    std::string text;
    for (const std::string& id : ids) {
        if (!text.empty())
            text += " ";
        text += "#" + id;
    }
    return text;
}

void DropApp::onDeviceClicked(const std::string& fingerprint)
{
    std::vector<Device> devices = devicesForSend();
    const Device* found = nullptr;
    for (const Device& device : devices) {
        if (device.fingerprint == fingerprint) {
            found = &device;
            break;
        }
    }
    if (!found)
        return;
    if (sendMode_ == 1) {
        auto it = std::find(multiTargets_.begin(), multiTargets_.end(), fingerprint);
        if (it == multiTargets_.end())
            multiTargets_.push_back(fingerprint);
        else
            multiTargets_.erase(it);
        refresh();
        return;
    }
    startSend(*found);
}

void DropApp::sendSelectedTargets()
{
    if (sendMode_ != 1 || multiTargets_.empty() || selection_.empty())
        return;
    // Snapshot first: startSend() mutates send state and can rebuild the device list.
    std::vector<Device> targets;
    for (const Device& device : devicesForSend()) {
        if (std::find(multiTargets_.begin(), multiTargets_.end(), device.fingerprint) != multiTargets_.end()
            && !device.channels.empty() && !device.channels.front().host.empty())
            targets.push_back(device);
    }
    for (const Device& device : targets)
        startSend(device);
}

void DropApp::toggleFavorite(const std::string& fingerprint)
{
    if (fingerprint.empty())
        return;
    if (settings_.favoriteByFingerprint(fingerprint)) {
        settings_.removeFavorite(fingerprint);
        multiTargets_.erase(std::remove(multiTargets_.begin(), multiTargets_.end(), fingerprint), multiTargets_.end());
        refresh();
        return;
    }
    for (const Device& device : devicesForSend()) {
        if (device.fingerprint != fingerprint)
            continue;
        FavoriteDevice favorite;
        favorite.id = uuid();
        favorite.fingerprint = fingerprint;
        favorite.alias = device.alias;
        favorite.customAlias = false;
        if (!device.channels.empty()) {
            favorite.ip = device.channels.front().host;
            favorite.port = device.channels.front().port;
            favorite.protocol = device.channels.front().protocol;
        }
        settings_.addFavorite(favorite);
        break;
    }
    refresh();
}

// ---------------------------------------------------------------------------
// Send flow
// ---------------------------------------------------------------------------

SendSession* DropApp::activeSend()
{
    auto it = sends_.find(activeSendId_);
    return it == sends_.end() ? nullptr : &it->second;
}

const SendSession* DropApp::activeSend() const
{
    auto it = sends_.find(activeSendId_);
    return it == sends_.end() ? nullptr : &it->second;
}

void DropApp::startSend(const Device& target)
{
    if (selection_.empty())
        return;
    if (target.channels.empty())
        return;
    for (SelectedFile& file : selection_) {
        if (file.isMessage)
            materializeMessage(file);
    }

    SendSession session;
    session.id = uuid();
    session.requestId = session.id + "#prepare";
    session.target = target;
    session.channel = target.channels.front();
    session.background = sendMode_ == 1;
    session.startedAt = nowMs();
    for (const SelectedFile& selected : selection_) {
        SendFileState state;
        state.file = selected;
        state.file.hashed = false;
        state.file.hashProgress = 0;
        state.file.sha256.clear();
        session.files.push_back(std::move(state));
    }
    const std::string id = session.id;
    const bool background = session.background;
    sends_[id] = std::move(session);
    if (!background) {
        activeSendId_ = id;
        overlay_ = Overlay::SendProgress;
        scroll_ = 0;
    }
    refresh();
    beginHashing(id);
}

void DropApp::beginHashing(const std::string& sessionId)
{
    auto it = sends_.find(sessionId);
    if (it == sends_.end())
        return;
    SendSession& session = it->second;
    if (!settings_.createChecksums) {
        for (SendFileState& file : session.files) {
            file.file.hashed = true;
            file.file.hashProgress = 1;
        }
        session.hashIndex = int(session.files.size());
        sendPrepare(sessionId);
        return;
    }
    session.status = SendStatus::Preparing;
    session.hashIndex = 0;
    requestNextHash(sessionId);
}

void DropApp::requestNextHash(const std::string& sessionId)
{
    auto it = sends_.find(sessionId);
    if (it == sends_.end())
        return;
    SendSession& session = it->second;
    if (session.cancelRequested)
        return;
    while (session.hashIndex < int(session.files.size())) {
        SendFileState& state = session.files[std::size_t(session.hashIndex)];
        if (state.file.path.empty() || !pathIsFile(state.file.path)) {
            state.file.hashed = true;
            state.file.hashProgress = 1;
            ++session.hashIndex;
            continue;
        }
        state.file.hashed = false;
        state.file.hashProgress = 0;
        const std::string requestId = session.id + "#hash#" + state.file.id;
        session.awaitingRequestId = requestId;
        Value cmd = jsonObject();
        cmd.insert("command", "hash_file");
        cmd.insert("request_id", requestId);
        cmd.insert("path", state.file.path);
        engineCall(cmd);
        refresh();
        return;
    }
    session.hashIndex = int(session.files.size());
    sendPrepare(sessionId);
}

void DropApp::sendPrepare(const std::string& sessionId)
{
    auto it = sends_.find(sessionId);
    if (it == sends_.end())
        return;
    SendSession& session = it->second;
    if (session.cancelRequested)
        return;
    session.status = SendStatus::Waiting;
    session.awaitingRequestId = session.requestId;
    session.preparePending = true;

    Value info = jsonObject();
    info.insert("alias", settings_.alias);
    info.insert("version", kAppVersion);
    info.insert("deviceModel", settings_.deviceModel);
    info.insert("deviceType", settings_.deviceType);
    info.insert("token", settings_.identity.certificateHash);
    info.insert("port", int(serverPort_ ? serverPort_ : settings_.port));
    info.insert("protocol", settings_.https ? "https" : "http");
    info.insert("hasWebInterface", true);

    Value files = jsonObject();
    for (const SendFileState& state : session.files)
        files.insert(state.file.id, fileDtoToJson(state.file));

    Value payload = jsonObject();
    payload.insert("info", info);
    payload.insert("files", files);

    Value cmd = jsonObject();
    cmd.insert("command", "prepare_upload");
    cmd.insert("request_id", session.requestId);
    cmd.insert("protocol", session.channel.protocol);
    cmd.insert("host", session.channel.host);
    cmd.insert("port", int(session.channel.port));
    if (!session.target.fingerprint.empty())
        cmd.insert("expected_fingerprint", session.target.fingerprint);
    if (!session.pin.empty())
        cmd.insert("pin", session.pin);
    cmd.insert("timeout_ms", 6000);
    cmd.insert("payload", payload);
    engineCall(cmd);
    refresh();
}

void DropApp::reportOutbound(const SendSession& session, const std::string& error, bool failed)
{
    if (session.target.fingerprint.empty())
        return;
    Value channel = jsonObject();
    channel.insert("host", session.channel.host);
    channel.insert("port", int(session.channel.port));
    channel.insert("protocol", session.channel.protocol);
    Value cmd = jsonObject();
    cmd.insert("command", "report_outbound");
    cmd.insert("fingerprint", session.target.fingerprint);
    cmd.insert("channel", channel);
    if (failed)
        cmd.insert("error", error.empty() ? std::string("Unreachable") : error);
    engineCall(cmd);
}

void DropApp::startUploadLoop(const std::string& sessionId)
{
    auto it = sends_.find(sessionId);
    if (it == sends_.end())
        return;
    SendSession& session = it->second;
    if (session.status != SendStatus::Sending || session.cancelRequested)
        return;
    for (int i = 0; i < int(session.files.size()); ++i) {
        SendFileState& state = session.files[std::size_t(i)];
        if (!state.hasToken || state.status != TransferStatus::Queue)
            continue;
        state.status = TransferStatus::Sending;
        state.progress = 0;
        session.uploadIndex = i;
        const std::string requestId = session.id + "#upload#" + state.file.id;
        session.awaitingRequestId = requestId;
        Value cmd = jsonObject();
        cmd.insert("command", "upload_file");
        cmd.insert("request_id", requestId);
        cmd.insert("protocol", session.channel.protocol);
        cmd.insert("host", session.channel.host);
        cmd.insert("port", int(session.channel.port));
        if (!session.target.fingerprint.empty())
            cmd.insert("expected_fingerprint", session.target.fingerprint);
        cmd.insert("session_id", session.remoteSessionId);
        cmd.insert("file_id", state.file.id);
        cmd.insert("token", state.token);
        cmd.insert("path", state.file.path);
        cmd.insert("file_size", int64_t(state.file.size));
        engineCall(cmd);
        refresh();
        return;
    }
    finishSend(sessionId);
}

void DropApp::finishSend(const std::string& sessionId)
{
    auto it = sends_.find(sessionId);
    if (it == sends_.end())
        return;
    SendSession& session = it->second;
    bool anyFailed = false;
    for (SendFileState& state : session.files) {
        if (state.status == TransferStatus::Failed)
            anyFailed = true;
        if (state.status == TransferStatus::Queue)
            state.status = TransferStatus::Skipped;
    }
    session.status = anyFailed ? SendStatus::FinishedWithErrors : SendStatus::Finished;
    session.endedAt = nowMs();
    session.awaitingRequestId.clear();
    const bool background = session.background;
    const bool singleSuccess = !background && session.status == SendStatus::Finished && sendMode_ == 0;
    if (background) {
        const SendStatus status = session.status;
        const std::string error = session.error;
        sends_.erase(it);
        refresh();
        const std::string message = sendStatusMessage(status, error);
        if (!message.empty())
            toast(message);
        return;
    }
    if (singleSuccess) {
        selection_.clear();
        multiTargets_.clear();
    }
    refresh();
}

void DropApp::failSend(const std::string& sessionId, SendStatus status, const std::string& error)
{
    auto it = sends_.find(sessionId);
    if (it == sends_.end())
        return;
    it->second.status = status;
    it->second.error = error;
    it->second.endedAt = nowMs();
    it->second.awaitingRequestId.clear();
    const bool background = it->second.background;
    if (background) {
        sends_.erase(it);
        refresh();
        const std::string message = sendStatusMessage(status, error);
        if (!message.empty())
            toast(message);
        return;
    }
    refresh();
}

SendSession* DropApp::findSendByRequest(const std::string& requestId)
{
    for (auto& [id, session] : sends_) {
        if (requestId.rfind(id + "#", 0) == 0)
            return &session;
    }
    return nullptr;
}

void DropApp::promptPin(const std::string& sessionId)
{
    auto it = sends_.find(sessionId);
    if (it == sends_.end())
        return;
    it->second.status = SendStatus::Waiting;
    const bool invalid = !it->second.pin.empty();
    pendingPinSession_ = sessionId;
    refresh();
    dialogs::promptText(&window_, i18n::tr("dialogs.pin.title"), std::string(), std::string(),
                        i18n::tr("general.confirm"), true,
                        invalid ? i18n::tr("web.invalidPin") : std::string(),
                        [this, sessionId](bool accepted, const std::string& text) {
                            if (pendingPinSession_ == sessionId)
                                pendingPinSession_.clear();
                            auto current = sends_.find(sessionId);
                            if (current == sends_.end())
                                return;
                            if (!accepted) {
                                failSend(sessionId, SendStatus::CanceledBySender, std::string());
                                return;
                            }
                            const std::string pin = trim(text);
                            if (pin.empty()) {
                                promptPin(sessionId);
                                return;
                            }
                            current->second.pin = pin;
                            current->second.preparePending = false;
                            sendPrepare(sessionId);
                        });
}

void DropApp::cancelSend(const std::string& sessionId)
{
    auto it = sends_.find(sessionId);
    if (it == sends_.end())
        return;
    SendSession& session = it->second;
    if (session.status != SendStatus::Preparing && session.status != SendStatus::Waiting
        && session.status != SendStatus::Sending)
        return;
    session.cancelRequested = true;

    // Stop checksum hashing and the pending prepare/upload request.
    Value cancel = jsonObject();
    cancel.insert("command", "cancel_request");
    cancel.insert("request_id", session.id + "#prepare");
    engineCall(cancel);
    if (!session.awaitingRequestId.empty()) {
        Value requestCancel = jsonObject();
        requestCancel.insert("command", "cancel_request");
        requestCancel.insert("request_id", session.awaitingRequestId);
        engineCall(requestCancel);
    }
    for (const SendFileState& state : session.files) {
        if (state.status == TransferStatus::Sending) {
            Value uploadCancel = jsonObject();
            uploadCancel.insert("command", "cancel_request");
            uploadCancel.insert("request_id", session.id + "#upload#" + state.file.id);
            engineCall(uploadCancel);
        }
    }
    if (!session.remoteSessionId.empty()) {
        Value remote = jsonObject();
        remote.insert("command", "cancel_remote");
        remote.insert("protocol", session.channel.protocol);
        remote.insert("host", session.channel.host);
        remote.insert("port", int(session.channel.port));
        remote.insert("session_id", session.remoteSessionId);
        if (!session.target.fingerprint.empty())
            remote.insert("expected_fingerprint", session.target.fingerprint);
        engineCall(remote);
    }
    failSend(sessionId, SendStatus::CanceledBySender, std::string());
}

void DropApp::closeSendProgress()
{
    if (!activeSendId_.empty()) {
        sends_.erase(activeSendId_);
        activeSendId_.clear();
    }
    overlay_ = Overlay::None;
    scroll_ = 0;
    refresh();
}

void DropApp::handleSendEvent(const Value& event)
{
    const std::string name = eventString(event, "event");
    const std::string requestId = eventString(event, "request_id");
    SendSession* found = findSendByRequest(requestId);
    if (!found)
        return;
    const std::string sessionId = found->id;

    if (name == "prepare_upload_result") {
        if (found->cancelRequested)
            return;
        found->preparePending = false;
        found->awaitingRequestId.clear();
        const int statusCode = eventInt(event, "status_code", 0);
        if (statusCode == 204) {
            for (SendFileState& state : found->files)
                state.status = TransferStatus::Skipped;
            finishSend(sessionId);
            return;
        }
        const std::string remoteSession = eventString(event, "session_id");
        if (remoteSession.empty() || statusCode != 200) {
            failSend(sessionId, SendStatus::Failed, "HTTP " + std::to_string(statusCode));
            return;
        }
        found->remoteSessionId = remoteSession;
        const Value& files = event["files"];
        for (SendFileState& state : found->files) {
            const std::string token = files[state.file.id].toString();
            if (!token.empty()) {
                state.token = token;
                state.hasToken = true;
                state.status = TransferStatus::Queue;
            } else {
                state.hasToken = false;
                state.status = TransferStatus::Skipped;
            }
        }
        found->status = SendStatus::Sending;
        found->uploadIndex = -1;
        found->totalSent = 0;
        found->speed = 0;
        found->lastSampleTime = 0;
        found->lastSampleSent = 0;
        found->startedAt = nowMs();
        reportOutbound(*found, std::string(), false);
        refresh();
        startUploadLoop(sessionId);
        return;
    }

    if (name == "prepare_upload_error") {
        if (found->cancelRequested)
            return;
        found->preparePending = false;
        found->awaitingRequestId.clear();
        const std::string kind = eventString(event, "kind");
        const std::string message = eventString(event, "message");
        const int status = eventInt(event, "status", 0);
        if (kind == "cancelled")
            return;
        if (status == 401) {
            reportOutbound(*found, std::string(), false);
            if (found->background) {
                failSend(sessionId, SendStatus::Failed, i18n::tr("web.invalidPin"));
            } else {
                promptPin(sessionId);
            }
            return;
        }
        if (status == 403) {
            reportOutbound(*found, std::string(), false);
            failSend(sessionId, SendStatus::Declined, std::string());
            return;
        }
        if (status == 409) {
            reportOutbound(*found, std::string(), false);
            failSend(sessionId, SendStatus::RecipientBusy, std::string());
            return;
        }
        if (status == 429) {
            reportOutbound(*found, std::string(), false);
            failSend(sessionId, SendStatus::TooManyAttempts, std::string());
            return;
        }
        if (kind == "status") {
            reportOutbound(*found, std::string(), false);
            failSend(sessionId, SendStatus::Failed, message.empty() ? "HTTP " + std::to_string(status) : message);
            return;
        }
        std::string detail = message;
        if (detail.empty())
            detail = i18n::tr("general.error");
        reportOutbound(*found, detail, true);
        failSend(sessionId, SendStatus::Failed, detail);
        return;
    }

    if (name == "upload_progress") {
        const std::string fileId = requestId.substr(sessionId.size() + 8);
        for (SendFileState& state : found->files) {
            if (state.file.id != fileId)
                continue;
            state.progress = std::clamp(eventDouble(event, "progress", state.progress), 0.0, 1.0);
            break;
        }
        double sent = 0;
        for (const SendFileState& state : found->files) {
            if (state.status == TransferStatus::Finished)
                sent += double(state.file.size);
            else if (state.status == TransferStatus::Sending || state.status == TransferStatus::Failed)
                sent += double(state.file.size) * state.progress;
        }
        found->totalSent = sent;
        const double now = double(nowMs());
        if (found->lastSampleTime <= 0) {
            found->lastSampleTime = now;
            found->lastSampleSent = sent;
        } else if (now - found->lastSampleTime >= 400) {
            const double dt = (now - found->lastSampleTime) / 1000.0;
            if (dt > 0) {
                const double instant = std::max(0.0, (sent - double(found->lastSampleSent)) / dt);
                found->speed = found->speed <= 0 ? instant : found->speed * 0.6 + instant * 0.4;
            }
            found->lastSampleTime = now;
            found->lastSampleSent = sent;
        }
        refresh();
        return;
    }

    if (name == "upload_finished") {
        if (found->cancelRequested)
            return;
        const std::string fileId = requestId.substr(sessionId.size() + 8);
        for (SendFileState& state : found->files) {
            if (state.file.id == fileId) {
                state.status = TransferStatus::Finished;
                state.progress = 1;
                break;
            }
        }
        found->awaitingRequestId.clear();
        found->uploadIndex = -1;
        startUploadLoop(sessionId);
        return;
    }

    if (name == "upload_failed") {
        if (found->cancelRequested)
            return;
        const std::string kind = eventString(event, "kind");
        if (kind == "cancelled")
            return;
        const std::string fileId = requestId.substr(sessionId.size() + 8);
        for (SendFileState& state : found->files) {
            if (state.file.id == fileId) {
                state.status = TransferStatus::Failed;
                state.error = eventString(event, "message");
                break;
            }
        }
        found->awaitingRequestId.clear();
        found->uploadIndex = -1;
        startUploadLoop(sessionId);
        return;
    }

    if (name == "hash_progress" || name == "hash_done" || name == "hash_failed") {
        if (found->cancelRequested)
            return;
        const size_t pos = requestId.find("#hash#");
        if (pos == std::string::npos)
            return;
        const std::string fileId = requestId.substr(pos + 6);
        int index = -1;
        for (int i = 0; i < int(found->files.size()); ++i) {
            if (found->files[std::size_t(i)].file.id == fileId) {
                index = i;
                break;
            }
        }
        if (index < 0)
            return;
        SendFileState& state = found->files[std::size_t(index)];
        if (name == "hash_progress") {
            const uint64_t bytes = eventUInt(event, "bytes");
            state.file.hashProgress = state.file.size > 0
                ? std::min(1.0, double(bytes) / double(state.file.size))
                : 0.0;
            refresh();
            return;
        }
        if (name == "hash_done") {
            state.file.sha256 = eventString(event, "hash");
            state.file.hashed = true;
            state.file.hashProgress = 1;
        } else {
            if (eventString(event, "kind") == "cancelled")
                return;
            state.file.hashed = true;
            state.file.hashProgress = 1;
        }
        found->hashIndex = std::max(found->hashIndex, index + 1);
        found->awaitingRequestId.clear();
        requestNextHash(sessionId);
        return;
    }
}

// ---------------------------------------------------------------------------
// Receive flow
// ---------------------------------------------------------------------------

ReceiveSession* DropApp::currentReceive()
{
    return hasReceive_ ? &receive_ : nullptr;
}

void DropApp::showIncomingNotification()
{
    if (!hasReceive_ || receive_.status != RecvStatus::Waiting)
        return;
    dismissIncomingNotification();
    notificationSession_ = receive_.id;
    const std::string alias = receive_.alias.empty() ? std::string("Drop") : receive_.alias;
    std::string summary;
    std::string body;
    if (!receive_.message.empty()) {
        const bool link = startsWith(receive_.message, "http://") || startsWith(receive_.message, "https://");
        summary = alias + " " + i18n::tr(link ? "receivePage.subTitleLink" : "receivePage.subTitleMessage");
        body = flattenForNotification(receive_.message);
    } else {
        summary = alias + " " + i18n::trn("receivePage.subTitle", receive_.files.size());
        int shown = 0;
        for (const ReceiveFileState& file : receive_.files) {
            if (shown >= 3)
                break;
            if (shown > 0)
                body += ", ";
            body += file.dto.fileName;
            ++shown;
        }
        if (int(receive_.files.size()) > shown)
            body += " +" + std::to_string(int(receive_.files.size()) - shown);
        body = flattenForNotification(body);
    }

    cutefish::base::dbus::Connection* bus = Application::instance()->sessionBus();
    const std::string sessionId = receive_.id;
    auto note = IncomingNotification::show(
        bus, summary, body, i18n::tr("general.accept"), i18n::tr("general.decline"), iconFilePath(),
        [this, sessionId](const std::string& action) {
            if (!hasReceive_ || receive_.id != sessionId)
                return;
            if (action == "accept") {
                acceptReceive(true);
            } else if (action == "decline") {
                declineReceive();
            } else if (action == "default") {
                showMainWindow();
            }
        },
        [this, sessionId] {
            if (notificationSession_ == sessionId)
                notificationSession_.clear();
        });
    if (!note) {
        // No banner is possible (quiet mode or no server): raise the window.
        showMainWindow();
        return;
    }
    notification_ = std::move(note);
}

void DropApp::dismissIncomingNotification()
{
    notificationSession_.clear();
    if (!notification_)
        return;
    auto doomed = std::shared_ptr<IncomingNotification>(std::move(notification_));
    loop().post([doomed]() { doomed->close(); });
}

void DropApp::closeReceiveState()
{
    hasReceive_ = false;
    receive_ = ReceiveSession();
}

void DropApp::handlePrepareUpload(const Value& event)
{
    if (autoFinishTimer_) {
        loop().stopTimer(autoFinishTimer_);
        autoFinishTimer_ = 0;
    }
    dismissIncomingNotification();
    if (hasReceive_)
        closeReceiveState();

    ReceiveSession session;
    session.id = eventString(event, "session_id");
    session.ip = eventString(event, "ip");
    const Value& info = event["info"];
    session.alias = firstString(info, {"alias"});
    session.senderPort = uint16_t(eventUInt(info, "port", kDefaultPort));
    session.senderProtocol = firstString(info, {"protocol"});
    if (session.senderProtocol.empty())
        session.senderProtocol = "http";
    session.fingerprint = eventString(event, "sender_fingerprint");
    session.destination = settings_.destination();

    const Value& files = event["files"];
    for (const auto& [key, value] : files.toObject()) {
        ReceiveFileState state;
        state.dto.id = key;
        state.dto.fileName = firstString(value, {"fileName", "file_name"});
        state.dto.size = eventUInt(value, "size");
        state.dto.fileType = firstString(value, {"fileType", "file_type"});
        if (state.dto.fileType.empty())
            state.dto.fileType = "other";
        state.dto.sha256 = firstString(value, {"sha256"});
        if (value["preview"].isString()) {
            state.dto.hasPreview = true;
            state.dto.preview = value["preview"].toString();
        }
        session.files.push_back(std::move(state));
    }
    std::sort(session.files.begin(), session.files.end(),
              [](const ReceiveFileState& a, const ReceiveFileState& b) { return a.dto.fileName < b.dto.fileName; });

    session.messageRequest = session.files.size() == 1 && session.files[0].dto.fileType == "text"
        && session.files[0].dto.hasPreview;
    if (session.messageRequest) {
        const FileDto& dto = session.files[0].dto;
        if (dto.size <= 16 * 1024 && dto.preview.size() <= 16 * 1024 && validUtf8(dto.preview))
            session.message = dto.preview;
    }
    const FavoriteDevice* favorite = settings_.favoriteByFingerprint(session.fingerprint);
    if (favorite && favorite->customAlias && !favorite->alias.empty())
        session.alias = favorite->alias;
    session.webUpload = webActive_ && webMode_ == "upload";
    const QuickSaveMode quickSave = settings_.quickSave;
    session.quickSave = !session.messageRequest
        && (quickSave == QuickSaveMode::On || (quickSave == QuickSaveMode::Favorites && favorite != nullptr)
            || (session.webUpload && settings_.receiveViaLinkAutoAccept));

    hasReceive_ = true;
    receive_ = std::move(session);

    if (receive_.quickSave) {
        Value accept = jsonArray();
        for (ReceiveFileState& file : receive_.files) {
            file.accepted = true;
            accept.append(file.dto.id);
        }
        Value cmd = jsonObject();
        cmd.insert("command", "respond_prepare_upload");
        cmd.insert("accept", accept);
        engineCall(cmd);
        receive_.status = RecvStatus::Sending;
        overlay_ = Overlay::ReceiveProgress;
        scroll_ = 0;
        refresh();
        return;
    }

    if (!receive_.message.empty()) {
        HistoryEntry entry;
        entry.id = receive_.files[0].dto.id;
        entry.fileName = receive_.message;
        entry.fileType = "text";
        entry.senderAlias = receive_.alias;
        entry.fileSize = receive_.files[0].dto.size;
        entry.timestamp = nowMs();
        entry.isMessage = true;
        settings_.addHistory(std::move(entry));
    }

    overlay_ = Overlay::ReceiveRequest;
    scroll_ = 0;
    refresh();

    const bool away = !windowShown_ || window_.isHidden() || !window_.isActive();
    if (away)
        showIncomingNotification();
}

void DropApp::acceptReceive(bool reveal)
{
    if (!hasReceive_)
        return;
    if (receive_.status != RecvStatus::Waiting)
        return;
    dismissIncomingNotification();
    if (reveal)
        showMainWindow();

    if (!receive_.message.empty()) {
        Value accept = jsonArray();
        Value cmd = jsonObject();
        cmd.insert("command", "respond_prepare_upload");
        cmd.insert("accept", accept);
        engineCall(cmd);
        closeReceiveState();
        page_ = Page::Receive;
        overlay_ = (webActive_ && webMode_ == "upload") ? Overlay::WebReceive : Overlay::None;
        scroll_ = 0;
        refresh();
        return;
    }

    Value accept = jsonArray();
    for (ReceiveFileState& file : receive_.files) {
        file.accepted = true;
        accept.append(file.dto.id);
    }
    Value cmd = jsonObject();
    cmd.insert("command", "respond_prepare_upload");
    cmd.insert("accept", accept);
    engineCall(cmd);
    receive_.status = RecvStatus::Sending;
    overlay_ = Overlay::ReceiveProgress;
    scroll_ = 0;
    refresh();
}

void DropApp::declineReceive()
{
    if (!hasReceive_)
        return;
    dismissIncomingNotification();
    if (receive_.status == RecvStatus::Waiting) {
        Value cmd = jsonObject();
        cmd.insert("command", "respond_prepare_upload");
        cmd.insert("accept", Value(nullptr));
        engineCall(cmd);
    }
    closeReceiveState();
    page_ = Page::Receive;
    if (overlay_ == Overlay::ReceiveRequest || overlay_ == Overlay::ReceiveProgress)
        overlay_ = Overlay::None;
    scroll_ = 0;
    refresh();
}

void DropApp::cancelReceive()
{
    if (!hasReceive_)
        return;
    const ReceiveSession session = receive_;
    dismissIncomingNotification();
    Value cancel = jsonObject();
    cancel.insert("command", "cancel_session");
    cancel.insert("session_id", session.id);
    engineCall(cancel);
    if (!session.fingerprint.empty()) {
        Value remote = jsonObject();
        remote.insert("command", "cancel_remote");
        remote.insert("protocol", session.senderProtocol);
        remote.insert("host", session.ip);
        remote.insert("port", int(session.senderPort ? session.senderPort : kDefaultPort));
        remote.insert("session_id", session.id);
        remote.insert("expected_fingerprint", session.fingerprint);
        engineCall(remote);
    }
    closeReceiveState();
    overlay_ = (webActive_ && webMode_ == "upload") ? Overlay::WebReceive : Overlay::None;
    scroll_ = 0;
    refresh();
}

void DropApp::closeReceive()
{
    dismissIncomingNotification();
    if (hasReceive_) {
        if (receive_.status == RecvStatus::Waiting) {
            Value cmd = jsonObject();
            cmd.insert("command", "respond_prepare_upload");
            cmd.insert("accept", Value(nullptr));
            engineCall(cmd);
        }
        closeReceiveState();
    }
    if (overlay_ == Overlay::ReceiveRequest || overlay_ == Overlay::ReceiveProgress)
        overlay_ = (webActive_ && webMode_ == "upload") ? Overlay::WebReceive : Overlay::None;
    scroll_ = 0;
    refresh();
}

void DropApp::openReceiveResult()
{
    if (!hasReceive_)
        return;
    for (const ReceiveFileState& file : receive_.files) {
        if (file.status == TransferStatus::Finished && !file.path.empty() && pathIsFile(file.path)) {
            openPath(file.path);
            return;
        }
    }
    openPath(receive_.destination);
}

void DropApp::maybeFinishReceive()
{
    if (!hasReceive_)
        return;
    if (receive_.status != RecvStatus::Sending && receive_.status != RecvStatus::FinishedWithErrors)
        return;
    int pending = 0;
    int failed = 0;
    for (const ReceiveFileState& file : receive_.files) {
        if (!file.accepted)
            continue;
        if (file.status == TransferStatus::Queue || file.status == TransferStatus::Sending)
            ++pending;
        else if (file.status == TransferStatus::Failed)
            ++failed;
    }
    if (pending > 0)
        return;
    if (failed > 0) {
        receive_.status = RecvStatus::FinishedWithErrors;
        refresh();
        return;
    }
    receive_.status = RecvStatus::Finished;
    if (receive_.quickSave) {
        std::string firstPath;
        std::string display;
        int count = 0;
        for (const ReceiveFileState& file : receive_.files) {
            if (file.status != TransferStatus::Finished)
                continue;
            ++count;
            if (firstPath.empty())
                firstPath = file.path;
            if (display.empty())
                display = baseName(file.desiredName);
        }
        const std::string destination = receive_.destination;
        if (count > 1)
            display = i18n::tr("general.files") + " (" + std::to_string(count) + ")";
        const std::string message = i18n::tr("general.finished") + (display.empty() ? std::string() : ": " + display);
        closeReceiveState();
        overlay_ = (webActive_ && webMode_ == "upload") ? Overlay::WebReceive : Overlay::None;
        scroll_ = 0;
        refresh();
        toast(message, i18n::tr("general.open"), [this, firstPath, destination] {
            openPath(firstPath.empty() ? destination : firstPath);
        });
        return;
    }
    if (settings_.autoFinish) {
        if (autoFinishTimer_) {
            loop().stopTimer(autoFinishTimer_);
            autoFinishTimer_ = 0;
        }
        const std::string sessionId = receive_.id;
        autoFinishTimer_ = loop().startTimer(std::chrono::seconds(3), false, [this, sessionId] {
            autoFinishTimer_ = 0;
            if (hasReceive_ && receive_.id == sessionId && overlay_ == Overlay::ReceiveProgress)
                closeReceive();
        });
    }
    refresh();
}

void DropApp::handleFileUpload(const Value& event)
{
    const std::string sessionId = eventString(event, "session_id");
    const std::string fileId = eventString(event, "file_id");
    auto reject = [&](const std::string& error) {
        Value cmd = jsonObject();
        cmd.insert("command", "fail_file_upload");
        cmd.insert("session_id", sessionId);
        cmd.insert("file_id", fileId);
        engineCall(cmd);
        (void)error;
    };
    if (!hasReceive_ || receive_.id != sessionId
        || (receive_.status != RecvStatus::Sending && receive_.status != RecvStatus::FinishedWithErrors)) {
        reject("No active session");
        return;
    }
    ReceiveFileState* target = nullptr;
    for (ReceiveFileState& file : receive_.files) {
        if (file.dto.id == fileId) {
            target = &file;
            break;
        }
    }
    if (!target || !target->accepted || target->status == TransferStatus::Sending
        || target->status == TransferStatus::Finished) {
        reject("Unexpected file");
        return;
    }
    const Value& dto = event["file"];
    if (dto.isObject()) {
        const std::string incomingName = firstString(dto, {"fileName", "file_name"});
        if (!incomingName.empty())
            target->dto.fileName = incomingName;
        const uint64_t incomingSize = eventUInt(dto, "size", target->dto.size);
        target->dto.size = incomingSize;
    }
    target->desiredName = target->dto.fileName;
    if (target->desiredName.empty() || sanitizeRelative(target->desiredName).empty()) {
        target->status = TransferStatus::Failed;
        target->error = i18n::tr("general.error");
        reject("Invalid file name");
        maybeFinishReceive();
        refresh();
        return;
    }
    const std::string path = uniqueSavePath(receive_.destination, target->desiredName);
    if (path.empty()) {
        target->status = TransferStatus::Failed;
        target->error = i18n::tr("general.error");
        reject("Cannot create file");
        maybeFinishReceive();
        refresh();
        return;
    }
    target->path = path;
    target->status = TransferStatus::Sending;
    target->progress = 0;
    Value cmd = jsonObject();
    cmd.insert("command", "respond_file_upload");
    cmd.insert("session_id", sessionId);
    cmd.insert("file_id", fileId);
    cmd.insert("path", path);
    cmd.insert("file_size", int64_t(target->dto.size));
    engineCall(cmd);
    refresh();
}

void DropApp::handleFileUploadResult(const Value& event)
{
    const std::string sessionId = eventString(event, "session_id");
    const std::string fileId = eventString(event, "file_id");
    if (!hasReceive_ || receive_.id != sessionId)
        return;
    ReceiveFileState* target = nullptr;
    for (ReceiveFileState& file : receive_.files) {
        if (file.dto.id == fileId) {
            target = &file;
            break;
        }
    }
    if (!target)
        return;
    const Value& errorValue = event["error"];
    if (errorValue.isString() && !errorValue.toString().empty()) {
        target->status = TransferStatus::Failed;
        target->error = errorValue.toString();
        maybeFinishReceive();
        refresh();
        return;
    }
    target->status = TransferStatus::Finished;
    target->progress = 1;
    const std::string path = eventString(event, "path", target->path);
    if (!path.empty())
        target->path = path;
    HistoryEntry entry;
    entry.id = fileId;
    entry.fileName = target->desiredName;
    entry.fileType = target->dto.fileType;
    entry.path = target->path;
    entry.senderAlias = receive_.alias.empty() ? std::string("Drop") : receive_.alias;
    entry.fileSize = target->dto.size;
    entry.timestamp = nowMs();
    entry.isMessage = false;
    settings_.addHistory(std::move(entry));
    maybeFinishReceive();
    refresh();
}

void DropApp::handleSessionEnd(const std::string& sessionId, const std::string& reason)
{
    if (!hasReceive_ || receive_.id != sessionId)
        return;
    if (reason == "cancelled") {
        dismissIncomingNotification();
        receive_.status = RecvStatus::CanceledBySender;
        for (ReceiveFileState& file : receive_.files) {
            if (file.status == TransferStatus::Sending || file.status == TransferStatus::Queue)
                file.status = TransferStatus::Failed;
        }
        refresh();
    }
}

// ---------------------------------------------------------------------------
// Web share
// ---------------------------------------------------------------------------

std::vector<std::string> DropApp::webUrls() const
{
    std::vector<std::string> urls;
    const uint16_t port = serverPort_ ? serverPort_ : settings_.port;
    const std::string protocol = webHttps_ ? "https" : "http";
    for (const std::string& address : localAddresses()) {
        std::string url = protocol + "://" + hostForUrl(address) + ":" + std::to_string(port);
        urls.push_back(url);
    }
    return urls;
}

void DropApp::openWebShare(bool download)
{
    if (download) {
        if (selection_.empty()) {
            toast(i18n::tr("sendTab.placeItems"));
            return;
        }
        webFiles_.clear();
        webFileIds_.clear();
        for (SelectedFile& file : selection_) {
            if (file.isMessage)
                materializeMessage(file);
            if (file.path.empty())
                continue;
            webFiles_[file.id] = file.path;
            webFileIds_.push_back(file.id);
        }
        if (webFiles_.empty()) {
            toast(i18n::tr("general.error"));
            return;
        }
        sendMode_ = 2;
        webMode_ = "download";
        overlay_ = Overlay::WebShare;
        page_ = Page::Send;
    } else {
        webMode_ = "upload";
        overlay_ = Overlay::WebReceive;
        page_ = Page::Receive;
    }
    webPin_ = settings_.receivePin;
    webHttps_ = false; // the old app starts the web page with plain http
    webActive_ = false;
    webRunning_ = false;
    webStarting_ = true;
    webError_.clear();
    webPending_.clear();
    webAccepted_.clear();
    webServed_.clear();
    scroll_ = 0;
    if (root_)
        root_->stopScrolling();
    refresh();
    startServer(webMode_, webPin_, webHttps_);
}

void DropApp::closeWeb()
{
    const bool wasDownload = overlay_ == Overlay::WebShare;
    overlay_ = Overlay::None;
    if (wasDownload)
        sendMode_ = sendModeBeforeLink_;
    scroll_ = 0;
    if (root_)
        root_->stopScrolling();
    restartServices();
}

void DropApp::setWebEncryption(bool on)
{
    if (webHttps_ == on)
        return;
    webHttps_ = on;
    restartWebServer();
}

void DropApp::setWebPin(const std::string& pin)
{
    if (webPin_ == pin)
        return;
    webPin_ = pin;
    restartWebServer();
}

void DropApp::promptWebPin()
{
    if (!webPin_.empty()) {
        setWebPin(std::string());
        return;
    }
    std::string alphabet = "abcdefghjkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::string generated;
    std::random_device device;
    std::mt19937 rng(device());
    std::uniform_int_distribution<size_t> pick(0, alphabet.size() - 1);
    for (int i = 0; i < 6; ++i)
        generated.push_back(alphabet[pick(rng)]);
    dialogs::promptText(&window_, i18n::tr("dialogs.pin.title"), generated, std::string(), i18n::tr("general.confirm"),
                        false, std::string(), [this](bool accepted, const std::string& text) {
                            if (!accepted)
                                return;
                            const std::string pin = trim(text);
                            if (pin.empty())
                                return;
                            setWebPin(pin);
                        });
}

void DropApp::restartWebServer()
{
    if (overlay_ != Overlay::WebShare && overlay_ != Overlay::WebReceive)
        return;
    webActive_ = false;
    webRunning_ = false;
    webStarting_ = true;
    webError_.clear();
    webPending_.clear();
    webAccepted_.clear();
    webServed_.clear();
    refresh();
    startServer(webMode_, webPin_, webHttps_);
}

void DropApp::acceptWebPending(const std::string& sessionId, bool accept)
{
    Value cmd = jsonObject();
    cmd.insert("command", "respond_prepare_download");
    cmd.insert("session_id", sessionId);
    cmd.insert("accept", accept);
    engineCall(cmd);
    if (accept)
        webAccepted_.insert(sessionId);
    std::erase_if(webPending_, [&](const WebPendingRequest& request) { return request.sessionId == sessionId; });
    refresh();
}

void DropApp::setWebAutoAccept(bool on)
{
    if (overlay_ == Overlay::WebShare) {
        settings_.shareViaLinkAutoAccept = on;
        settings_.save();
        if (on) {
            for (const WebPendingRequest& request : webPending_) {
                Value cmd = jsonObject();
                cmd.insert("command", "respond_prepare_download");
                cmd.insert("session_id", request.sessionId);
                cmd.insert("accept", true);
                engineCall(cmd);
                webAccepted_.insert(request.sessionId);
            }
            webPending_.clear();
        }
    } else if (overlay_ == Overlay::WebReceive) {
        settings_.receiveViaLinkAutoAccept = on;
        settings_.save();
    }
    refresh();
}

// ---------------------------------------------------------------------------
// Server and discovery
// ---------------------------------------------------------------------------

void DropApp::startServer(const std::string& webMode, const std::string& webPin, bool https)
{
    Value cmd = jsonObject();
    cmd.insert("command", "start_server");
    cmd.insert("port", int(settings_.port));
    cmd.insert("alias", settings_.alias);
    cmd.insert("version", kAppVersion);
    cmd.insert("fingerprint", settings_.identity.certificateHash);
    if (!settings_.receivePin.empty())
        cmd.insert("pin", settings_.receivePin);
    cmd.insert("verify_checksums", settings_.verifyChecksums);
    cmd.insert("device_model", settings_.deviceModel);
    cmd.insert("device_type", settings_.deviceType);
    if (webMode.empty()) {
        runningAlias_ = settings_.alias;
        runningPort_ = settings_.port;
        runningHttps_ = https;
    }
    if (https) {
        Value tls = jsonObject();
        tls.insert("cert", settings_.identity.certificate);
        tls.insert("private_key", settings_.identity.privateKey);
        cmd.insert("tls", tls);
    } else {
        cmd.insert("tls", Value(nullptr));
    }
    if (!settings_.showToken.empty())
        cmd.insert("show_token", settings_.showToken);

    Value web = jsonObject();
    if (webMode == "download") {
        web.insert("mode", "download");
        web.insert("pin", webPin);
        Value files = jsonObject();
        for (const std::string& id : webFileIds_) {
            for (const SelectedFile& file : selection_) {
                if (file.id == id) {
                    files.insert(id, fileDtoToJson(file));
                    break;
                }
            }
        }
        web.insert("files", files);
    } else if (webMode == "upload") {
        web.insert("mode", "upload");
        web.insert("pin", webPin);
    } else {
        web.insert("mode", "disabled");
    }
    Value i18n = jsonObject();
    i18n.insert("waiting", drop::i18n::tr("web.waiting"));
    i18n.insert("enterPin", drop::i18n::tr("web.enterPin"));
    i18n.insert("invalidPin", drop::i18n::tr("web.invalidPin"));
    i18n.insert("tooManyAttempts", drop::i18n::tr("web.tooManyAttempts"));
    i18n.insert("rejected", drop::i18n::tr("web.rejected"));
    i18n.insert("uploadRejected", drop::i18n::tr("sendPage.rejected"));
    i18n.insert("busy", drop::i18n::tr("sendPage.busy"));
    i18n.insert("dropHint", drop::i18n::tr("sendTab.placeItems"));
    i18n.insert("files", drop::i18n::tr("web.files"));
    i18n.insert("fileName", drop::i18n::tr("web.fileName"));
    i18n.insert("size", drop::i18n::tr("web.size"));
    web.insert("i18n", i18n);
    cmd.insert("web", web);
    engineCall(cmd);
}

void DropApp::startDiscoveryCmd()
{
    Value cmd = jsonObject();
    cmd.insert("command", "start_discovery");
    cmd.insert("alias", settings_.alias);
    cmd.insert("version", kAppVersion);
    cmd.insert("fingerprint", settings_.identity.certificateHash);
    cmd.insert("device_model", settings_.deviceModel);
    cmd.insert("device_type", settings_.deviceType);
    cmd.insert("port", int(settings_.port));
    cmd.insert("protocol", settings_.https ? "https" : "http");
    cmd.insert("download", true);
    cmd.insert("cert_pem", settings_.identity.certificate);
    cmd.insert("private_key_pem", settings_.identity.privateKey);
    cmd.insert("timeout_ms", settings_.discoveryTimeout > 0 ? settings_.discoveryTimeout : kDefaultDiscoveryTimeout);
    cmd.insert("answer", true);
    // An empty whitelist would exclude every interface; omit it for "All".
    if (!settings_.networkWhitelist.empty()) {
        Value whitelist = jsonArray();
        for (const std::string& item : settings_.networkWhitelist)
            whitelist.append(item);
        cmd.insert("whitelist", whitelist);
    }
    if (!settings_.multicastGroup.empty() && settings_.multicastGroup != kDefaultMulticast)
        cmd.insert("multicast_group", settings_.multicastGroup);
    discoveryStarted_ = false;
    discoveryMulticastFailed_ = false;
    engineCall(cmd);
}

void DropApp::startServices()
{
    serverStarting_ = true;
    serverError_.clear();
    webActive_ = false;
    webRunning_ = false;
    startServer("disabled", std::string(), settings_.https);
    startDiscoveryCmd();
    refresh();
}

void DropApp::stopServices()
{
    Value stopServer = jsonObject();
    stopServer.insert("command", "stop_server");
    engineCall(stopServer);
    Value stopDiscovery = jsonObject();
    stopDiscovery.insert("command", "stop_discovery");
    engineCall(stopDiscovery);
    serverRunning_ = false;
    serverStarting_ = false;
    discoveryStarted_ = false;
    localIps_.clear();
    refresh();
}

void DropApp::restartDiscovery()
{
    startDiscoveryCmd();
    refresh();
}

bool DropApp::serverNeedsRestart() const
{
    return serverRunning_
        && (runningAlias_ != settings_.alias || runningPort_ != settings_.port || runningHttps_ != settings_.https);
}

void DropApp::restartServices()
{
    webActive_ = false;
    webRunning_ = false;
    webStarting_ = false;
    webMode_.clear();
    webError_.clear();
    webPending_.clear();
    webAccepted_.clear();
    webServed_.clear();
    webFiles_.clear();
    webFileIds_.clear();
    if (overlay_ == Overlay::WebShare || overlay_ == Overlay::WebReceive) {
        if (overlay_ == Overlay::WebShare)
            sendMode_ = sendModeBeforeLink_;
        overlay_ = Overlay::None;
        scroll_ = 0;
    }
    serverRunning_ = false;
    startServices();
}

void DropApp::onSecurityContext(const Value& event)
{
    settings_.identity.privateKey = eventString(event, "private_key");
    settings_.identity.publicKey = eventString(event, "public_key");
    settings_.identity.certificate = eventString(event, "certificate");
    settings_.identity.certificateHash = eventString(event, "certificate_hash");
    settings_.save();
    Value cmd = jsonObject();
    cmd.insert("command", "set_identity");
    cmd.insert("private_key", settings_.identity.privateKey);
    cmd.insert("certificate", settings_.identity.certificate);
    cmd.insert("certificate_hash", settings_.identity.certificateHash);
    engineCall(cmd);
    startServices();
}

void DropApp::afterServerStartedForWeb()
{
    webStarting_ = false;
    webError_.clear();
    if (!webMode_.empty()) {
        webActive_ = true;
        webRunning_ = true;
    }
}

void DropApp::onServerEvent(const Value& event)
{
    const std::string name = eventString(event, "event");
    if (name == "server_started") {
        serverRunning_ = true;
        serverStarting_ = false;
        serverError_.clear();
        serverPort_ = uint16_t(eventUInt(event, "port", settings_.port));
        localIps_ = localIds();
        if (webStarting_)
            afterServerStartedForWeb();
        refresh();
        return;
    }
    if (name == "server_start_failed") {
        serverRunning_ = false;
        serverStarting_ = false;
        serverError_ = eventString(event, "error");
        if (webStarting_) {
            webStarting_ = false;
            webActive_ = false;
            webRunning_ = false;
            webError_ = serverError_;
        } else {
            toast(serverError_);
        }
        refresh();
        return;
    }
    if (name == "server_stopped") {
        serverRunning_ = false;
        refresh();
        return;
    }
    if (name == "listener_failed") {
        serverRunning_ = false;
        const std::string error = eventString(event, "error");
        if (webActive_ || webStarting_) {
            webRunning_ = false;
            webActive_ = false;
            webError_ = error;
        } else {
            toast(error);
        }
        refresh();
        return;
    }
    if (name == "register") {
        const Value& info = event["info"];
        const std::string fingerprint = firstString(info, {"token", "fingerprint"});
        if (fingerprint.empty() || fingerprint == settings_.identity.certificateHash)
            return;
        Value device = jsonObject();
        device.insert("alias", firstString(info, {"alias"}));
        device.insert("version", firstString(info, {"version"}));
        device.insert("device_model", firstString(info, {"deviceModel", "device_model"}));
        device.insert("device_type", firstString(info, {"deviceType", "device_type"}));
        device.insert("fingerprint", fingerprint);
        device.insert("host", eventString(event, "ip"));
        device.insert("port", int(eventUInt(info, "port", kDefaultPort)));
        std::string protocol = firstString(info, {"protocol"});
        device.insert("protocol", protocol.empty() ? "http" : protocol);
        device.insert("download", true);
        Value cmd = jsonObject();
        cmd.insert("command", "observe_inbound");
        cmd.insert("device", device);
        engineCall(cmd);
        return;
    }
    if (name == "prepare_upload") {
        handlePrepareUpload(event);
        return;
    }
    if (name == "file_upload") {
        handleFileUpload(event);
        return;
    }
    if (name == "file_upload_progress") {
        if (!hasReceive_ || receive_.id != eventString(event, "session_id"))
            return;
        const std::string fileId = eventString(event, "file_id");
        for (ReceiveFileState& file : receive_.files) {
            if (file.dto.id == fileId) {
                file.progress = std::clamp(eventDouble(event, "progress", file.progress), 0.0, 1.0);
                break;
            }
        }
        refresh();
        return;
    }
    if (name == "file_upload_result") {
        handleFileUploadResult(event);
        return;
    }
    if (name == "session_end") {
        handleSessionEnd(eventString(event, "session_id"), eventString(event, "reason"));
        return;
    }
    if (name == "prepare_upload_aborted") {
        const std::string sessionId = eventString(event, "session_id");
        if (hasReceive_ && receive_.id == sessionId && receive_.status == RecvStatus::Waiting) {
            dismissIncomingNotification();
            receive_.status = RecvStatus::CanceledBySender;
            refresh();
        }
        return;
    }
    if (name == "cancel_received") {
        const std::string ip = eventString(event, "ip");
        const std::string remoteSession = eventString(event, "session_id");
        for (auto& [id, session] : sends_) {
            if (session.remoteSessionId == remoteSession && session.target.channels.front().host == ip
                && session.status == SendStatus::Sending && !session.cancelRequested) {
                session.cancelRequested = true;
                const std::string sessionId = id;
                Value cancel = jsonObject();
                cancel.insert("command", "cancel_request");
                cancel.insert("request_id", sessionId + "#prepare");
                engineCall(cancel);
                for (const SendFileState& state : session.files) {
                    if (state.status == TransferStatus::Sending) {
                        Value uploadCancel = jsonObject();
                        uploadCancel.insert("command", "cancel_request");
                        uploadCancel.insert("request_id", sessionId + "#upload#" + state.file.id);
                        engineCall(uploadCancel);
                    }
                }
                failSend(sessionId, SendStatus::CanceledByReceiver, std::string());
                break;
            }
        }
        return;
    }
    if (name == "web_prepare_download") {
        if (webMode_ != "download") {
            Value decline = jsonObject();
            decline.insert("command", "respond_prepare_download");
            decline.insert("session_id", eventString(event, "session_id"));
            decline.insert("accept", false);
            engineCall(decline);
            return;
        }
        const std::string sessionId = eventString(event, "session_id");
        const std::string ip = eventString(event, "ip");
        const std::string userAgent = eventString(event, "user_agent");
        WebServedRequest served;
        served.ip = ip;
        served.userAgent = userAgent;
        served.time = nowMs();
        webServed_.push_back(served);
        if (settings_.shareViaLinkAutoAccept) {
            Value cmd = jsonObject();
            cmd.insert("command", "respond_prepare_download");
            cmd.insert("session_id", sessionId);
            cmd.insert("accept", true);
            engineCall(cmd);
            webAccepted_.insert(sessionId);
        } else {
            webPending_.push_back({sessionId, ip, userAgent});
        }
        refresh();
        return;
    }
    if (name == "web_file_download") {
        const std::string sessionId = eventString(event, "session_id");
        const std::string fileId = eventString(event, "file_id");
        auto path = webFiles_.find(fileId);
        if (path != webFiles_.end() && webAccepted_.count(sessionId)) {
            Value cmd = jsonObject();
            cmd.insert("command", "respond_file_download");
            cmd.insert("session_id", sessionId);
            cmd.insert("file_id", fileId);
            cmd.insert("path", path->second);
            engineCall(cmd);
        } else {
            Value cmd = jsonObject();
            cmd.insert("command", "fail_file_download");
            cmd.insert("session_id", sessionId);
            cmd.insert("file_id", fileId);
            engineCall(cmd);
        }
        return;
    }
    if (name == "show") {
        showMainWindow();
        const Value& args = event["args"];
        if (args.isArray()) {
            std::vector<std::string> list;
            for (const Value& item : args.toArray()) {
                if (item.isString())
                    list.push_back(item.toString());
            }
            if (!list.empty())
                handleArguments(list);
        }
        return;
    }
}

void DropApp::onEngineEvent(const Value& event)
{
    const std::string name = eventString(event, "event");
    if (name == "security_context") {
        onSecurityContext(event);
        return;
    }
    if (name == "security_context_failed" || name == "engine_error") {
        toast(eventString(event, "message", i18n::tr("general.error")));
        return;
    }
    if (name == "server_started" || name == "server_start_failed" || name == "server_stopped"
        || name == "listener_failed" || name == "register" || name == "prepare_upload" || name == "file_upload"
        || name == "file_upload_progress" || name == "file_upload_result" || name == "session_end"
        || name == "prepare_upload_aborted" || name == "cancel_received" || name == "web_prepare_download"
        || name == "web_file_download" || name == "show") {
        onServerEvent(event);
        return;
    }
    if (name.rfind("prepare_upload_", 0) == 0 || name.rfind("upload_", 0) == 0 || name.rfind("hash_", 0) == 0
        || name == "cancel_remote_result") {
        handleSendEvent(event);
        return;
    }
    if (name == "discovery_started") {
        discoveryStarted_ = true;
        const std::string multicastError = eventString(event, "multicast_error");
        discoveryMulticastFailed_ = !multicastError.empty();
        Value announce = jsonObject();
        announce.insert("command", "announce");
        engineCall(announce);
        if (scanning_)
            sendDiscover();
        refresh();
        return;
    }
    if (name == "discovery_device") {
        const Value& value = event["device"];
        Device device;
        device.alias = firstString(value, {"alias"});
        device.version = firstString(value, {"version"});
        device.deviceModel = firstString(value, {"device_model", "deviceModel"});
        device.deviceType = firstString(value, {"device_type", "deviceType"});
        device.fingerprint = firstString(value, {"fingerprint"});
        device.download = value["download"].isBool() ? value["download"].toBool() : true;
        if (device.fingerprint.empty() || device.fingerprint == settings_.identity.certificateHash)
            return;
        for (const Value& channelValue : value["channels"].toArray()) {
            Channel channel;
            channel.host = firstString(channelValue, {"host"});
            channel.port = uint16_t(eventUInt(channelValue, "port", kDefaultPort));
            channel.protocol = firstString(channelValue, {"protocol"});
            if (channel.protocol.empty())
                channel.protocol = "http";
            channel.outbound = firstString(channelValue, {"outbound"});
            if (!channel.host.empty())
                device.channels.push_back(channel);
        }
        device.favorite = isFavorite(device.fingerprint);
        bool replaced = false;
        for (Device& existing : discovered_) {
            if (existing.fingerprint == device.fingerprint) {
                existing = device;
                replaced = true;
                break;
            }
        }
        if (!replaced)
            discovered_.push_back(device);
        refresh();
        return;
    }
    if (name == "discovery_unreachable" || name == "discovery_multicast_failed") {
        if (name == "discovery_multicast_failed")
            discoveryMulticastFailed_ = true;
        return;
    }
    if (name == "discover_finished") {
        scanning_ = false;
        refresh();
        return;
    }
    if (name == "discovery_stopped") {
        discoveryStarted_ = false;
        return;
    }
}

// ---------------------------------------------------------------------------
// Settings actions
// ---------------------------------------------------------------------------

void DropApp::applyAlias(const std::string& value)
{
    setAlias(value);
}

void DropApp::setAlias(const std::string& value)
{
    const std::string alias = trim(value);
    if (alias.empty() || alias == settings_.alias) {
        if (root_)
            root_->syncSettingsFields();
        return;
    }
    // Like the old app: saved now, the server picks it up on its restart.
    settings_.alias = alias;
    settings_.save();
    if (root_)
        root_->syncSettingsFields();
    refresh();
}

void DropApp::promptAlias()
{
    dialogs::promptText(&window_, i18n::tr("settingsTab.network.alias"), settings_.alias, std::string(),
                        i18n::tr("general.confirm"), false, std::string(), [this](bool accepted, const std::string& text) {
                            if (accepted)
                                setAlias(text);
                        });
}

void DropApp::applyPort(const std::string& value)
{
    const std::string text = trim(value);
    long port = 0;
    try {
        size_t used = 0;
        port = std::stol(text, &used);
        if (used != text.size())
            port = 0;
    } catch (...) {
        port = 0;
    }
    if (port <= 0 || port > 65535 || uint16_t(port) == settings_.port) {
        if (root_)
            root_->syncSettingsFields();
        return;
    }
    settings_.port = uint16_t(port);
    settings_.save();
    if (root_)
        root_->syncSettingsFields();
    refresh();
}

void DropApp::applyPin(const std::string& value)
{
    const std::string pin = trim(value);
    if (pin == settings_.receivePin) {
        if (root_)
            root_->syncSettingsFields();
        return;
    }
    settings_.receivePin = pin;
    settings_.save();
    if (root_)
        root_->syncSettingsFields();
    restartServices();
}

void DropApp::promptReceivePin()
{
    if (!settings_.receivePin.empty()) {
        settings_.receivePin.clear();
        settings_.save();
        if (root_)
            root_->syncSettingsFields();
        restartServices();
        return;
    }
    dialogs::promptText(&window_, i18n::tr("dialogs.pin.title"), std::string(), std::string(),
                        i18n::tr("general.confirm"), false, std::string(), [this](bool accepted, const std::string& text) {
                            if (!accepted)
                                return;
                            const std::string pin = trim(text);
                            if (pin.empty())
                                return;
                            settings_.receivePin = pin;
                            settings_.save();
                            if (root_)
                                root_->syncSettingsFields();
                            restartServices();
                        });
}

void DropApp::setThemeMode(const std::string& mode)
{
    if (mode != "system" && mode != "light" && mode != "dark")
        return;
    if (settings_.theme == mode)
        return;
    settings_.theme = mode;
    settings_.save();
    applyThemeMode();
    refresh();
}

void DropApp::setColorMode(const std::string& mode)
{
    if (mode != "system" && mode != "drop" && mode != "oled")
        return;
    settings_.colorMode = mode;
    if (mode == "oled")
        settings_.theme = "dark";
    settings_.save();
    applyThemeMode();
    refresh();
}

void DropApp::setLocale(const std::string& locale)
{
    const std::string value = locale == "system" ? std::string() : locale;
    if (settings_.locale == value)
        return;
    settings_.locale = value;
    settings_.save();
    i18n::init(settings_.locale);
    if (root_)
        root_->syncSettingsFields();
    refresh();
}

void DropApp::applyThemeMode()
{
    gColorMode = settings_.colorMode;
    cutefish::ui::Theme target = systemTheme_;
    if (settings_.theme == "dark")
        target.darkMode = true;
    else if (settings_.theme == "light")
        target.darkMode = false;
    const bool differs = target.darkMode != Theme::current().darkMode
        || target.fontFamily != Theme::current().fontFamily || settings_.theme == "system";
    if (differs) {
        applyingTheme_ = true;
        Theme::setCurrent(target);
        applyingTheme_ = false;
    }
    window_.setBackgroundColor(ColorRecipe(palette().windowBg));
}

void DropApp::setDeviceType(const std::string& type)
{
    static const char* types[] = {"mobile", "desktop", "web", "headless", "server"};
    if (std::find_if(std::begin(types), std::end(types), [&](const char* item) { return type == item; }) == std::end(types))
        return;
    if (settings_.deviceType == type)
        return;
    settings_.deviceType = type;
    settings_.save();
    restartDiscovery();
}

void DropApp::applyDeviceModel(const std::string& value)
{
    const std::string model = trim(value);
    if (model == settings_.deviceModel) {
        if (root_)
            root_->syncSettingsFields();
        return;
    }
    settings_.deviceModel = model;
    settings_.save();
    if (root_)
        root_->syncSettingsFields();
    restartDiscovery();
}

void DropApp::applyDiscoveryTimeout(const std::string& value)
{
    const std::string text = trim(value);
    long timeout = 0;
    try {
        size_t used = 0;
        timeout = std::stol(text, &used);
        if (used != text.size())
            timeout = 0;
    } catch (...) {
        timeout = 0;
    }
    if (timeout < 50 || timeout > 60000) {
        if (root_)
            root_->syncSettingsFields();
        return;
    }
    if (int(timeout) == settings_.discoveryTimeout) {
        if (root_)
            root_->syncSettingsFields();
        return;
    }
    settings_.discoveryTimeout = int(timeout);
    settings_.save();
    if (root_)
        root_->syncSettingsFields();
    restartDiscovery();
}

void DropApp::applyMulticast(const std::string& value)
{
    const std::string group = trim(value);
    struct in_addr address {};
    bool valid = inet_pton(AF_INET, group.c_str(), &address) == 1 && (ntohl(address.s_addr) >> 24) >= 224
        && (ntohl(address.s_addr) >> 24) <= 239;
    if (!valid || group == settings_.multicastGroup) {
        if (root_)
            root_->syncSettingsFields();
        return;
    }
    settings_.multicastGroup = group;
    settings_.save();
    if (root_)
        root_->syncSettingsFields();
    restartDiscovery();
}

void DropApp::setNetworkWhitelist(const std::string& address)
{
    settings_.networkWhitelist.clear();
    if (!address.empty())
        settings_.networkWhitelist.push_back(address);
    settings_.save();
    restartDiscovery();
}

void DropApp::toggleHttpsSetting()
{
    const bool old = settings_.https;
    settings_.https = !settings_.https;
    settings_.save();
    refresh();
    if (old && !settings_.https) {
        dialogs::message(&window_, i18n::tr("dialogs.encryptionDisabledNotice.title"),
                         i18n::tr("dialogs.encryptionDisabledNotice.content"));
    }
}

void DropApp::pickDestination()
{
    auto chooser = std::make_unique<FileChooser>(&window_);
    chooser->setMode(FileChooser::Mode::OpenFolder);
    chooser->setTitle(i18n::tr("settingsTab.receive.destination"));
    chooser->setAcceptLabel(i18n::tr("general.confirm"));
    chooser->setCurrentFolder(settings_.destination());
    chooser->setModal(true);
    chooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
        if (!paths.empty()) {
            settings_.destinationDir = paths.front();
            settings_.save();
            refresh();
        }
        loop().post([this] { chooser_.reset(); });
    };
    chooser->onRejected = [this] { loop().post([this] { chooser_.reset(); }); };
    chooser->open();
    chooser_ = std::move(chooser);
}

void DropApp::resetDestination()
{
    if (settings_.destinationDir.empty())
        return;
    settings_.destinationDir.clear();
    settings_.save();
    refresh();
}

void DropApp::setQuickSave(QuickSaveMode mode)
{
    settings_.quickSave = mode;
    settings_.save();
    refresh();
}

void DropApp::setAdvancedSettings(bool on)
{
    if (settings_.advancedSettings == on)
        return;
    settings_.advancedSettings = on;
    settings_.save();
    refresh();
}

void DropApp::toggleSetting(int which)
{
    switch (which) {
    case 0:
        settings_.verifyChecksums = !settings_.verifyChecksums;
        settings_.save();
        restartServices();
        break;
    case 1:
        settings_.saveToHistory = !settings_.saveToHistory;
        settings_.save();
        refresh();
        break;
    case 2:
        settings_.receiveViaLinkAutoAccept = !settings_.receiveViaLinkAutoAccept;
        settings_.save();
        refresh();
        break;
    case 3:
        settings_.shareViaLinkAutoAccept = !settings_.shareViaLinkAutoAccept;
        settings_.save();
        refresh();
        break;
    case 4:
        settings_.createChecksums = !settings_.createChecksums;
        settings_.save();
        refresh();
        break;
    case 5:
        toggleHttpsSetting();
        break;
    case 6:
        settings_.minimizeToTray = !settings_.minimizeToTray;
        settings_.save();
        refresh();
        break;
    case 7:
        settings_.enableAnimations = !settings_.enableAnimations;
        settings_.save();
        if (!settings_.enableAnimations) {
            animReceiveDeg_ = animScanDeg_ = animSpinnerDeg_ = 0;
            animating_ = false;
            if (root_)
                root_->setSpinAngles(0, 0, 0);
        }
        refresh();
        break;
    case 8:
        settings_.autoFinish = !settings_.autoFinish;
        settings_.save();
        refresh();
        break;
    case 9:
        setAdvancedSettings(!settings_.advancedSettings);
        break;
    case 10:
        settings_.softwareRendering = !settings_.softwareRendering;
        settings_.save();
        refresh();
        break;
    default:
        break;
    }
}

void DropApp::toggleAutoStart()
{
    autoStart_ = !autoStart_;
    if (autoStart_) {
        writeAutoStartFile();
    } else {
        std::error_code ec;
        std::filesystem::remove(autostartPath(), ec);
    }
    refresh();
}

void DropApp::setAutoStartHidden(bool hidden)
{
    if (settings_.autoStartLaunchHidden == hidden)
        return;
    settings_.autoStartLaunchHidden = hidden;
    settings_.save();
    if (autoStart_)
        writeAutoStartFile();
    refresh();
}

void DropApp::writeAutoStartFile()
{
    const std::string path = autostartPath();
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::string executable;
    char buffer[4096];
    const ssize_t length = ::readlink("/proc/self/exe", buffer, sizeof buffer - 1);
    if (length > 0) {
        buffer[length] = 0;
        executable = buffer;
    } else {
        executable = "cutefish-drop";
    }
    if (executable.find(' ') != std::string::npos)
        executable = "\"" + executable + "\"";
    std::string entry = "[Desktop Entry]\nType=Application\nName=Drop\nComment=Share files and messages with nearby devices\nExec="
        + executable + (settings_.autoStartLaunchHidden ? " --hidden" : "")
        + "\nIcon=cutefish-drop\nTerminal=false\nX-GNOME-Autostart-enabled=true\n";
    atomicWriteFile(path, entry);
}

void DropApp::tickAnimation()
{
    const bool animations = settings_.enableAnimations;
    const bool spinReceive = animations && serverRunning_ && page_ == Page::Receive && overlay_ == Overlay::None;
    const bool spinScan = animations && scanning_ && page_ == Page::Send && overlay_ == Overlay::None;
    const bool spinLoading = (overlay_ == Overlay::WebShare || overlay_ == Overlay::WebReceive) && webStarting_
        && !webRunning_;
    const bool need = spinReceive || spinScan || spinLoading;
    if (!need) {
        if (animating_) {
            animating_ = false;
            animReceiveDeg_ = animScanDeg_ = animSpinnerDeg_ = 0;
            if (root_)
                root_->setSpinAngles(0, 0, 0);
        }
        return;
    }
    const double elapsed = double(steadyMs() - animStartMs_) / 1000.0;
    animating_ = true;
    animReceiveDeg_ = spinReceive ? std::fmod(elapsed, 15.0) / 15.0 * 360.0 : 0.0;
    animScanDeg_ = spinScan ? -std::fmod(elapsed, 2.0) / 2.0 * 360.0 : 0.0;
    animSpinnerDeg_ = spinLoading ? std::fmod(elapsed, 1.3) / 1.3 * 360.0 : 0.0;
    if (root_)
        root_->setSpinAngles(animReceiveDeg_, animScanDeg_, animSpinnerDeg_);
}

void DropApp::setSpinAngles(double receiveDeg, double scanDeg, double spinnerDeg)
{
    animReceiveDeg_ = receiveDeg;
    animScanDeg_ = scanDeg;
    animSpinnerDeg_ = spinnerDeg;
    if (root_)
        root_->setSpinAngles(receiveDeg, scanDeg, spinnerDeg);
}

void DropApp::showAbout()
{
    if (!aboutDialog_) {
        aboutDialog_ = std::make_unique<AboutDialog>(&window_);
        aboutDialog_->setName("Drop");
        aboutDialog_->setDescription("Share files with nearby devices.");
        aboutDialog_->setIconSource(iconFilePath());
        aboutDialog_->setLink("https://localsend.org");
    }
    aboutDialog_->show();
}

std::string DropApp::iconFilePath() const
{
    std::vector<std::string> candidates;
    if (const char* env = std::getenv("DROP_DATA_DIR"); env && *env)
        candidates.push_back(std::string(env) + "/icons/cutefish-drop.png");
#ifdef DROP_SOURCE_DATA_DIR
    candidates.push_back(std::string(DROP_SOURCE_DATA_DIR) + "/icons/cutefish-drop.png");
#endif
    char exe[4096];
    const ssize_t length = ::readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (length > 0) {
        exe[length] = 0;
        candidates.push_back((std::filesystem::path(exe).parent_path() / ".." / "share" / "cutefish-drop" / "icons"
                              / "cutefish-drop.png")
                                 .lexically_normal()
                                 .string());
    }
    candidates.push_back("/usr/share/icons/hicolor/512x512/apps/cutefish-drop.png");
    candidates.push_back("/usr/share/cutefish-drop/icons/cutefish-drop.png");
    for (const std::string& candidate : candidates) {
        if (pathIsFile(candidate))
            return candidate;
    }
    return "cutefish-drop";
}

// ---------------------------------------------------------------------------
// History, clipboard, opening
// ---------------------------------------------------------------------------

void DropApp::openHistoryEntry(size_t index)
{
    if (index >= settings_.history.size())
        return;
    const HistoryEntry entry = settings_.history[index];
    if (entry.isMessage) {
        copyToClipboard(entry.fileName, i18n::tr("general.copiedToClipboard"));
        return;
    }
    if (!entry.path.empty() && pathExists(entry.path))
        openPath(entry.path);
    else
        toast(i18n::tr("general.error"));
}

void DropApp::openHistoryInFolder(size_t index)
{
    if (index >= settings_.history.size())
        return;
    const HistoryEntry& entry = settings_.history[index];
    const std::filesystem::path parent = std::filesystem::path(entry.path).parent_path();
    openPath(parent.empty() ? settings_.destination() : parent.string());
}

void DropApp::deleteHistoryEntry(size_t index)
{
    if (index >= settings_.history.size())
        return;
    settings_.removeHistory(settings_.history[index].id);
    refresh();
}

void DropApp::confirmClearHistory()
{
    if (settings_.history.empty())
        return;
    dialogs::confirm(&window_, i18n::tr("dialogs.historyClearDialog.title"),
                     i18n::tr("dialogs.historyClearDialog.content"), i18n::tr("general.delete"), true,
                     [this] { clearHistory(); });
}

void DropApp::clearHistory()
{
    settings_.clearHistory();
    refresh();
}

void DropApp::showHistoryInfo(size_t index)
{
    if (index >= settings_.history.size())
        return;
    const HistoryEntry& entry = settings_.history[index];
    std::string body;
    if (!entry.isMessage) {
        body += i18n::tr("dialogs.fileInfo.fileName") + " " + entry.fileName + "\n";
        body += i18n::tr("dialogs.fileInfo.path") + " " + entry.path + "\n";
    }
    body += i18n::tr("dialogs.fileInfo.size") + " " + formatSize(entry.fileSize) + "\n";
    body += i18n::tr("dialogs.fileInfo.sender") + " " + entry.senderAlias + "\n";
    body += i18n::tr("dialogs.fileInfo.time") + " " + formatTimestamp(entry.timestamp);
    if (entry.isMessage)
        body += "\n\n" + entry.fileName;
    dialogs::message(&window_, i18n::tr("dialogs.fileInfo.title"), body);
}

void DropApp::openDonation()
{
    openUri("https://localsend.org/donate");
}

void DropApp::openPrivacy()
{
    openUri("https://localsend.org/privacy");
}

void DropApp::openChangelog()
{
    openUri("https://github.com/6erk/cutefish-drop/releases");
}

void DropApp::showUrlZoom(const std::string& url)
{
    std::string body = url;
    if (!webPin_.empty())
        body += "\n\n" + webPin_;
    dialogs::message(&window_, i18n::tr("dialogs.zoom.title"), body, 22, true);
}

void DropApp::showQrDialog(const std::string& url)
{
    std::string data = url;
    if (!webPin_.empty())
        data += "/?pin=" + encodeQueryComponent(webPin_);
    dialogs::qrCode(&window_, data, url, webPin_);
}

void DropApp::copyToClipboard(const std::string& text, const std::string& toastMessage)
{
    if (text.empty())
        return;
    Clipboard::setText(text);
    if (!toastMessage.empty())
        toast(toastMessage);
}

void DropApp::openUri(const std::string& uri)
{
    if (uri.empty())
        return;
    cutefish::base::Process::startDetached("xdg-open", {uri});
}

void DropApp::openPath(const std::string& path)
{
    if (path.empty())
        return;
    if (!pathExists(path)) {
        toast(i18n::tr("general.error"));
        return;
    }
    cutefish::base::Process::startDetached("xdg-open", {path});
}

void DropApp::toast(const std::string& message, const std::string& actionText, std::function<void()> action)
{
    if (!toast_ || message.empty())
        return;
    toast_->show(message, Toast::Normal, actionText, std::move(action));
}

// ---------------------------------------------------------------------------
// Window, tray, arguments
// ---------------------------------------------------------------------------

void DropApp::showMainWindow(const std::string& activationToken)
{
    windowShown_ = true;
    if (window_.isHidden())
        window_.show();
    if (!activationToken.empty()) {
        window_.activate(activationToken);
    } else {
        window_.activate();
        activateExternalWindow(std::string());
    }
    refresh();
}

void DropApp::hideMainWindow()
{
    windowShown_ = false;
    window_.hideApplication();
}

void DropApp::toggleFromTray()
{
    if (windowShown_ && window_.isActive() && !window_.isHidden())
        hideMainWindow();
    else
        showMainWindow();
}

void DropApp::showTrayMenu()
{
    if (!trayMenu_) {
        trayMenu_ = std::make_unique<Menu>();
        trayMenu_->addItem(i18n::tr("tray.open"), [this] { showMainWindow(); });
        trayMenu_->addSeparator();
        trayMenu_->addItem(i18n::tr("tray.close"), [this] { quit(); });
    }
    if (statusItem_)
        trayMenu_->popupAt(&statusItem_->window(), {0, 0});
    else
        trayMenu_->popup(&window_, {0, 0});
}

void DropApp::quit()
{
    if (quitting_)
        return;
    quitting_ = true;
    dismissIncomingNotification();
    Application::instance()->quit(0);
}

void DropApp::activateExternalWindow(const std::string&)
{
    cutefish::base::dbus::Connection* bus = Application::instance()->sessionBus();
    if (!bus)
        return;
    using namespace cutefish::base::dbus;
    Proxy debug(bus, "org.cutefish.WindowDebug1", "/org/cutefish/WindowDebug1", "org.cutefish.WindowDebug1");
    debug.setTimeout(std::chrono::milliseconds(800));
    const Reply reply = debug.call("ListWindows");
    if (reply.isError())
        return;
    const auto jsonText = reply.value<std::string>(0);
    if (!jsonText)
        return;
    const auto parsed = Value::parse(*jsonText);
    if (!parsed || !parsed->isArray())
        return;
    uint64_t windowId = 0;
    for (const Value& item : parsed->toArray()) {
        if (!item.isObject())
            continue;
        const std::string role = item["role"].toString();
        const std::string appId = item["appId"].toString();
        if (role == "normal" && (appId == "org.cutefish.drop" || appId == "cutefish-drop")) {
            // The compositor sends the window id as a decimal string; accept
            // a number too in case the debug service changes shape.
            const Value& idValue = item["id"];
            if (idValue.isString()) {
                try {
                    windowId = std::stoull(idValue.toString());
                } catch (...) {
                    windowId = 0;
                }
            } else if (idValue.isNumber()) {
                windowId = uint64_t(idValue.toDouble());
            }
            if (windowId != 0)
                break;
        }
    }
    if (windowId == 0)
        return;
    (void)debug.call("RestoreWindow", windowId);
    (void)debug.call("ActivateWindow", windowId);
}

void DropApp::handleArguments(const std::vector<std::string>& args)
{
    bool addedFiles = false;
    bool addedMessage = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "-t" || arg == "--text") {
            if (i + 1 < args.size()) {
                addMessage(args[++i]);
                addedMessage = true;
            }
            continue;
        }
        if (arg.empty() || arg.front() == '-')
            continue;
        if (addPath(arg)) {
            addedFiles = true;
        }
    }
    if (addedFiles) {
        updateSelectionPreviews();
        page_ = Page::Send;
        // Do not hide an incoming request or transfer that is in progress.
        if (overlay_ != Overlay::ReceiveRequest && overlay_ != Overlay::ReceiveProgress)
            overlay_ = Overlay::None;
        scroll_ = 0;
        afterSelectionChanged();
        refresh();
    }
    (void)addedMessage;
}

} // namespace drop
