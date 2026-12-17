#include "BlenderExport.h"

#include "FileManager.h"


static bool IsBlender52(const std::filesystem::path& rExecutable)
{
	HMODULE hmodule = LoadLibraryW(L"version.dll");
	if (hmodule == nullptr)
	{
		return false;
	}
	std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)> pModule(hmodule, FreeLibrary);
	DWORD (WINAPI* GetSize)(LPCWSTR, LPDWORD) = reinterpret_cast<DWORD(WINAPI*)(LPCWSTR, LPDWORD)>(GetProcAddress(hmodule, "GetFileVersionInfoSizeW"));
	BOOL (WINAPI* GetInfo)(LPCWSTR, DWORD, DWORD, LPVOID) = reinterpret_cast<BOOL(WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID)>(GetProcAddress(hmodule, "GetFileVersionInfoW"));
	BOOL (WINAPI* Query)(LPCVOID, LPCWSTR, LPVOID*, PUINT) = reinterpret_cast<BOOL(WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT)>(GetProcAddress(hmodule, "VerQueryValueW"));
	if (GetSize == nullptr || GetInfo == nullptr || Query == nullptr)
	{
		return false;
	}
	DWORD uiIgnored = 0;
	DWORD uiSize = GetSize(rExecutable.c_str(), &uiIgnored);
	if (uiSize == 0)
	{
		return false;
	}
	std::vector<std::byte> bytes(uiSize);
	if (!GetInfo(rExecutable.c_str(), 0, uiSize, bytes.data()))
	{
		return false;
	}
	VS_FIXEDFILEINFO* pInfo = nullptr;
	UINT uiInfoSize = 0;
	if (!Query(bytes.data(), L"\\", reinterpret_cast<void**>(&pInfo), &uiInfoSize) || uiInfoSize < sizeof(VS_FIXEDFILEINFO))
	{
		return false;
	}
	return pInfo->dwSignature == 0xFEEF04BD && HIWORD(pInfo->dwFileVersionMS) == 5 && LOWORD(pInfo->dwFileVersionMS) == 2;
}

static std::filesystem::path FindBlender()
{
	std::vector<std::filesystem::path> candidates;
	for (const wchar_t* pcVariable : {L"ProgramW6432", L"ProgramFiles", L"LOCALAPPDATA"})
	{
		const wchar_t* pcDirectory = _wgetenv(pcVariable);
		if (pcDirectory == nullptr)
		{
			continue;
		}
		std::filesystem::path directory(pcDirectory);
		if (std::wstring_view(pcVariable) == L"LOCALAPPDATA")
		{
			directory /= "Programs";
		}
		directory /= "Blender Foundation";
		if (!std::filesystem::is_directory(directory))
		{
			continue;
		}
		for (const std::filesystem::directory_entry& rEntry : std::filesystem::directory_iterator(directory))
		{
			candidates.push_back(rEntry.path() / "blender.exe");
		}
	}
	std::ranges::sort(candidates);
	const wchar_t* pcPath = _wgetenv(L"PATH");
	if (pcPath != nullptr)
	{
		std::wistringstream stream(pcPath);
		std::wstring directory;
		while (std::getline(stream, directory, L';'))
		{
			if (directory.starts_with(L'"') && directory.ends_with(L'"'))
			{
				directory = directory.substr(1, directory.size() - 2);
			}
			if (!directory.empty())
			{
				candidates.push_back(std::filesystem::path(directory) / "blender.exe");
			}
		}
	}
	for (const std::filesystem::path& rCandidate : candidates)
	{
		if (std::filesystem::is_regular_file(rCandidate) && IsBlender52(rCandidate))
		{
			return std::filesystem::canonical(rCandidate);
		}
	}
	throw std::runtime_error("Blender 5.2 LTS was not found in installed programs or PATH");
}

static std::filesystem::path BlenderScript()
{
	return gpFileManager->mpInputDirectories[0].parent_path().parent_path() / "DataPacker" / "Scripts" / "ExportBlenderScene.py";
}

struct InputRootPath
{
	int64_t iRoot = -1;
	std::string path;
};

