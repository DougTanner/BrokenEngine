#pragma once

// Shared nlohmann::json adapter for Common/ExternalHeaders.h and ThirdParty/Prebuilts/Source/DataPacker/tinygltf.cpp.
// Callers must include Common/ErrorUtils.h first so ASSERT is defined. The explicit bool cast accepts json's
// smart-pointer asserts, which ASSERT's bool copy-initialization rejects.
#define JSON_ASSERT(x) ASSERT(static_cast<bool>(x))
#define JSON_STRICT_NUL_HANDLING 1
#include "json/single_include/nlohmann/json.hpp"
