#include "ExportScene.h"

#include "Scene/AssimpSceneDecoder.h"
#include "Scene/GltfSceneDecoder.h"
#include "Scene/SceneVerticesLoader.h"
#include "Texture/Texture.h"
#include "BlenderExport.h"
#include "FileManager.h"
#include "SourceReadValidation.h"

static bool IsAssimpScene(const std::filesystem::path& rPath)
{
	std::string extension = rPath.extension().string();
	return extension == ".dae" || extension == ".ply" || extension == ".stl" || extension == ".3ds";
}

// Lowercase: a source's extension is lowercased before it is compared with these.
constexpr std::string_view kpBlenderSourceExtensions[] = {".blend", ".fbx", ".obj"};

static bool IsBlenderSource(const std::filesystem::path& rPath)
{
	return std::ranges::contains(kpBlenderSourceExtensions, common::ToLower(rPath.extension().string()));
}

ExportScene::ExportScene(common::ChunkFlags_t rChunkFlags, const std::filesystem::path& rFile)
: ExportJob(rChunkFlags, IsBlenderSource(rFile) ? std::filesystem::path(rFile) += ".glb" : rFile, kiVersion)
, mBlenderSourcePath(IsBlenderSource(rFile) ? rFile : std::filesystem::path())
{
}

std::optional<common::ChunkFlags_t> ExportScene::Handles(const std::filesystem::directory_entry& rDirectoryEntry)
{
	if (!IsAssimpScene(rDirectoryEntry.path()) && rDirectoryEntry.path().extension() != ".gltf" && rDirectoryEntry.path().extension() != ".glb" && !IsBlenderSource(rDirectoryEntry.path()))
	{
		return std::nullopt;
	}
	if (rDirectoryEntry.path().extension() == ".glb")
	{
		std::filesystem::path sourcePath = std::filesystem::path(rDirectoryEntry.path()).replace_extension();
		if (IsBlenderSource(sourcePath) && std::filesystem::is_regular_file(sourcePath))
		{
			return std::nullopt;
		}
	}
	return std::optional<common::ChunkFlags_t>(common::ChunkFlags::kScene);
}

bool ExportScene::CheckDirty(const std::filesystem::path& rPackFile)
{
	if (ExportJob::CheckDirty(rPackFile))
	{
		return true;
	}

	if (!mBlenderSourcePath.empty() && BlenderExportDirty(mBlenderSourcePath, mInputPath, ReadMarkerFile(GetBlenderExportMarkerPath())))
	{
		mbDirty = true;
		return true;
	}

	// Main file is clean, but generated .MODEL and texture intermediates are tracked in the checkout. A matching
	// kiPreExportMarkerVersion proof proves the tracked outputs match the current inputs, and a matching cache
	// sidecar proves those outputs belong to this cache entry (preventing cross-checkout sharing of stale chunks
	// when key inputs match but converted GLB or Assimp external dependencies differ).
	std::optional<ValidatedPreExport> optionalPreExport = ValidatePreExportProof();
	if (!optionalPreExport.has_value() || ReadMarkerFile(GetPreExportSidecarPath()) != optionalPreExport->proofJson)
	{
		LOG(kDefault, kDebug, "Pre-export outputs stale for \"{}\", marking dirty", mInputPath);
		mbDirty = true;
		return true;
	}

	return false;
}


constexpr const char* kpcContext = "ExportScene";

// Collects the glTF's external file references (images[].uri and buffers[].uri) by reading the JSON directly:
// going through tinygltf would re-read every .bin and stb-decode every texture on each dirty check. Reading
// "uri" is exact, because tinygltf only treats it as an external file here too - bufferView-backed and
// data-URI images leave the loaded image's uri empty.
static std::vector<std::string> ReadExternalUris(const std::filesystem::path& rGltfPath)
{
	std::vector<std::string> uris;

	// Non-throwing parse: CheckDirty runs outside the per-asset try/catch, so a throw here would abort the
	// whole run instead of failing one asset. An unreadable or malformed scene contributes no dependencies
	// and still fails per-asset later through Export().
	nlohmann::json gltfJson;
	if (rGltfPath.extension() == ".glb")
	{
		std::optional<std::string> optionalJson = ReadGlbJson(rGltfPath);
		if (!optionalJson.has_value())
		{
			return uris;
		}
		gltfJson = nlohmann::json::parse(optionalJson.value(), nullptr, false);
	}
	else
	{
		std::fstream fileStreamIn(rGltfPath, std::ios::in | std::ios::binary);
		gltfJson = nlohmann::json::parse(fileStreamIn, nullptr, false);
	}
	if (gltfJson.is_discarded())
	{
		return uris;
	}

	for (const char* pcArrayName : {"images", "buffers"})
	{
		auto arrayIterator = gltfJson.find(pcArrayName);
		if (arrayIterator == gltfJson.end() || !arrayIterator->is_array())
		{
			continue;
		}

		for (const nlohmann::json& rElement : *arrayIterator)
		{
			if (!rElement.is_object())
			{
				continue;
			}

			auto uriIterator = rElement.find("uri");
			if (uriIterator == rElement.end() || !uriIterator->is_string())
			{
				continue;
			}

			const std::string& rUri = uriIterator->get_ref<const std::string&>();
			if (!rUri.empty() && !tinygltf::IsDataURI(rUri))
			{
				uris.push_back(rUri);
			}
		}
	}

	return uris;
}

// A generated scene texture intermediate is a "<scene>.Texture<imageIndex>.<BCn>" sibling of the source scene.
// Ownership folds ASCII case with common::ToLower to match SortAndCheckDuplicateExportJobs, while callers check
// exact spelling for expected outputs so case-only renames still sweep old-case orphans and reject stale-case proofs.
static bool IsSceneTextureIntermediate(std::string_view name, std::string_view intermediatePrefix, bool* pbExactSpelling = nullptr)
{
	if (name.size() < intermediatePrefix.size() || common::ToLower(name.substr(0, intermediatePrefix.size())) != common::ToLower(intermediatePrefix))
	{
		return false;
	}

	std::string_view indexAndSuffix = name.substr(intermediatePrefix.size());
	int64_t iSuffixStart = static_cast<int64_t>(indexAndSuffix.find('.'));
	if (iSuffixStart <= 0)
	{
		return false;
	}
	if (std::ranges::any_of(indexAndSuffix.substr(0, static_cast<size_t>(iSuffixStart)), [](char cCharacter)
	{
		return cCharacter < '0' || cCharacter > '9';
	}))
	{
		return false;
	}

	static constexpr std::string_view kpSuffixes[] =
	{
		TextureIntermediateSuffix(VK_FORMAT_BC4_UNORM_BLOCK),
		TextureIntermediateSuffix(VK_FORMAT_BC5_UNORM_BLOCK),
		TextureIntermediateSuffix(VK_FORMAT_BC7_UNORM_BLOCK),
	};
	std::string_view suffix = indexAndSuffix.substr(static_cast<size_t>(iSuffixStart));
	std::string lowerSuffix = common::ToLower(suffix);
	for (std::string_view expectedSuffix : kpSuffixes)
	{
		if (lowerSuffix == common::ToLower(expectedSuffix))
		{
			if (pbExactSpelling != nullptr)
			{
				*pbExactSpelling = name.starts_with(intermediatePrefix) && suffix == expectedSuffix;
			}
			return true;
		}
	}
	return false;
}