static std::optional<InputRootPath> FindInputRootPath(const std::filesystem::path& rCanonicalPath)
{
	for (int64_t i = 0; i < std::ssize(gpFileManager->mpInputDirectories); ++i)
	{
		std::filesystem::path relative = rCanonicalPath.lexically_relative(gpFileManager->mpInputDirectories[i]);
		if (!relative.empty() && *relative.begin() != "..")
		{
			return InputRootPath {.iRoot = i, .path = PathToUtf8(relative)};
		}
	}
	return std::nullopt;
}

static InputRootPath PortableSourceLocation(const std::filesystem::path& rSource)
{
	std::optional<InputRootPath> optionalLocation = FindInputRootPath(std::filesystem::canonical(rSource));
	if (!optionalLocation.has_value())
	{
		throw std::runtime_error(std::format("Blender source \"{}\" is outside input roots", rSource));
	}
	return std::move(*optionalLocation);
}

static nlohmann::json BlenderRecipe(const std::filesystem::path& rSource)
{
	InputRootPath sourceLocation = PortableSourceLocation(rSource);
	return nlohmann::json
	{
		{"version", kiBlenderExportVersion},
		{"blenderVersion", "5.2"},
		{"scriptHash", gpFileManager->mpInputFingerprintCache->Get(BlenderScript())},
		{"sourceRoot", sourceLocation.iRoot},
		{"sourcePath", std::move(sourceLocation.path)},
		{"sourceHash", gpFileManager->mpInputFingerprintCache->Get(rSource)},
	};
}

static nlohmann::json BlenderDependency(const std::filesystem::path& rSource, const std::filesystem::path& rDependency, bool bPin)
{
	std::filesystem::path dependency = std::filesystem::canonical(rDependency);
	std::string hash = bPin ? gpFileManager->mpInputFingerprintCache->Get(dependency) : gpFileManager->mpInputFingerprintCache->GetUnpinned(dependency);
	std::optional<InputRootPath> optionalLocation = FindInputRootPath(dependency);
	if (optionalLocation.has_value())
	{
		return nlohmann::json {{"root", optionalLocation->iRoot}, {"path", std::move(optionalLocation->path)}, {"hash", std::move(hash)}};
	}
	std::filesystem::path relative = dependency.lexically_relative(std::filesystem::canonical(rSource).parent_path());
	return nlohmann::json {{"root", -1}, {"path", PathToUtf8(relative.empty() ? dependency : relative)}, {"hash", std::move(hash)}};
}

// Mirrors ExportBlenderScene.py's source and sibling textures roots.
static std::vector<std::filesystem::path> FindBlenderCandidateImages(const std::filesystem::path& rSource)
{
	std::vector<std::filesystem::path> images;
	std::vector<std::filesystem::path> roots {std::filesystem::canonical(rSource).parent_path()};
	std::filesystem::path textures = roots.at(0).parent_path() / "textures";
	if (std::filesystem::is_directory(textures) && !std::filesystem::equivalent(textures, roots.at(0)))
	{
		roots.push_back(std::filesystem::canonical(textures));
	}
	static constexpr std::string_view kpCandidateImageExtensions[] = {".png", ".jpg", ".jpeg", ".tga"};
	for (const std::filesystem::path& rRoot : roots)
	{
		for (const std::filesystem::directory_entry& rEntry : std::filesystem::recursive_directory_iterator(rRoot))
		{
			if (rEntry.is_regular_file() && std::ranges::contains(kpCandidateImageExtensions, common::ToLower(PathToUtf8(rEntry.path().extension()))))
			{
				images.push_back(rEntry.path());
			}
		}
	}
	return images;
}

static bool IsAsciiWhitespace(char cCharacter)
{
	return cCharacter == ' ' || cCharacter == '\t' || cCharacter == '\n' || cCharacter == '\r' || cCharacter == '\v' || cCharacter == '\f';
}

