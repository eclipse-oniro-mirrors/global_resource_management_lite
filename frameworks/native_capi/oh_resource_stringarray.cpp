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

#include <cstdlib>
#include <limits>

#include <securec.h>
#include <vector>

#include "resource_manager.h"
#include "oh_resource_internal.h"
#include "res_config.h"
#include "rstate.h"

using OHOS::Global::Resource::ResourceManager;
using OHOS::Global::Resource::ResConfig;
using OHOS::Global::Resource::CreateResourceManager;
using OHOS::Global::Resource::CreateResConfig;
using OHOS::Global::Resource::RState;
using OHOS::Global::Resource::SUCCESS;
using OHOS::Global::Resource::NOT_FOUND;
using OHOS::Global::Resource::NOT_ENOUGH_MEM;
using OHOS::Global::Resource::ERROR;

bool OhResourceInternalInitBackend(OH_ResourceManagerHandle *handle, const char *resIndexPath)
{
    ResourceManager *resourceManager = CreateResourceManager();
    if (resourceManager == nullptr) {
        return false;
    }
    if (!resourceManager->AddResource(resIndexPath)) {
        delete resourceManager;
        return false;
    }
    handle->resMgr = resourceManager;
    return true;
}

void OhResourceInternalReleaseBackend(OH_ResourceManagerHandle *handle)
{
    delete static_cast<ResourceManager *>(handle->resMgr);
    handle->resMgr = nullptr;
}

static RState SyncLanguageToResMgr(ResourceManager *rm)
{
    if (rm == nullptr) {
        return ERROR;
    }
    const char *lang = OhResourceInternalGetLanguage();
    if (lang == nullptr || lang[0] == '\0') {
        return SUCCESS;
    }
    const char *script = OhResourceInternalGetScript();
    const char *region = OhResourceInternalGetRegion();
    ResConfig *cfg = CreateResConfig();
    if (cfg == nullptr) {
        return NOT_ENOUGH_MEM;
    }
    RState state = cfg->SetLocaleInfo(lang,
                                      (script != nullptr && script[0] != '\0') ? script : nullptr,
                                      (region != nullptr && region[0] != '\0') ? region : nullptr);
    if (state != SUCCESS) {
        delete cfg;
        return state;
    }
    state = rm->UpdateResConfig(*cfg);
    delete cfg;
    return state;
}

static int32_t MapResourceState(RState state)
{
    return state == NOT_ENOUGH_MEM ? OH_RESOURCE_MANAGER_ERR_OUT_OF_MEMORY :
                                     OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
}

static char *DupStdString(const std::string &src)
{
    if (src.size() == std::numeric_limits<size_t>::max()) {
        return nullptr;
    }
    char *dst = static_cast<char *>(std::malloc(src.size() + 1));
    if (dst == nullptr) {
        return nullptr;
    }
    if (memcpy_s(dst, src.size() + 1, src.c_str(), src.size()) != EOK) {
        std::free(dst);
        return nullptr;
    }
    dst[src.size()] = '\0';
    return dst;
}

static int32_t CopyStringArray(const std::vector<std::string> &source, char ***resultValue, uint32_t *resultLen)
{
    size_t count = source.size();
    if (count > std::numeric_limits<uint32_t>::max() ||
        count > std::numeric_limits<size_t>::max() / sizeof(char *)) {
        return OH_RESOURCE_MANAGER_ERR_OUT_OF_MEMORY;
    }
    char **array = static_cast<char **>(std::malloc(count * sizeof(char *)));
    if (array == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < count; i++) {
        array[i] = nullptr;
    }
    for (size_t i = 0; i < count; i++) {
        array[i] = DupStdString(source[i]);
        if (array[i] == nullptr) {
            for (size_t j = 0; j < i; j++) {
                std::free(array[j]);
            }
            std::free(array);
            return OH_RESOURCE_MANAGER_ERR_OUT_OF_MEMORY;
        }
    }
    *resultValue = array;
    *resultLen = static_cast<uint32_t>(count);
    return OH_RESOURCE_MANAGER_OK;
}

int32_t OH_ResourceManager_GetStringArrayByName(OH_ResourceManagerHandle *handle, const char *name,
                                                char ***resultValue, uint32_t *resultLen)
{
    if (handle == nullptr || handle->resMgr == nullptr || name == nullptr || name[0] == '\0' ||
        resultValue == nullptr || resultLen == nullptr) {
        return OH_RESOURCE_MANAGER_ERR_INVALID_PARAM;
    }
    *resultValue = nullptr;
    *resultLen = 0;

    ResourceManager *rm = static_cast<ResourceManager *>(handle->resMgr);
    RState state = SyncLanguageToResMgr(rm);
    if (state != SUCCESS) {
        return MapResourceState(state);
    }
    std::vector<std::string> outValue;
    state = rm->GetStringArrayByName(name, outValue);
    if (state == NOT_FOUND) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    if (state != SUCCESS) {
        return MapResourceState(state);
    }
    if (outValue.empty()) {
        return OH_RESOURCE_MANAGER_ERR_NOT_FOUND;
    }
    return CopyStringArray(outValue, resultValue, resultLen);
}