std::string ExportScene::GetInputFingerprint() const
{
	if (IsAssimpScene(mInputPath))
	{
		return ExportJob::GetInputFingerprint();
	}
	if (!mBlenderSourcePath.empty())
	{
		// RunExport snapshots this before Export replaces the generated GLB.
		return BlenderExportContentKeyInput(mBlenderSourcePath);
	}

	nlohmann::json fingerprint;
	fingerprint["gltf"] = gpFileManager->mpInputFingerprintCache->Get(mInputPath);
	for (const std::string& rUri : ReadExternalUris(mInputPath))
	{
		std::string decodedUri;
		tinygltf::URIDecode(rUri, &decodedUri, nullptr);
		std::filesystem::path dependencyPath = mInputPath.parent_path() / decodedUri;
		// A missing dependency records null rather than looking up the fingerprint cache, which throws on a missing file
		// and would kill the run from CheckDirty. Null never equals a stored hash, so the scene stays dirty and
		// the failure surfaces per-asset in Export().
		fingerprint["uris"][rUri] = std::filesystem::exists(dependencyPath) ? nlohmann::json(gpFileManager->mpInputFingerprintCache->Get(dependencyPath)) : nlohmann::json();
	}
	return fingerprint.dump();
}

static std::optional<nlohmann::json> BuildGltfPreExportInputs(const std::filesystem::path& rGltfPath, bool bPin)
{
	nlohmann::json inputs;
	inputs["gltf"] = bPin ? gpFileManager->mpInputFingerprintCache->Get(rGltfPath) : gpFileManager->mpInputFingerprintCache->GetUnpinned(rGltfPath);
	for (const std::string& rUri : ReadExternalUris(rGltfPath))
	{
		std::string decodedUri;
		tinygltf::URIDecode(rUri, &decodedUri, nullptr);
		std::filesystem::path dependencyPath = rGltfPath.parent_path() / decodedUri;
		std::error_code errorCode;
		if (!std::filesystem::is_regular_file(dependencyPath, errorCode) || errorCode)
		{
			return std::nullopt;
		}
		inputs["uris"][rUri] = bPin ? gpFileManager->mpInputFingerprintCache->Get(dependencyPath) : gpFileManager->mpInputFingerprintCache->GetUnpinned(dependencyPath);
	}
	return inputs;
}

static nlohmann::json BuildAssimpDependenciesJson(const std::vector<std::filesystem::path>& rDependencies)
{
	std::vector<nlohmann::json> entries;
	entries.reserve(static_cast<size_t>(std::ssize(rDependencies)));
	for (const std::filesystem::path& rDependency : rDependencies)
	{
		bool bFound = false;
		for (int64_t i = 0; i < std::ssize(gpFileManager->mpInputDirectories); ++i)
		{
			std::filesystem::path relativePath = std::filesystem::relative(rDependency, gpFileManager->mpInputDirectories[i]);
			if (!relativePath.empty() && *relativePath.begin() != "..")
			{
				entries.push_back(nlohmann::json {{"root", i}, {"path", PathToUtf8(relativePath)}, {"hash", gpFileManager->mpInputFingerprintCache->Get(rDependency)}});
				bFound = true;
				break;
			}
		}
		ASSERT(bFound);
	}
	SortAndDeduplicateDependencies(entries);
	return nlohmann::json(std::move(entries));
}

std::filesystem::path ExportScene::GetBlenderExportMarkerPath() const
{
	std::filesystem::path markerPath = mInputPath;
	markerPath += ".BlenderExport";
	return markerPath;
}

std::filesystem::path ExportScene::GetPreExportMarkerPath() const
{
	std::filesystem::path path(mInputPath);
	path += ".PreExport";
	return path;
}

std::filesystem::path ExportScene::GetPreExportSidecarPath() const
{
	std::filesystem::path path = GetCacheMetadataFile();
	path += ".pre-export";
	return path;
}

// Validates the tracked kiPreExportMarkerVersion <scene>.PreExport proof against current source inputs (plus
// Assimp dependencies when applicable) and every generated output on disk without pinning outputs, so a stale
// pre-export can replace them. Returns nullopt on any missing file, schema mismatch, or filesystem error.
std::optional<ExportScene::ValidatedPreExport> ExportScene::ValidatePreExportProof() const
{
	try
	{
		std::filesystem::path markerPath = GetPreExportMarkerPath();
		if (!HasExactFilename(markerPath))
		{
			return std::nullopt;
		}
		std::optional<std::string> optionalMarker = ReadMarkerFile(markerPath);
		if (!optionalMarker.has_value())
		{
			return std::nullopt;
		}
		nlohmann::json proof = nlohmann::json::parse(*optionalMarker);
		if (!proof.is_object())
		{
			return std::nullopt;
		}
		if (!proof.contains("markerVersion") || !proof.at("markerVersion").is_number_integer() || proof.at("markerVersion").get<int64_t>() != kiPreExportMarkerVersion)
		{
			return std::nullopt;
		}
		if (!proof.contains("version") || !proof.at("version").is_number_integer() || proof.at("version").get<int64_t>() != miVersion)
		{
			return std::nullopt;
		}

		nlohmann::json expectedInputs;
		nlohmann::json validatedAssimpDependencies;
		if (IsAssimpScene(mInputPath))
		{
			const nlohmann::json& rProofInputs = proof.at("inputs");
			if (!rProofInputs.is_object() || rProofInputs.size() != 2)
			{
				return std::nullopt;
			}
			if (!rProofInputs.at("source").is_string())
			{
				return std::nullopt;
			}
			if (!rProofInputs.at("dependencies").is_array())
			{
				return std::nullopt;
			}
			nlohmann::json expectedDependencies = nlohmann::json::array();
			bool bHasPrevious = false;
			int64_t iPreviousRoot = 0;
			std::string previousPath;
			for (const nlohmann::json& rDependency : rProofInputs.at("dependencies"))
			{
				if (!rDependency.is_object() || rDependency.size() != 3)
				{
					return std::nullopt;
				}
				if (!rDependency.at("root").is_number_integer())
				{
					return std::nullopt;
				}
				if (!rDependency.at("path").is_string())
				{
					return std::nullopt;
				}
				if (!rDependency.at("hash").is_string())
				{
					return std::nullopt;
				}
				int64_t iRoot = rDependency.at("root").get<int64_t>();
				std::string pathString = rDependency.at("path").get<std::string>();
				std::filesystem::path relativePath = PathFromUtf8(pathString);
				if (iRoot < 0 || iRoot >= std::ssize(gpFileManager->mpInputDirectories))
				{
					return std::nullopt;
				}
				if (relativePath.empty())
				{
					return std::nullopt;
				}
				if (relativePath.is_absolute())
				{
					return std::nullopt;
				}
				if (std::ranges::contains(relativePath, std::filesystem::path("..")))
				{
					return std::nullopt;
				}
				if (bHasPrevious && (iRoot < iPreviousRoot || (iRoot == iPreviousRoot && pathString <= previousPath)))
				{
					return std::nullopt;
				}
				bHasPrevious = true;
				iPreviousRoot = iRoot;
				previousPath = pathString;

				std::filesystem::path dependencyPath = gpFileManager->mpInputDirectories[iRoot] / relativePath;
				if (!std::filesystem::is_regular_file(dependencyPath))
				{
					return std::nullopt;
				}
				std::string actualHash = gpFileManager->mpInputFingerprintCache->GetUnpinned(dependencyPath);
				if (actualHash != rDependency.at("hash").get_ref<const std::string&>())
				{
					return std::nullopt;
				}
				expectedDependencies.push_back(nlohmann::json {{"root", iRoot}, {"path", PathToUtf8(relativePath)}, {"hash", std::move(actualHash)}});
			}
			validatedAssimpDependencies = expectedDependencies;
			expectedInputs = nlohmann::json
			{
				{"source", gpFileManager->mpInputFingerprintCache->GetUnpinned(mInputPath)},
				{"dependencies", std::move(expectedDependencies)},
			};
		}
		else
		{
			std::optional<nlohmann::json> optionalInputs = BuildGltfPreExportInputs(mInputPath, false);
			if (!optionalInputs.has_value())
			{
				return std::nullopt;
			}
			expectedInputs = std::move(*optionalInputs);
		}

		std::filesystem::path modelPath(mInputPath);
		modelPath += ".MODEL";
		if (!std::filesystem::is_regular_file(modelPath))
		{
			return std::nullopt;
		}
		if (!HasExactFilename(modelPath))
		{
			return std::nullopt;
		}
		std::string modelHash = gpFileManager->mpInputFingerprintCache->GetUnpinned(modelPath);
		nlohmann::json currentOutputs;
		currentOutputs[modelPath.filename().string()] = modelHash;

		std::unordered_map<std::string, std::string> textureHashes;
		std::string intermediatePrefix = mInputPath.filename().string() + ".Texture";
		for (const std::filesystem::directory_entry& rEntry : std::filesystem::directory_iterator(mInputPath.parent_path()))
		{
			if (!rEntry.is_regular_file())
			{
				continue;
			}
			std::string name = rEntry.path().filename().string();
			bool bExactSpelling = false;
			if (!IsSceneTextureIntermediate(name, intermediatePrefix, &bExactSpelling))
			{
				continue;
			}
			if (!bExactSpelling)
			{
				return std::nullopt;
			}
			std::string textureHash = gpFileManager->mpInputFingerprintCache->GetUnpinned(rEntry.path());
			textureHashes.insert_or_assign(name, textureHash);
			currentOutputs[name] = std::move(textureHash);
		}

		nlohmann::json expectedProof
		{
			{"markerVersion", kiPreExportMarkerVersion},
			{"version", miVersion},
			{"inputs", std::move(expectedInputs)},
			{"outputs", std::move(currentOutputs)},
		};
		if (proof != expectedProof)
		{
			return std::nullopt;
		}

		return ValidatedPreExport
		{
			.proofJson = expectedProof.dump(),
			.modelHash = std::move(modelHash),
			.textureHashes = std::move(textureHashes),
			.assimpDependencies = std::move(validatedAssimpDependencies),
		};
	}
	catch (const std::exception&)
	{
		return std::nullopt;
	}
}

