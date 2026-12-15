#pragma once

#include "ExportJob.h"

class ExportShader : public ExportJob
{
public:

	static inline constexpr std::string_view kName = "Shader";

	static std::optional<common::ChunkFlags_t> Handles(const std::filesystem::directory_entry& rDirectoryEntry);

	static constexpr int64_t kiVersion = Version(16 + VK_HEADER_VERSION);

	ExportShader(common::ChunkFlags_t rChunkFlags, const std::filesystem::path& rFile);

	~ExportShader() override = default;

protected:

	void Export() override;
	void CleanupOnFailure() override;
	std::string GetInputFingerprint() const override;

	std::vector<std::filesystem::path> mIntermediateFiles;

private:

	std::filesystem::path RunVulkanTool(const std::filesystem::path& rExecutable, std::wstring& rParameters, const std::filesystem::path& rOutputFile, bool bThrowOnAnyOutput);

	std::filesystem::path PreprocessShader();
	std::filesystem::path CompileShader(const std::filesystem::path& rPreProcessedFile);
	std::filesystem::path OptimizeShader(const std::filesystem::path& rSpirvFile);
	void ReflectAndWriteShader(const std::filesystem::path& rSpirvFile);
};
