#include "fit_processor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace {

constexpr std::uint8_t COMPRESSED_HEADER_MASK = 0x80;
constexpr std::uint8_t COMPRESSED_HEADER_LOCAL_SHIFT = 5;
constexpr std::uint8_t COMPRESSED_HEADER_LOCAL_MASK = 0x03;
constexpr std::uint8_t COMPRESSED_HEADER_TIMESTAMP_MASK = 0x1F;

constexpr std::uint8_t NORMAL_HEADER_DEFINITION_MASK = 0x40;
constexpr std::uint8_t NORMAL_HEADER_DEVELOPER_MASK = 0x20;
constexpr std::uint8_t NORMAL_HEADER_LOCAL_MASK = 0x0F;

constexpr std::uint16_t GLOBAL_MESSAGE_RECORD = 20;

struct FieldDefinition {
    std::uint8_t fieldDefinitionNumber{};
    std::uint8_t size{};
    std::uint8_t baseType{};
};

struct DeveloperFieldDefinition {
    std::uint8_t fieldNumber{};
    std::uint8_t size{};
    std::uint8_t developerDataIndex{};
};

struct DefinitionMessage {
    std::uint8_t localMessageNumber{};
    bool littleEndian{true};
    std::uint16_t globalMessageNumber{};
    std::vector<FieldDefinition> fields;
    std::vector<DeveloperFieldDefinition> developerFields;
};

struct ParserState {
    std::array<std::optional<DefinitionMessage>, 16> definitions{};
    std::uint32_t lastTimestamp{0};
    bool hasLastTimestamp{false};

    std::uint32_t applyCompressedTimestamp(std::uint8_t offset) {
        if (!hasLastTimestamp) {
            throw std::runtime_error("Compressed timestamp encountered before any absolute timestamp");
        }

        std::uint32_t candidate = (lastTimestamp & ~0x1FU) | offset;
        if (candidate <= lastTimestamp) {
            candidate += 0x20;
        }
        lastTimestamp = candidate;
        return lastTimestamp;
    }

    void updateTimestamp(std::uint32_t timestamp) {
        lastTimestamp = timestamp;
        hasLastTimestamp = true;
    }
};

void readExact(std::istream& input,
               char* destination,
               std::size_t count,
               std::uint32_t& bytesProcessed,
               std::uint32_t dataSize) {
    if (bytesProcessed + count > dataSize) {
        throw std::runtime_error("FIT stream ended unexpectedly inside data section");
    }

    input.read(destination, static_cast<std::streamsize>(count));
    if (!input) {
        throw std::runtime_error("Failed to read expected number of bytes from FIT stream");
    }

    bytesProcessed += static_cast<std::uint32_t>(count);
}

std::uint16_t readUint16FromBytes(const std::uint8_t* data, bool littleEndian) {
    if (littleEndian) {
        return static_cast<std::uint16_t>(data[0] | (data[1] << 8));
    }
    return static_cast<std::uint16_t>((data[0] << 8) | data[1]);
}

std::uint32_t readUint32FromBytes(const std::uint8_t* data, bool littleEndian) {
    if (littleEndian) {
        return static_cast<std::uint32_t>(
            data[0] |
            (data[1] << 8) |
            (data[2] << 16) |
            (data[3] << 24)
        );
    }
    return static_cast<std::uint32_t>(
        (data[0] << 24) |
        (data[1] << 16) |
        (data[2] << 8) |
        data[3]
    );
}

std::size_t calculatePayloadSize(const DefinitionMessage& definition) {
    std::size_t total = 0;
    for (const auto& field : definition.fields) {
        total += field.size;
    }
    for (const auto& field : definition.developerFields) {
        total += field.size;
    }
    return total;
}

DefinitionMessage readDefinition(std::istream& input,
                                 std::uint8_t localMessageNumber,
                                 bool hasDeveloperData,
                                 std::uint32_t& bytesProcessed,
                                 std::uint32_t dataSize) {
    DefinitionMessage message;
    message.localMessageNumber = localMessageNumber;

    char reserved{};
    readExact(input, &reserved, 1, bytesProcessed, dataSize);

    char architecture{};
    readExact(input, &architecture, 1, bytesProcessed, dataSize);
    message.littleEndian = architecture == 0;

    std::array<char, 2> globalNumberBuffer{};
    readExact(input, globalNumberBuffer.data(), globalNumberBuffer.size(), bytesProcessed, dataSize);
    message.globalMessageNumber = readUint16FromBytes(
        reinterpret_cast<const std::uint8_t*>(globalNumberBuffer.data()),
        message.littleEndian
    );

    char fieldCountChar{};
    readExact(input, &fieldCountChar, 1, bytesProcessed, dataSize);
    const auto fieldCount = static_cast<std::size_t>(static_cast<unsigned char>(fieldCountChar));

    message.fields.reserve(fieldCount);
    for (std::size_t i = 0; i < fieldCount; ++i) {
        std::array<char, 3> buffer{};
        readExact(input, buffer.data(), buffer.size(), bytesProcessed, dataSize);
        FieldDefinition field{};
        field.fieldDefinitionNumber = static_cast<std::uint8_t>(buffer[0]);
        field.size = static_cast<std::uint8_t>(buffer[1]);
        field.baseType = static_cast<std::uint8_t>(buffer[2]);
        message.fields.push_back(field);
    }

    if (hasDeveloperData) {
        char developerFieldCountChar{};
        readExact(input, &developerFieldCountChar, 1, bytesProcessed, dataSize);
        const auto developerFieldCount = static_cast<std::size_t>(static_cast<unsigned char>(developerFieldCountChar));
        message.developerFields.reserve(developerFieldCount);

        for (std::size_t i = 0; i < developerFieldCount; ++i) {
            std::array<char, 3> buffer{};
            readExact(input, buffer.data(), buffer.size(), bytesProcessed, dataSize);
            DeveloperFieldDefinition developerField{};
            developerField.fieldNumber = static_cast<std::uint8_t>(buffer[0]);
            developerField.size = static_cast<std::uint8_t>(buffer[1]);
            developerField.developerDataIndex = static_cast<std::uint8_t>(buffer[2]);
            message.developerFields.push_back(developerField);
        }
    }

    return message;
}