nlohmann::json ExportScene::PinAndVerifyPreExportOutputs() const
{
	std::filesystem::path modelPath(mInputPath);
	modelPath += ".MODEL";
	std::string actualModelHash = gpFileManager->mpInputFingerprintCache->Get(modelPath);
	if (!HasExactFilename(modelPath) || actualModelHash != mExpectedModelHash)
	{
		throw std::runtime_error(std::format("Scene model intermediate \"{}\" changed before MainExport", modelPath));
	}

	nlohmann::json outputs;
	outputs[modelPath.filename().string()] = actualModelHash;

	std::string intermediatePrefix = mInputPath.filename().string() + ".Texture";
	std::unordered_map<std::string, std::string> actualTextureHashes;
	for (const std::filesystem::directory_entry& rEntry : std::filesystem::directory_iterator(mInputPath.parent_path()))
	{
		if (!rEntry.is_regular_file())
		{
			continue;
		}
		std::string name = rEntry.path().filename().string();
		if (!IsSceneTextureIntermediate(name, intermediatePrefix))
		{
			continue;
		}
		std::string hash = gpFileManager->mpInputFingerprintCache->Get(rEntry.path());
		actualTextureHashes.insert_or_assign(name, hash);
		outputs[name] = std::move(hash);
	}

	if (actualTextureHashes != mExpectedTextureHashes)
	{
		throw std::runtime_error(std::format("Scene texture intermediates for \"{}\" changed before MainExport", mInputPath));
	}

	return outputs;
}

std::filesystem::path ExportScene::GetTextureIntermediatePath(int64_t iTextureIndex, VkFormat vkFormat) const
{
	std::filesystem::path path(mInputPath);
	path += ".Texture";
	path += std::to_string(iTextureIndex);
	path += TextureIntermediateSuffix(vkFormat);
	return path;
}

std::filesystem::path ExportScene::GetTextureIntermediateStagePath(int64_t iStageIndex) const
{
	// Stage outside tracked Data/ so identical regenerations produce zero Data/ filesystem events.
	return GetStagingDirectory() / (L"SceneTextureStage." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(miId) + L"." + std::to_wstring(iStageIndex) + L".tmp");
}

void ExportScene::Export()
{
	if (!mBlenderSourcePath.empty())
	{
		std::optional<std::string> optionalBlenderMarker = ReadMarkerFile(GetBlenderExportMarkerPath());
		if (BlenderExportDirty(mBlenderSourcePath, mInputPath, optionalBlenderMarker))
		{
			std::string marker = ExportBlenderScene(mBlenderSourcePath, mInputPath, [](const std::filesystem::path& rStagePath)
			{
				GltfSceneDecoder::ValidateSource(rStagePath, true);
			}, [this]()
			{
				std::filesystem::remove(GetBlenderExportMarkerPath());
				std::filesystem::remove(GetPreExportMarkerPath());
			});
			WriteMarkerFile(GetBlenderExportMarkerPath(), marker);
		}
		else
		{
			std::string expectedOutputHash = nlohmann::json::parse(optionalBlenderMarker.value()).at("outputHash").get<std::string>();
			if (gpFileManager->mpInputFingerprintCache->Get(mInputPath) != expectedOutputHash)
			{
				throw std::runtime_error(std::format("Blender converted scene \"{}\" changed after freshness validation", mInputPath));
			}
		}
	}

	if (mBlenderSourcePath.empty() && !IsAssimpScene(mInputPath))
	{
		for (const std::string& rUri : ReadExternalUris(mInputPath))
		{
			std::string decodedUri;
			tinygltf::URIDecode(rUri, &decodedUri, nullptr);
			std::filesystem::path dependencyPath = mInputPath.parent_path() / decodedUri;
			gpFileManager->mpInputFingerprintCache->RequirePinned(dependencyPath);
		}
	}

	bool bPreExportRemoved = false;
	auto InvalidatePreExport = [this, &bPreExportRemoved]()
	{
		if (!bPreExportRemoved)
		{
			// Drop the marker before the first Data/ mutation so a mid-export kill never leaves a half-written
			// set vouched for as current.
			std::filesystem::remove(GetPreExportMarkerPath());
			bPreExportRemoved = true;
		}
	};

	std::optional<ValidatedPreExport> optionalPreExport = ValidatePreExportProof();
	bool bNeedsPreExport = !optionalPreExport.has_value();

	SceneExportData sceneData;
	if (IsAssimpScene(mInputPath))
	{
		AssimpSceneDecoder decoder(mInputPath, sceneData);
		nlohmann::json assimpDependencies = BuildAssimpDependenciesJson(decoder.mDependencies);
		if (!bNeedsPreExport && optionalPreExport->assimpDependencies != assimpDependencies)
		{
			bNeedsPreExport = true;
		}
		if (bNeedsPreExport)
		{
			ProcessTextures(sceneData, InvalidatePreExport);
			GenerateTangents(sceneData, decoder.GetNormalTextureSets());
			OptimizeMeshes(sceneData.materials, sceneData.vertices);
			WriteModelFile(sceneData, InvalidatePreExport);
		}
		else
		{
			mExpectedModelHash = optionalPreExport->modelHash;
			mExpectedTextureHashes = optionalPreExport->textureHashes;
		}

		nlohmann::json pinnedOutputs = PinAndVerifyPreExportOutputs();
		nlohmann::json proof
		{
			{"markerVersion", kiPreExportMarkerVersion},
			{"version", miVersion},
			{"inputs", nlohmann::json {{"source", gpFileManager->mpInputFingerprintCache->Get(mInputPath)}, {"dependencies", std::move(assimpDependencies)}}},
			{"outputs", std::move(pinnedOutputs)},
		};
		mValidatedPreExportProof = proof.dump();
		MainExport(nullptr, &decoder, sceneData);
		return;
	}

	GltfSceneDecoder decoder(mInputPath, mInputPath.extension() == ".glb", sceneData);
	// A model that declares no animation and no skin needs no skeleton, and LoadSkeletonData would reject one that lists
	// a child node before its parent, which a static export accepts.
	if (sceneData.iSourceAnimationCount > 0)
	{
		decoder.DecodeAnimationSection(sceneData);
	}

	if (bNeedsPreExport)
	{
		PreExport(decoder, sceneData, InvalidatePreExport);
	}
	else
	{
		mExpectedModelHash = optionalPreExport->modelHash;
		mExpectedTextureHashes = optionalPreExport->textureHashes;
	}

	nlohmann::json pinnedOutputs = PinAndVerifyPreExportOutputs();
	std::optional<nlohmann::json> optionalPinnedInputs = BuildGltfPreExportInputs(mInputPath, true);
	if (!optionalPinnedInputs.has_value())
	{
		throw std::runtime_error(std::format("Scene inputs for \"{}\" became unreadable before MainExport", mInputPath));
	}
	nlohmann::json proof
	{
		{"markerVersion", kiPreExportMarkerVersion},
		{"version", miVersion},
		{"inputs", std::move(*optionalPinnedInputs)},
		{"outputs", std::move(pinnedOutputs)},
	};
	mValidatedPreExportProof = proof.dump();

	MainExport(&decoder, nullptr, sceneData);
}

