# Initial exploratory observations — 2026-10-27

`runtime/2026-10-27/*.json` contains real process executions, outputs and missing-metric fields.
`environments/*hardware.json` records the actual local machine. The earlier environment receipt preserves
the restricted inventory failure; it is not silently replaced.

| Experiment | Result | Scope |
|---|---|---|
| ImGui Settings attempt 01 | failed | synthetic mouse release lost the button position; failure preserved |
| ImGui Settings attempt 02 | passed | invalid/valid Save through injected ImGui mouse events, model changes, readback |
| Qt Settings 01 | passed | QML UI properties, clicked signal, validation and screenshot |
| RmlUi Settings 01 | passed | data model/dirty updates, dispatched Save event, validation and readback |
| Slint Settings 01 | passed | generated C++ properties/callback, validation and snapshot; stdout unavailable in this receipt |
| SDK hardware/WARP/validation | passed | opaque quad, scissor, full image/reference, fence and release |

Initial implementation receipts precede the first GraphicsUI commit, so `source_commit` is null.
They are exploratory observations, not release certification or controlled productivity trials.
The source, fixtures and lock are preserved in the initial repository commit; exact at-run source hashing
and repeated comparable runs remain in the roadmap.

ImGui samples time NewFrame + UI authoring + Render (CPU, excludes GL backend).
RmlUi samples time Context::Update only. These are **different intervals** and cannot establish a ranking.
Process wall times include startup, fixed smoke timers and shutdown; they are not TTFA/TTFI or frame times.
Productivity milestones, OS IME, accessibility, GPU UI timings and display latency remain unmeasured.
No general framework performance or productivity superiority claim is made.

PPM screenshots stay local and have lossless PNG counterparts when converted for repository viewing.
Source-controlled PNGs preserve actual rendered pixels; font files and external dependencies are excluded.
Full feature checks, matched design, Dashboard/Editor parity and change trials remain open.