void processRecordMessage(const DefinitionMessage& definition,
                          const std::vector<std::uint8_t>& payload,
                          const std::optional<std::uint32_t>& forcedTimestamp,
                          ParserState& state,
                          FitProcessingResult& result) {
    std::optional<std::uint32_t> timestamp = forcedTimestamp;
    std::optional<double> distanceMeters;
    std::optional<double> speedMetersPerSecond;
    std::optional<std::uint8_t> heartRate;

    std::size_t offset = 0;
    for (const auto& field : definition.fields) {
        const auto* data = payload.data() + offset;

        switch (field.fieldDefinitionNumber) {
            case 253: { // timestamp
                if (!timestamp && field.size >= 4) {
                    const auto raw = readUint32FromBytes(data, definition.littleEndian);
                    if (raw != 0xFFFFFFFF) {
                        timestamp = raw;
                        state.updateTimestamp(raw);
                    }
                }
                break;
            }
            case 5: { // distance (scale 100, meters)
                if (field.size >= 4) {
                    const auto raw = readUint32FromBytes(data, definition.littleEndian);
                    if (raw != 0xFFFFFFFF) {
                        distanceMeters = static_cast<double>(raw) / 100.0;
                    }
                }
                break;
            }
            case 6: { // speed (scale 1000, m/s)
                if (field.size >= 2) {
                    const auto raw = readUint16FromBytes(data, definition.littleEndian);
                    if (raw != 0xFFFF) {
                        speedMetersPerSecond = static_cast<double>(raw) / 1000.0;
                    }
                }
                break;
            }
            case 3: { // heart rate (bpm)
                if (field.size >= 1) {
                    const auto raw = static_cast<std::uint8_t>(data[0]);
                    if (raw != 0xFF) {
                        heartRate = raw;
                    }
                }
                break;
            }
            default:
                break;
        }

        offset += field.size;
    }

    auto& summary = result.recordSummary;
    summary.messageCount++;

    if (timestamp) {
        if (!summary.firstTimestamp) {
            summary.firstTimestamp = timestamp;
        }
        summary.lastTimestamp = timestamp;
    }

    if (distanceMeters) {
        summary.totalDistanceMeters = std::max(summary.totalDistanceMeters, *distanceMeters);
    }

    if (speedMetersPerSecond) {
        summary.totalSpeedMetersPerSecond += *speedMetersPerSecond;
        summary.speedSampleCount++;
        summary.maxSpeedMetersPerSecond = std::max(summary.maxSpeedMetersPerSecond, *speedMetersPerSecond);
    }

    if (heartRate) {
        summary.totalHeartRate += static_cast<double>(*heartRate);
        summary.heartRateSampleCount++;
        summary.maxHeartRate = std::max(summary.maxHeartRate, *heartRate);
    }
}

void handleDataMessage(std::istream& input,
                       ParserState& state,
                       const FitHeader& header,
                       std::uint8_t localMessageNumber,
                       const std::optional<std::uint32_t>& forcedTimestamp,
                       std::uint32_t& bytesProcessed,
                       FitProcessingResult& result) {
    const auto& definitionOpt = state.definitions.at(localMessageNumber);
    if (!definitionOpt) {
        throw std::runtime_error("Data message encountered without prior definition");
    }

    const auto payloadSize = calculatePayloadSize(*definitionOpt);
    std::vector<std::uint8_t> payload(payloadSize);
    if (!payload.empty()) {
        readExact(input, reinterpret_cast<char*>(payload.data()), payload.size(), bytesProcessed, header.dataSize);
    }

    result.dataMessageCount++;
    if (!definitionOpt->developerFields.empty()) {
        result.developerDataMessageCount++;
    }

    if (definitionOpt->globalMessageNumber == GLOBAL_MESSAGE_RECORD) {
        processRecordMessage(*definitionOpt, payload, forcedTimestamp, state, result);
    }
}

} // namespace