void ExportScene::PreExport(const GltfSceneDecoder& rDecoder, SceneExportData& rData, const std::function<void()>& rBeforeMutate)
{
	LOG(kDefault, kDebug, "PreExport Gltf: {}", mInputPath);

	ASSERT(std::ssize(rData.textures) <= common::SceneHeader::kiMaxTextures);
	LOG(kDefault, kDebug, "Pre-processing {} textures", std::ssize(rData.textures));
	rDecoder.DecodeTextureFormats(rData);
	ProcessTextures(rData, rBeforeMutate);

	LOG(kDefault, kDebug, "Loading {} materials", rData.iSourceMaterialCount);
	rData.materials.resize(static_cast<size_t>(rData.iSourceMaterialCount));
	rData.materialNodeInfos = SourceMaterialNodeInfos(rData.iSourceMaterialCount);
	bool bHasSkeleton = rDecoder.SetupSkeletonAndMaterials(rData);
	rDecoder.DecodeVertices(bHasSkeleton, rData);
	GenerateTangents(rData, rDecoder.GetNormalTextureSets());
	OptimizeMeshes(rData.materials, rData.vertices);
	rDecoder.DecodeMaterialInfos(bHasSkeleton, rData);
	WriteModelFile(rData, rBeforeMutate);
	rDecoder.ValidateSamplers();
}

void ExportScene::ProcessTextures(const SceneExportData& rData, const std::function<void()>& rBeforeMutate)
{
	struct TextureAttempt
	{
		int64_t iSource = 0;
		VkFormat vkFormat = VK_FORMAT_UNDEFINED;
		std::filesystem::path finalPath;
		std::filesystem::path stagingPath;
	};

	std::vector<TextureAttempt> textureAttempts;
	textureAttempts.reserve(static_cast<size_t>(std::ssize(rData.textures)));
	mTextureAttemptFiles.reserve(static_cast<size_t>(std::ssize(mTextureAttemptFiles) + std::ssize(rData.textures)));
	for (int64_t i = 0; i < std::ssize(rData.textures); ++i)
	{
		int64_t iSource = rData.textures.at(static_cast<size_t>(i)).iSource;
		VkFormat vkFormat = rData.textures.at(static_cast<size_t>(i)).vkFormat;
		int64_t iAttempt = 0;
		for (; iAttempt < std::ssize(textureAttempts); ++iAttempt)
		{
			const TextureAttempt& rAttempt = textureAttempts.at(static_cast<size_t>(iAttempt));
			if (rAttempt.iSource == iSource && rAttempt.vkFormat == vkFormat)
			{
				break;
			}
		}
		if (iAttempt == std::ssize(textureAttempts))
		{
			textureAttempts.push_back(
			{
				.iSource = iSource,
				.vkFormat = vkFormat,
				.finalPath = GetTextureIntermediatePath(iSource, vkFormat),
				.stagingPath = GetTextureIntermediateStagePath(iAttempt),
			});
			mTextureAttemptFiles.push_back(textureAttempts.back().stagingPath);
		}
	}

	// Process each unique source/format pair on this export-job thread. BC encoding dispatches its
	// block rows across the shared worker pool, while the outer stages remain available for cleanup.
	for (const TextureAttempt& rAttempt : textureAttempts)
	{
		const SceneImage& rImage = rData.images.at(rAttempt.iSource);
		std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
		Texture texture(reinterpret_cast<const std::byte*>(rImage.pixels.data()), rImage.iWidth, rImage.iHeight, rImage.iComponents);
		texture.MakeMipmaps(rAttempt.vkFormat);
		texture.Save(rAttempt.stagingPath, rAttempt.vkFormat, {});
	}

	// Publish staged textures only after all textureAttempts succeed. Record only actually mutated finals so
	// CleanupOnFailure removes newly written finals without deleting untouched pre-existing files.
	mPublishedTextureFiles.reserve(static_cast<size_t>(std::ssize(textureAttempts)));
	for (int64_t i = 0; i < std::ssize(textureAttempts); ++i)
	{
		const TextureAttempt& rAttempt = textureAttempts.at(static_cast<size_t>(i));
		// Keep sibling publish temp untagged so ExportTexture::Handles never claims an interrupted publish.
		std::filesystem::path siblingTemp = rAttempt.finalPath.parent_path() / (L".TexturePublish." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(miId) + L"." + std::to_wstring(i) + L".tmp");
		PublishFileResult publishResult = PublishFileIfChanged(rAttempt.stagingPath, rAttempt.finalPath, siblingTemp, rBeforeMutate);
		if (publishResult.bChanged)
		{
			mPublishedTextureFiles.push_back(rAttempt.finalPath);
		}
		mExpectedTextureHashes.insert_or_assign(rAttempt.finalPath.filename().string(), std::move(publishResult.hash));
	}
	mTextureAttemptFiles.clear();

	// Log each source slot, including slots sharing one unique worker, in glTF texture order so each logged
	// index matches that slot's texture CRC index in MainExport.
	int64_t iTextureIndex = 0;
	for (int64_t i = 0; i < std::ssize(rData.textures); ++i)
	{
		const SceneImage& rImage = rData.images.at(rData.textures.at(static_cast<size_t>(i)).iSource);
		std::filesystem::path finalPath = GetTextureIntermediatePath(rData.textures.at(static_cast<size_t>(i)).iSource, rData.textures.at(static_cast<size_t>(i)).vkFormat);
		LOG(kDefault, kVerbose, "  {}: Texture {} -> {}", iTextureIndex++, rImage.uri, finalPath.filename().native());
	}

	// Sweep texture intermediates orphaned by a texture being removed, renumbered, or re-formatted in the
	// source scene; recursive ExportTexture discovery claims any .BCn_UNORM_BLOCK file, so a stale leftover
	// would ship as a live texture chunk that no longer matches the scene.
	std::unordered_set<std::string> currentIntermediateNames;
	for (const TextureAttempt& rAttempt : textureAttempts)
	{
		currentIntermediateNames.insert(rAttempt.finalPath.filename().string());
	}

	std::string intermediatePrefix = mInputPath.filename().string() + ".Texture";
	std::vector<std::filesystem::path> orphanedIntermediates;
	for (const std::filesystem::directory_entry& rEntry : std::filesystem::directory_iterator(mInputPath.parent_path()))
	{
		if (!rEntry.is_regular_file())
		{
			continue;
		}
		std::string name = rEntry.path().filename().string();
		if (!IsSceneTextureIntermediate(name, intermediatePrefix))
		{
			continue;
		}
		if (!currentIntermediateNames.contains(name))
		{
			orphanedIntermediates.push_back(rEntry.path());
		}
	}
	if (!orphanedIntermediates.empty())
	{
		rBeforeMutate();
		for (const std::filesystem::path& rOrphanedIntermediate : orphanedIntermediates)
		{
			std::filesystem::remove(rOrphanedIntermediate);
			LOG(kDefault, kDebug, "Removed orphaned scene texture intermediate: \"{}\"", rOrphanedIntermediate.filename().native());
		}
	}
}

