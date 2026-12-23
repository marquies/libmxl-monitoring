#include <algorithm>
#include "Flow.hpp"

namespace mxl::monitoring
{
    namespace
    {
        // As long as the span `delivering` looks back.
        constexpr std::uint64_t WindowNs = DeliveringWindowNs;

        // Whether the span from start to at has passed. A clock that stepped
        // back before start starts the span again rather than stretching it.
        bool passed(std::uint64_t& start, std::uint64_t at, std::uint64_t span) noexcept
        {
            if (at < start)
            {
                start = at;
            }
            return at - start >= span;
        }

        // Reported from the moment it holds until it has not held for delay.
        void step(Health::Level& level, bool holds, std::uint64_t at, std::uint64_t delay) noexcept
        {
            if (holds)
            {
                level.reported = true;
            }
            else if (level.holds)
            {
                level.leftNs = at;
            }
            else if (level.reported && passed(level.leftNs, at, delay))
            {
                level.reported = false;
            }
            level.holds = holds;
        }
    }

    bool validLimits(mxlMonitoringLimits const& limits) noexcept
    {
        auto const share = [](double limit) { return limit >= 0.0 && limit <= 1.0; }; // false for NaN
        return share(limits.lost) && share(limits.late) && share(limits.inputLate);
    }

    void Flow::restartHealth() noexcept
    {
        auto const at = now();
        counts(health.start, at);
        health.earlier = health.start;
        health.startNs = at;
        health.started = true;
        health.stream = MXL_MONITORING_BCP008_HEALTHY;
        health.active = false;
        // Reported at once, unless nothing was judged yet.
        auto const next = target.empty() ? MXL_MONITORING_HEALTH_INACTIVE : MXL_MONITORING_HEALTH_HEALTHY;
        if (health.changedNs != 0 && next != health.health)
        {
            health.health = next;
            health.changedNs = at;
        }
    }

    void Flow::judge(std::uint64_t at)
    {
        auto const lock = std::lock_guard{mutex};
        auto& h = health;
        auto current = mxlMonitoringFlowSnapshot{};
        counts(current, at);
        if (!h.started)
        {
            // Everything counted before the first poll belongs to the first
            // window.
            h.start.version = current.version;
            h.start.size = current.size;
            h.start.role = current.role;
            copyText(id, h.start.flowId, sizeof(h.start.flowId));
            h.earlier = h.start;
            h.startNs = at;
            h.started = true;
        }

        // Judged on at least a window's counts, so that a share is one of a
        // second and not of the few grains since a window started.
        auto const ended = passed(h.startNs, at, WindowNs);
        auto statuses = mxlMonitoringBcp008Statuses{};
        statuses.version = 1;
        statuses.size = sizeof(statuses);
        auto const judged = mxlMonitoringBcp008GetStatusesWithLimits(ended ? &h.start : &h.earlier, &current, &owner.limits, &statuses);
        if (judged != MXL_STATUS_OK)
        {
            return;
        }
        if (ended)
        {
            h.earlier = h.start;
            h.start = current;
            h.startNs = at;
        }

        auto next = MXL_MONITORING_HEALTH_HEALTHY;
        if (statuses.connection.status == MXL_MONITORING_BCP008_INACTIVE)
        {
            h.active = false;
            h.stream = MXL_MONITORING_BCP008_HEALTHY;
            next = MXL_MONITORING_HEALTH_INACTIVE;
        }
        else
        {
            if (!h.active)
            {
                h.active = true;
                h.settled = false;
                h.activeSinceNs = at;
                h.partially = {};
                h.unhealthy = {};
            }
            if (statuses.stream.status != MXL_MONITORING_BCP008_UNCHANGED)
            {
                h.stream = statuses.stream.status;
            }
            // A flow is expected to be unstable while it starts.
            h.settled = h.settled || passed(h.activeSinceNs, at, owner.statusReportingDelayNs);
            if (h.settled)
            {
                auto const worst = std::max({statuses.link.status, statuses.connection.status, h.stream});
                step(h.partially, worst >= MXL_MONITORING_BCP008_PARTIALLY_HEALTHY, at, owner.statusReportingDelayNs);
                step(h.unhealthy, worst >= MXL_MONITORING_BCP008_UNHEALTHY, at, owner.statusReportingDelayNs);
                next = h.unhealthy.reported ? MXL_MONITORING_HEALTH_UNHEALTHY
                     : h.partially.reported ? MXL_MONITORING_HEALTH_PARTIALLY_HEALTHY
                                            : MXL_MONITORING_HEALTH_HEALTHY;
            }
        }
        if (h.changedNs == 0 || next != h.health)
        {
            h.health = next;
            h.changedNs = at;
        }
    }
}

extern "C"
{
    char const* mxlMonitoringHealthName(mxlMonitoringHealth health)
    {
        switch (health)
        {
            case MXL_MONITORING_HEALTH_INACTIVE:          return "inactive";
            case MXL_MONITORING_HEALTH_HEALTHY:           return "healthy";
            case MXL_MONITORING_HEALTH_PARTIALLY_HEALTHY: return "partially_healthy";
            case MXL_MONITORING_HEALTH_UNHEALTHY:         return "unhealthy";
            case MXL_MONITORING_HEALTH_COUNT:             break;
        }
        return "unknown";
    }
}
