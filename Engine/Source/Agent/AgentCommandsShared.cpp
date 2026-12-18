#include "Pch.h"

#include "Agent/AgentCommandsShared.h"

#include "Agent/Commands/CellCoordinateProbe.h"
#include "Agent/Commands/CrashReportHarnessRig.h"

namespace engine
{

static common::LogLevel ParseLogLevel(std::string_view name)
{
	if (name == "Verbose")
	{
		return kVerbose;
	}
	if (name == "Debug")
	{
		return kDebug;
	}
	if (name == "Info")
	{
		return kInfo;
	}
	if (name == "Warning")
	{
		return kWarning;
	}
	if (name == "Error")
	{
		return kError;
	}
	throw std::runtime_error("unknown log level");
}

static const char* LogLevelName(common::LogLevel eLevel)
{
	switch (eLevel)
	{
		case kVerbose: return "Verbose";
		case kDebug: return "Debug";
		case kInfo: return "Info";
		case kWarning: return "Warning";
		case kError: return "Error";
	}
	ASSERT(false);
	std::unreachable();
}

static common::LogCategory ParseLogCategory(std::string_view name)
{
	for (int64_t i = 0; i < common::kiLogCategoryCount; ++i)
	{
		if (name == common::kpcLogCategoryNames[i])
		{
			return static_cast<common::LogCategory>(i);
		}
	}
	throw std::runtime_error("unknown log category");
}

static void CommandPing([[maybe_unused]] const nlohmann::json& rParameters, nlohmann::json& rResult, int64_t iGameTick)
{
#if defined(BT_CLIENT)
	rResult["build"] = "client";
#else
	rResult["build"] = "server";
#endif
	rResult["tick"] = iGameTick;
}

static void CommandQuit([[maybe_unused]] const nlohmann::json& rParameters, nlohmann::json& rResult)
{
	rResult = nlohmann::json::object();
	engine::gbQuit.store(true, std::memory_order_relaxed);
}

static void CommandFlushLogs([[maybe_unused]] const nlohmann::json& rParameters, nlohmann::json& rResult)
{
	common::FlushLogSink();
	rResult = nlohmann::json::object();
}

static void CommandSetLogLevel(const nlohmann::json& rParameters, nlohmann::json& rResult)
{
	if (!rParameters.contains("level"))
	{
		throw std::runtime_error("set_log_level requires 'level'");
	}
	common::LogLevel eLevel = ParseLogLevel(rParameters.at("level").get<std::string>());

	rResult = nlohmann::json::object();

	// LOG() compile-eliminates any line below a category's compile-time floor (kpeLogLevels), so storing a runtime
	// level below that floor can never actually emit. Clamp to the floor and report the effective level(s) back.
	auto ApplyClamped = [eLevel](common::LogCategory eCategory) -> common::LogLevel
	{
		common::LogLevel eFloor = kpeLogLevels[static_cast<int64_t>(eCategory)];
		common::LogLevel eEffective = eLevel < eFloor ? eFloor : eLevel;
		common::SetLogRuntimeLevel(eCategory, eEffective);
		return eEffective;
	};

	if (rParameters.contains("category"))
	{
		common::LogCategory eCategory = ParseLogCategory(rParameters.at("category").get<std::string>());
		rResult["effective"] = LogLevelName(ApplyClamped(eCategory));
	}
	else
	{
		nlohmann::json effective = nlohmann::json::object();
		for (int64_t i = 0; i < common::kiLogCategoryCount; ++i)
			effective[common::kpcLogCategoryNames[i]] = LogLevelName(ApplyClamped(static_cast<common::LogCategory>(i)));
		rResult["effective"] = std::move(effective);
	}
}

nlohmann::json AgentCoordinateJson(GridCoord coordinate)
{
	return nlohmann::json::array({coordinate.iQ, coordinate.iR});
}

nlohmann::json AgentLocalPositionJson(FXMVECTOR vecLocalPosition)
{
	return nlohmann::json::array({XMVectorGetX(vecLocalPosition), XMVectorGetY(vecLocalPosition), XMVectorGetZ(vecLocalPosition)});
}

int64_t AgentGridCoordinateValue(const nlohmann::json& rValue, std::string_view name)
{
	if (!rValue.is_number_integer())
	{
		throw std::runtime_error(std::format("{} must be an array of 2 integers", name));
	}

	if (rValue.is_number_unsigned())
	{
		if (!std::in_range<int32_t>(rValue.get<uint64_t>()))
		{
			throw std::runtime_error(std::format("{} values must fit in a signed 32-bit integer", name));
		}
		int64_t iValue = rValue.get<int64_t>();
		return iValue;
	}

	int64_t iValue = rValue.get<int64_t>();
	if (!std::in_range<int32_t>(iValue))
	{
		throw std::runtime_error(std::format("{} values must fit in a signed 32-bit integer", name));
	}
	return iValue;
}

GridCoord CoordinateFromParameter(const nlohmann::json& rParameters, std::string_view key)
{
	if (!rParameters.contains(key) || !rParameters.at(std::string(key)).is_array() || rParameters.at(std::string(key)).size() != 2)
	{
		std::string message("'");
		message.append(key);
		message.append("' must be a [q,r] array");
		throw std::runtime_error(message);
	}
	const nlohmann::json& rCoordinate = rParameters.at(std::string(key));
	std::string name = std::format("'{}'", key);
	return GridCoord {.iQ = static_cast<int32_t>(AgentGridCoordinateValue(rCoordinate.at(0), name)), .iR = static_cast<int32_t>(AgentGridCoordinateValue(rCoordinate.at(1), name))};
}

float AgentFloatValue(const nlohmann::json& rValue, std::string_view name)
{
	// The transport parse already rejects a literal that overflows double, so only the narrowing to float can leave
	// the finite range.
	if (rValue.is_number())
	{
		double fValue = rValue.get<double>();
		if (std::abs(fValue) <= std::numeric_limits<float>::max())
		{
			return static_cast<float>(fValue);
		}
	}
	throw std::runtime_error(std::format("'{}' must be a finite number within the float range", name));
}

bool ExecuteSharedAgentCommand(std::string_view command, const nlohmann::json& rParameters, nlohmann::json& rResult, int64_t iGameTick)
{
	if (command == "ping")
	{
		CommandPing(rParameters, rResult, iGameTick);
	}
	else if (command == "quit")
	{
		CommandQuit(rParameters, rResult);
	}
	else if (command == "flush_logs")
	{
		CommandFlushLogs(rParameters, rResult);
	}
	else if (command == "set_log_level")
	{
		CommandSetLogLevel(rParameters, rResult);
	}
	else if (command == "crash_report_harness_rig")
	{
		CommandCrashReportHarnessRig(rParameters, rResult);
	}
	else if (command == "cell_coordinate_probe")
	{
		CommandCellCoordinateProbe(rParameters, rResult);
	}
	else
	{
		return false;
	}
	return true;
}

} // namespace engine
