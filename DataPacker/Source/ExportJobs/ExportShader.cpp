#include "ExportShader.h"

#include "FileManager.h"
#include "InputFingerprint.h"


static const std::filesystem::path& GetVulkanSdkBinariesDirectory()
{
	static std::filesystem::path sPath = []()
	{
		wchar_t pcDirectory[MAX_PATH] {};
		int64_t iResult = GetEnvironmentVariableW(L"VK_SDK_PATH", pcDirectory, static_cast<DWORD>(std::size(pcDirectory) - 1));
		if (iResult == 0)
		{
			throw std::runtime_error("VK_SDK_PATH environment variable not found");
		}
		std::filesystem::path path(pcDirectory);
		VERIFY_SUCCESS(std::filesystem::exists(path));
		path.append("Bin");
		LOG(kDefault, kDebug, "Vulkan binaries directory: \"{}\"", path);
		return path;
	}();
	return sPath;
}

template <typename T>
static T ResolveShadercSymbol(HMODULE hmodule, const std::filesystem::path& rLibraryPath, const char* pcSymbolName)
{
	FARPROC pProcedure = GetProcAddress(hmodule, pcSymbolName);
	if (pProcedure == nullptr)
	{
		throw std::runtime_error(std::format("Failed to resolve {} from \"{}\": {}", pcSymbolName, rLibraryPath, common::LastErrorString()));
	}
	return reinterpret_cast<T>(pProcedure);
}

struct ShadercApi
{
	HMODULE hmodule = nullptr;
	shaderc_compiler_t pCompiler = nullptr;

	decltype(&shaderc_compiler_initialize) pCompilerInitialize = nullptr;
	decltype(&shaderc_compiler_release) pCompilerRelease = nullptr;
	decltype(&shaderc_compile_options_initialize) pCompileOptionsInitialize = nullptr;
	decltype(&shaderc_compile_options_release) pCompileOptionsRelease = nullptr;
	decltype(&shaderc_compile_options_set_optimization_level) pCompileOptionsSetOptimizationLevel = nullptr;
	decltype(&shaderc_compile_options_set_warnings_as_errors) pCompileOptionsSetWarningsAsErrors = nullptr;
	decltype(&shaderc_compile_options_set_include_callbacks) pCompileOptionsSetIncludeCallbacks = nullptr;
	decltype(&shaderc_compile_into_preprocessed_text) pCompileIntoPreprocessedText = nullptr;
	decltype(&shaderc_result_release) pResultRelease = nullptr;
	decltype(&shaderc_result_get_compilation_status) pResultGetCompilationStatus = nullptr;
	decltype(&shaderc_result_get_bytes) pResultGetBytes = nullptr;
	decltype(&shaderc_result_get_length) pResultGetLength = nullptr;
	decltype(&shaderc_result_get_error_message) pResultGetErrorMessage = nullptr;
	decltype(&shaderc_result_get_num_errors) pResultGetErrorCount = nullptr;
	decltype(&shaderc_result_get_num_warnings) pResultGetWarningCount = nullptr;

