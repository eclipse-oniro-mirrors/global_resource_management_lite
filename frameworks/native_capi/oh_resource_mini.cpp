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

#include "oh_resource_internal.h"

bool OhResourceInternalInitBackend(OH_ResourceManagerHandle *handle, const char *resIndexPath)
{
    (void)handle;
    (void)resIndexPath;
    return true;
}

void OhResourceInternalReleaseBackend(OH_ResourceManagerHandle *handle)
{
    (void)handle;
}

int32_t OH_ResourceManager_GetStringArrayByName(OH_ResourceManagerHandle *handle, const char *name,
                                                char ***resultValue, uint32_t *resultLen)
{
    (void)handle;
    (void)name;
    if (resultValue != nullptr) {
        *resultValue = nullptr;
    }
    if (resultLen != nullptr) {
        *resultLen = 0;
    }
    return OH_RESOURCE_MANAGER_ERR_NOT_SUPPORTED;
}
