# Changelog

## [0.7.0](https://github.com/marquies/libmxl-monitoring/compare/v0.6.0...v0.7.0) (2026-12-23)


### ⚠ BREAKING CHANGES

* renamed, old -> new. Header: mxl-monitoring/content.h -> mxl-monitoring/essence.h. Type: mxlMonitoringContent -> mxlMonitoringEssence. Constants: MXL_MONITORING_CONTENT_WRONG_FORMAT, _WRONG_RESOLUTION, _WRONG_RATE, _WRONG_SIZE, _MISSING, _INVALID, _INCOMPLETE, _ILLEGAL_VALUES, _COUNT -> MXL_MONITORING_ESSENCE_ with the same suffixes; MXL_MONITORING_READ_INVALID_CONTENT -> MXL_MONITORING_READ_INVALID_ESSENCE. Functions: mxlMonitoringContentName -> mxlMonitoringEssenceName, mxlMonitoringRecordReadContent -> mxlMonitoringRecordReadEssence, mxlMonitoringRecordWriteContent -> mxlMonitoringRecordWriteEssence. Fields: mxlMonitoringFlowSnapshot.content -> essence, mxlMonitoringFlowSnapshot.losses -> accessLosses, mxlMonitoringEvent.content -> essence. Go: Content -> Essence; ContentWrongFormat, ContentWrongResolution, ContentWrongRate, ContentWrongSize, ContentMissing, ContentInvalid, ContentIncomplete, ContentIllegalValues, ContentCount -> Essence with the same suffixes; ReadInvalidContent -> ReadInvalidEssence; Flow.RecordReadContent -> Flow.RecordReadEssence; Flow.RecordWriteContent -> Flow.RecordWriteEssence; Snapshot.Content -> Snapshot.Essence; Snapshot.Losses -> Snapshot.AccessLosses. Read outcome name and OTLP mxl.read.result value: invalid_content -> invalid_essence. OTLP attribute: mxl.content.issue -> mxl.essence.issue. OTLP metric: mxl.flow.reopens (unit {open}) -> mxl.flow.access.losses (unit {loss}). Prometheus metric: <prefix>_lost_total -> <prefix>_access_losses_total, e.g. mxl_reader_lost_total -> mxl_reader_access_losses_total and mxl_writer_lost_total -> mxl_writer_access_losses_total. Prometheus prefixes: mxl_gateway_source -> mxl_replication_source, mxl_gateway_target -> mxl_replication_target. Prometheus result values of mxl_writer_writes_total and mxl_replication_target_writes_total: permission_error -> permission_denied, other_error -> write_error. Prometheus result values of mxl_replication_source_reads_total: permission_error -> permission_denied, other_error -> read_error; missing, invalid, incomplete, wrong_size, wrong_format, illegal_values -> invalid_essence, with the issue in the new mxl_replication_source_invalid_essence_total{issue}, where wrong_format no longer includes wrong_resolution and wrong_rate. Prometheus reason values of open_failures_total for mxl_writer and both replication prefixes: domain -> domain_unavailable, not_found -> flow_not_found, permission -> permission_denied, other -> flow_invalid and other, counted apart.

### Features

* name essence, access losses and exporter values consistently ([c69249d](https://github.com/marquies/libmxl-monitoring/commit/c69249d0dccbb5a158337c6cb77f8670541b93d4))

## [0.6.0](https://github.com/marquies/libmxl-monitoring/compare/v0.5.0...v0.6.0) (2026-11-01)


### Features

* report a flow's BCP-008 monitor statuses and counters ([#20](https://github.com/marquies/libmxl-monitoring/issues/20)) ([14e516e](https://github.com/marquies/libmxl-monitoring/commit/14e516e5d2cad8696c2f6a506f6fce60965178b4))

## [0.5.0](https://github.com/marquies/libmxl-monitoring/compare/v0.4.0...v0.5.0) (2026-10-31)


### Features

* bind the C API for Go ([#19](https://github.com/marquies/libmxl-monitoring/issues/19)) ([4fe8d2f](https://github.com/marquies/libmxl-monitoring/commit/4fe8d2f91881d835ef5d598f289189c31d407ff7))
* extend the latency buckets to 81.92 s ([#18](https://github.com/marquies/libmxl-monitoring/issues/18)) ([e4130b0](https://github.com/marquies/libmxl-monitoring/commit/e4130b027495d08545cb93b1fe39e4a5d8439163))
* name read and write outcomes and content issues ([#16](https://github.com/marquies/libmxl-monitoring/issues/16)) ([216d86a](https://github.com/marquies/libmxl-monitoring/commit/216d86a39a9fa30d9c347580c2049a268bcd49c4))

## [0.4.0](https://github.com/marquies/libmxl-monitoring/compare/v0.3.0...v0.4.0) (2026-10-28)


### Features

* export metrics and events over OTLP/HTTP ([#11](https://github.com/marquies/libmxl-monitoring/issues/11)) ([226822c](https://github.com/marquies/libmxl-monitoring/commit/226822c91ac3108da6264c9cb85a96ea2811d5eb))

## [0.3.0](https://github.com/marquies/libmxl-monitoring/compare/v0.2.0...v0.3.0) (2026-10-27)


### Features

* record what a writer's libmxl calls return ([#9](https://github.com/marquies/libmxl-monitoring/issues/9)) ([16b52ec](https://github.com/marquies/libmxl-monitoring/commit/16b52ecd0df0556c5a1dfeda4aabe95ea2578287))
* serve /metrics from a process without an HTTP server ([#10](https://github.com/marquies/libmxl-monitoring/issues/10)) ([c084354](https://github.com/marquies/libmxl-monitoring/commit/c08435496612ab409a19192bcb35f98afc1e33ff))


### Bug Fixes

* count a domain that went away as unavailable ([#8](https://github.com/marquies/libmxl-monitoring/issues/8)) ([ae95acc](https://github.com/marquies/libmxl-monitoring/commit/ae95acc96995d76b6dac994a3332c69013edf3b1))


### Continuous Integration

* test against the libmxl of go-mxl 1.1.0-rc.7 ([#6](https://github.com/marquies/libmxl-monitoring/issues/6)) ([af33312](https://github.com/marquies/libmxl-monitoring/commit/af333124d90b7b46b42100c04946881fadb7b667))

## [0.2.0](https://github.com/marquies/libmxl-monitoring/compare/v0.1.0...v0.2.0) (2026-10-25)


### ⚠ BREAKING CHANGES

* mxlMonitoringFlowSnapshot and mxlMonitoringEvent carry the flow id in MXL_MONITORING_ID bytes, the snapshot gains the target, and MXL_MONITORING_ACCESS_DISCONNECTED precedes MXL_MONITORING_ACCESS_COUNT.

### Features

* report a flow handle under a name of its own ([#3](https://github.com/marquies/libmxl-monitoring/issues/3)) ([87d843f](https://github.com/marquies/libmxl-monitoring/commit/87d843fb4db26a639e05b7fda5fe17e092020de0))

## 0.1.0 (2026-10-24)


### Features

* record MXL flow outcomes and expose them for Prometheus ([#1](https://github.com/marquies/libmxl-monitoring/issues/1)) ([665bb22](https://github.com/marquies/libmxl-monitoring/commit/665bb220df7db29603c6e9bd6db18a13c9036040))


### Miscellaneous

* add the Apache-2.0 license ([2f996b5](https://github.com/marquies/libmxl-monitoring/commit/2f996b57f414282f633b611f778125668bc74c7a))
