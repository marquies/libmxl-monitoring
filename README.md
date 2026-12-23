# libmxl-monitoring

[![CI](https://github.com/marquies/libmxl-monitoring/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/marquies/libmxl-monitoring/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/marquies/libmxl-monitoring)](https://github.com/marquies/libmxl-monitoring/releases)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

A media function that reads or writes [MXL](https://github.com/dmf-mxl/mxl)
flows gets a status from every libmxl call and nothing more: no count of how
often a flow was out of reach, read too early or too late, or written without
its input in time, and no check that the essence is what the flow declares.
AMWA's [IN-004](https://specs.amwa.tv/in-004/latest/Overview/) (Flow Connection
Phase 2 Requirements and Gaps, work in progress) asks for monitoring of MXL
writers, readers and replication: notification of these errors, counters of
them and of correct operation, and latency, over IS-12, OpenTelemetry or
ST 2138. This library provides it for readers and writers. For replication it
has the roles, which the Prometheus text renders; the OTLP exporter does not
export them yet.

A process records what happened to each flow it uses: whether the
domain and the flow could be reached, the outcome of every read or write, and
whether the essence was what it should be. The library counts it, measures
latency against the grains' media timestamps, turns failures into rate-limited
events, and exports it all as Prometheus text or over OTLP.

It is a C API, implemented in C++20, built as static libraries against libmxl.
Linking it statically leaves `libmxl.so` the only library every process on a
domain has to load identically.

## What it records

| Outcome | Values | IN-004 category |
| --- | --- | --- |
| Access to the domain and flow | open, domain unavailable, flow not found, permission denied, flow invalid, other | Access Status |
| Reads | ok, too early, too late, permission denied, error | Read Status |
| | invalid essence | Essence Status |
| Writes | ok, permission denied, out of space, error | Write Status |
| | input late, invalid input | Essence Status |
| Essence, for reads and writes | wrong format, wrong resolution, wrong rate, wrong size, missing, invalid, incomplete, illegal values | Essence Status |

Input late, invalid input and invalid essence are reported as write and read
outcomes, in their place among the results, though IN-004 puts them under
Essence Status; the essence issues say what was wrong.

Every libmxl status is classified into these by `mxlMonitoringClassify*`. A
too-early read counts once per index, and only once the index is a grace period
past its timestamp, since a reader at the head normally waits for the next
grain. A flow that disappears under an open reader or writer counts as a loss
of access, not as a failed read.

Each failure is a condition with three events: started, persisting (once a
minute while it recurs) and recovered. The events come from comparing the
counters between calls to `mxlMonitoringPoll`, so recording itself only
increments atomics. `DESIGN.md` gives the reasons behind these rules, and
[docs/architecture.md](docs/architecture.md) shows the parts on one page.

## Libraries

| Target | Header | Provides |
| --- | --- | --- |
| `mxl-monitoring` | `mxl-monitoring/monitoring.h` | flows, recording, snapshots, events |
| | `mxl-monitoring/essence.h` | flow definitions, expectations, grain and sample checks |
| | `mxl-monitoring/reader.h` | libmxl reader calls that record their own outcome |
| | `mxl-monitoring/writer.h` | libmxl writer calls that record their own outcome |
| | `mxl-monitoring/bcp008.h` | the statuses and counters of a flow's AMWA BCP-008-01 receiver monitor or BCP-008-02 sender monitor, for the IS-12 implementation of a Node |
| `mxl-monitoring-prometheus` | `mxl-monitoring/prometheus.h` | text exposition for `/metrics` |
| `mxl-monitoring-http` | `mxl-monitoring/http.h` | an endpoint serving `/metrics` and `/healthz`, for a process without an HTTP server |
| `mxl-monitoring-otlp` | `mxl-monitoring/otlp.h` | metrics and events pushed over OTLP/HTTP to an OpenTelemetry Collector; built with `-DMXL_MONITORING_OTLP=ON` |

In Prometheus text, readers are exported under `mxl_reader_*`, with the names
and label values `mxl-reader` serves but for `access_losses_total`; writers
under `mxl_writer_*`; replication under `mxl_replication_source_*` and
`mxl_replication_target_*`, all three with the label values of OTLP. Over
OTLP, readers and writers are exported under the `mxl.*` names of
[DESIGN.md](DESIGN.md#opentelemetry), replication not yet.

## Use

[docs/hello-world.md](docs/hello-world.md) builds and runs a first reader, and
[docs/tutorial.md](docs/tutorial.md) a writer and a reader through access
failures, events and essence checks; their programs are in
[examples/](examples/). [mxl-reader](https://github.com/marquies/dmf-mf-mxl-reader)
is a complete media function built on the library. In short:

```c
mxlMonitoring monitoring;
mxlMonitoringCreate(NULL, &monitoring);

mxlMonitoringFlow flow;
mxlMonitoringAddFlow(monitoring, flowId, MXL_MONITORING_ROLE_READER, &flow);

mxlInstance instance = mxlMonitoringCreateInstance(flow, domain, "");
mxlFlowReader reader;
if (mxlMonitoringCreateFlowReader(flow, instance, "", &reader) == MXL_STATUS_OK)
{
    mxlGrainInfo grain;
    uint8_t* payload;
    mxlMonitoringFlowReaderGetGrain(flow, reader, index, timeoutNs, &grain, &payload);
}

mxlMonitoringPoll(monitoring);   /* from one thread, more often than once a second */
mxlMonitoringPrometheusRender(monitoring, buffer, &size);
```

The OTLP exporter reads its configuration from the standard `OTEL_*`
environment variables, so a chart sets them and no code carries an address:

```c
mxlMonitoringOtlp otlp;
mxlMonitoringOtlpStart(monitoring, "mxl-reader", &otlp);  /* service.name unless OTEL_* set one */
/* ... */
mxlMonitoringOtlpStop(otlp);
```

```sh
OTEL_EXPORTER_OTLP_ENDPOINT=http://$NODE_IP:4318
OTEL_METRIC_EXPORT_INTERVAL=5000
OTEL_RESOURCE_ATTRIBUTES=dmf.media_function=clip-player-1
```

The wrappers take the arguments of the libmxl function they are named after and
return its status unchanged. A process that calls libmxl itself records with
`mxlMonitoringRecordRead`, `mxlMonitoringRecordWrite` and the other
`mxlMonitoringRecord*` functions instead.
`mxlMonitoringDescribe` gives the events of such a condition their text.

A flow handle is reported under its id and opens the libmxl flow of the same
id, unless `mxlMonitoringSetFlowTarget` points it at another: a reader slot
an NMOS controller connects keeps its name and its counts while the flow it
reads changes, and is `disconnected` while it reads none.

## Build

Inside a dmf-mxl/mxl checkout, after the `mxl` target is defined:

```cmake
add_subdirectory(libmxl-monitoring)
target_link_libraries(my-function PRIVATE mxl-monitoring mxl-monitoring-prometheus)
```

On its own, against an installed libmxl, with the vcpkg toolchain for picojson
and Catch2:

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DCMAKE_PREFIX_PATH=/opt/libmxl
cmake --build build
LD_LIBRARY_PATH=/opt/libmxl/lib build/tests/mxl-monitoring-tests
```

The OTLP exporter needs opentelemetry-cpp with its OTLP/HTTP exporter, which
the manifest's `otlp` feature installs:

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DCMAKE_PREFIX_PATH=/opt/libmxl \
  -DVCPKG_MANIFEST_FEATURES=otlp -DMXL_MONITORING_OTLP=ON
```

Inside a dmf-mxl/mxl checkout, vcpkg installs from that checkout's manifest,
which does not list opentelemetry-cpp; the consumer provides it.

`ghcr.io/qvest-digital/go-mxl-builder` carries libmxl under `/opt/libmxl` and
the vcpkg toolchain; CI builds both ways in it and runs the concurrency tests
under ThreadSanitizer as well. The reader tests need a writable `/dev/shm`.

## Go

`github.com/marquies/libmxl-monitoring/go` binds flows, recording, snapshots
and the Prometheus text through cgo, and `.../go/otlp` the OTLP exporter.
libmxl is left to [go-mxl](https://github.com/qvest-digital/go-mxl): the
binding takes its errors, finds the libmxl status in them, and links no
libmxl of its own. A Go process records what go-mxl returns, since the
wrappers need the C handles go-mxl keeps to itself:

```go
m, _ := mxlmonitoring.New()
flow, _ := m.AddFlow(flowID, mxlmonitoring.RoleReader)

reader, err := instance.NewReader(flowID)
flow.RecordAccess(err)
grain, err := reader.GetGrain(index, timeout)
flow.RecordRead(err, index, 1)

exporter, _ := otlp.Start(m, "my-function")
```

The static libraries are found through `CGO_LDFLAGS`, which also carries
opentelemetry-cpp for `go/otlp`; its package documentation gives the flags,
and the Go test step of `.github/workflows/ci.yml` uses them.

## Roadmap

Released:

| Version | What it added |
| --- | --- |
| 0.1 | the core model, the reader wrappers, the essence checks and the Prometheus text |
| 0.2 | a flow handle reported under a name of its own, so a reader slot keeps its counts while the flow it reads changes |
| 0.3 | the writer wrappers, and `/metrics` and `/healthz` for a process without an HTTP server |
| 0.4 | the OTLP/HTTP exporter: metrics and the events as log records |
| 0.5 | the Go binding, names for every outcome and essence issue, and latency buckets up to 81.92 s |
| 0.6 | AMWA BCP-008-01 and BCP-008-02 statuses and counters for a flow, judged from two snapshots, for the monitors an IS-12 Node holds |

Planned, in no fixed order:

- **Health in the exporters**: the core judges each flow's health, with limits
  and a reporting delay the media function configures, and the snapshot carries
  it. Planned are its export by Prometheus and OTLP and the Go binding.
- **Replication**: the source and target roles exist and the Prometheus text
  renders them with their read and write outcomes. Planned are the outcomes of
  the copy itself, which a gateway records around its own copy of a flow since
  no wrapper applies, and their export under `mxl.replication.*` over OTLP.
- **Jitter**: IN-004 asks media functions to measure latency and jitter. The
  library measures latency against the media timestamps; jitter is not
  measured, and IN-004 has yet to define a common method of calculating it.
- **Go events**: subscribing to events from Go. The Go binding records,
  snapshots and exports; events reach a collector only through the OTLP
  exporter.

Changes to libmxl that would let the library do more with less are candidates
to propose to [dmf-mxl/mxl](https://github.com/dmf-mxl/mxl), not
prerequisites: a status of its own for a full domain, which today the writer
wrappers infer from `errno` or the domain's free space; an observer hook reporting every read, write and open with its
status, which would make the wrappers unnecessary; and transfer counters in
libmxl-fabrics for replication.

## License

Apache-2.0, as MXL.
