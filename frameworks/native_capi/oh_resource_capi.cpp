/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "oh_resource.h"

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <securec.h>
#include <sys/stat.h>
#include <unistd.h>

#include "global.h"
#include "oh_resource_internal.h"

static char g_language[8] = {0};
static char g_script[8] = {0};
static char g_region[8] = {0};

constexpr size_t BCP47_MAX_LANGUAGE_TAG_LENGTH = 64;
constexpr size_t BCP47_MIN_LANGUAGE_LENGTH = 2;
constexpr size_t BCP47_MAX_LANGUAGE_LENGTH = 3;
constexpr size_t BCP47_SCRIPT_LENGTH = 4;
constexpr size_t BCP47_ALPHA_REGION_LENGTH = 2;
constexpr size_t BCP47_DIGIT_REGION_LENGTH = 3;
constexpr size_t SHORT_COLOR_LENGTH = 6;
constexpr size_t LONG_COLOR_LENGTH = 8;
constexpr int32_t DECIMAL_RADIX = 10;
constexpr uint32_t HEX_RADIX_BITS = 4;
constexpr uint32_t DEFAULT_ALPHA_MASK = 0xFF000000u;

const char *OhResourceInternalGetLanguage(void)
{
    return g_language;
}

const char *OhResourceInternalGetScript(void)
{
    return g_script;
}

const char *OhResourceInternalGetRegion(void)
{
    return g_region;
}

static bool IsAlphaStr(const char *s, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z'))) {
            return false;
        }
    }
    return true;
}

static bool IsDigitStr(const char *s, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        if (!(s[i] >= '0' && s[i] <= '9')) {
            return false;
        }
    }
    return true;
}

static bool CopySeg(char *dst, size_t dstSize, const char *src, size_t len)
{
    if (len + 1 > dstSize) {
        return false;
    }
    if (memcpy_s(dst, dstSize, src, len) != EOK) {
        return false;
    }
    dst[len] = '\0';
    return true;
}

static void FindSeparators(const char *tag, const char **first, const char **second)
{
    *first = std::strchr(tag, '-');
    char separator = '-';
    if (*first == nullptr) {
        *first = std::strchr(tag, '_');
        separator = '_';
    }
    *second = (*first == nullptr) ? nullptr : std::strchr(*first + 1, separator);
}

static bool ParseLanguage(const char *tag, size_t len, char *language, size_t languageSize)
{
    if (len < BCP47_MIN_LANGUAGE_LENGTH || len > BCP47_MAX_LANGUAGE_LENGTH || !IsAlphaStr(tag, len)) {
        return false;
    }
    return CopySeg(language, languageSize, tag, len);
}

static bool ParseRegion(const char *segment, size_t len, char *region, size_t regionSize)
{
    bool validAlphaRegion = (len == BCP47_ALPHA_REGION_LENGTH) && IsAlphaStr(segment, len);
    bool validDigitRegion = (len == BCP47_DIGIT_REGION_LENGTH) && IsDigitStr(segment, len);
    return (validAlphaRegion || validDigitRegion) && CopySeg(region, regionSize, segment, len);
}

static bool ParseTrailingSegments(const char *first, const char *second, char *script, size_t scriptSize,
                                  char *region, size_t regionSize)
{
    const char *segment = first + 1;
    if (second == nullptr) {
        size_t segmentLength = std::strlen(segment);
        if (segmentLength == BCP47_SCRIPT_LENGTH && IsAlphaStr(segment, segmentLength)) {
            return CopySeg(script, scriptSize, segment, segmentLength);
        }
        return ParseRegion(segment, segmentLength, region, regionSize);
    }

    size_t scriptLength = static_cast<size_t>(second - segment);
    if (scriptLength != BCP47_SCRIPT_LENGTH || !IsAlphaStr(segment, scriptLength) ||
        !CopySeg(script, scriptSize, segment, scriptLength)) {
        return false;
    }
    const char *regionStart = second + 1;
    return ParseRegion(regionStart, std::strlen(regionStart), region, regionSize);
}

static bool ParseBcp47(const char *tag, char *lang, size_t langSize,
                       char *script, size_t scriptSize,
                       char *region, size_t regionSize)
{
    if (tag == nullptr || tag[0] == '\0') {
        return false;
    }
    size_t tagLen = std::strlen(tag);
    if (tagLen >= BCP47_MAX_LANGUAGE_TAG_LENGTH) {
        return false;
    }
    lang[0] = '\0';
    script[0] = '\0';
    region[0] = '\0';

    const char *sep1 = nullptr;
    const char *sep2 = nullptr;
    FindSeparators(tag, &sep1, &sep2);

    if (sep1 == nullptr) {
        return ParseLanguage(tag, tagLen, lang, langSize);
    }

    size_t langLen = static_cast<size_t>(sep1 - tag);
    if (!ParseLanguage(tag, langLen, lang, langSize)) {
        return false;
    }
    return ParseTrailingSegments(sep1, sep2, script, scriptSize, region, regionSize);
}

