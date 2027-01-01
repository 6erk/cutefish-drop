// Bridge to the Rust protocol engine (packages/drop-engine).
#pragma once

#include "base/event_loop.h"
#include "base/json.h"

#include <functional>
#include <memory>
#include <string>

namespace drop {

class Engine
{
public:
    using EventHandler = std::function<void(const cutefish::base::json::Value&)>;

    Engine(cutefish::base::LoopHandle loop, EventHandler handler);
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Sends one JSON command. Safe to call from the UI thread.
    void call(const cutefish::base::json::Value& command);
    void call(const std::string& json);

    struct Bridge;

private:
    std::unique_ptr<Bridge> m_bridge;
    void* m_native = nullptr;
};

} // namespace drop
