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
		if (!relative.empty() && *relative.begin() != ".." && relative != ".")
		{
			return InputRootPath {.iRoot = i, .path = PathToUtf8(relative)};
		}
	}
	return std::nullopt;
}

static InputRootPath RequireInputRootPath(const std::filesystem::path& rCanonicalPath)
{
	std::optional<InputRootPath> optionalLocation = FindInputRootPath(rCanonicalPath);
	if (!optionalLocation.has_value())
	{
		throw std::runtime_error(std::format("Blender path \"{}\" is outside input roots", rCanonicalPath));
	}
	return std::move(*optionalLocation);
}

static nlohmann::json BlenderRecipe(const std::filesystem::path& rSource)
{
	std::filesystem::path canonicalSource = std::filesystem::canonical(rSource);
	InputRootPath sourceLocation = RequireInputRootPath(canonicalSource);
	return nlohmann::json
	{
		{"version", kiBlenderExportVersion},
		{"blenderVersion", "5.2"},
		{"scriptHash", gpFileManager->mpInputFingerprintCache->Get(BlenderScript())},
		{"sourceRoot", sourceLocation.iRoot},
		{"sourcePath", std::move(sourceLocation.path)},
		{"sourceHash", gpFileManager->mpInputFingerprintCache->Get(canonicalSource)},
	};
}

static nlohmann::json BlenderDependency(const std::filesystem::path& rDependency, bool bPin)
{
	std::filesystem::path dependency = std::filesystem::canonical(rDependency);
	InputRootPath location = RequireInputRootPath(dependency);
	std::string hash = bPin ? gpFileManager->mpInputFingerprintCache->Get(dependency) : gpFileManager->mpInputFingerprintCache->GetUnpinned(dependency);
	return nlohmann::json {{"root", location.iRoot}, {"path", std::move(location.path)}, {"hash", std::move(hash)}};
}

