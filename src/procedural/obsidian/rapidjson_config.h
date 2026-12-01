// SPDX-License-Identifier: GPL-3.0-or-later
// rapidjson is header-only: every translation unit linked into the engine must
// see the same configuration as src/common/engine/serializer_rapidjson.h, or
// the same template members get different layouts (ODR violation). With LTCG
// the linker then mixes both versions and the engine serializer breaks
// (prediction rollback, "Array expected for 'rngs'").
#pragma once

#ifndef RAPIDJSON_48BITPOINTER_OPTIMIZATION
#define RAPIDJSON_48BITPOINTER_OPTIMIZATION 0
#endif
#ifndef RAPIDJSON_HAS_CXX11_RVALUE_REFS
#define RAPIDJSON_HAS_CXX11_RVALUE_REFS 1
#endif
#ifndef RAPIDJSON_HAS_CXX11_RANGE_FOR
#define RAPIDJSON_HAS_CXX11_RANGE_FOR 1
#endif
#ifndef RAPIDJSON_PARSE_DEFAULT_FLAGS
#define RAPIDJSON_PARSE_DEFAULT_FLAGS kParseFullPrecisionFlag
#endif

#include "../../common/thirdparty/rapidjson/document.h"