// Generates tangents from each normal-mapped material's normal texture UV set into the vertices that carry none, leaving
// authored tangents untouched. No vertex is shared between effective materials, so a split stays inside its material.
void ExportScene::GenerateTangents(SceneExportData& rData, std::span<const int64_t> sourceNormalTextureSets)
{
	// The UV field getUV (Model.frag) samples for each set: sets 4 and above share f2Uv4.
	static constexpr XMFLOAT2 common::ModelVertex::* kpUvMembers[] = {&common::ModelVertex::f2Uv, &common::ModelVertex::f2Uv1, &common::ModelVertex::f2Uv2, &common::ModelVertex::f2Uv3, &common::ModelVertex::f2Uv4};

	std::vector<bool> authoredTangents(static_cast<size_t>(std::ssize(rData.vertices)));
	for (int64_t i = 0; i < std::ssize(rData.vertices); ++i)
	{
		authoredTangents.at(i) = !XMVector4Equal(XMLoadFloat4(&rData.vertices.at(i).f4Tangent), XMVectorZero());
	}

	// Each vertex's appended copies, each carrying a generated tangent that differs from the vertex's own.
	std::unordered_map<uint32_t, std::vector<uint32_t>> vertexCopies;
	for (int64_t i = 0; i < std::ssize(rData.materials); ++i)
	{
		std::vector<uint32_t>& rIndexBuffer = rData.materials.at(i).indexBuffer;
		int64_t iNormalTextureSet = sourceNormalTextureSets[static_cast<size_t>(rData.materialNodeInfos.at(i).iOriginalMaterialIndex)];
		if (rIndexBuffer.empty())
		{
			continue;
		}
		if (iNormalTextureSet < 0)
		{
			continue;
		}

		std::vector<float> tangents(static_cast<size_t>(4 * std::ssize(rIndexBuffer)));
		const common::ModelVertex& rFirstVertex = rData.vertices.at(0);
		const XMFLOAT2& rf2FirstUv = rFirstVertex.*kpUvMembers[std::min<int64_t>(iNormalTextureSet, std::ssize(kpUvMembers) - 1)];
		meshopt_generateTangents(tangents.data(), rIndexBuffer.data(), static_cast<size_t>(std::ssize(rIndexBuffer)), &rFirstVertex.f3Pos.x, static_cast<size_t>(std::ssize(rData.vertices)), sizeof(common::ModelVertex), &rFirstVertex.f3Normal.x, sizeof(common::ModelVertex), &rf2FirstUv.x, sizeof(common::ModelVertex), meshopt_TangentCompatible | meshopt_TangentZeroFallback);

		int64_t iSplitCount = 0;
		for (int64_t j = 0; j < std::ssize(rIndexBuffer); ++j)
		{
			uint32_t uiVertex = rIndexBuffer.at(j);
			if (authoredTangents.at(uiVertex))
			{
				continue;
			}

			// Negating meshoptimizer's w turns the bitangent w * cross(N, T) from +V to -V of the normal texture's UVs.
			XMFLOAT4 f4Tangent(tangents.at(4 * j), tangents.at(4 * j + 1), tangents.at(4 * j + 2), -tangents.at(4 * j + 3));
			common::ModelVertex& rVertex = rData.vertices.at(uiVertex);
			// Generated w is +-1, so a vertex without an authored tangent stays all zero until its first corner writes one.
			if (XMVector4Equal(XMLoadFloat4(&rVertex.f4Tangent), XMVectorZero()))
			{
				rVertex.f4Tangent = f4Tangent;
				continue;
			}
			if (std::memcmp(&rVertex.f4Tangent, &f4Tangent, sizeof(XMFLOAT4)) == 0)
			{
				continue;
			}

			std::vector<uint32_t>& rCopies = vertexCopies.try_emplace(uiVertex).first->second;
			std::vector<uint32_t>::iterator copyIterator = std::ranges::find_if(rCopies, [&rData, &f4Tangent](uint32_t uiCopy)
			{
				return std::memcmp(&rData.vertices.at(uiCopy).f4Tangent, &f4Tangent, sizeof(XMFLOAT4)) == 0;
			});
			if (copyIterator != rCopies.end())
			{
				rIndexBuffer.at(j) = *copyIterator;
				continue;
			}

			common::ModelVertex vertexCopy = rVertex;
			vertexCopy.f4Tangent = f4Tangent;
			uint32_t uiCopy = static_cast<uint32_t>(std::ssize(rData.vertices));
			rData.vertices.push_back(vertexCopy);
			rCopies.push_back(uiCopy);
			rIndexBuffer.at(j) = uiCopy;
			++iSplitCount;
		}
		LOG(kDefault, kVerbose, "  Material {}: generated tangents from UV set {}, {} vertices split", i, iNormalTextureSet, iSplitCount);
	}
}

void ExportScene::OptimizeMeshes(std::vector<Material>& rMaterials, std::vector<common::ModelVertex>& rVertices)
{
	for (int64_t i = 0; i < std::ssize(rMaterials); ++i)
	{
		std::vector<uint32_t>& rIndexBuffer = rMaterials.at(i).indexBuffer;
		if (rIndexBuffer.empty())
		{
			continue;
		}
		meshopt_optimizeVertexCache(rIndexBuffer.data(), rIndexBuffer.data(), static_cast<size_t>(std::ssize(rIndexBuffer)), static_cast<size_t>(std::ssize(rVertices)));
		meshopt_optimizeOverdraw(rIndexBuffer.data(), rIndexBuffer.data(), static_cast<size_t>(std::ssize(rIndexBuffer)), &rVertices.at(0).f3Pos.x, static_cast<size_t>(std::ssize(rVertices)), sizeof(common::ModelVertex), 1.05f);
		LOG(kDefault, kVerbose, "  Material {}: optimized {} triangles", i, std::ssize(rIndexBuffer) / 3);
	}
}

