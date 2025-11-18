# miles-2go CLI

Minimal C++20 command-line application that inspects Garmin `.fit` files. It now parses the data section, decodes record messages, and reports aggregate workout statistics (distance, duration, pace in min/mi, and heart-rate summaries) in imperial units.

## Prerequisites

- CMake ≥ 3.16
- A modern C++20 compiler (Clang, GCC, or MSVC)
- Optional GUI: Qt 6 (Widgets) preferred; Qt 5 (Widgets) also works.

## Building

```bash
cmake -S . -B build
cmake --build build
```

The resulting executable will be `build/miles2go_cli`.

## Usage

```bash
# quick interactive mode (auto-prompts and will use the bundled sample if you hit Enter)
./build/miles2go_cli --interactive

# direct usage
./build/miles2go_cli path/to/activity.fit
```

The CLI now opens with a small console UI: a banner, sections for header + message counts, and a formatted workout summary (distance, duration, average/best pace, heart-rate statistics). Interactive mode prompts for a path and defaults to the included `20914334454_ACTIVITY.fit` fixture if you just press Enter.

### Qt GUI (optional)

- Build (enabled by default if Qt is available):
  ```bash
  cmake -S . -B build -DMILES2GO_ENABLE_QT_GUI=ON
  cmake --build build
  ```
- Run: `./build/miles2go_gui`
- Click **Open FIT…**, choose a `.fit` file (or the bundled `20914334454_ACTIVITY.fit`), and the window will show the workout summary. The **Settings** tab includes placeholder fields for OpenAI/Claude API keys and model selection (not persisted yet).

## Next Steps

1. **Expand record decoding**: track additional fields such as altitude, cadence, power, and GPS positions so downstream exports (JSON, CSV, PDF) have richer data.
2. **Add unit tests**: capture sample FIT fixtures and validate header parsing plus downstream decoding.
3. **Extend the CLI**: add subcommands (e.g., `summary`, `export-json`, `split`) using a lightweight argument parser such as `CLI11`.
4. **Export reports**: format the parsed stats into JSON/CSV or create an HTML/PDF report for easy sharing.
