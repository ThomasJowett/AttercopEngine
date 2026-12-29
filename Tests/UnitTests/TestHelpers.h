#pragma once

#include "Logging/Logger.h"
#include "math/Vector3f.h"

#include <spdlog/sinks/ostream_sink.h>

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <string>
#include <memory>
#include <utility>
#include <spdlog/common.h>
#include <vector>

// A file in the repository, for tests that need a real asset
inline std::filesystem::path RepositoryPath(const std::filesystem::path& relativePath)
{
	return std::filesystem::path(ATTERCOP_SOURCE_DIR) / relativePath;
}

// The value read through volatile, so the compiler can't work out at compile time what's built from it. sinf and cosf of
// constants can round differently from the run-time library (macOS x64), which breaks exact comparisons
inline float AtRunTime(float value)
{
	volatile float copy = value;
	return copy;
}

inline Vector3f AtRunTime(const Vector3f& value)
{
	return Vector3f(AtRunTime(value.x), AtRunTime(value.y), AtRunTime(value.z));
}

// Collects a logger's warnings, the engine's by default, while it exists
struct WarningCapture
{
	std::ostringstream stream;
	std::shared_ptr<spdlog::sinks::ostream_sink_mt> sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(stream);
	std::shared_ptr<spdlog::logger> logger;

	explicit WarningCapture(std::shared_ptr<spdlog::logger> logger = Logger::GetEngineLogger()) : logger(std::move(logger))
	{
		sink->set_level(spdlog::level::warn);
		this->logger->sinks().push_back(sink);
	}
	~WarningCapture()
	{
		std::vector<spdlog::sink_ptr>& sinks = logger->sinks();
		sinks.erase(std::remove(sinks.begin(), sinks.end(), sink), sinks.end());
	}
	std::string Text()
	{
		logger->flush();
		return stream.str();
	}
};