// Mirrors ExportBlenderScene.py's record_material_libraries.
static std::vector<std::filesystem::path> FindBlenderObjMaterialLibraries(const std::filesystem::path& rSource)
{
	std::vector<std::filesystem::path> libraries;
	if (common::ToLower(rSource.extension().string()) != ".obj")
	{
		return libraries;
	}

	std::filesystem::path canonicalSource = std::filesystem::canonical(rSource);
	std::filesystem::path sourceDirectory = canonicalSource.parent_path();
	std::ifstream stream(canonicalSource, std::ios::binary);
	if (!stream)
	{
		throw std::runtime_error(std::format("Failed to open OBJ source \"{}\" for material library discovery", rSource));
	}

	std::string line;
	while (std::getline(stream, line))
	{
		int64_t iSize = std::ssize(line);
		int64_t iTokenStart = 0;
		while (iTokenStart < iSize && IsAsciiWhitespace(line.at(iTokenStart)))
		{
			++iTokenStart;
		}
		int64_t iTokenEnd = iTokenStart;
		while (iTokenEnd < iSize && !IsAsciiWhitespace(line.at(iTokenEnd)))
		{
			++iTokenEnd;
		}
		if (iTokenEnd == iSize)
		{
			continue;
		}
		if (std::string_view(line).substr(static_cast<size_t>(iTokenStart), static_cast<size_t>(iTokenEnd - iTokenStart)) != "mtllib")
		{
			continue;
		}

		int64_t iNameStart = iTokenEnd;
		while (iNameStart < iSize && IsAsciiWhitespace(line.at(iNameStart)))
		{
			++iNameStart;
		}
		int64_t iNameEnd = iSize;
		while (iNameEnd > iNameStart && IsAsciiWhitespace(line.at(iNameEnd - 1)))
		{
			--iNameEnd;
		}
		if (iNameStart >= iNameEnd)
		{
			continue;
		}

		std::string_view name = std::string_view(line).substr(static_cast<size_t>(iNameStart), static_cast<size_t>(iNameEnd - iNameStart));
		if (name.size() > 2 && name.front() == '"' && name.back() == '"')
		{
			name = name.substr(1, name.size() - 2);
		}

		std::filesystem::path candidate = sourceDirectory / PathFromUtf8(name);
		std::error_code statusError;
		if (std::filesystem::is_regular_file(candidate, statusError) && !statusError)
		{
			libraries.push_back(std::filesystem::canonical(candidate));
		}
	}
	if (stream.bad())
	{
		throw std::runtime_error(std::format("Failed to read OBJ source \"{}\" for material library discovery", rSource));
	}

	// Blender also reads the same-stem .mtl whether or not an mtllib line names it.
	std::filesystem::path sameStem = canonicalSource;
	sameStem.replace_extension(".mtl");
	std::error_code statusError;
	if (std::filesystem::is_regular_file(sameStem, statusError) && !statusError)
	{
		libraries.push_back(std::filesystem::canonical(sameStem));
	}

	std::ranges::sort(libraries);
	std::ranges::subrange<std::vector<std::filesystem::path>::iterator> duplicateRange = std::ranges::unique(libraries);
	libraries.erase(duplicateRange.begin(), duplicateRange.end());
	return libraries;
}

static std::vector<std::pair<std::string, std::string>> CollectPathFingerprints(const std::vector<std::filesystem::path>& rPaths)
{
	std::vector<std::pair<std::string, std::string>> fingerprints;
	fingerprints.reserve(static_cast<size_t>(std::ssize(rPaths)));
	for (const std::filesystem::path& rPath : rPaths)
	{
		std::filesystem::path canonicalPath = std::filesystem::canonical(rPath);
		fingerprints.emplace_back(PathToUtf8(canonicalPath), gpFileManager->mpInputFingerprintCache->Get(canonicalPath));
	}
	std::ranges::sort(fingerprints);
	std::ranges::subrange<std::vector<std::pair<std::string, std::string>>::iterator> duplicateRange = std::ranges::unique(fingerprints);
	fingerprints.erase(duplicateRange.begin(), duplicateRange.end());
	return fingerprints;
}

// The tool stays out of the key: it does not vary by tree, and FindBlender throws. A failed image walk leaves the images
// out, and BlenderExportDirty's catch then reports dirty, so the failure stays per asset. Sorting keeps the key
// independent of directory order.
std::string BlenderExportContentKeyInput(const std::filesystem::path& rSource)
{
	std::string keyInput = gpFileManager->mpInputFingerprintCache->Get(rSource) + gpFileManager->mpInputFingerprintCache->Get(BlenderScript());
	try
	{
		std::vector<std::filesystem::path> images = FindBlenderCandidateImages(rSource);
		std::vector<std::string> imageFingerprints;
		imageFingerprints.reserve(static_cast<size_t>(std::ssize(images)));
		for (const std::filesystem::path& rImage : images)
		{
			imageFingerprints.push_back(gpFileManager->mpInputFingerprintCache->Get(rImage));
		}
		std::ranges::sort(imageFingerprints);
		for (const std::string& rFingerprint : imageFingerprints)
		{
			keyInput += rFingerprint;
		}
	}
	catch (const std::exception& rException)
	{
		LOG(kDefault, kWarning, "Could not fingerprint the candidate images of \"{}\": {}", rSource, common::Utf8ToWide(rException.what()));
	}
	return keyInput;
}

