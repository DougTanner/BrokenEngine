#include <codeanalysis/warnings.h>
#include <cstdint>
#include <source_location>
#include <string_view>
#include "../../../../Common/ErrorUtils.h"

#pragma warning(push, 0)
#pragma warning(disable: ALL_CODE_ANALYSIS_WARNINGS)

#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_INCLUDE_JSON

#include "Prebuilts/Source/Engine/Json.h"
#include "tinygltf/attic/tiny_gltf.h"

#pragma warning(pop)
