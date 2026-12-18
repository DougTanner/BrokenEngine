#include "DiagnosticLog.h"

namespace common
{

DiagnosticLog::DiagnosticLog(int64_t iIndex, const std::filesystem::path& rFilename)
: common::Singleton<DiagnosticLog>(gpDiagnosticLogs[iIndex], this)
, mFile((std::filesystem::create_directories(rFilename.parent_path()), rFilename), std::ios::out | std::ios::trunc)
{
}

} // namespace common