	ShadercApi()
	{
		std::filesystem::path libraryPath = GetVulkanSdkBinariesDirectory() / "shaderc_shared.dll";
		hmodule = LoadLibraryW(libraryPath.native().c_str());
		if (hmodule == nullptr)
		{
			throw std::runtime_error(std::format("Failed to load \"{}\": {}", libraryPath, common::LastErrorString()));
		}

		try
		{
			pCompilerInitialize = ResolveShadercSymbol<decltype(&shaderc_compiler_initialize)>(hmodule, libraryPath, "shaderc_compiler_initialize");
			pCompilerRelease = ResolveShadercSymbol<decltype(&shaderc_compiler_release)>(hmodule, libraryPath, "shaderc_compiler_release");
			pCompileOptionsInitialize = ResolveShadercSymbol<decltype(&shaderc_compile_options_initialize)>(hmodule, libraryPath, "shaderc_compile_options_initialize");
			pCompileOptionsRelease = ResolveShadercSymbol<decltype(&shaderc_compile_options_release)>(hmodule, libraryPath, "shaderc_compile_options_release");
			pCompileOptionsSetOptimizationLevel = ResolveShadercSymbol<decltype(&shaderc_compile_options_set_optimization_level)>(hmodule, libraryPath, "shaderc_compile_options_set_optimization_level");
			pCompileOptionsSetWarningsAsErrors = ResolveShadercSymbol<decltype(&shaderc_compile_options_set_warnings_as_errors)>(hmodule, libraryPath, "shaderc_compile_options_set_warnings_as_errors");
			pCompileOptionsSetIncludeCallbacks = ResolveShadercSymbol<decltype(&shaderc_compile_options_set_include_callbacks)>(hmodule, libraryPath, "shaderc_compile_options_set_include_callbacks");
			pCompileIntoPreprocessedText = ResolveShadercSymbol<decltype(&shaderc_compile_into_preprocessed_text)>(hmodule, libraryPath, "shaderc_compile_into_preprocessed_text");
			pResultRelease = ResolveShadercSymbol<decltype(&shaderc_result_release)>(hmodule, libraryPath, "shaderc_result_release");
			pResultGetCompilationStatus = ResolveShadercSymbol<decltype(&shaderc_result_get_compilation_status)>(hmodule, libraryPath, "shaderc_result_get_compilation_status");
			pResultGetBytes = ResolveShadercSymbol<decltype(&shaderc_result_get_bytes)>(hmodule, libraryPath, "shaderc_result_get_bytes");
			pResultGetLength = ResolveShadercSymbol<decltype(&shaderc_result_get_length)>(hmodule, libraryPath, "shaderc_result_get_length");
			pResultGetErrorMessage = ResolveShadercSymbol<decltype(&shaderc_result_get_error_message)>(hmodule, libraryPath, "shaderc_result_get_error_message");
			pResultGetErrorCount = ResolveShadercSymbol<decltype(&shaderc_result_get_num_errors)>(hmodule, libraryPath, "shaderc_result_get_num_errors");
			pResultGetWarningCount = ResolveShadercSymbol<decltype(&shaderc_result_get_num_warnings)>(hmodule, libraryPath, "shaderc_result_get_num_warnings");

			pCompiler = pCompilerInitialize();
			if (pCompiler == nullptr)
			{
				throw std::runtime_error(std::format("shaderc_compiler_initialize failed for \"{}\"", libraryPath));
			}
		}
		catch (...)
		{
			FreeLibrary(hmodule);
			hmodule = nullptr;
			throw;
		}
	}

	~ShadercApi()
	{
		// Release the compiler while shaderc_shared.dll is still loaded.
		pCompilerRelease(pCompiler);
		FreeLibrary(hmodule);
	}

	ShadercApi(const ShadercApi&) = delete;
	ShadercApi& operator=(const ShadercApi&) = delete;
};

static const ShadercApi& GetShadercApi()
{
	static const ShadercApi sShadercApi;
	return sShadercApi;
}

struct ShaderIncludeContext
{
	std::array<std::filesystem::path, 2> searchDirectories;
	// glslang retries includeLocal errors via includeSystem; keep terminal include failures sticky without allocating.
	bool bFatalError = false;
	std::string fatalError;
};

struct ShaderIncludeRecord
{
	shaderc_include_result result {};
	std::string sourceName;
	std::string content;
};

// Fallback returned by ResolveShaderInclude on allocation failure; libshaderc requires a non-null include result.
constexpr std::string_view kAllocationFailureMessage = "Out of memory allocating shader include result";
static shaderc_include_result sAllocationFailureIncludeResult
{
	.source_name = "",
	.source_name_length = 0,
	.content = kAllocationFailureMessage.data(),
	.content_length = kAllocationFailureMessage.size(),
	.user_data = nullptr,
};

static shaderc_include_result* MakeShaderIncludeError(ShaderIncludeContext& rContext, std::string_view message) noexcept
{
	try
	{
		std::unique_ptr<ShaderIncludeRecord> pRecord = std::make_unique<ShaderIncludeRecord>();
		pRecord->content.assign(message);
		pRecord->result = shaderc_include_result
		{
			.source_name = "",
			.source_name_length = 0,
			.content = pRecord->content.c_str(),
			.content_length = pRecord->content.size(),
			.user_data = pRecord.get(),
		};
		return &pRecord.release()->result;
	}
	catch (...)
	{
		rContext.bFatalError = true;
		return &sAllocationFailureIncludeResult;
	}
}

constexpr std::string_view kFallbackFatalIncludeError = "Fatal error resolving shader #include";

static shaderc_include_result* RecordFatalShaderIncludeError(ShaderIncludeContext& rContext, std::string_view message) noexcept
{
	rContext.bFatalError = true;
	try
	{
		rContext.fatalError.assign(message);
	}
	catch (...)
	{
	}
	return MakeShaderIncludeError(rContext, message);
}

static bool IsPathInInputRoot(const std::filesystem::path& rCanonicalPath)
{
	return std::ranges::any_of(gpFileManager->mpInputDirectories, [&rCanonicalPath](const std::filesystem::path& rInputRoot)
	{
		std::filesystem::path relativePath = rCanonicalPath.lexically_relative(rInputRoot);
		return !relativePath.empty() && *relativePath.begin() != "..";
	});
}