// One default-pose position per vertex of an animated scene, as the runtime draws it. indices holds each material's
// indices into rData.vertices, starting at its materialIndexPositions entry. A vertex no index uses stays at zero.
static std::vector<XMFLOAT3> BuildDefaultPosePositions(const SceneExportData& rData, std::span<const uint32_t> indices, std::span<const uint32_t> materialIndexPositions)
{
	const SkeletonData& rSkeletonData = rData.skeletonData;
	// Parents precede their children in SkeletonData::nodes, and the local matrix matches AnimationData::Load.
	std::vector<XMMATRIX> worldMatrices;
	worldMatrices.reserve(static_cast<size_t>(std::ssize(rSkeletonData.nodes)));
	for (const common::ModelNode& rNode : rSkeletonData.nodes)
	{
		XMMATRIX matBind = XMLoadFloat4x4(&rNode.f4x4BindMatrix);
		XMMATRIX matScale = XMMatrixScalingFromVector(XMLoadFloat4(&rNode.f4BindScale));
		XMMATRIX matRotation = XMMatrixRotationQuaternion(XMLoadFloat4(&rNode.f4BindRotation));
		XMMATRIX matTranslation = XMMatrixTranslationFromVector(XMLoadFloat4(&rNode.f4BindTranslation));
		XMMATRIX matLocal = matBind * matScale * matRotation * matTranslation;
		worldMatrices.push_back(rNode.iParentIndex >= 0 ? matLocal * worldMatrices.at(rNode.iParentIndex) : matLocal);
	}

	std::vector<XMMATRIX> jointMatrices;
	jointMatrices.reserve(static_cast<size_t>(std::ssize(rSkeletonData.skinJointToNode)));
	for (int64_t i = 0; i < std::ssize(rSkeletonData.skinJointToNode); ++i)
	{
		jointMatrices.push_back(XMLoadFloat4x4(&rSkeletonData.inverseBindMatrices.at(i)) * worldMatrices.at(rSkeletonData.skinJointToNode.at(i)));
	}

	std::vector<XMFLOAT3> positions(static_cast<size_t>(std::ssize(rData.vertices)));
	for (int64_t i = 0; i < std::ssize(rData.materials); ++i)
	{
		for (int64_t iVertexIndex : indices.subspan(materialIndexPositions[i], static_cast<size_t>(std::ssize(rData.materials.at(i).indexBuffer))))
		{
			XMStoreFloat3(&positions.at(iVertexIndex), DefaultPosePosition(rData.vertices.at(iVertexIndex), rData.materialNodeInfos.at(i), jointMatrices));
		}
	}
	return positions;
}

void ExportScene::WriteModelFile(SceneExportData& rData, const std::function<void()>& rBeforeMutate)
{
	const std::vector<Material>& rMaterials = rData.materials;
	const std::vector<common::MaterialInfo>& rMaterialInfos = rData.materialInfos;
	std::vector<common::ModelVertex>& rVertices = rData.vertices;

	std::filesystem::path path(mInputPath);
	path += ".MODEL";

	LOG(kDefault, kDebug, "Total vertices: {}", std::ssize(rVertices));

	std::unordered_map<float, int64_t> jointsMap;
	XMFLOAT3 f3Min = rVertices.at(0).f3Pos;
	XMFLOAT3 f3Max = rVertices.at(0).f3Pos;
	for (const common::ModelVertex& rVertex : rVertices)
	{
		f3Min.x = std::min(f3Min.x, rVertex.f3Pos.x);
		f3Min.y = std::min(f3Min.y, rVertex.f3Pos.y);
		f3Min.z = std::min(f3Min.z, rVertex.f3Pos.z);
		f3Max.x = std::max(f3Max.x, rVertex.f3Pos.x);
		f3Max.y = std::max(f3Max.y, rVertex.f3Pos.y);
		f3Max.z = std::max(f3Max.z, rVertex.f3Pos.z);

		++jointsMap.try_emplace(rVertex.fJoint, 0).first->second;
	}
	LOG(kDefault, kDebug, "f3Min: {} f3Max: {}", f3Min, f3Max);

	LOG(kDefault, kDebug, "Joints:");
	for (const auto& [rfJointId, riCount] : jointsMap)
	{
		LOG(kDefault, kVerbose, "  {}: {}", rfJointId, riCount);
	}

	std::vector<uint32_t> indices32;
	std::vector<uint32_t> materialIndexPositions(static_cast<size_t>(std::ssize(rMaterials)));
	for (int64_t i = 0; i < std::ssize(rMaterials); ++i)
	{
		materialIndexPositions.at(i) = static_cast<uint32_t>(std::ssize(indices32));
		indices32.append_range(rMaterials.at(i).indexBuffer);
	}

	std::vector<common::ModelVertex> optimizedVertices(static_cast<size_t>(std::ssize(rVertices)));
	meshopt_optimizeVertexFetch(optimizedVertices.data(), indices32.data(), static_cast<size_t>(std::ssize(indices32)), rVertices.data(), static_cast<size_t>(std::ssize(rVertices)), sizeof(common::ModelVertex));
	rVertices = std::move(optimizedVertices);
	LOG(kDefault, kDebug, "Mesh optimized: {} vertices, {} indices ({} materials)", std::ssize(rVertices), std::ssize(indices32), std::ssize(rMaterials));

	// Without an animation the vertices already are the default-pose positions, so nothing is appended
	std::vector<XMFLOAT3> defaultPosePositions;
	if (!rData.animations.empty())
	{
		defaultPosePositions = BuildDefaultPosePositions(rData, indices32, materialIndexPositions);
	}

	std::vector<uint16_t> indices16;
	if (common::ModelHeader::UsesU16Indices(std::ssize(rVertices)))
	{
		indices16.reserve(static_cast<size_t>(std::ssize(indices32)));
		for (int64_t iIndex : indices32)
		{
			indices16.push_back(static_cast<uint16_t>(iIndex));
		}
	}

	std::filesystem::path stagePath = GetStagingDirectory() / (L"SceneModelStage." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(miId) + L".tmp");
	try
	{
		std::fstream fileStreamOut(stagePath, std::ios::out | std::ios::binary | std::ios::trunc);
		size_t uiMaterialCount = static_cast<size_t>(std::ssize(rMaterials));
		size_t uiIndexCount = static_cast<size_t>(std::ssize(indices32));
		size_t uiVertexCount = static_cast<size_t>(std::ssize(rVertices));
		fileStreamOut.write(reinterpret_cast<const char*>(&uiMaterialCount), sizeof(uiMaterialCount));
		fileStreamOut.write(reinterpret_cast<const char*>(materialIndexPositions.data()), common::VectorByteSize(materialIndexPositions));
		fileStreamOut.write(reinterpret_cast<const char*>(rMaterialInfos.data()), common::VectorByteSize(rMaterialInfos));
		fileStreamOut.write(reinterpret_cast<const char*>(&uiIndexCount), sizeof(uiIndexCount));
		fileStreamOut.write(reinterpret_cast<const char*>(&uiVertexCount), sizeof(uiVertexCount));
		if (std::ssize(indices16) > 0)
		{
			fileStreamOut.write(reinterpret_cast<const char*>(indices16.data()), common::VectorByteSize(indices16));
		}
		else
		{
			fileStreamOut.write(reinterpret_cast<const char*>(indices32.data()), common::VectorByteSize(indices32));
		}
		fileStreamOut.write(reinterpret_cast<const char*>(rVertices.data()), common::VectorByteSize(rVertices));
		fileStreamOut.write(reinterpret_cast<const char*>(defaultPosePositions.data()), common::VectorByteSize(defaultPosePositions));
		fileStreamOut.close();
		VERIFY_SUCCESS(fileStreamOut.good());
	}
	catch (...)
	{
		std::error_code removeError;
		std::filesystem::remove(stagePath, removeError);
		throw;
	}

	std::filesystem::path siblingTemp = path.parent_path() / (L".ModelPublish." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(miId) + L".tmp");
	PublishFileResult publishResult = PublishFileIfChanged(stagePath, path, siblingTemp, rBeforeMutate);
	mExpectedModelHash = std::move(publishResult.hash);
	if (publishResult.bChanged)
	{
		mIntermediateFiles.push_back(std::move(path));
	}
}

