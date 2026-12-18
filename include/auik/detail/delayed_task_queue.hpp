#pragma once

#include <acul/functional/unique_function.hpp>
#include <acul/scalars.hpp>
#include <acul/vector.hpp>

namespace auik::detail
{
    class delayed_task_queue
    {
        struct task
        {
            u64 id;
            u64 owner_id;
            f64 due_time;
            acul::unique_function<void()> fn;
        };

    public:
        bool empty() const { return _pending == 0; }
        size_t size() const { return _pending; }

        u64 schedule(u64 owner_id, f64 due_time, acul::unique_function<void()> fn)
        {
            if (!fn) return 0;
            const u64 id = _next_id++;
            _tasks.push_back(task{id, owner_id, due_time, acul::move(fn)});
            if (empty() || due_time < _next_due_time) _next_due_time = due_time;
            ++_pending;
            return id;
        }

        void cancel(u64 id) { cancel_if([id](const task &entry) { return entry.id == id; }); }

        void cancel_owner(u64 owner_id)
        {
            cancel_if([owner_id](const task &entry) { return entry.owner_id == owner_id; });
        }

        void cancel_all()
        {
            if (_dispatching)
                cancel_if([](const task &) { return true; });
            else
            {
                _tasks.clear();
                _pending = 0;
            }
        }

        void pause(f64 now)
        {
            if (_paused_at < 0.0) _paused_at = now;
        }

        bool resume(f64 now)
        {
            if (_paused_at < 0.0) return false;
            const f64 delta = now - _paused_at;
            _paused_at = -1.0;
            if (delta <= 0.0 || empty()) return false;
            _next_due_time += delta;
            for (auto &entry : _tasks) entry.due_time += delta;
            return true;
        }

        f64 next_in(f64 now) const
        {
            if (_paused_at >= 0.0 || empty()) return -1.0;
            if (!_dispatching) return _next_due_time > now ? _next_due_time - now : 0.0;

            // A callback can query the queue before compact() rebuilds the minimum.
            f64 next = -1.0;
            for (const auto &entry : _tasks)
            {
                if (!entry.fn) continue;
                const f64 remaining = entry.due_time - now;
                if (remaining <= 0.0) return 0.0;
                if (next < 0.0 || remaining < next) next = remaining;
            }
            return next;
        }

        bool dispatch(f64 now)
        {
            if (_dispatching || _paused_at >= 0.0 || empty() || now < _next_due_time) return false;
            struct dispatch_guard
            {
                delayed_task_queue &queue;
                ~dispatch_guard()
                {
                    queue._dispatching = false;
                    queue.compact();
                }
            } guard{*this};
            _dispatching = true;

            // Callbacks can reallocate the vector. Newly scheduled tasks wait for the next pass.
            const size_t count = _tasks.size();
            for (size_t i = 0; i < count; ++i)
            {
                if (!_tasks[i].fn || _tasks[i].due_time > now) continue;
                auto fn = acul::move(_tasks[i].fn);
                --_pending;
                fn();
            }
            return true;
        }

    private:
        template <class Predicate> void cancel_if(Predicate matches)
        {
            for (auto &entry : _tasks)
            {
                if (!entry.fn || !matches(entry)) continue;
                --_pending;
                entry.fn = nullptr;
            }
            if (!_dispatching) compact();
        }

        void compact()
        {
            if (_pending == _tasks.size()) return;
            size_t dst = 0;
            for (size_t src = 0; src < _tasks.size(); ++src)
            {
                if (!_tasks[src].fn) continue;
                if (dst == 0 || _tasks[src].due_time < _next_due_time) _next_due_time = _tasks[src].due_time;
                if (dst != src) _tasks[dst] = acul::move(_tasks[src]);
                ++dst;
            }
            _tasks.resize(dst);
        }

        acul::vector<task> _tasks;
        u64 _next_id = 1;
        size_t _pending = 0;
        f64 _next_due_time = 0.0;
        f64 _paused_at = -1.0;
        bool _dispatching = false;
    };
} // namespace auik::detail