extern "C"
{

// Traps all exceptions so none cross the shaderc_shared.dll C boundary.
static shaderc_include_result* ResolveShaderInclude(void* pUserData, const char* pcRequestedSource, int iType, const char* pcRequestingSource, [[maybe_unused]] size_t uiIncludeDepth) noexcept
{
	ShaderIncludeContext* pContext = static_cast<ShaderIncludeContext*>(pUserData);
	if (pContext->bFatalError)
	{
		return MakeShaderIncludeError(*pContext, pContext->fatalError.empty() ? kFallbackFatalIncludeError : std::string_view(pContext->fatalError));
	}

	try
	{
		if (pcRequestedSource == nullptr || pcRequestedSource[0] == '\0')
		{
			return MakeShaderIncludeError(*pContext, "Shader #include path is empty");
		}
		std::filesystem::path requestedPath = PathFromUtf8(pcRequestedSource);

		std::filesystem::path resolvedPath;
		auto TryCandidate = [&resolvedPath](const std::filesystem::path& rCandidate) -> bool
		{
			std::error_code error;
			if (std::filesystem::is_regular_file(rCandidate, error) && !error)
			{
				resolvedPath = rCandidate;
				return true;
			}
			return false;
		};

		bool bFound = false;
		if (requestedPath.is_absolute())
		{
			bFound = TryCandidate(requestedPath);
		}
		else
		{
			if (iType == shaderc_include_type_relative)
			{
				if (pcRequestingSource == nullptr || pcRequestingSource[0] == '\0')
				{
					return MakeShaderIncludeError(*pContext, std::format("Missing requesting source for relative shader #include \"{}\"", pcRequestedSource));
				}
				std::filesystem::path requestingPath = PathFromUtf8(pcRequestingSource);
				bFound = TryCandidate(requestingPath.parent_path() / requestedPath);
			}

			if (!bFound)
			{
				for (const std::filesystem::path& rSearchDirectory : pContext->searchDirectories)
				{
					if (TryCandidate(rSearchDirectory / requestedPath))
					{
						bFound = true;
						break;
					}
				}
			}
		}

		if (!bFound)
		{
			return MakeShaderIncludeError(*pContext, std::format("Shader #include file not found: \"{}\"", pcRequestedSource));
		}

		std::filesystem::path canonicalPath = std::filesystem::canonical(resolvedPath);
		if (!IsPathInInputRoot(canonicalPath))
		{
			return RecordFatalShaderIncludeError(*pContext, std::format("Shader #include \"{}\" is outside DataPacker input roots", PathToUtf8(canonicalPath)));
		}

		gpFileManager->mpInputFingerprintCache->RequirePinned(canonicalPath);
		std::vector<std::byte> fileBytes = common::ReadEntireFile(canonicalPath);
		std::unique_ptr<ShaderIncludeRecord> pRecord = std::make_unique<ShaderIncludeRecord>();
		pRecord->sourceName = PathToUtf8(canonicalPath);
		if (!fileBytes.empty())
		{
			pRecord->content.assign(reinterpret_cast<const char*>(fileBytes.data()), static_cast<size_t>(std::ssize(fileBytes)));
		}
		pRecord->result = shaderc_include_result
		{
			.source_name = pRecord->sourceName.c_str(),
			.source_name_length = pRecord->sourceName.size(),
			.content = pRecord->content.c_str(),
			.content_length = pRecord->content.size(),
			.user_data = pRecord.get(),
		};
		return &pRecord.release()->result;
	}
	catch (const std::exception& rException)
	{
		return RecordFatalShaderIncludeError(*pContext, rException.what());
	}
	catch (...)
	{
		return RecordFatalShaderIncludeError(*pContext, "Unknown error resolving shader #include");
	}
}

static void ReleaseShaderInclude([[maybe_unused]] void* pUserData, shaderc_include_result* pResult) noexcept
{
	if (pResult == nullptr || pResult->user_data == nullptr)
	{
		return;
	}
	delete static_cast<ShaderIncludeRecord*>(pResult->user_data);
}

}

std::optional<common::ChunkFlags_t> ExportShader::Handles(const std::filesystem::directory_entry& rDirectoryEntry)
{
	std::filesystem::path extension = rDirectoryEntry.path().extension();
	return extension == ".comp" || extension == ".frag" || extension == ".vert" ? std::optional<common::ChunkFlags_t>(common::ChunkFlags::kShader) : std::nullopt;
}


// In-progress binding-table state shared by every CollectBindings call for one shader.
// The buffers and riBindingCount refer to caller-owned storage; CollectBindings updates riBindingCount as bindings land.
struct BindingTable
{
	VkDescriptorSetLayoutBinding* pVkDescriptorSetLayoutBindings = nullptr;
	uint32_t* puiSetIndices = nullptr;
	int64_t& riBindingCount;
	common::ChunkFlags_t chunkFlags;
};

