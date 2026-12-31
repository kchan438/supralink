# SupraLink UI redesign and design guide

[Track progress and discuss the plan in issue #109](https://github.com/kchan438/supralink/issues/109)

**Goal** — Give every SupraLink dashboard a consistent visual language while keeping fast telemetry responsive. Evaluate the design in the car, approve and merge one page at a time, then publish one coordinated release.

[Issue #106](https://github.com/kchan438/supralink/issues/106) and [PR #108](https://github.com/kchan438/supralink/pull/108) give us a working Trackday prototype. We can evaluate its design on the head unit and adopt the parts that work across SupraLink without merging the prototype.

[Preview plan](#1-evaluate-trackday) · [Shared standards](#2-write-the-two-guides-in-parallel) · [Components](#3-build-the-shared-components) · [Page sequence](#4-redesign-one-page-at-a-time) · [Release](#5-validate-and-release) · [Decisions](#decisions-to-record)

## How we will work together

| Place | What belongs there | When to update it |
| --- | --- | --- |
| [Parent issue #109](https://github.com/kchan438/supralink/issues/109) | Phase, next action, links to work and blockers | Update the current step and link each issue, PR and test result as work progresses. |
| Individual issue | Scope, owner, mockups, unresolved questions and acceptance checks for one deliverable | Open when that work is ready to begin. Link it to the parent. |
| Pull request | Proposed change, before/after evidence, tests, review and approval | Link the individual issue. Use a separate branch for each change. |
| Guides on `main` | Approved rules, examples, reasons and exceptions | Change the relevant guide when a decision changes the standard. |

Use the parent issue for live status and the guides for decisions that future contributors will need after the redesign ships.

**Proposed responsibilities** — Invite i3igpete to lead the visual guide. The maintainer leads telemetry requirements, builds, head-unit evaluation and release decisions. Both review the guides and preview results together. Confirm ownership before assigning work.

## 1. Evaluate Trackday

**Question** — Which parts of this design should carry over to existing dashboards?

The [reviewed revision](https://github.com/i3igpete/supralink/tree/fe186b110f8b43a45ad09087e5a898b1605b7a04) adds one dashboard with a G-meter and four vital readings. Trackday is a sixth visible tab after G Meter. Its Display menu changes appearance. Existing dashboard bodies retain their designs, but the footer, page transitions and shared telemetry code change. The [walkthrough and previews](https://github.com/i3igpete/supralink/blob/fe186b110f8b43a45ad09087e5a898b1605b7a04/docs/TRACKDAY_WALKTHROUGH.md) document the experiment.

- [ ] Agree with i3igpete on a focused timing change in #108 before the first evaluation build. Keep the PR experimental and unmerged.
- [ ] Replay a series of fresh pressure readings within one alert band. The current number can hold for 1,000 ms while the bar follows the latest reading. Verify that both use the same fresh sample on the next rendered frame without increasing polling. Check stale and missing samples too.
- [ ] Evaluate G-force digit readability separately from ball and trail motion. Review the proposed 500 ms alert persistence independently. Keep experimental thresholds and alert timing out of the shared visual rules.
- [ ] Build the QNX plugin and collector together from the exact PR revision. Package a clearly identified local test installer. Record the commit, package hash, host checks and target firmware.
- [ ] Compare the installed preview with a baseline build on the same head unit running NBTevo_T24081I. Use parked checks for layout, day/night legibility, focus, swipe navigation, page switching and optional tabs. Use recorded or simulated data for warning and fault states. Label each source of evidence.
- [ ] Review the findings together. For each design choice, record **adopt**, **revise** or **drop**, with a screenshot or measurement and a short reason.
- [ ] Record the agreed scope in the parent issue. Decide whether to keep #108 open for another iteration or close it without merging. Preserve its screenshots and findings either way.

**Trackday as a product feature is a separate decision.** If retained, propose a dedicated PR with Developer Options → Show Trackday disabled by default. Verify that hiding it restores normal navigation. The redesign can ship without Trackday.

## 2. Write the two guides in parallel

After evaluating the preview, open one issue and one documentation PR for each guide. Each guide should be useful independently. Cross-link them and review one example together before starting a production dashboard.

### A. Establish the SupraLink UI design guide

**Proposed lead** — i3igpete · **Deliverable** — `docs/design/DESIGN_GUIDE.md`

- [ ] Review the [human-factors research](https://github.com/i3igpete/trackday-hmi-guide/blob/71b7200/TRACKDAY_HMI_DESIGN_GUIDE.md) together. Credit the source and identify which principles apply across SupraLink, which are track-specific and which need more evidence.
- [ ] Define reading hierarchy, layout, spacing, type sizes, units, color meanings, contrast, gauge selection, scale labels, focus, navigation and motion.
- [ ] Illustrate normal, warning, critical, stale and unavailable states. Include examples with wide values, both unit systems and cues that work without color alone.
- [ ] Show an annotated Oil & Cooling example on the 1280 × 480 target. Identify what stays consistent and what each page may customize.

**Ready to merge when** both reviewers can use the examples to assess a new layout and identify the same required changes. Mark unverified display assumptions explicitly.

### B. Establish telemetry responsiveness standards

**Proposed lead** — Maintainer · **Deliverable** — `docs/design/TELEMETRY.md`

| Signal | Proposed rule | Evidence to collect |
| --- | --- | --- |
| Boost and oil pressure | Draw the latest fresh value. Avoid an extra display timer for the number or gauge. | Replay rapid changes and compare sample timestamps with rendered values. |
| RPM and shift lights | Preserve RPM responsiveness and evaluate threshold crossings independently of digit smoothing. | Replay ramps and brief crossings. Record a separate comparison of Oil-page RPM with the factory KOMBI when available. |
| G-force | Keep the ball and trail current. Justify any separate digit cadence. | Compare motion, direction and recovery after gaps using the same input trace. |
| Temperatures | Match the useful update rate of each source. | Check fresh, stale, missing and recovered values on both diagnostic routes where supported. |
| Warnings | Evaluate from input samples independently of animation and number formatting. | Replay entry, clearance, brief excursions, missing RPM and simultaneous warnings. Document persistence separately for each alert. |

- [ ] Capture a baseline from a named `main` commit before setting numerical budgets. Record the page, signal, transport, fixture or firmware, sample count and test conditions.
- [ ] Separate requested polling interval, observed sample spacing, sample-to-render delay and physical display latency. Compare median and 95th percentile delays under the same conditions. Keep unavailable measurements explicitly marked.
- [ ] Agree on per-signal budgets, stale behavior and exceptions. Document what blocks a merge and how to reproduce each check. A requested polling interval alone cannot establish visible latency.
- [ ] In a follow-up test PR, add repeatable regression cases for the agreed rules. Start with `native/supralink/test_dashboard.c`, `test_reading_hold.cpp`, `test_topics.cpp` and `test_g_meter.cpp` in that directory. Run `bash tools/test-host.sh`. Separate host results from in-car observations.

**Ready to merge when** a reviewer can reproduce a baseline comparison, identify an artificial display delay and tell which claims still require hardware validation.

### C. Make the guides part of routine reviews

- [ ] Link both documents from `AGENTS.md`, `CONTRIBUTING.md` and the existing `automotive-ui` and `vehicle-telemetry` skills under `.agents/skills/`.
- [ ] Add a short UI section to `.github/pull_request_template.md` covering visual evidence, telemetry impact, verification and exceptions. Allow unrelated PRs to skip it.
- [ ] Walk through the template using the preview evidence. Check the links and remove duplicated rules so contributors have one place to change each standard.

## 3. Build the shared components

- [ ] Use the approved Oil & Cooling concept to identify shared colors, text styles, spacing, gauge drawing, units and state indicators. Document their use in `docs/design/COMPONENTS.md`.
- [ ] Introduce common rendering helpers in a focused PR. Keep vehicle thresholds, sampling and alert decisions separate from presentation. Extract additional helpers when a second page needs them.
- [ ] Compare existing screens before and after the shared change using identical fixtures. Check full-screen rendering, footer positions and frame timing. Resolve unintended differences before merging.

The components are ready when the first dashboard can reuse them and comparison tests confirm that existing pages still work as expected.

## 4. Redesign one page at a time

Start with Oil & Cooling because the prototype already shows pressure and temperature together. Use the lessons from the other dashboards when redesigning Home. Open each page issue as work starts.

| Order | Page | Main review question |
| --- | --- | --- |
| 1 | Oil & Cooling | Can the driver read pressure and temperatures quickly while pressure stays live and RPM keeps pace? |
| 2 | Intake & Fuel | Do the shared scales, units and labels work with the wider range of values? |
| 3 | Cylinders | Can readers compare all six values against a shared reference, including one missing value? |
| 4 | G Meter | Are direction, motion, trail and peak readings clear without redundant graphics? |
| 5 | Home | Do boost, RPM, shift lights and urgent warnings keep their priority and responsiveness? |
| 6 | Navigation and remaining screens | Do footer, menus, tuning and head-unit stats work consistently with optional tabs on and off? Split distinct changes into separate PRs. |

### Copy this checklist into each dashboard issue

- [ ] Agree on the page's main purpose, scope, owner, reference screenshots and applicable guide sections.
- [ ] Review the proposed layout with the visual guide lead before implementation. Record any approved exception and its reason.
- [ ] Open a dedicated PR from current `main`. Include before/after renders with matching data, metric and imperial units, wide values, warnings, stale data and missing readings.
- [ ] Run the relevant host tests and compare responsiveness with the agreed baseline. Verify adjacent pages, footer, focus and navigation.
- [ ] For native changes, rebuild the matching plugin and collector, refresh the bundled binaries and `installer/native.sha256`, then verify the test installer and its embedded payloads.
- [ ] Record the exact tested revision, firmware, observed results and outstanding checks. Separate emulator evidence from vehicle evidence. Resolve blocking findings.
- [ ] Obtain maintainer approval and merge the confirmed page into `main`. Close its issue and link the evidence and PR from the parent tracker.

## 5. Validate and release

Merging approved pages into `main` runs checks. The maintainer chooses when to publish. Keep the current public release available while the redesign progresses.

- [ ] Test all pages together on the final candidate. Check page changes, startup, saved settings, units, warnings, stale recovery, optional tabs and telemetry timing against the baseline.
- [ ] Verify the final dashboard payload and Windows x64 and ARM64 packages. Include the full release number in downloadable filenames and ZIP top-level folders.
- [ ] Update the main README, screenshots, download references and release notes together. Describe only features included in the candidate.
- [ ] Publish one release when the maintainer approves it. Verify the download links and package contents. Link the release and close the parent issue.

## Decisions to record

| Decision | Starting position | Decide by |
| --- | --- | --- |
| Which prototype elements should become shared rules? | Compare solid bars, G-meter treatments and alert states on the display. | Preview review |
| Should Trackday ship? | Keep it experimental. No merge required. | Separate feature decision |
| Which timing limits are acceptable? | Protect fast signals and measure the baseline first. | Telemetry guide review |
| Who owns each guide and approves exceptions? | Visual lead and maintainer review each other's work. | Before assigning guide issues |
| Which remaining screens need redesign? | Review optional screens and navigation individually. | Before finalizing page scope |

For a lasting decision, record the date, decision, rationale, evidence link and affected guide section in the relevant PR. Update the guide in that PR so future contributors can find the answer without reading old discussions.
