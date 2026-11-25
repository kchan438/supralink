---
name: raspberry-pi-deployment
description: Plan and verify requested Pi automotive app releases, service startup, touchscreen behavior and rollback.
---

# raspberry-pi-deployment

Use for requests such as “How do we verify a Pi release after a power cycle?” Route head-unit installation separately.

1. Identify the Pi project, SSH host, revision, service working directory, dependencies and startup unit from the target. SupraLink’s QNX installer is a separate target.
2. For a requested deployment, preserve the previous revision and settings, synchronize the verified build, inspect startup logs and resource usage, and verify touchscreen input on the Pi.
3. Check network recovery, boot and clean shutdown when authorized. Assess sudden-power-loss resilience from persistence design or disposable test media. Roll back to saved revision and settings if acceptance fails.

Start with [the project evidence](../../../README.md). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