bool BlenderExportDirty(const std::filesystem::path& rSource, const std::filesystem::path& rOutput, const std::optional<std::string>& rOptionalMarker) noexcept
{
	try
	{
		if (!rOptionalMarker.has_value())
		{
			return true;
		}
		nlohmann::json marker = nlohmann::json::parse(*rOptionalMarker);
		if (!marker.is_object() || marker.size() != 3)
		{
			return true;
		}
		if (marker.at("recipe") != BlenderRecipe(rSource))
		{
			return true;
		}
		if (!HasExactFilename(rOutput))
		{
			return true;
		}
		if (marker.at("outputHash") != gpFileManager->mpInputFingerprintCache->GetUnpinned(rOutput))
		{
			return true;
		}
		if (!marker.at("dependencies").is_array())
		{
			return true;
		}
		for (const nlohmann::json& rDependency : marker.at("dependencies"))
		{
			if (!rDependency.is_object() || rDependency.size() != 3)
			{
				return true;
			}
			if (!rDependency.at("root").is_number_integer())
			{
				return true;
			}
			if (!rDependency.at("path").is_string())
			{
				return true;
			}
			if (!rDependency.at("hash").is_string())
			{
				return true;
			}
			int64_t iRoot = rDependency.at("root").get<int64_t>();
			std::filesystem::path relative = PathFromUtf8(rDependency.at("path").get<std::string>());
			if (relative.empty())
			{
				return true;
			}
			if (iRoot < -1 || iRoot >= std::ssize(gpFileManager->mpInputDirectories))
			{
				return true;
			}
			if (iRoot >= 0 && (relative.is_absolute() || *relative.begin() == ".."))
			{
				return true;
			}
			std::filesystem::path dependency = iRoot == -1 ? rSource.parent_path() / relative : gpFileManager->mpInputDirectories[iRoot] / relative;
			if (rDependency.at("hash") != gpFileManager->mpInputFingerprintCache->GetUnpinned(dependency))
			{
				return true;
			}
		}
		// An added candidate image or OBJ material library has no recorded dependency.
		for (const std::filesystem::path& rImage : FindBlenderCandidateImages(rSource))
		{
			if (!std::ranges::contains(marker.at("dependencies"), BlenderDependency(rSource, rImage, false)))
			{
				return true;
			}
		}
		for (const std::filesystem::path& rLibrary : FindBlenderObjMaterialLibraries(rSource))
		{
			if (!std::ranges::contains(marker.at("dependencies"), BlenderDependency(rSource, rLibrary, false)))
			{
				return true;
			}
		}
		return false;
	}
	catch (const std::exception&)
	{
		return true;
	}
}

