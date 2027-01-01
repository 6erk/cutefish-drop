#include "engine.h"

#include <mutex>

extern "C" {
struct DropEngine;
typedef void (*DropEventCallback)(void* user, const char* json);
DropEngine* drop_engine_new(DropEventCallback callback, void* user);
void drop_engine_call(DropEngine* engine, const char* command);
void drop_engine_free(DropEngine* engine);
}

namespace drop {

struct Engine::Bridge
{
    std::mutex mutex;
    cutefish::base::LoopHandle loop;
    Engine::EventHandler handler;
    bool alive = true;
};

static void engineEvent(void* user, const char* json)
{
    auto* bridge = static_cast<Engine::Bridge*>(user);
    if (!json)
        return;
    const auto parsed = cutefish::base::json::Value::parse(json);
    if (!parsed)
        return;
    std::lock_guard<std::mutex> lock(bridge->mutex);
    if (!bridge->alive)
        return;
    auto loop = bridge->loop;
    auto handler = bridge->handler;
    if (!handler)
        return;
    loop.post([handler, value = std::move(*parsed)]() mutable { handler(value); });
}

Engine::Engine(cutefish::base::LoopHandle loop, EventHandler handler)
    : m_bridge(std::make_unique<Bridge>())
{
    m_bridge->loop = std::move(loop);
    m_bridge->handler = std::move(handler);
    m_native = drop_engine_new(&engineEvent, m_bridge.get());
}

Engine::~Engine()
{
    if (m_bridge) {
        {
            std::lock_guard<std::mutex> lock(m_bridge->mutex);
            m_bridge->alive = false;
        }
        if (m_native) {
            drop_engine_free(static_cast<DropEngine*>(m_native));
            m_native = nullptr;
        }
    }
}

void Engine::call(const cutefish::base::json::Value& command)
{
    call(command.serialize(true));
}

void Engine::call(const std::string& json)
{
    if (m_native)
        drop_engine_call(static_cast<DropEngine*>(m_native), json.c_str());
}

} // namespace drop