static void WriteBinding(BindingTable& rTable, int64_t iBinding, int64_t iSet, VkDescriptorType vkDescriptorType, int64_t iDescriptorCount)
{
	ASSERT(iBinding < common::ShaderHeader::kiMaxDescriptorSetLayoutBindings);
	// Table is indexed by binding number alone — a second write means two sets reuse one binding number, which would silently overwrite the first entry
	ASSERT(rTable.pVkDescriptorSetLayoutBindings[iBinding].descriptorCount == 0);
	VkDescriptorSetLayoutBinding& rVkDescriptorSetLayoutBinding = rTable.pVkDescriptorSetLayoutBindings[iBinding];
	rVkDescriptorSetLayoutBinding.binding = static_cast<uint32_t>(iBinding);
	rVkDescriptorSetLayoutBinding.descriptorType = vkDescriptorType;
	rVkDescriptorSetLayoutBinding.descriptorCount = static_cast<uint32_t>(iDescriptorCount);
	rVkDescriptorSetLayoutBinding.stageFlags = rTable.chunkFlags & common::ChunkFlags::kCompute ? VK_SHADER_STAGE_COMPUTE_BIT : (rTable.chunkFlags & common::ChunkFlags::kFragment ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT);
	rVkDescriptorSetLayoutBinding.pImmutableSamplers = nullptr;
	rTable.puiSetIndices[iBinding] = static_cast<uint32_t>(iSet);
}

// Enumerates one SPIRV-Cross resource category, writing a descriptor binding per resource.
// countFn maps the reflected type to a descriptor count (constant for buffers/samplers, array-derived for images).
template <typename COUNT_FN>
static void CollectBindings(const spirv_cross::SmallVector<spirv_cross::Resource>& rResources, std::string_view label, VkDescriptorType vkDescriptorType, const spirv_cross::Compiler& rCompiler, BindingTable& rTable, COUNT_FN&& countFn)
{
	if (rResources.empty())
	{
		return;
	}

	LOG(kDefault, kVerbose, "{}", label);
	for (const spirv_cross::Resource& rResource : rResources)
	{
		int64_t iBinding = rCompiler.get_decoration(rResource.id, spv::DecorationBinding);
		int64_t iSet = rCompiler.get_decoration(rResource.id, spv::DecorationDescriptorSet);
		LOG(kDefault, kVerbose, "   {} {} {} set {} bound at {}", static_cast<uint32_t>(rResource.type_id), static_cast<uint32_t>(rResource.base_type_id), rResource.name, iSet, iBinding);

		const spirv_cross::SPIRType& rSpirvType = rCompiler.get_type(rResource.type_id);
		if (!rSpirvType.array.empty())
		{
			LOG(kDefault, kVerbose, "   Array size: {}", rSpirvType.array[0]);
		}

		WriteBinding(rTable, iBinding, iSet, vkDescriptorType, countFn(rSpirvType));
		rTable.riBindingCount = std::max(iBinding + 1, rTable.riBindingCount);
	}
}


void ExportShader::Export()
{
	mIntermediateFiles.reserve(3);
	std::filesystem::path preProcessedFile = PreprocessShader();
	std::filesystem::path spirvFile = CompileShader(preProcessedFile);
	spirvFile = OptimizeShader(spirvFile);
	ReflectAndWriteShader(spirvFile);
}

std::filesystem::path ExportShader::RunVulkanTool(const std::filesystem::path& rExecutable, std::wstring& rParameters, const std::filesystem::path& rOutputFile)
{
	LOG(kDefault, kVerbose, "{}: {}{}", common::gpThreadLocal->mOptionalThreadId.value_or(0), rExecutable, rParameters);

	// Register before launching so CleanupOnFailure removes partial output if the child fails.
	mIntermediateFiles.push_back(rOutputFile);
	std::optional<common::ExecutableResult> optionalResult = common::RunExecutable(rExecutable, rParameters, rOutputFile.parent_path());

	std::string toolName = rExecutable.filename().string();
	if (!optionalResult)
	{
		throw std::runtime_error(std::format("{} could not be started", toolName));
	}

	if (optionalResult->iExitCode != 0)
	{
		throw std::runtime_error(std::format("{} error: {}", toolName, common::ToString(common::Utf8ToWide(optionalResult->output))));
	}

	if (!std::filesystem::exists(rOutputFile))
	{
		throw std::runtime_error(std::format("{} did not produce \"{}\"", toolName, rOutputFile));
	}

	if (!optionalResult->output.empty())
	{
		LOG(kDefault, kWarning, "{} output: {}", toolName, common::ToString(common::Utf8ToWide(optionalResult->output)));
	}

	return rOutputFile;
}

