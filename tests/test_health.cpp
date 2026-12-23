// The health in a snapshot: the BCP-008 statuses judged once, in the core, and
// reported as a controller would see them. A dashboard and a controller that
// disagree on whether a flow is healthy are worse than either alone.

#include <functional>
#include <string>
#include <catch2/catch_test_macros.hpp>
#include "mxl-monitoring/monitoring.h"
#include "Support.hpp"

using namespace mxl::monitoring::tests;

namespace
{
    using Tick = std::function<void(std::uint64_t index)>;

    // One tick per grain at 50 grains a second, polled every fifth.
    void run(Context& context, std::uint64_t duration, Tick const& tick)
    {
        for (auto const end = context.now + duration; context.now < end;)
        {
            context.now += 20 * Ms;
            tick(context.dueIndex());
            if (context.dueIndex() % 5 == 0)
            {
                REQUIRE(mxlMonitoringPoll(context.monitoring) == MXL_STATUS_OK);
            }
        }
    }

    Tick reading(mxlMonitoringFlow flow)
    {
        return [flow](std::uint64_t index) { mxlMonitoringRecordRead(flow, MXL_STATUS_OK, index, 1); };
    }

    Tick writing(mxlMonitoringFlow flow)
    {
        return [flow](std::uint64_t index) { mxlMonitoringRecordWrite(flow, MXL_STATUS_OK, index, 1); };
    }

    Tick filling(mxlMonitoringFlow flow)
    {
        return [flow](std::uint64_t index)
        { mxlMonitoringRecordWriteOutcome(flow, MXL_MONITORING_WRITE_INPUT_LATE, MXL_STATUS_OK, index, 1); };
    }

    void idle(std::uint64_t)
    {}

    std::string health(Context const& context)
    {
        return mxlMonitoringHealthName(context.snapshot().health);
    }
}

TEST_CASE("Health says nothing before the first poll", "[health]")
{
    auto context = Context{};
    context.open();
    CHECK(context.snapshot().healthChangedNs == 0);
    REQUIRE(mxlMonitoringPoll(context.monitoring) == MXL_STATUS_OK);
    CHECK(context.snapshot().healthChangedNs == context.now);
}

TEST_CASE("A flow is healthy while it starts, and unhealthy once it has had its time", "[health]")
{
    auto context = Context{};
    auto const flow = context.add();
    mxlMonitoringRecordAccess(flow, MXL_MONITORING_ACCESS_FLOW_NOT_FOUND, MXL_ERR_FLOW_NOT_FOUND);
    run(context, 2900 * Ms, idle);
    CHECK(health(context) == "healthy");
    run(context, 200 * Ms, idle);
    CHECK(health(context) == "unhealthy");
}

TEST_CASE("A fault shows at the next poll, and is gone only after the delay without one", "[health]")
{
    auto context = Context{};
    auto const flow = context.open();
    run(context, 5 * Second, reading(flow));
    REQUIRE(health(context) == "healthy");

    mxlMonitoringRecordSkipped(flow, 1);
    run(context, 100 * Ms, reading(flow));
    CHECK(health(context) == "unhealthy");
    auto const changed = context.snapshot().healthChangedNs;
    CHECK(changed == context.now);

    run(context, 3 * Second, reading(flow));
    CHECK(health(context) == "unhealthy");
    CHECK(context.snapshot().healthChangedNs == changed);
    INFO("the fault leaves the judged counts within two seconds, then the delay runs");
    run(context, 2200 * Ms, reading(flow));
    CHECK(health(context) == "healthy");
    CHECK(context.snapshot().healthChangedNs > changed);
}

TEST_CASE("A fault that keeps coming back within the delay holds the flow unhealthy", "[health]")
{
    auto context = Context{};
    auto const flow = context.open();
    run(context, 5 * Second, reading(flow));
    for (int i = 0; i < 5; ++i)
    {
        mxlMonitoringRecordSkipped(flow, 1);
        run(context, 100 * Ms, reading(flow));
        CHECK(health(context) == "unhealthy");
        run(context, 2900 * Ms, reading(flow));
        CHECK(health(context) == "unhealthy");
    }
}

TEST_CASE("Recovering from unhealthy to partially healthy takes the delay too", "[health]")
{
    auto context = Context{};
    auto const flow = context.open();
    auto const interlaced = [flow](std::uint64_t index)
    { mxlMonitoringRecordReadEssence(flow, MXL_MONITORING_ESSENCE_WRONG_RATE, index, 1); };
    run(context, 5 * Second, interlaced);
    REQUIRE(health(context) == "partially_healthy");
    mxlMonitoringRecordSkipped(flow, 1);
    run(context, 3 * Second, interlaced);
    CHECK(health(context) == "unhealthy");
    run(context, 2300 * Ms, interlaced);
    CHECK(health(context) == "partially_healthy");
}