void ExportScene::MainExport(const GltfSceneDecoder* pGltfDecoder, const AssimpSceneDecoder* pAssimpDecoder, SceneExportData& rData)
{
	// Split materials can make the MODEL material count larger than the source count.
	std::filesystem::path modelPath(mInputPath);
	modelPath += ".MODEL";
	size_t uiMaterialCount = 0;
	int64_t iModelFileSize = SourceFileSize(modelPath, kpcContext);
	std::fstream materialCountFileStream(modelPath, std::ios::in | std::ios::binary);
	if (!materialCountFileStream)
	{
		throw std::runtime_error("ExportScene failed to open model file");
	}
	RequireSourceExtent(static_cast<uintmax_t>(iModelFileSize), 0, sizeof(uiMaterialCount), kpcContext);
	ReadSourceBytes(materialCountFileStream, std::span<char>(reinterpret_cast<char*>(&uiMaterialCount), sizeof(uiMaterialCount)), kpcContext);
	materialCountFileStream.close();
	if (uiMaterialCount > static_cast<size_t>(common::SceneHeader::kiMaxMaterials))
	{
		throw std::runtime_error("ExportScene model material count is invalid");
	}
	int64_t iMaterialIndexBytes = static_cast<int64_t>(MultiplySourceBytes(static_cast<uintmax_t>(uiMaterialCount), sizeof(uint32_t), kpcContext));
	int64_t iMaterialInfoBytes = static_cast<int64_t>(MultiplySourceBytes(static_cast<uintmax_t>(uiMaterialCount), sizeof(common::MaterialInfo), kpcContext));
	int64_t iMaterialBytes = static_cast<int64_t>(AddSourceBytes(static_cast<uintmax_t>(iMaterialIndexBytes), static_cast<uintmax_t>(iMaterialInfoBytes), kpcContext));
	RequireSourceExtent(static_cast<uintmax_t>(iModelFileSize), sizeof(uiMaterialCount), static_cast<uintmax_t>(iMaterialBytes), kpcContext);

	int64_t iTextureCount = std::ssize(rData.textures);
	int64_t iMaterialCount = static_cast<int64_t>(uiMaterialCount);
	int64_t iSceneArraysSize = common::SceneHeader::MaterialDataOffset(iTextureCount, iMaterialCount);
	int64_t iMaterialShaderDataBytes = static_cast<int64_t>(MultiplySourceBytes(static_cast<uintmax_t>(uiMaterialCount), sizeof(common::MaterialShaderData), kpcContext));
	int64_t iDataSize = iSceneArraysSize + iMaterialShaderDataBytes;
	auto [pHeader, dataSpan] = AllocateHeaderAndData(iDataSize);
	common::crc_t* pTextureCrcs = reinterpret_cast<common::crc_t*>(dataSpan.data());
	uint32_t* puiIndexStarts = reinterpret_cast<uint32_t*>(dataSpan.data() + common::SceneHeader::IndexStartsOffset(iTextureCount));
	common::MaterialShaderData* pMaterialShaderDatas = reinterpret_cast<common::MaterialShaderData*>(dataSpan.data() + iSceneArraysSize);

	LOG(kDefault, kDebug, "Textures: {}", std::ssize(rData.textures));
	if (pGltfDecoder != nullptr)
	{
		pGltfDecoder->DecodeTextureFormats(rData);
	}
	pHeader->sceneHeader.uiTextureCount = 0;
	for (int64_t i = 0; i < std::ssize(rData.textures); ++i)
	{
		const SceneTexture& rTexture = rData.textures.at(static_cast<size_t>(i));
		pTextureCrcs[pHeader->sceneHeader.uiTextureCount++] = common::Crc(mRelativeFile + ".Texture" + std::to_string(rTexture.iSource) + TextureIntermediateSuffix(rData.textures.at(static_cast<size_t>(i)).vkFormat));
	}

	LOG(kDefault, kDebug, "Materials: {} (original), {} (after splitting)", rData.iSourceMaterialCount, uiMaterialCount);

	pHeader->sceneHeader.modelCrc = common::Crc(mRelativeFile + ".MODEL");

	rData.materialInfos.resize(uiMaterialCount);
	std::vector<common::MaterialInfo>& materialInfos = rData.materialInfos;
	ReadMaterialInfosFromModel(modelPath, std::span<uint32_t>(puiIndexStarts, uiMaterialCount), materialInfos);
	pHeader->sceneHeader.uiMaterialCount = static_cast<uint32_t>(iMaterialCount);
	ASSERT(pHeader->sceneHeader.uiMaterialCount <= common::SceneHeader::kiMaxMaterials);

	if (pGltfDecoder != nullptr)
	{
		pGltfDecoder->DecodeMaterialShaderDatas(rData);
	}
	else
	{
		pAssimpDecoder->DecodeMaterialShaderDatas(rData);
	}
	std::copy(rData.materialShaderDatas.begin(), rData.materialShaderDatas.end(), pMaterialShaderDatas);

	WriteAnimationSection(rData, pHeader);
}

void ExportScene::ReadMaterialInfosFromModel(const std::filesystem::path& rModelPath, std::span<uint32_t> indexStarts, std::vector<common::MaterialInfo>& rMaterialInfos)
{
	int64_t iMaterialCount = std::ssize(indexStarts);
	int64_t iFileSize = SourceFileSize(rModelPath, kpcContext);
	std::fstream fileStream(rModelPath, std::ios::in | std::ios::binary);
	if (!fileStream)
	{
		throw std::runtime_error("ExportScene failed to open model file");
	}
	RequireSourceExtent(static_cast<uintmax_t>(iFileSize), 0, sizeof(size_t), kpcContext);
	size_t uiMaterialCountVerify = 0;
	ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(&uiMaterialCountVerify), sizeof(uiMaterialCountVerify)), kpcContext);
	if (uiMaterialCountVerify != static_cast<size_t>(iMaterialCount))
	{
		throw std::runtime_error("ExportScene model material count changed while reading");
	}
	int64_t iMaterialIndexBytes = static_cast<int64_t>(MultiplySourceBytes(static_cast<uintmax_t>(iMaterialCount), sizeof(uint32_t), kpcContext));
	int64_t iMaterialInfoBytes = static_cast<int64_t>(MultiplySourceBytes(static_cast<uintmax_t>(iMaterialCount), sizeof(common::MaterialInfo), kpcContext));
	int64_t iFileOffset = sizeof(size_t);
	RequireSourceExtent(static_cast<uintmax_t>(iFileSize), static_cast<uintmax_t>(iFileOffset), static_cast<uintmax_t>(iMaterialIndexBytes), kpcContext);
	ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(indexStarts.data()), static_cast<size_t>(iMaterialIndexBytes)), kpcContext);
	iFileOffset = static_cast<int64_t>(AddSourceBytes(static_cast<uintmax_t>(iFileOffset), static_cast<uintmax_t>(iMaterialIndexBytes), kpcContext));

	RequireSourceExtent(static_cast<uintmax_t>(iFileSize), static_cast<uintmax_t>(iFileOffset), static_cast<uintmax_t>(iMaterialInfoBytes), kpcContext);
	ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(rMaterialInfos.data()), static_cast<size_t>(iMaterialInfoBytes)), kpcContext);

	fileStream.close();
}

