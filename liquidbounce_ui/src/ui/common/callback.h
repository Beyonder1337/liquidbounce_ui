#pragma once

#include <cstdio>
#include <exception>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace ui::common
{
    inline unsigned int                       g_callback_depth           = 0;
    inline bool                               g_is_dispatching_callbacks = false;
    inline std::vector<std::function<void()>> g_pending_callbacks        = {};

    inline void dispatch_callbacks() noexcept
    {
        if (g_callback_depth != 0 || g_is_dispatching_callbacks)
        {
            return;
        }
        g_is_dispatching_callbacks = true;
        while (!g_pending_callbacks.empty())
        {
            std::vector<std::function<void()>> callbacks = {};
            callbacks.swap(g_pending_callbacks);
            for (const std::function<void()>& callback : callbacks)
            {
                try
                {
                    callback();
                }
                catch (const std::exception& error)
                {
                    std::fprintf(stderr, "UI action callback failed: %s\n", error.what());
                }
                catch (...)
                {
                    std::fputs("UI action callback failed\n", stderr);
                }
            }
        }
        g_is_dispatching_callbacks = false;
    }

    class callback_scope
    {
    public:
        callback_scope()
        {
            ++g_callback_depth;
        }

        ~callback_scope()
        {
            --g_callback_depth;
            dispatch_callbacks();
        }

        callback_scope(const callback_scope&)            = delete;
        callback_scope& operator=(const callback_scope&) = delete;
    };

    inline void defer_callback(std::function<void()> callback)
    {
        if (callback)
        {
            g_pending_callbacks.push_back(std::move(callback));
            dispatch_callbacks();
        }
    }

    template <typename... args>
    class shared_callback
    {
    public:
        explicit shared_callback(std::shared_ptr<std::function<void(args...)>> callback) : m_callback(std::move(callback))
        {
        }

        void operator()(args... arguments) const
        {
            (*m_callback)(std::forward<args>(arguments)...);
        }

    private:
        std::shared_ptr<std::function<void(args...)>> m_callback = {};
    };

    template <typename... args>
    shared_callback<args...> share_callback(std::function<void(args...)>& callback)
    {
        if (const shared_callback<args...>* shared = callback.template target<shared_callback<args...>>())
        {
            return *shared;
        }
        const std::shared_ptr<std::function<void(args...)>> instance = std::make_shared<std::function<void(args...)>>();
        const shared_callback<args...>                      shared(instance);
        std::function<void(args...)>                        replacement = shared;
        instance->swap(callback);
        callback.swap(replacement);
        return shared;
    }

    inline void defer_action(std::function<void()>& callback)
    {
        if (!callback)
        {
            return;
        }
        defer_callback(share_callback(callback));
    }
}
