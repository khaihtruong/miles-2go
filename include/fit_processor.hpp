#pragma once

#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>

struct FitHeader {
    std::uint8_t headerSize{};
    std::uint8_t protocolVersion{};
    std::uint16_t profileVersion{};
    std::uint32_t dataSize{};
    std::string dataType;
    std::uint16_t crc{};

    bool hasCrc() const { return headerSize == 14; }
};

struct FitRecordSummary {
    std::size_t messageCount{};
    double totalDistanceMeters{};
    double maxSpeedMetersPerSecond{};
    double totalSpeedMetersPerSecond{};
    std::size_t speedSampleCount{};
    double totalHeartRate{};
    std::size_t heartRateSampleCount{};
    std::uint8_t maxHeartRate{};
    std::optional<std::uint32_t> firstTimestamp;
    std::optional<std::uint32_t> lastTimestamp;

    double durationSeconds() const;
    double averageSpeedMetersPerSecond() const;
    double averageHeartRateBpm() const;
};

struct FitProcessingResult {
    FitHeader header;
    std::size_t definitionMessageCount{};
    std::size_t dataMessageCount{};
    std::size_t developerDataMessageCount{};
    FitRecordSummary recordSummary;
};

class FitProcessor {
public:
    FitProcessingResult process(const std::filesystem::path& fitPath);

private:
    static FitHeader readHeader(std::istream& input);
    static std::uint16_t readUint16(std::istream& input);
    static std::uint32_t readUint32(std::istream& input);
    static void parseDataMessages(std::istream& input, const FitHeader& header, FitProcessingResult& result);
};