void ExportScene::WriteAnimationSection(const SceneExportData& rData, common::ChunkHeader* pHeader)
{
	const SkeletonData& skeletonData = rData.skeletonData;
	const std::vector<common::MaterialInfo>& rMaterialInfos = rData.materialInfos;
	const std::vector<common::AnimationClip>& animations = rData.animations;
	const std::vector<common::AnimationChannel>& channels = rData.channels;
	const std::vector<common::AnimationKeyframe>& keyframes = rData.keyframes;
	const std::vector<common::AnimationKeyframeCubic>& cubicKeyframes = rData.cubicKeyframes;
	if (animations.empty())
	{
		return;
	}

	// The marker implies a clip section holding at least one animation: the runtime rejects a count of 0 as a corrupt
	// stream (AnimationData::Load). Must stay before mHeaderAndData grows below, which invalidates pHeader.
	pHeader->sceneHeader.bHasAnimation = true;

	for (const common::AnimationClip& rAnimation : animations)
	{
		LOG(kDefault, kVerbose, "    \"{}\": {} channels, {:.2f}s duration", rAnimation.pcName, rAnimation.uiChannelCount, rAnimation.fDuration);
	}

	common::AnimationHeader animationHeader {};
	animationHeader.uiAnimationCount = static_cast<uint32_t>(std::ssize(animations));
	animationHeader.uiChannelCount = static_cast<uint32_t>(std::ssize(channels));
	animationHeader.uiKeyframeCount = static_cast<uint32_t>(std::ssize(keyframes));
	animationHeader.uiCubicKeyframeCount = static_cast<uint32_t>(std::ssize(cubicKeyframes));
	animationHeader.skeleton = skeletonData.skeleton;
	ASSERT(std::ssize(animations) <= common::AnimationHeader::kiMaxAnimations);

	for (int64_t i = 0; i < std::ssize(rMaterialInfos); ++i)
	{
		if (rMaterialInfos.at(i).iParentNodeIndex >= 0)
		{
			LOG(kDefault, kVerbose, "  Material {}: {}, parent node {}", i, (rMaterialInfos.at(i).flags & common::MaterialFlags::kSkinned) ? "skinned" : "non-skinned", rMaterialInfos.at(i).iParentNodeIndex);
		}
	}

	int64_t iSkinJointToNodeSize = common::RoundUp<int64_t, common::kiAnimationSectionAlignment>(std::ssize(skeletonData.skinJointToNode) * static_cast<int64_t>(sizeof(uint16_t)));
	int64_t iAnimationDataSize = sizeof(common::AnimationHeader)
		+ std::ssize(skeletonData.nodes) * sizeof(common::ModelNode)
		+ iSkinJointToNodeSize
		+ std::ssize(skeletonData.inverseBindMatrices) * sizeof(XMFLOAT4X4)
		+ std::ssize(animations) * sizeof(common::AnimationClip)
		+ std::ssize(rMaterialInfos) * sizeof(common::MaterialInfo)
		+ std::ssize(channels) * sizeof(common::AnimationChannel)
		+ std::ssize(keyframes) * sizeof(common::AnimationKeyframe)
		+ std::ssize(cubicKeyframes) * sizeof(common::AnimationKeyframeCubic);

	int64_t iCurrentSize = std::ssize(mHeaderAndData);
	// Mirrors the reader's math (LoadAnimationDataFromEagerChunks, AnimationData.cpp): the MaterialShaderData block is 16-byte rounded by AllocateHeaderAndData
	int64_t iExpectedOffset = common::kiChunkDataOffset + common::SceneHeader::AnimationSectionOffset(std::ssize(rData.textures), std::ssize(rMaterialInfos));
	LOG(kDefault, kVerbose, "  Animation data: writing at offset {} (buffer size {}), expected runtime offset {} (diff {})", iCurrentSize, std::ssize(mHeaderAndData), iExpectedOffset, iCurrentSize - iExpectedOffset);
	ASSERT(iCurrentSize == iExpectedOffset);
	mHeaderAndData.resize(iCurrentSize + iAnimationDataSize);
	std::byte* pAnimationData = mHeaderAndData.data() + iCurrentSize;

	std::memcpy(pAnimationData, &animationHeader, sizeof(animationHeader));
	pAnimationData += sizeof(animationHeader);

	std::memcpy(pAnimationData, skeletonData.nodes.data(), static_cast<size_t>(std::ssize(skeletonData.nodes)) * sizeof(common::ModelNode));
	pAnimationData += std::ssize(skeletonData.nodes) * sizeof(common::ModelNode);

	if (!skeletonData.skinJointToNode.empty())
	{
		std::memcpy(pAnimationData, skeletonData.skinJointToNode.data(), static_cast<size_t>(std::ssize(skeletonData.skinJointToNode)) * sizeof(uint16_t));
	}
	pAnimationData += iSkinJointToNodeSize;

	if (!skeletonData.inverseBindMatrices.empty())
	{
		std::memcpy(pAnimationData, skeletonData.inverseBindMatrices.data(), static_cast<size_t>(std::ssize(skeletonData.inverseBindMatrices)) * sizeof(XMFLOAT4X4));
	}
	pAnimationData += std::ssize(skeletonData.inverseBindMatrices) * sizeof(XMFLOAT4X4);

	std::memcpy(pAnimationData, animations.data(), static_cast<size_t>(std::ssize(animations)) * sizeof(common::AnimationClip));
	pAnimationData += std::ssize(animations) * sizeof(common::AnimationClip);

	std::memcpy(pAnimationData, rMaterialInfos.data(), static_cast<size_t>(std::ssize(rMaterialInfos)) * sizeof(common::MaterialInfo));
	pAnimationData += std::ssize(rMaterialInfos) * sizeof(common::MaterialInfo);

	std::memcpy(pAnimationData, channels.data(), static_cast<size_t>(std::ssize(channels)) * sizeof(common::AnimationChannel));
	pAnimationData += std::ssize(channels) * sizeof(common::AnimationChannel);

	std::memcpy(pAnimationData, keyframes.data(), static_cast<size_t>(std::ssize(keyframes)) * sizeof(common::AnimationKeyframe));
	pAnimationData += std::ssize(keyframes) * sizeof(common::AnimationKeyframe);

	std::memcpy(pAnimationData, cubicKeyframes.data(), static_cast<size_t>(std::ssize(cubicKeyframes)) * sizeof(common::AnimationKeyframeCubic));
}

void ExportScene::CleanupTextureAttemptFiles()
{
	std::error_code errorCode;
	for (const std::filesystem::path& rPath : mTextureAttemptFiles)
	{
		std::filesystem::remove(rPath, errorCode);
	}
	mTextureAttemptFiles.clear();
}

void ExportScene::UpdateCacheMetadata()
{
	// RunExport calls this only after Export() and the chunk write both succeeded while inputs and generated
	// outputs stay pinned, so both the tracked proof and the cache sidecar record the exact verified
	// kiPreExportMarkerVersion proof.
	ASSERT(!mValidatedPreExportProof.empty());
	WriteMarkerFile(GetPreExportMarkerPath(), mValidatedPreExportProof);
	// No removal pairs with this write: a clean result also needs the tracked marker, whose lazy removal keeps an interrupted set dirty.
	WriteMarkerFile(GetPreExportSidecarPath(), mValidatedPreExportProof);
}

void ExportScene::CleanupOnFailure()
{
	CleanupTextureAttemptFiles();
	std::error_code errorCode;
	if (IsAssimpScene(mInputPath))
	{
		std::filesystem::remove(GetCacheMetadataFile(), errorCode);
	}
	for (const std::filesystem::path& rPath : mPublishedTextureFiles)
	{
		std::filesystem::remove(rPath, errorCode);
	}
	mPublishedTextureFiles.clear();
	for (const std::filesystem::path& rPath : mIntermediateFiles)
	{
		std::filesystem::remove(rPath, errorCode);
	}
	mIntermediateFiles.clear();
}