std::filesystem::path ExportShader::PreprocessShader()
{
	std::vector<std::byte> sourceBytes = common::ReadEntireFile(mInputPath);
	std::filesystem::path canonicalInputPath = std::filesystem::canonical(mInputPath);

	ShaderIncludeContext includerContext
	{
		.searchDirectories = std::array<std::filesystem::path, 2> {gpFileManager->mpInputDirectories[0] / "Shaders", gpFileManager->mpInputDirectories[1] / "Shaders"},
		.bFatalError = false,
		.fatalError = {},
	};

	shaderc_shader_kind eShaderKind = shaderc_glsl_vertex_shader;
	if (mChunkFlags & common::ChunkFlags::kCompute)
	{
		eShaderKind = shaderc_glsl_compute_shader;
	}
	else if (mChunkFlags & common::ChunkFlags::kFragment)
	{
		eShaderKind = shaderc_glsl_fragment_shader;
	}
	else if (mChunkFlags & common::ChunkFlags::kVertex)
	{
		eShaderKind = shaderc_glsl_vertex_shader;
	}
	else
	{
		ASSERT(false);
		std::unreachable();
	}

	const ShadercApi& rApi = GetShadercApi();
	shaderc_compile_options_t pOptions = rApi.pCompileOptionsInitialize();
	if (pOptions == nullptr)
	{
		throw std::runtime_error(std::format("shaderc_compile_options_initialize failed for \"{}\"", mInputPath));
	}
	common::ScopedLambda optionsGuard([&rApi, pOptions]()
	{
		rApi.pCompileOptionsRelease(pOptions);
	});
	rApi.pCompileOptionsSetOptimizationLevel(pOptions, shaderc_optimization_level_performance);
	rApi.pCompileOptionsSetWarningsAsErrors(pOptions);
	rApi.pCompileOptionsSetIncludeCallbacks(pOptions, ResolveShaderInclude, ReleaseShaderInclude, &includerContext);

	std::string inputFileNameUtf8 = PathToUtf8(canonicalInputPath);
	const char* pcSource = sourceBytes.empty() ? "" : reinterpret_cast<const char*>(sourceBytes.data());
	shaderc_compilation_result_t pResult = rApi.pCompileIntoPreprocessedText(rApi.pCompiler, pcSource, static_cast<size_t>(std::ssize(sourceBytes)), eShaderKind, inputFileNameUtf8.c_str(), "main", pOptions);
	if (pResult == nullptr)
	{
		throw std::runtime_error(std::format("shaderc_compile_into_preprocessed_text returned null for \"{}\"", mInputPath));
	}
	common::ScopedLambda resultGuard([&rApi, pResult]()
	{
		rApi.pResultRelease(pResult);
	});

	if (includerContext.bFatalError)
	{
		std::string_view errorMessage = includerContext.fatalError.empty() ? kFallbackFatalIncludeError : std::string_view(includerContext.fatalError);
		throw std::runtime_error(std::format("shaderc preprocessing failed for \"{}\": {}", mInputPath, errorMessage));
	}

	shaderc_compilation_status eStatus = rApi.pResultGetCompilationStatus(pResult);
	int64_t iErrorCount = static_cast<int64_t>(rApi.pResultGetErrorCount(pResult));
	int64_t iWarningCount = static_cast<int64_t>(rApi.pResultGetWarningCount(pResult));
	if (eStatus != shaderc_compilation_status_success || iErrorCount > 0 || iWarningCount > 0)
	{
		const char* pcErrorMessage = rApi.pResultGetErrorMessage(pResult);
		std::string_view errorMessage = pcErrorMessage != nullptr && pcErrorMessage[0] != '\0' ? std::string_view(pcErrorMessage) : std::string_view("unknown error");
		throw std::runtime_error(std::format("shaderc preprocessing failed for \"{}\": {}", mInputPath, errorMessage));
	}

	const char* pcBytes = rApi.pResultGetBytes(pResult);
	size_t uiLength = rApi.pResultGetLength(pResult);
	if (uiLength > 0 && pcBytes == nullptr)
	{
		throw std::runtime_error(std::format("shaderc preprocessing returned null bytes for \"{}\"", mInputPath));
	}
	std::string_view preprocessedText = uiLength > 0 ? std::string_view(pcBytes, uiLength) : std::string_view("");

	// Pure-ASCII name so glslangValidator and spirv-opt receive only ASCII arguments relative to the UTF-16 working directory.
	std::filesystem::path preProcessedFile = gpFileManager->mCacheDirectory / mRelativeDirectory / std::format("{:016x}{}", mCrc, mInputPath.extension().string());
	// Register before writing so CleanupOnFailure removes partial output if writing throws.
	mIntermediateFiles.push_back(preProcessedFile);
	WriteEntireFile(preProcessedFile, preprocessedText);

	return preProcessedFile;
}