std::string ExportBlenderScene(const std::filesystem::path& rSource, const std::filesystem::path& rOutput, const std::function<void(const std::filesystem::path&)>& rValidate, const std::function<void()>& rInvalidate)
{
	static constexpr int64_t kiMaxBlenderDiscoveryPasses = 4;
	static std::atomic<uint64_t> suiStageSequence = 0;

	std::filesystem::path executable = FindBlender();
	nlohmann::json recipe = BlenderRecipe(rSource);
	std::vector<std::pair<std::string, std::string>> preLaunchCandidates = CollectPathFingerprints(FindBlenderCandidateImages(rSource));
	std::vector<std::pair<std::string, std::string>> preLaunchMaterialLibraries = CollectPathFingerprints(FindBlenderObjMaterialLibraries(rSource));

	uint64_t uiSequence = ++suiStageSequence;
	std::filesystem::path stagingDirectory = GetStagingDirectory();
	std::filesystem::path stage = stagingDirectory / std::format("BlenderStage.{}.{}.glb", GetCurrentProcessId(), uiSequence);
	std::filesystem::path dependencies = stagingDirectory / std::format("BlenderDependencies.{}.{}.json", GetCurrentProcessId(), uiSequence);
	try
	{
		std::vector<nlohmann::json> dependencyEntries;
		bool bConverged = false;
		for (int64_t i = 0; i < kiMaxBlenderDiscoveryPasses; ++i)
		{
			std::error_code removeError;
			std::filesystem::remove(stage, removeError);
			std::filesystem::remove(dependencies, removeError);
			std::wstring commandLine = L"\"" + executable.native() + L"\" --background --factory-startup --disable-autoexec --python-exit-code 1 --python \"" + BlenderScript().native() + L"\" -- \"" + rSource.native() + L"\" \"" + stage.native() + L"\" \"" + dependencies.native() + L"\"";
			LOG(kDefault, kInfo, "Exporting Blender scene: \"{}\"", rSource);
			std::optional<common::ExecutableResult> optionalResult = common::RunExecutable(executable, commandLine);
			if (!optionalResult.has_value())
			{
				throw std::runtime_error(std::format("Unable to launch Blender for \"{}\"", rSource));
			}
			if (optionalResult->iExitCode != 0)
			{
				throw std::runtime_error(std::format("Blender failed for \"{}\" (exit {}): {}", rSource, optionalResult->iExitCode, common::ToString(common::Utf8ToWide(optionalResult->output))));
			}
			std::ifstream stream(dependencies, std::ios::binary);
			nlohmann::json report = nlohmann::json::parse(stream);
			stream.close();
			if (!report.is_array())
			{
				throw std::runtime_error("Blender dependency report is not an array");
			}

			// Re-run Blender after pinning any dependency it discovered that was not already pinned before launch,
			// so the published GLB is guaranteed to come from pinned inputs only.
			std::vector<std::filesystem::path> unpinnedDependencies;
			for (const nlohmann::json& rDependency : report)
			{
				std::filesystem::path dependencyPath = PathFromUtf8(rDependency.get<std::string>());
				if (!gpFileManager->mpInputFingerprintCache->IsPinned(dependencyPath))
				{
					unpinnedDependencies.push_back(std::move(dependencyPath));
				}
			}
			if (!unpinnedDependencies.empty())
			{
				for (const std::filesystem::path& rUnpinned : unpinnedDependencies)
				{
					gpFileManager->mpInputFingerprintCache->Pin(rUnpinned);
				}
				std::filesystem::remove(stage, removeError);
				std::filesystem::remove(dependencies, removeError);
				continue;
			}

			dependencyEntries.reserve(report.size());
			for (const nlohmann::json& rDependency : report)
			{
				dependencyEntries.push_back(BlenderDependency(rSource, PathFromUtf8(rDependency.get<std::string>()), true));
			}
			SortAndDeduplicateDependencies(dependencyEntries);
			bConverged = true;
			break;
		}
		if (!bConverged)
		{
			throw std::runtime_error(std::format("Blender dependency discovery for \"{}\" did not converge within {} passes", rSource, kiMaxBlenderDiscoveryPasses));
		}
		if (recipe != BlenderRecipe(rSource) || preLaunchCandidates != CollectPathFingerprints(FindBlenderCandidateImages(rSource))
		 || preLaunchMaterialLibraries != CollectPathFingerprints(FindBlenderObjMaterialLibraries(rSource)))
		{
			throw std::runtime_error("Blender conversion inputs changed during export");
		}
		rValidate(stage);
		std::error_code removeError;
		std::filesystem::remove(dependencies, removeError);

		std::filesystem::path siblingTemp = rOutput.parent_path() / std::format(".BlenderPublish.{}.{}.tmp", GetCurrentProcessId(), uiSequence);
		PublishFileResult publishResult = PublishFileIfChanged(stage, rOutput, siblingTemp, rInvalidate);
		if (gpFileManager->mpInputFingerprintCache->Get(rOutput) != publishResult.hash)
		{
			throw std::runtime_error(std::format("Published Blender scene \"{}\" changed immediately after publish", rOutput));
		}

		nlohmann::json marker
		{
			{"recipe", std::move(recipe)},
			{"dependencies", std::move(dependencyEntries)},
			{"outputHash", std::move(publishResult.hash)},
		};
		return marker.dump();
	}
	catch (...)
	{
		std::error_code error;
		std::filesystem::remove(stage, error);
		std::filesystem::remove(dependencies, error);
		throw;
	}
}
