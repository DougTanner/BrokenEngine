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
	std::filesystem::path preProcessedFile = PreprocessShader();
	std::filesystem::path spirvFile = CompileShader(preProcessedFile);
	spirvFile = OptimizeShader(spirvFile);
	ReflectAndWriteShader(spirvFile);
}

std::filesystem::path ExportShader::RunVulkanTool(const std::filesystem::path& rExecutable, std::wstring& rParameters, const std::filesystem::path& rOutputFile, bool bThrowOnAnyOutput)
{
	LOG(kDefault, kVerbose, "{}: {}{}", common::gpThreadLocal->mOptionalThreadId.value_or(0), rExecutable, rParameters);

	std::optional<common::ExecutableResult> optionalResult = common::RunExecutable(rExecutable, rParameters);

	std::string toolName = rExecutable.filename().string();
	if (!optionalResult)
	{
		throw std::runtime_error(std::format("{} could not be started", toolName));
	}

	// glslc fails silently on compile errors (empty stdout + success exit code), so the preprocess caller treats any
	// stdout as fatal; glslangValidator / spirv-opt key on the exit code and only warn on non-empty stdout.
	if (bThrowOnAnyOutput)
	{
		if (!optionalResult->output.empty())
		{
			throw std::runtime_error(std::format("{} error: {}", toolName, optionalResult->output));
		}
	}
	else if (optionalResult->iExitCode != 0)
	{
		throw std::runtime_error(std::format("{} error: {}", toolName, optionalResult->output));
	}

	if (!std::filesystem::exists(rOutputFile))
	{
		throw std::runtime_error(std::format("{} did not produce \"{}\"", toolName, rOutputFile));
	}

	if (!bThrowOnAnyOutput && !optionalResult->output.empty())
	{
		LOG(kDefault, kWarning, "{} output: {}", toolName, common::ToString(common::Utf8ToWide(optionalResult->output)));
	}

	mIntermediateFiles.push_back(rOutputFile);

	return rOutputFile;
}

std::filesystem::path ExportShader::PreprocessShader()
{
	// glslc preprocesses shaders with #include support; glslangValidator compiles them because glslc can
	// return success with compile errors.
	std::filesystem::path glslcExecutable(GetVulkanSdkBinariesDirectory());
	glslcExecutable.append("glslc.exe");

	std::filesystem::path preProcessedFile(gpFileManager->mCacheDirectory);
	preProcessedFile /= mRelativeDirectory;
	preProcessedFile /= mInputPath.filename();
	std::filesystem::remove(preProcessedFile);

	std::wstring commandLineParameters(L"");
	commandLineParameters += L" -O";      // Enable optimization
	commandLineParameters += L" -E";      // Pre-process only
	commandLineParameters += L" -Werror"; // Treat warnings as errors
	commandLineParameters += L" -I \"" + gpFileManager->mpInputDirectories[0].native() + L"/Shaders\"";
	commandLineParameters += L" -I \"" + gpFileManager->mpInputDirectories[1].native() + L"/Shaders\"";
	commandLineParameters += L" -o \"" + preProcessedFile.native() + L"\"";
	commandLineParameters += L" \"" + mInputPath.native() + L"\"";

	return RunVulkanTool(glslcExecutable, commandLineParameters, preProcessedFile, /*bThrowOnAnyOutput*/ true);
}

// Shader #include targets are .h files under the two input roots' Shaders directories, so ExportJob::CheckDirty tracks
// header dependencies through this fingerprint alone. Recording iSourceRoot distinguishes shaders moved between roots
// (glslc -E resolves quoted sibling includes beside the shader); sorting root-relative header records keeps the key
// portable across worktrees and independent of directory order, and hashing the ordered records into a SHA-256 digest
// bounds stored metadata size below ReadFingerprintMetadata's ceiling.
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
	commandLineParameters += L" -o \"" + spirvFile.native() + L"\"";
	commandLineParameters += L" \"" + rPreProcessedFile.native() + L"\"";

	return RunVulkanTool(glslangValidatorExecutable, commandLineParameters, spirvFile, /*bThrowOnAnyOutput*/ false);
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
	spirvOptCommandLineParameters += L" -o \"" + optimizedSpirvFile.native() + L"\"";
	spirvOptCommandLineParameters += L" \"" + rSpirvFile.native() + L"\"";

	return RunVulkanTool(spirvOptExecutable, spirvOptCommandLineParameters, optimizedSpirvFile, /*bThrowOnAnyOutput*/ false);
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