// Mirrors ExportBlenderScene.py's canonical in-root candidate walk, rejecting symlink/junction aliases
// across candidate roots, subdirectories, candidate images, and .obj .mtl files.
static std::vector<std::filesystem::path> FindBlenderCandidateImages(const std::filesystem::path& rSource)
{
	std::filesystem::path canonicalSource = std::filesystem::canonical(rSource);
	std::vector<std::filesystem::path> candidates;
	std::vector<std::filesystem::path> roots {canonicalSource.parent_path()};
	std::filesystem::path textures = roots.at(0).parent_path() / "textures";
	if (FindInputRootPath(textures).has_value())
	{
		std::filesystem::file_type eTexturesType = std::filesystem::symlink_status(textures).type();
		if (eTexturesType == std::filesystem::file_type::junction || eTexturesType == std::filesystem::file_type::symlink)
		{
			throw std::runtime_error(std::format("Blender candidate alias is not allowed: \"{}\"", textures));
		}
		if (eTexturesType == std::filesystem::file_type::directory && !std::filesystem::equivalent(textures, roots.at(0)))
		{
			std::filesystem::path canonicalTextures = std::filesystem::canonical(textures);
			if (canonicalTextures.parent_path() != roots.at(0).parent_path() || common::ToLower(PathToUtf8(canonicalTextures.filename())) != "textures")
			{
				throw std::runtime_error(std::format("Blender candidate alias is not allowed: \"{}\"", textures));
			}
			roots.push_back(std::move(canonicalTextures));
		}
	}
	bool bIncludeMaterialLibraries = common::ToLower(PathToUtf8(canonicalSource.extension())) == ".obj";
	static constexpr std::string_view kpCandidateImageExtensions[] = {".png", ".jpg", ".jpeg", ".tga"};
	for (const auto& [iRoot, rRoot] : std::views::enumerate(std::as_const(roots)))
	{
		for (const std::filesystem::directory_entry& rEntry : std::filesystem::recursive_directory_iterator(rRoot))
		{
			std::filesystem::file_type eEntryType = rEntry.symlink_status().type();
			if (eEntryType == std::filesystem::file_type::junction)
			{
				throw std::runtime_error(std::format("Blender candidate alias is not allowed: \"{}\"", rEntry.path()));
			}
			std::string extension = common::ToLower(PathToUtf8(rEntry.path().extension()));
			bool bCandidateImage = std::ranges::contains(kpCandidateImageExtensions, extension);
			bool bMaterialLibrary = bIncludeMaterialLibraries && iRoot == 0 && extension == ".mtl";
			if (eEntryType == std::filesystem::file_type::symlink)
			{
				std::error_code statusError;
				DWORD uiAttributes = GetFileAttributesW(rEntry.path().c_str());
				bool bDirectorySymlink = rEntry.is_directory(statusError) || (uiAttributes != INVALID_FILE_ATTRIBUTES && (uiAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
				if (bDirectorySymlink || bCandidateImage || bMaterialLibrary)
				{
					throw std::runtime_error(std::format("Blender candidate alias is not allowed: \"{}\"", rEntry.path()));
				}
				continue;
			}
			if (!bCandidateImage && !bMaterialLibrary)
			{
				continue;
			}
			if (!rEntry.is_regular_file())
			{
				continue;
			}
			std::filesystem::path canonicalEntry = std::filesystem::canonical(rEntry.path());
			if (canonicalEntry != rEntry.path())
			{
				throw std::runtime_error(std::format("Blender candidate alias is not allowed: \"{}\"", rEntry.path()));
			}
			if (FindInputRootPath(canonicalEntry).has_value())
			{
				candidates.push_back(std::move(canonicalEntry));
			}
		}
	}
	return candidates;
}

static std::vector<std::pair<std::string, std::string>> CollectPathFingerprints(const std::vector<std::filesystem::path>& rPaths)
{
	std::vector<std::pair<std::string, std::string>> fingerprints;
	fingerprints.reserve(static_cast<size_t>(std::ssize(rPaths)));
	for (const std::filesystem::path& rPath : rPaths)
	{
		fingerprints.emplace_back(PathToUtf8(rPath), gpFileManager->mpInputFingerprintCache->Get(rPath));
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
			if (iRoot < 0 || iRoot >= std::ssize(gpFileManager->mpInputDirectories))
			{
				return true;
			}
			if (relative.empty())
			{
				return true;
			}
			if (relative.has_root_path())
			{
				return true;
			}
			if (std::ranges::contains(relative, std::filesystem::path(".")))
			{
				return true;
			}
			if (std::ranges::contains(relative, std::filesystem::path("..")))
			{
				return true;
			}
			std::filesystem::path dependency = gpFileManager->mpInputDirectories[iRoot] / relative;
			if (rDependency.at("hash") != gpFileManager->mpInputFingerprintCache->GetUnpinned(dependency))
			{
				return true;
			}
		}
		// An added candidate image or OBJ material library has no recorded dependency.
		for (const std::filesystem::path& rCandidate : FindBlenderCandidateImages(rSource))
		{
			if (!std::ranges::contains(marker.at("dependencies"), BlenderDependency(rCandidate, false)))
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
	std::filesystem::path canonicalSource = std::filesystem::canonical(rSource);
	nlohmann::json recipe = BlenderRecipe(canonicalSource);
	std::vector<std::pair<std::string, std::string>> preLaunchCandidates = CollectPathFingerprints(FindBlenderCandidateImages(canonicalSource));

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
			std::wstring commandLine = L"\"" + executable.native() + L"\" --background --factory-startup --disable-autoexec --python-exit-code 1 --python \"" + BlenderScript().native() + L"\" -- \"" + canonicalSource.native() + L"\" \"" + stage.native() + L"\" \"" + dependencies.native() + L"\" \"" + gpFileManager->mpInputDirectories[0].native() + L"\" \"" + gpFileManager->mpInputDirectories[1].native() + L"\"";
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
				if (!rDependency.is_string())
				{
					throw std::runtime_error("Blender dependency report entry is not a string");
				}
				const std::string& rDependencyString = rDependency.get_ref<const std::string&>();
				if (rDependencyString.empty())
				{
					throw std::runtime_error("Blender dependency report contains an empty path");
				}
				std::filesystem::path canonicalDependency = std::filesystem::canonical(PathFromUtf8(rDependencyString));
				std::ignore = RequireInputRootPath(canonicalDependency);
				if (!gpFileManager->mpInputFingerprintCache->IsPinned(canonicalDependency))
				{
					unpinnedDependencies.push_back(std::move(canonicalDependency));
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
				dependencyEntries.push_back(BlenderDependency(PathFromUtf8(rDependency.get<std::string>()), true));
			}
			SortAndDeduplicateDependencies(dependencyEntries);
			bConverged = true;
			break;
		}
		if (!bConverged)
		{
			throw std::runtime_error(std::format("Blender dependency discovery for \"{}\" did not converge within {} passes", rSource, kiMaxBlenderDiscoveryPasses));
		}
		if (recipe != BlenderRecipe(rSource) || preLaunchCandidates != CollectPathFingerprints(FindBlenderCandidateImages(rSource)))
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