FitProcessingResult FitProcessor::process(const std::filesystem::path& fitPath) {
    std::ifstream input(fitPath, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Unable to open FIT file: " + fitPath.string());
    }

    auto header = readHeader(input);

    FitProcessingResult result;
    result.header = header;
    parseDataMessages(input, header, result);
    return result;
}

FitHeader FitProcessor::readHeader(std::istream& input) {
    FitHeader header;

    if (!input.read(reinterpret_cast<char*>(&header.headerSize), sizeof(header.headerSize))) {
        throw std::runtime_error("Truncated FIT header (size byte missing)");
    }

    if (header.headerSize != 12 && header.headerSize != 14) {
        throw std::runtime_error("Unexpected FIT header size: " + std::to_string(header.headerSize));
    }

    if (!input.read(reinterpret_cast<char*>(&header.protocolVersion), sizeof(header.protocolVersion))) {
        throw std::runtime_error("Truncated FIT header (protocol version)");
    }

    header.profileVersion = readUint16(input);
    header.dataSize = readUint32(input);

    header.dataType.resize(4);
    if (!input.read(header.dataType.data(), header.dataType.size())) {
        throw std::runtime_error("Truncated FIT header (data type)");
    }
    if (header.dataType != ".FIT") {
        throw std::runtime_error("Unexpected FIT identifier: " + header.dataType);
    }

    if (header.hasCrc()) {
        header.crc = readUint16(input);
    }

    return header;
}

void FitProcessor::parseDataMessages(std::istream& input, const FitHeader& header, FitProcessingResult& result) {
    ParserState state;
    std::uint32_t bytesProcessed = 0;

    while (bytesProcessed < header.dataSize) {
        char recordHeaderChar{};
        input.read(&recordHeaderChar, 1);
        if (!input) {
            throw std::runtime_error("Unexpected end of stream while reading FIT record header");
        }

        const auto recordHeader = static_cast<std::uint8_t>(recordHeaderChar);
        bytesProcessed += 1;

        if (recordHeader & COMPRESSED_HEADER_MASK) {
            const auto localMessageNumber =
                static_cast<std::uint8_t>((recordHeader >> COMPRESSED_HEADER_LOCAL_SHIFT) & COMPRESSED_HEADER_LOCAL_MASK);
            const auto timestampOffset = static_cast<std::uint8_t>(recordHeader & COMPRESSED_HEADER_TIMESTAMP_MASK);
            const auto timestamp = state.applyCompressedTimestamp(timestampOffset);
            handleDataMessage(input, state, header, localMessageNumber, timestamp, bytesProcessed, result);
            continue;
        }

        const bool isDefinition = (recordHeader & NORMAL_HEADER_DEFINITION_MASK) != 0;
        const bool hasDeveloperData = (recordHeader & NORMAL_HEADER_DEVELOPER_MASK) != 0;
        const auto localMessageNumber = static_cast<std::uint8_t>(recordHeader & NORMAL_HEADER_LOCAL_MASK);

        if (isDefinition) {
            auto definition = readDefinition(input, localMessageNumber, hasDeveloperData, bytesProcessed, header.dataSize);
            state.definitions[localMessageNumber] = std::move(definition);
            result.definitionMessageCount++;
            continue;
        }

        handleDataMessage(input, state, header, localMessageNumber, std::nullopt, bytesProcessed, result);
    }
}

std::uint16_t FitProcessor::readUint16(std::istream& input) {
    std::array<unsigned char, 2> buffer{};
    if (!input.read(reinterpret_cast<char*>(buffer.data()), buffer.size())) {
        throw std::runtime_error("Unexpected end of stream while reading uint16");
    }

    return static_cast<std::uint16_t>(buffer[0] | (buffer[1] << 8));
}

std::uint32_t FitProcessor::readUint32(std::istream& input) {
    std::array<unsigned char, 4> buffer{};
    if (!input.read(reinterpret_cast<char*>(buffer.data()), buffer.size())) {
        throw std::runtime_error("Unexpected end of stream while reading uint32");
    }

    return static_cast<std::uint32_t>(
        buffer[0] |
        (buffer[1] << 8) |
        (buffer[2] << 16) |
        (buffer[3] << 24)
    );
}

double FitRecordSummary::durationSeconds() const {
    if (!firstTimestamp || !lastTimestamp || *lastTimestamp < *firstTimestamp) {
        return 0.0;
    }
    return static_cast<double>(*lastTimestamp - *firstTimestamp);
}

double FitRecordSummary::averageSpeedMetersPerSecond() const {
    if (speedSampleCount == 0) {
        return 0.0;
    }
    return totalSpeedMetersPerSecond / static_cast<double>(speedSampleCount);
}

double FitRecordSummary::averageHeartRateBpm() const {
    if (heartRateSampleCount == 0) {
        return 0.0;
    }
    return totalHeartRate / static_cast<double>(heartRateSampleCount);
}
