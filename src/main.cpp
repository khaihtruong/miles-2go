#include "fit_processor.hpp"

#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>

namespace {

constexpr double METERS_PER_MILE = 1609.34;

std::string formatDuration(double seconds) {
    if (seconds <= 0.0) {
        return "00:00:00";
    }

    const auto totalSeconds = static_cast<long long>(seconds + 0.5);
    const auto hours = totalSeconds / 3600;
    const auto minutes = (totalSeconds % 3600) / 60;
    const auto secs = totalSeconds % 60;

    std::ostringstream oss;
    oss << std::setfill('0') << std::setw(2) << hours << ':'
        << std::setw(2) << minutes << ':'
        << std::setw(2) << secs;
    return oss.str();
}

double metersToMiles(double meters) {
    return meters / METERS_PER_MILE;
}

std::string formatPace(double speedMetersPerSecond) {
    if (speedMetersPerSecond <= 0.0) {
        return "N/A";
    }

    const auto totalSeconds = static_cast<int>(std::round(METERS_PER_MILE / speedMetersPerSecond));
    const auto minutes = totalSeconds / 60;
    const auto seconds = totalSeconds % 60;

    std::ostringstream oss;
    oss << minutes << ':' << std::setw(2) << std::setfill('0') << seconds << " min/mi";
    return oss.str();
}

std::string formatNumber(double value, int precision) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(precision) << value;
    return oss.str();
}

} // namespace

void printUsage(const char* exeName) {
    std::cerr << "Usage: " << exeName << " [--interactive|-i] <path/to/activity.fit>\n";
    std::cerr << " - Provide a FIT file directly or run in interactive mode to be prompted.\n";
}

void printBanner() {
    std::cout << "=====================================\n";
    std::cout << "   miles-2go — FIT activity viewer\n";
    std::cout << "=====================================\n\n";
}

void printSectionTitle(const std::string& title) {
    std::cout << "\n" << title << '\n';
    std::cout << std::string(title.size(), '-') << '\n';
}

void printStatRow(const std::string& label, const std::string& value) {
    std::cout << "  " << std::left << std::setw(28) << label << value << '\n';
}

std::optional<std::filesystem::path> promptForFitPath(const std::filesystem::path& defaultSample) {
    const bool hasSample = !defaultSample.empty() && std::filesystem::exists(defaultSample);
    for (int attempt = 0; attempt < 3; ++attempt) {
        std::cout << "Enter a FIT file path";
        if (hasSample) {
            std::cout << " [press Enter to use " << defaultSample.filename().string() << "]";
        }
        std::cout << ":\n> ";

        std::string input;
        if (!std::getline(std::cin, input)) {
            return std::nullopt;
        }

        if (input.empty() && hasSample) {
            return defaultSample;
        }

        if (input.empty()) {
            std::cout << "No path entered. Please try again.\n";
            continue;
        }

        std::filesystem::path chosen = input;
        if (!chosen.is_absolute()) {
            chosen = std::filesystem::current_path() / chosen;
        }

        if (std::filesystem::exists(chosen)) {
            return chosen;
        }

        std::cout << "File not found: " << chosen << "\n";
    }

    return std::nullopt;
}

void printSummaryView(const FitProcessingResult& result, const std::filesystem::path& fitPath) {
    printBanner();
    std::cout << "Loaded file: " << fitPath << "\n";

    printSectionTitle("Header");
    printStatRow("Header size", std::to_string(static_cast<int>(result.header.headerSize)) + " bytes");
    printStatRow("Protocol version", std::to_string(static_cast<int>(result.header.protocolVersion)));
    printStatRow("Profile version", std::to_string(result.header.profileVersion));
    printStatRow("Data size", std::to_string(result.header.dataSize) + " bytes");
    printStatRow("CRC present", result.header.hasCrc() ? "yes" : "no");

    printSectionTitle("Messages");
    printStatRow("Definition messages", std::to_string(result.definitionMessageCount));
    printStatRow("Data messages", std::to_string(result.dataMessageCount));
    printStatRow("Developer data messages", std::to_string(result.developerDataMessageCount));
    printStatRow("Record messages parsed", std::to_string(result.recordSummary.messageCount));

    if (result.recordSummary.messageCount == 0) {
        std::cout << "\nNo record messages found.\n";
        return;
    }

    const auto& records = result.recordSummary;
    const auto totalDistanceMiles = metersToMiles(records.totalDistanceMeters);
    const auto durationSeconds = records.durationSeconds();
    const auto avgSpeedDistance = durationSeconds > 0.0
        ? records.totalDistanceMeters / durationSeconds
        : 0.0;
    const auto avgSpeedSamples = records.averageSpeedMetersPerSecond();

    printSectionTitle("Workout Summary");
    printStatRow("Total distance", formatNumber(totalDistanceMiles, 2) + " mi");
    printStatRow("Duration", formatDuration(durationSeconds) + " (" + formatNumber(durationSeconds, 0) + " s)");
    printStatRow("Average pace (distance/time)", formatPace(avgSpeedDistance));
    printStatRow("Average pace (samples)", formatPace(avgSpeedSamples));
    printStatRow("Best pace", formatPace(records.maxSpeedMetersPerSecond));
    printStatRow("Average heart rate", formatNumber(records.averageHeartRateBpm(), 1) + " bpm");
    printStatRow("Max heart rate", std::to_string(static_cast<int>(records.maxHeartRate)) + " bpm");
}

int main(int argc, char** argv) {
    std::filesystem::path fitPath;
    bool interactiveMode = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        }
        if (arg == "-i" || arg == "--interactive") {
            interactiveMode = true;
            continue;
        }
        if (fitPath.empty()) {
            fitPath = arg;
        } else {
            std::cerr << "Unexpected argument: " << arg << "\n";
            printUsage(argv[0]);
            return 1;
        }
    }

    if (fitPath.empty()) {
        interactiveMode = true;
    }

    if (interactiveMode) {
        const auto samplePath = std::filesystem::current_path() / "20914334454_ACTIVITY.fit";
        const auto chosen = promptForFitPath(samplePath);
        if (!chosen) {
            std::cerr << "No FIT file selected. Exiting.\n";
            return 1;
        }
        fitPath = *chosen;
    }

    if (!std::filesystem::exists(fitPath)) {
        std::cerr << "File not found: " << fitPath << '\n';
        return 1;
    }

    FitProcessor processor;

    try {
        const auto result = processor.process(fitPath);
        printSummaryView(result, fitPath);
    } catch (const std::exception& ex) {
        std::cerr << "Failed to process FIT file: " << ex.what() << '\n';
        return 1;
    }

    return 0;
}
