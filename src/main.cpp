#include "drop_app.h"
#include "i18n.h"
#include "icons.h"
#include "settings.h"
#include "theme.h"

#include "base/dbus.h"
#include "ui/application.h"
#include "ui/window.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace cutefish;

int main(int argc, char** argv)
{
    const bool headless = std::getenv("DROP_HEADLESS") != nullptr;
    // Settings that must be known before the toolkit starts: locale (first
    // frame) and software rendering (chosen EGL driver for this process).
    const drop::Settings earlySettings = drop::Settings::load();
    if (earlySettings.softwareRendering)
        setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
    drop::gColorMode = earlySettings.colorMode;
    ui::Application app(argc, argv, headless ? ui::Application::Platform::Headless : ui::Application::Platform::Wayland);
    app.setApplicationId("org.cutefish.drop");
    drop::i18n::init(earlySettings.locale);
    drop::registerGlyphs();

    std::vector<std::string> arguments(app.arguments().begin(), app.arguments().end());
    if (!arguments.empty())
        arguments.erase(arguments.begin()); // program name
    const bool startHidden = std::find(arguments.begin(), arguments.end(), std::string("--hidden")) != arguments.end();

    base::dbus::Connection* bus = headless ? nullptr : app.sessionBus();
    std::function<void(const std::vector<std::string>&, const std::string&)> openHandler;
    std::function<void()> quitHandler;
    std::unique_ptr<base::dbus::Object> serviceObject;
    std::unique_ptr<base::dbus::Object> instanceObject;

    if (bus) {
        // The object goes up before the name, so a second launch that finds
        // the name always finds someone to raise.
        serviceObject = std::make_unique<base::dbus::Object>(bus, "/org/cutefish/Drop", "org.cutefish.Drop");
        serviceObject->addMethod(
            "open",
            [&openHandler](const std::vector<std::string>& paths, const std::string& activationToken) {
                if (openHandler)
                    openHandler(paths, activationToken);
            },
            base::dbus::ArgumentNames{{"paths", "activationToken"}, {}});
        serviceObject->publish();
        if (!bus->requestName("org.cutefish.Drop")) {
            base::dbus::Proxy running(bus, "org.cutefish.Drop", "/org/cutefish/Drop", "org.cutefish.Drop");
            running.setTimeout(std::chrono::seconds(3));
            if (!running.call("open", arguments, app.takeActivationToken()).isError())
                return 0;
        }
        instanceObject = std::make_unique<base::dbus::Object>(bus, "/org/cutefish/Application",
                                                              "org.cutefish.Application");
        instanceObject->addProperty("AppId", [] { return std::string("cutefish-drop"); });
        instanceObject->addProperty("ShowsInDock", [] { return true; });
        instanceObject->addMethod(
            "Launch",
            [&openHandler](const std::vector<std::string>& paths, const std::string& activationToken) {
                if (openHandler)
                    openHandler(paths, activationToken);
            },
            base::dbus::ArgumentNames{{"paths", "activationToken"}, {}});
        instanceObject->addMethod("Quit", [&quitHandler] {
            if (quitHandler)
                quitHandler();
        });
        instanceObject->publish();
        bus->requestName("org.cutefish.Application.cutefish_drop");
    }

    ui::Window window;
    drop::DropApp dropApp(window);
    window.show();
    dropApp.initialize();
    if (startHidden)
        dropApp.hideMainWindow();

    openHandler = [&dropApp](const std::vector<std::string>& paths, const std::string& activationToken) {
        dropApp.showMainWindow(activationToken);
        if (!paths.empty())
            dropApp.handleArguments(paths);
    };
    quitHandler = [&dropApp] { dropApp.quit(); };

    if (!arguments.empty())
        dropApp.handleArguments(arguments);

    return app.run();
}
