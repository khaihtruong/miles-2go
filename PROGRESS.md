# miles-2go Progress

## Initial CLI Skeleton
- Bootstrapped a CMake-based C++20 project (`CMakeLists.txt`, `src/`, `include/`).
- Implemented `FitProcessor` interface and a basic `main.cpp` CLI that validated `.fit` headers.
- Added README with build/run instructions.

## FIT Parsing Upgrade
- Replaced placeholder logic with a real FIT data parser:
  - Handles definition/data messages, developer-field flags, and compressed headers.
  - Decodes key record fields (timestamp, distance, speed, heart rate).
  - Tracks aggregate stats in `FitRecordSummary` (counts, distance, duration, pace metrics in miles/min-per-mile).
- Updated CLI output to display header metadata plus workout summary metrics reported in imperial units with pace formatting.
- README now reflects the richer functionality and outlines future enhancements.

## Console UI Refresh
- Enhanced CLI output into a friendlier console UI with sections (header, message counts, workout summary).
- Added interactive mode flag (`--interactive/-i`); prompts for a FIT path and defaults to bundled sample `20914334454_ACTIVITY.fit` on Enter.
- Formatting tweaks for distance/heart-rate decimals and duration display.

## Qt GUI (Optional)
- New `miles2go_gui` target (Qt Widgets) gated by `MILES2GO_ENABLE_QT_GUI` (auto-detects Qt5/Qt6).
- GUI includes:
  - Summary tab: Open a FIT file and show workout summary (distance, duration, pace, heart-rate).
  - Settings tab: placeholder fields for OpenAI/Claude API keys and model selection (not persisted/wired yet).
  - Plan tab: CSV import/export plus editable table columns (Week, Day, Workout Type, Description, Pace/Effort, Result Distance, Result Pace, Result Duration, FIT Path).
  - Plan tab can attach a FIT file to the selected row; it parses with `FitProcessor` and autofills result distance/pace/duration and stores the FIT path.
  - Plan tab now persists to a local SQLite database in the app data directory (auto-load on startup, auto-save on updates) and visually highlights result columns.
- Build: `cmake -S . -B build -DMILES2GO_ENABLE_QT_GUI=ON && cmake --build build`
- Run: `./build/miles2go_gui` (requires a display and Qt installed).

## Current Usage
```bash
cmake -S . -B build
cmake --build build
./build/miles2go_cli path/to/activity.fit
```

Running against `20914334454_ACTIVITY.fit` (sample from the repo) prints counts for definition/data messages, total distance (~6.0 mi), workout duration (~53 min), average/best pace, and heart-rate stats.

## Next Ideas
1. Decode additional fields (GPS, altitude, cadence, power) and store samples for downstream reporting.
2. Add automated tests with FIT fixtures to guard the parser.
3. Introduce export formats (JSON/CSV/PDF) once parsing covers the desired metrics.
4. GUI roadmap: add a Plan tab (CSV load/save, per-row FIT attachment), wire Settings to real LLM calls for plan adjustments, persist settings/plan state.