TEST_CASE("Disconnecting is inactive at once, and connecting again starts afresh", "[health]")
{
    auto context = Context{};
    auto const flow = context.open();
    run(context, 5 * Second, reading(flow));
    mxlMonitoringRecordSkipped(flow, 1);
    run(context, 100 * Ms, reading(flow));
    REQUIRE(health(context) == "unhealthy");

    REQUIRE(mxlMonitoringSetFlowTarget(flow, "") == MXL_STATUS_OK);
    run(context, 100 * Ms, idle);
    CHECK(health(context) == "inactive");

    REQUIRE(mxlMonitoringSetFlowTarget(flow, FlowId) == MXL_STATUS_OK);
    mxlMonitoringRecordAccess(flow, MXL_MONITORING_ACCESS_OPEN, MXL_STATUS_OK);
    run(context, 5 * Second, [&](std::uint64_t index)
        {
            reading(flow)(index);
            CHECK(health(context) != "unhealthy");
        });
    CHECK(health(context) == "healthy");
}

TEST_CASE("Faults of the flow left do not count against the one connected instead", "[health]")
{
    // A controller may move a receiver from flow to flow without a
    // disconnect in between. With a delay shorter than the judged span, the
    // old flow's faults would show on the new one.
    auto now = 1'000 * Second;
    auto config = mxlMonitoringConfig{};
    config.version = 1;
    config.size = sizeof(config);
    config.now = [](void* user) { return *static_cast<std::uint64_t*>(user); };
    config.nowUser = &now;
    config.statusReportingDelayNs = 200 * Ms;
    auto monitoring = mxlMonitoring{};
    REQUIRE(mxlMonitoringCreate(&config, &monitoring) == MXL_STATUS_OK);
    auto flow = mxlMonitoringFlow{};
    REQUIRE(mxlMonitoringAddFlow(monitoring, "slot", MXL_MONITORING_ROLE_READER, &flow) == MXL_STATUS_OK);
    auto s = mxlMonitoringFlowSnapshot{};
    auto const read = [&](int polls)
    {
        for (int i = 0; i < polls; ++i)
        {
            now += 100 * Ms;
            mxlMonitoringRecordRead(flow, MXL_STATUS_OK, now / (20 * Ms), 5);
            REQUIRE(mxlMonitoringPoll(monitoring) == MXL_STATUS_OK);
        }
        auto count = std::size_t{1};
        REQUIRE(mxlMonitoringSnapshot(monitoring, &s, &count) == MXL_STATUS_OK);
        return s.health;
    };
    CHECK(read(20) == MXL_MONITORING_HEALTH_HEALTHY);
    mxlMonitoringRecordSkipped(flow, 1);
    CHECK(read(1) == MXL_MONITORING_HEALTH_UNHEALTHY);
    REQUIRE(mxlMonitoringSetFlowTarget(flow, "another") == MXL_STATUS_OK);
    for (int i = 0; i < 10; ++i)
    {
        CHECK(read(1) == MXL_MONITORING_HEALTH_HEALTHY);
    }
    REQUIRE(mxlMonitoringDestroy(monitoring) == MXL_STATUS_OK);
}