static bool IsValidPath(const char *path)
{
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        return false;
    }
    if (!S_ISREG(st.st_mode)) {
        return false;
    }
    if (st.st_size < RES_CONFIG_NUM_OFFSET + INDEX_DEFAULT_OFFSET) {
        return false;
    }
    if (access(path, R_OK) != 0) {
        return false;
    }
    return true;
}

static char *DupString(const char *src)
{
    if (src == nullptr) {
        return nullptr;
    }
    size_t len = std::strlen(src);
    if (len == std::numeric_limits<size_t>::max()) {
        return nullptr;
    }
    char *dst = static_cast<char *>(std::malloc(len + 1));
    if (dst == nullptr) {
        return nullptr;
    }
    if (memcpy_s(dst, len + 1, src, len) != EOK) {
        std::free(dst);
        return nullptr;
    }
    dst[len] = '\0';
    return dst;
}

static int32_t QueryRawValue(OH_ResourceManagerHandle *handle, const char *name, char **value)
{
    *value = nullptr;
    char *raw = nullptr;
    int32_t ret = GLOBAL_GetValueByName(name, handle->resIndexPath, &raw);
    if (ret != 0) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    if (raw == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    *value = raw;
    return OH_RESOURCE_MANAGER_OK;
}

static int32_t ParseIntValue(const char *raw, int32_t *value)
{
    errno = 0;
    char *endPtr = nullptr;
    long result = std::strtol(raw, &endPtr, DECIMAL_RADIX);
    if (errno == ERANGE || result > INT32_MAX || result < INT32_MIN) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    if (endPtr == raw || *endPtr != '\0') {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    *value = static_cast<int32_t>(result);
    return OH_RESOURCE_MANAGER_OK;
}

static int32_t ParseFloatValue(const char *raw, float *value)
{
    errno = 0;
    char *endPtr = nullptr;
    float result = std::strtof(raw, &endPtr);
    if (errno == ERANGE) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    if (endPtr == raw || *endPtr != '\0') {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    if (!std::isfinite(result)) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    *value = result;
    return OH_RESOURCE_MANAGER_OK;
}

static int32_t ParseBoolValue(const char *raw, bool *value)
{
    if (raw == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    if (std::strcmp(raw, "true") == 0 || std::strcmp(raw, "1") == 0) {
        *value = true;
        return OH_RESOURCE_MANAGER_OK;
    }
    if (std::strcmp(raw, "false") == 0 || std::strcmp(raw, "0") == 0) {
        *value = false;
        return OH_RESOURCE_MANAGER_OK;
    }
    return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
}

static int32_t ParseHexDigit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + DECIMAL_RADIX;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + DECIMAL_RADIX;
    }
    return -1;
}

static int32_t ParseColorValue(const char *raw, uint32_t *value)
{
    if (raw == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    const char *p = raw;
    if (*p == '#') {
        p++;
    }
    size_t len = std::strlen(p);
    if (len != SHORT_COLOR_LENGTH && len != LONG_COLOR_LENGTH) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    uint32_t result = 0;
    for (size_t i = 0; i < len; i++) {
        int32_t digit = ParseHexDigit(p[i]);
        if (digit < 0) {
            return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
        }
        result = (result << HEX_RADIX_BITS) | static_cast<uint32_t>(digit);
    }
    if (len == SHORT_COLOR_LENGTH) {
        result |= DEFAULT_ALPHA_MASK;
    }
    *value = result;
    return OH_RESOURCE_MANAGER_OK;
}

OH_ResourceManagerHandle *OH_ResourceManager_Init(const char *resIndexPath)
{
    if (!IsValidPath(resIndexPath)) {
        return nullptr;
    }
    OH_ResourceManagerHandle *handle = static_cast<OH_ResourceManagerHandle *>(
        std::malloc(sizeof(OH_ResourceManagerHandle)));
    if (handle == nullptr) {
        return nullptr;
    }
    handle->resMgr = nullptr;
    handle->resIndexPath = DupString(resIndexPath);
    if (handle->resIndexPath == nullptr) {
        std::free(handle);
        return nullptr;
    }
    if (!OhResourceInternalInitBackend(handle, resIndexPath)) {
        std::free(handle->resIndexPath);
        std::free(handle);
        return nullptr;
    }
    return handle;
}

void OH_ResourceManager_Release(OH_ResourceManagerHandle *handle)
{
    if (handle == nullptr) {
        return;
    }
    OhResourceInternalReleaseBackend(handle);
    if (handle->resIndexPath != nullptr) {
        std::free(handle->resIndexPath);
        handle->resIndexPath = nullptr;
    }
    std::free(handle);
}

int32_t OH_ResourceManager_GetStringByName(OH_ResourceManagerHandle *handle, const char *name, char **value)
{
    if (handle == nullptr || handle->resIndexPath == nullptr || name == nullptr || name[0] == '\0' ||
        value == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    *value = nullptr;
    return QueryRawValue(handle, name, value);
}

int32_t OH_ResourceManager_GetMediaByName(OH_ResourceManagerHandle *handle, const char *name, char **path)
{
    if (handle == nullptr || handle->resIndexPath == nullptr || name == nullptr || name[0] == '\0' || path == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    *path = nullptr;
    return QueryRawValue(handle, name, path);
}

void OH_ResourceManager_FreeString(char *value)
{
    if (value != nullptr) {
        std::free(value);
    }
}

void OH_ResourceManager_FreeMedia(char *path)
{
    if (path != nullptr) {
        std::free(path);
    }
}

void OH_ResourceManager_ReleaseStringArray(char **resultValue, uint32_t len)
{
    if (resultValue == nullptr) {
        return;
    }
    for (uint32_t i = 0; i < len; i++) {
        std::free(resultValue[i]);
    }
    std::free(resultValue);
}

int32_t OH_ResourceManager_GetIntByName(OH_ResourceManagerHandle *handle, const char *name, int32_t *value)
{
    if (handle == nullptr || handle->resIndexPath == nullptr || name == nullptr || name[0] == '\0' ||
        value == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    *value = 0;
    char *raw = nullptr;
    int32_t ret = QueryRawValue(handle, name, &raw);
    if (ret != OH_RESOURCE_MANAGER_OK) {
        return ret;
    }
    ret = ParseIntValue(raw, value);
    std::free(raw);
    return ret;
}

int32_t OH_ResourceManager_GetFloatByName(OH_ResourceManagerHandle *handle, const char *name, float *value)
{
    if (handle == nullptr || handle->resIndexPath == nullptr || name == nullptr || name[0] == '\0' ||
        value == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    *value = 0.0f;
    char *raw = nullptr;
    int32_t ret = QueryRawValue(handle, name, &raw);
    if (ret != OH_RESOURCE_MANAGER_OK) {
        return ret;
    }
    ret = ParseFloatValue(raw, value);
    std::free(raw);
    return ret;
}

int32_t OH_ResourceManager_GetBoolByName(OH_ResourceManagerHandle *handle, const char *name, bool *value)
{
    if (handle == nullptr || handle->resIndexPath == nullptr || name == nullptr || name[0] == '\0' ||
        value == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    *value = false;
    char *raw = nullptr;
    int32_t ret = QueryRawValue(handle, name, &raw);
    if (ret != OH_RESOURCE_MANAGER_OK) {
        return ret;
    }
    ret = ParseBoolValue(raw, value);
    std::free(raw);
    return ret;
}

int32_t OH_ResourceManager_GetColorByName(OH_ResourceManagerHandle *handle, const char *name, uint32_t *value)
{
    if (handle == nullptr || handle->resIndexPath == nullptr || name == nullptr || name[0] == '\0' ||
        value == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    *value = 0;
    char *raw = nullptr;
    int32_t ret = QueryRawValue(handle, name, &raw);
    if (ret != OH_RESOURCE_MANAGER_OK) {
        return ret;
    }
    ret = ParseColorValue(raw, value);
    std::free(raw);
    return ret;
}

int32_t OH_ResourceManager_ConfigLanguage(const char *language)
{
    if (language == nullptr || language[0] == '\0') {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    char lang[8] = {0};
    char script[8] = {0};
    char region[8] = {0};
    if (!ParseBcp47(language, lang, sizeof(lang), script, sizeof(script),
                    region, sizeof(region))) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    GLOBAL_ConfigLanguage(language);
    if (strcpy_s(g_language, sizeof(g_language), lang) != EOK ||
        strcpy_s(g_script, sizeof(g_script), script) != EOK ||
        strcpy_s(g_region, sizeof(g_region), region) != EOK) {
        return OH_RESOURCE_MANAGER_ERR_OUT_OF_MEMORY;
    }
    return OH_RESOURCE_MANAGER_OK;
}

int32_t OH_ResourceManager_GetLanguage(char *language, uint8_t len)
{
    if (language == nullptr || len == 0) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    language[0] = '\0';
    return GLOBAL_GetLanguage(language, len) == 0 ? OH_RESOURCE_MANAGER_OK : OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
}

int32_t OH_ResourceManager_GetRegion(char *region, uint8_t len)
{
    if (region == nullptr || len == 0) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    region[0] = '\0';
    return GLOBAL_GetRegion(region, len) == 0 ? OH_RESOURCE_MANAGER_OK : OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
}
