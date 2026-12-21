#pragma once

namespace common
{

enum class ModelHardpointKind : uint8_t
{
	kMissileTube,
	kFighterLaunchBay,
};

inline constexpr const char* kpcModelHardpointKindNames[] = {"missileTube", "fighterLaunchBay"};

// Both vectors are in pre-alignment rest model coordinates, the space of ModelMetadata::f3Offset. The direction is
// stored as read: nonzero, not necessarily unit length.
struct ModelHardpoint
{
	ModelHardpointKind eKind = ModelHardpointKind::kMissileTube;
	XMFLOAT3A f3Position {};
	XMFLOAT3A f3Direction {};
};

// An adjacent `.model.json` sidecar's alignment, navigation obstacle tag and hardpoints, read by DataPacker export and
// ModelViewer authoring. Its "hitbox" key has its own reader, ReadModelHitboxCornerCount.
struct ModelMetadata
{
	XMFLOAT3A f3RotationDegrees {};
	XMFLOAT3A f3Scale {1.0f, 1.0f, 1.0f};
	XMFLOAT3A f3Offset {};
	bool bNavigationObstacle = false;
	std::vector<ModelHardpoint> hardpoints;
};

inline nlohmann::json ReadModelMetadataJson(const std::filesystem::path& rMetadataPath)
{
	std::vector<std::byte> metadataBytes = ReadEntireFile(rMetadataPath);
	const char* pcMetadata = reinterpret_cast<const char*>(metadataBytes.data());
	return nlohmann::json::parse(pcMetadata, pcMetadata + std::ssize(metadataBytes));
}

inline XMFLOAT3A ReadModelMetadataVector(const nlohmann::json& rMetadata, std::string_view name, const std::filesystem::path& rMetadataPath)
{
	const nlohmann::json& rValues = rMetadata.at(name);
	if (!rValues.is_array() || rValues.size() != 3)
	{
		throw std::runtime_error(std::format("\"{}\" {} must contain exactly three numeric components", rMetadataPath.string(), name));
	}
	float pfValues[3] {};
	for (int64_t i = 0; i < std::ssize(pfValues); ++i)
	{
		if (!rValues.at(static_cast<size_t>(i)).is_number())
		{
			throw std::runtime_error(std::format("\"{}\" {} component {} must be numeric", rMetadataPath.string(), name, i));
		}
		double fValue = rValues.at(static_cast<size_t>(i)).get<double>();
		if (!std::isfinite(fValue) || std::abs(fValue) > std::numeric_limits<float>::max())
		{
			throw std::runtime_error(std::format("\"{}\" {} component {} must fit in a finite float", rMetadataPath.string(), name, i));
		}
		pfValues[i] = static_cast<float>(fValue);
	}
	return XMFLOAT3A(pfValues[0], pfValues[1], pfValues[2]);
}

// Trust boundary: the sidecar is an authored source file, parsed by ReadModelMetadataJson. Throws std::exception on any
// invalid record.
inline ModelMetadata ReadModelMetadata(const nlohmann::json& rMetadata, const std::filesystem::path& rMetadataPath)
{
	if (!rMetadata.is_object() || !rMetadata.at("version").is_number_integer() || rMetadata.at("version") != 8)
	{
		throw std::runtime_error(std::format("\"{}\" must contain model metadata version 8", rMetadataPath.string()));
	}
	const nlohmann::json& rNavigationObstacle = rMetadata.at("navigationObstacle");
	if (!rNavigationObstacle.is_boolean())
	{
		throw std::runtime_error(std::format("\"{}\" navigationObstacle must be true or false", rMetadataPath.string()));
	}
	ModelMetadata modelMetadata
	{
		.f3RotationDegrees = ReadModelMetadataVector(rMetadata, "rotationDegrees", rMetadataPath),
		.f3Scale = ReadModelMetadataVector(rMetadata, "scale", rMetadataPath),
		.f3Offset = ReadModelMetadataVector(rMetadata, "offset", rMetadataPath),
		.bNavigationObstacle = rNavigationObstacle.get<bool>(),
	};
	if (modelMetadata.f3Scale.x <= 0.0f || modelMetadata.f3Scale.y <= 0.0f || modelMetadata.f3Scale.z <= 0.0f)
	{
		throw std::runtime_error(std::format("\"{}\" scale components must be positive", rMetadataPath.string()));
	}
	const nlohmann::json& rHardpoints = rMetadata.at("hardpoints");
	if (!rHardpoints.is_array())
	{
		throw std::runtime_error(std::format("\"{}\" hardpoints must be an array", rMetadataPath.string()));
	}
	modelMetadata.hardpoints.reserve(rHardpoints.size());
	for (const nlohmann::json& rHardpoint : rHardpoints)
	{
		if (!rHardpoint.is_object())
		{
			throw std::runtime_error(std::format("\"{}\" hardpoints entries must be objects", rMetadataPath.string()));
		}
		const nlohmann::json& rKind = rHardpoint.at("kind");
		const char* const* ppcKindName = std::find(std::begin(kpcModelHardpointKindNames), std::end(kpcModelHardpointKindNames), rKind);
		if (ppcKindName == std::end(kpcModelHardpointKindNames))
		{
			throw std::runtime_error(std::format("\"{}\" hardpoint kind must be missileTube or fighterLaunchBay", rMetadataPath.string()));
		}
		ModelHardpoint& rHardpointRecord = modelMetadata.hardpoints.emplace_back(ModelHardpoint
		{
			.eKind = static_cast<ModelHardpointKind>(ppcKindName - std::begin(kpcModelHardpointKindNames)),
			.f3Position = ReadModelMetadataVector(rHardpoint, "position", rMetadataPath),
			.f3Direction = ReadModelMetadataVector(rHardpoint, "direction", rMetadataPath),
		});
		if (rHardpointRecord.f3Direction.x == 0.0f && rHardpointRecord.f3Direction.y == 0.0f && rHardpointRecord.f3Direction.z == 0.0f)
		{
			throw std::runtime_error(std::format("\"{}\" hardpoints direction must be nonzero", rMetadataPath.string()));
		}
	}
	return modelMetadata;
}

// The sidecar's "hitbox" value as a hit-shape corner count: 0 for "sphere", otherwise a whole number from 3 to
// kiModelOutlineVertexMaximum. Only the hit-shape bake and ModelViewer read it, so model export never depends on it.
// Trust boundary: throws std::exception on any other value, including a missing key.
inline int64_t ReadModelHitboxCornerCount(const nlohmann::json& rMetadata, const std::filesystem::path& rMetadataPath)
{
	if (rMetadata.contains("hitbox"))
	{
		const nlohmann::json& rHitbox = rMetadata.at("hitbox");
		if (rHitbox == "sphere")
		{
			return 0;
		}
		if (rHitbox.is_number_integer() && rHitbox >= 3 && rHitbox <= kiModelOutlineVertexMaximum)
		{
			return rHitbox.get<int64_t>();
		}
	}
	throw std::runtime_error(std::format(R"("{}" hitbox must be "sphere" or a whole number from 3 to {})", rMetadataPath.string(), kiModelOutlineVertexMaximum));
}

} // namespace common