TEST_CASE("A tolerated loss stays tolerated wherever in the window it falls", "[health]")
{
    // One grain in 51 is 2 %; judged on the five grains of one poll it would
    // be 17 %.
    auto context = Context{1'000 * Second, {.lost = 0.02, .late = 0, .inputLate = 0}};
    auto const flow = context.open();
    run(context, 5 * Second, reading(flow));
    for (int phase = 0; phase < 60; ++phase)
    {
        mxlMonitoringRecordSkipped(flow, 1);
        run(context, 2060 * Ms, reading(flow));
        REQUIRE(health(context) == "healthy");
    }
    INFO("two in a second are over it");
    mxlMonitoringRecordSkipped(flow, 3);
    run(context, 100 * Ms, reading(flow));
    CHECK(health(context) == "unhealthy");
}

TEST_CASE("A sender filling every grain transmits, and has no essence", "[health]")
{
    auto context = Context{};
    auto const flow = context.open(MXL_MONITORING_ROLE_WRITER);
    run(context, 5 * Second, filling(flow));
    CHECK(context.snapshot().delivering);
    CHECK(health(context) == "unhealthy");

    INFO("input in time for some grains is essence with gaps");
    run(context, 6 * Second, [&](std::uint64_t index) { (index % 10 == 0 ? filling(flow) : writing(flow))(index); });
    CHECK(health(context) == "partially_healthy");
    run(context, 6 * Second, writing(flow));
    CHECK(health(context) == "healthy");
}

TEST_CASE("Late input up to its limit leaves a sender healthy", "[health]")
{
    auto context = Context{1'000 * Second, {.lost = 0, .late = 0, .inputLate = 0.2}};
    auto const flow = context.open(MXL_MONITORING_ROLE_WRITER);
    run(context, 5 * Second, [&](std::uint64_t index) { (index % 10 == 0 ? filling(flow) : writing(flow))(index); });
    CHECK(health(context) == "healthy");
}

TEST_CASE("A stream nothing decides keeps the status it last had", "[health]")
{
    // Missing grains are tolerated here, and say nothing about whether the
    // stream decodes.
    auto context = Context{1'000 * Second, {.lost = 1, .late = 0, .inputLate = 0}};
    auto const flow = context.open();
    run(context, 5 * Second,
        [flow](std::uint64_t index) { mxlMonitoringRecordReadEssence(flow, MXL_MONITORING_ESSENCE_WRONG_RESOLUTION, index, 1); });
    REQUIRE(health(context) == "partially_healthy");
    run(context, 10 * Second,
        [flow](std::uint64_t index) { mxlMonitoringRecordReadEssence(flow, MXL_MONITORING_ESSENCE_MISSING, index, 1); });
    CHECK(health(context) == "partially_healthy");
}

TEST_CASE("Polling less often than a window judges what was counted since the last poll", "[health]")
{
    auto context = Context{};
    auto const flow = context.open();
    auto const poll = [&]
    {
        for (int i = 0; i < 100; ++i)
        {
            context.now += 20 * Ms;
            reading(flow)(context.dueIndex());
        }
        REQUIRE(mxlMonitoringPoll(context.monitoring) == MXL_STATUS_OK);
        return health(context);
    };
    for (int i = 0; i < 4; ++i)
    {
        poll();
    }
    REQUIRE(poll() == "healthy");
    mxlMonitoringRecordSkipped(flow, 1);
    CHECK(poll() == "unhealthy");
    CHECK(poll() == "unhealthy"); // counted no more, the delay starts
    CHECK(poll() == "unhealthy"); // 2 s of 3
    CHECK(poll() == "healthy");
}

TEST_CASE("A clock set back does not hold a flow unhealthy until it catches up", "[health]")
{
    auto context = Context{};
    auto const flow = context.open();
    run(context, 5 * Second, reading(flow));
    mxlMonitoringRecordSkipped(flow, 1);
    run(context, 3 * Second, reading(flow));
    REQUIRE(health(context) == "unhealthy");
    context.now -= 500 * Second;
    INFO("nor is it taken for a flow just connected, healthy until it settles");
    run(context, 100 * Ms, reading(flow));
    CHECK(health(context) == "unhealthy");
    run(context, 6 * Second, reading(flow));
    CHECK(health(context) == "healthy");
}

TEST_CASE("A flow connected in place of another gets its own time to settle", "[health]")
{
    auto context = Context{};
    auto const flow = context.open();
    run(context, 5 * Second, reading(flow));
    REQUIRE(mxlMonitoringSetFlowTarget(flow, "another") == MXL_STATUS_OK);
    run(context, 2900 * Ms, idle);
    CHECK(health(context) == "healthy");
    run(context, 300 * Ms, idle);
    CHECK(health(context) == "unhealthy");
}

TEST_CASE("A change of target shows without a poll", "[health]")
{
    auto context = Context{};
    auto const flow = context.open();
    run(context, 5 * Second, idle);
    REQUIRE(health(context) == "unhealthy");
    context.now += Ms;
    REQUIRE(mxlMonitoringSetFlowTarget(flow, "") == MXL_STATUS_OK);
    CHECK(health(context) == "inactive");
    CHECK(context.snapshot().healthChangedNs == context.now);
    REQUIRE(mxlMonitoringSetFlowTarget(flow, FlowId) == MXL_STATUS_OK);
    CHECK(health(context) == "healthy");
}

TEST_CASE("A disconnected sender that still misses input stays inactive", "[health]")
{
    auto context = Context{};
    auto const flow = context.open(MXL_MONITORING_ROLE_WRITER);
    run(context, 5 * Second, writing(flow));
    REQUIRE(mxlMonitoringSetFlowTarget(flow, "") == MXL_STATUS_OK);
    filling(flow)(context.dueIndex());
    run(context, 5 * Second, idle);
    CHECK(context.snapshot().access == MXL_MONITORING_ACCESS_DISCONNECTED);
    CHECK(health(context) == "inactive");
}