// Shader #include targets are .h files under the two input roots' Shaders directories, so ExportJob::CheckDirty tracks
// header dependencies through this fingerprint alone. Recording iSourceRoot distinguishes shaders moved between roots
// (PreprocessShader resolves quoted sibling includes beside the shader); sorting root-relative header records keeps the
// key portable across worktrees and independent of directory order, and hashing the ordered records into a SHA-256
// digest bounds stored metadata size below ReadFingerprintMetadata's ceiling.
std::string ExportShader::GetInputFingerprint() const
{
	int64_t iSourceRoot = -1;
	std::vector<std::string> headerFingerprints;
	for (const auto& [iRoot, rInputRoot] : std::views::enumerate(std::as_const(gpFileManager->mpInputDirectories)))
	{
		if (iSourceRoot < 0)
		{
			std::filesystem::path relativeSource = mInputPath.lexically_relative(rInputRoot);
			if (!relativeSource.empty() && *relativeSource.begin() != "..")
			{
				iSourceRoot = iRoot;
			}
		}

		std::filesystem::path shadersDirectory = rInputRoot / "Shaders";
		for (const std::filesystem::directory_entry& rEntry : std::filesystem::recursive_directory_iterator(shadersDirectory))
		{
			if (rEntry.is_regular_file() && rEntry.path().extension() == ".h")
			{
				std::string relativePath = common::ToString(rEntry.path().lexically_relative(shadersDirectory).generic_wstring());
				headerFingerprints.push_back(std::format("{}\n{}\n{}", iRoot, relativePath, gpFileManager->mpInputFingerprintCache->Get(rEntry.path())));
			}
		}
	}
	ASSERT(iSourceRoot >= 0);
	std::ranges::sort(headerFingerprints);

	common::Sha256Hasher hasher;
	std::string sourceRecord = std::format("{}\n{}", iSourceRoot, ExportJob::GetInputFingerprint());
	hasher.Update(std::as_writable_bytes(std::span(sourceRecord)));
	std::array<std::byte, 1> separator {static_cast<std::byte>('\n')};
	for (std::string& rFingerprint : headerFingerprints)
	{
		hasher.Update(separator);
		hasher.Update(std::as_writable_bytes(std::span(rFingerprint)));
	}
	return FinishFingerprint(hasher);
}

ExportShader::ExportShader(common::ChunkFlags_t rChunkFlags, const std::filesystem::path& rFile)
: ExportJob(rChunkFlags, rFile, kiVersion)
{
	if (rFile.extension() == ".comp")
	{
		mChunkFlags.Set(common::ChunkFlags::kCompute);
	}
	else if (rFile.extension() == ".frag")
	{
		mChunkFlags.Set(common::ChunkFlags::kFragment);
	}
	else if (rFile.extension() == ".vert")
	{
		mChunkFlags.Set(common::ChunkFlags::kVertex);
	}
}

std::filesystem::path ExportShader::CompileShader(const std::filesystem::path& rPreProcessedFile)
{
	std::filesystem::path glslangValidatorExecutable(GetVulkanSdkBinariesDirectory());
	glslangValidatorExecutable.append("glslangValidator.exe");

	std::filesystem::path spirvFile(rPreProcessedFile);
	spirvFile += ".spv";
	std::filesystem::remove(spirvFile);

	std::wstring commandLineParameters = L"";
	commandLineParameters += L" -g0"; // Strip debug info
	commandLineParameters += L" -V";      // Generate binary
	commandLineParameters += L" --target-env vulkan1.2"; // Also update VK_API_VERSION_1_2 in engine
	commandLineParameters += L" -o \"" + spirvFile.filename().native() + L"\"";
	commandLineParameters += L" \"" + rPreProcessedFile.filename().native() + L"\"";

	return RunVulkanTool(glslangValidatorExecutable, commandLineParameters, spirvFile);
}

std::filesystem::path ExportShader::OptimizeShader(const std::filesystem::path& rSpirvFile)
{
	std::filesystem::path spirvOptExecutable(GetVulkanSdkBinariesDirectory());
	spirvOptExecutable.append("spirv-opt.exe");

	std::filesystem::path optimizedSpirvFile(rSpirvFile);
	optimizedSpirvFile += ".opt.spv";
	std::filesystem::remove(optimizedSpirvFile);

	std::wstring spirvOptCommandLineParameters = L"";
	spirvOptCommandLineParameters += L" -O";
	// Keep unreferenced inputs and bindings: reflection derives vertex stride, attribute offsets, and descriptor layouts from the interface
	spirvOptCommandLineParameters += L" --preserve-interface";
	spirvOptCommandLineParameters += L" --target-env=vulkan1.2";
	spirvOptCommandLineParameters += L" --scalar-block-layout";
	spirvOptCommandLineParameters += L" -o \"" + optimizedSpirvFile.filename().native() + L"\"";
	spirvOptCommandLineParameters += L" \"" + rSpirvFile.filename().native() + L"\"";

	return RunVulkanTool(spirvOptExecutable, spirvOptCommandLineParameters, optimizedSpirvFile);
}

void ExportShader::ReflectAndWriteShader(const std::filesystem::path& rSpirvFile)
{
	std::vector<std::byte> spirvData = common::ReadEntireFile(rSpirvFile);
	int64_t iSpirvFileBytes = std::ssize(spirvData);

	VkDescriptorSetLayoutBinding pVkDescriptorSetLayoutBindings[common::ShaderHeader::kiMaxDescriptorSetLayoutBindings] {};
	uint32_t puiSetIndices[common::ShaderHeader::kiMaxDescriptorSetLayoutBindings] {};
	VkVertexInputAttributeDescription pVkVertexInputAttributeDescriptions[common::ShaderHeader::kiMaxVertexInputAttributeDescriptions] {};
	int64_t iBindingCount = 0;
	int64_t iAttributeCount = 0;
	int64_t iVertexInputStride = 0;

	spirv_cross::Compiler spirvCrossCompiler(reinterpret_cast<uint32_t*>(spirvData.data()), iSpirvFileBytes / sizeof(uint32_t));
	spirv_cross::ShaderResources shaderResources = spirvCrossCompiler.get_shader_resources();

	// stage_inputs can be reported out of order; sort by location once, then process ascending
	std::vector<std::pair<int64_t, const spirv_cross::Resource*>> sortedStageInputs;
	sortedStageInputs.reserve(shaderResources.stage_inputs.size());
	for (const spirv_cross::Resource& rResource : shaderResources.stage_inputs)
	{
		sortedStageInputs.emplace_back(spirvCrossCompiler.get_decoration(rResource.id, spv::DecorationLocation), &rResource);
	}
	std::sort(sortedStageInputs.begin(), sortedStageInputs.end(), [](const std::pair<int64_t, const spirv_cross::Resource*>& rLeftHandSide, const std::pair<int64_t, const spirv_cross::Resource*>& rRightHandSide) { return rLeftHandSide.first < rRightHandSide.first; });

	for (const auto& [iLocation, pResource] : sortedStageInputs)
	{
		const spirv_cross::SPIRType& rSpirvType = spirvCrossCompiler.get_type(pResource->type_id);
		LOG(kDefault, kVerbose, "   {} {} {} size {}", static_cast<uint32_t>(pResource->type_id), static_cast<uint32_t>(pResource->base_type_id), pResource->name, rSpirvType.vecsize);

		ASSERT(iLocation < common::ShaderHeader::kiMaxVertexInputAttributeDescriptions);
		// Format mapping below assumes 32-bit float inputs (SPIRV-Cross Half/Double are distinct basetypes) — an int attribute would be silently mis-typed.
		// Vertex stage only: fragment interpolants are legitimately flat int/uint and never feed VkVertexInputAttributeDescription
		ASSERT(rSpirvType.basetype == spirv_cross::SPIRType::Float || !(mChunkFlags & common::ChunkFlags::kVertex));
		VkVertexInputAttributeDescription& rVkVertexInputAttributeDescription = pVkVertexInputAttributeDescriptions[iLocation];
		rVkVertexInputAttributeDescription.location = static_cast<uint32_t>(iLocation);
		rVkVertexInputAttributeDescription.binding = 0;
		rVkVertexInputAttributeDescription.format = rSpirvType.vecsize == 1 ? VK_FORMAT_R32_SFLOAT : (rSpirvType.vecsize == 2 ? VK_FORMAT_R32G32_SFLOAT : (rSpirvType.vecsize == 3 ? VK_FORMAT_R32G32B32_SFLOAT : VK_FORMAT_R32G32B32A32_SFLOAT));
		rVkVertexInputAttributeDescription.offset = static_cast<uint32_t>(iVertexInputStride);
		++iAttributeCount;

		LOG(kDefault, kVerbose, "       location {} binding {} format {} offset {}", rVkVertexInputAttributeDescription.location, rVkVertexInputAttributeDescription.binding, static_cast<int64_t>(rVkVertexInputAttributeDescription.format), rVkVertexInputAttributeDescription.offset);

		iVertexInputStride += rSpirvType.vecsize * sizeof(float);
	}
	LOG(kDefault, kVerbose, "   Descriptions: {} Input stride: {}", iAttributeCount, iVertexInputStride);

	if (std::ssize(shaderResources.stage_outputs) > 0)
	{
		LOG(kDefault, kVerbose, "Stage outputs:");
		for (const spirv_cross::Resource& rResource : shaderResources.stage_outputs)
		{
			int64_t iBinding = spirvCrossCompiler.get_decoration(rResource.id, spv::DecorationBinding);
			LOG(kDefault, kVerbose, "   {} {} {} bound at {}", static_cast<uint32_t>(rResource.type_id), static_cast<uint32_t>(rResource.base_type_id), rResource.name, iBinding);
		}
	}

	auto ConstantOne = [](const spirv_cross::SPIRType&) -> int64_t { return 1; };
	// Unsized arrays report array[0] == 0 in these categories; a 0 descriptorCount disarms the WriteBinding double-write guard, so fail loud (no current shader hits this)
	auto ArrayCount = [](const spirv_cross::SPIRType& rType) -> int64_t { ASSERT(rType.array.empty() || rType.array[0] != 0); return rType.array.empty() ? 1 : rType.array[0]; };
	// Runtime-sized arrays (unsized) report array[0] == 0; use UINT32_MAX sentinel for pipeline to resolve
	auto RuntimeArrayCount = [](const spirv_cross::SPIRType& rType) -> int64_t { return rType.array.empty() ? 1 : (rType.array[0] == 0 ? std::numeric_limits<uint32_t>::max() : rType.array[0]); };

	BindingTable bindingTable {.pVkDescriptorSetLayoutBindings = pVkDescriptorSetLayoutBindings, .puiSetIndices = puiSetIndices, .riBindingCount = iBindingCount, .chunkFlags = mChunkFlags};
	CollectBindings(shaderResources.uniform_buffers, "Uniform buffers:", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, spirvCrossCompiler, bindingTable, ConstantOne);
	CollectBindings(shaderResources.storage_buffers, "Storage buffers:", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, spirvCrossCompiler, bindingTable, ArrayCount);
	CollectBindings(shaderResources.sampled_images, "Sampled images:", VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, spirvCrossCompiler, bindingTable, ArrayCount);
	CollectBindings(shaderResources.storage_images, "Storage images:", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, spirvCrossCompiler, bindingTable, ArrayCount);
	CollectBindings(shaderResources.separate_images, "Separate images:", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, spirvCrossCompiler, bindingTable, RuntimeArrayCount);
	CollectBindings(shaderResources.separate_samplers, "Separate samplers:", VK_DESCRIPTOR_TYPE_SAMPLER, spirvCrossCompiler, bindingTable, ConstantOne);

	// Allocate data span: [bindings ALIGN16] [setIndices ALIGN16] [attrs ALIGN16] [SPIR-V]
	auto [pHeader, dataSpan] = AllocateHeaderAndData(common::ShaderHeader::SpirvOffset(iBindingCount, iAttributeCount) + iSpirvFileBytes);
	pHeader->shaderHeader = common::ShaderHeader {};
	pHeader->shaderHeader.iDescriptorSetLayoutBindings = iBindingCount;
	pHeader->shaderHeader.iVertexInputAttributeDescriptions = iAttributeCount;
	pHeader->shaderHeader.iVertexInputStride = iVertexInputStride;

	std::memcpy(dataSpan.data(), pVkDescriptorSetLayoutBindings, iBindingCount * sizeof(VkDescriptorSetLayoutBinding));
	std::memcpy(dataSpan.data() + common::ShaderHeader::SetIndicesOffset(iBindingCount), puiSetIndices, iBindingCount * sizeof(uint32_t));
	std::memcpy(dataSpan.data() + common::ShaderHeader::AttributesOffset(iBindingCount), pVkVertexInputAttributeDescriptions, iAttributeCount * sizeof(VkVertexInputAttributeDescription));

	std::memcpy(dataSpan.data() + common::ShaderHeader::SpirvOffset(iBindingCount, iAttributeCount), spirvData.data(), iSpirvFileBytes);

	ASSERT(*reinterpret_cast<uint32_t*>(dataSpan.data() + common::ShaderHeader::SpirvOffset(iBindingCount, iAttributeCount)) == common::ShaderHeader::kiSpirvMagic);
}

void ExportShader::CleanupOnFailure()
{
	for (const std::filesystem::path& rPath : mIntermediateFiles)
	{
		std::filesystem::remove(rPath);
	}
	mIntermediateFiles.clear();
}
