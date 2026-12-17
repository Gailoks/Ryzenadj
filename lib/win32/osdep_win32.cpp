// SPDX-License-Identifier: LGPL
/* Copyright (C) 2018-2019 Jiaxun Yang <jiaxun.yang@flygoat.com> */
/* Access PCI Config Space - winring0 */
extern "C" {
#include "../nb_smu_ops.h"
}
#include <cstdlib>
#include <cstring>

#include "OlsApi.h"
#include "OlsDef.h"

typedef BOOL (__stdcall *lpIsInpOutDriverOpen)(void);
typedef PBYTE (__stdcall *lpMapPhysToLin)(uintptr_t pbPhysAddr, size_t dwPhysSize, HANDLE *pPhysicalMemoryHandle);

#ifdef __cplusplus
extern "C" {
#endif

os_access_obj_t *init_os_access_obj() {
    InitializeOls();

    const DWORD dllStatus = GetDllStatus();

    switch (dllStatus) {
        case OLS_DLL_NO_ERROR: {
            os_access_obj_t *obj = static_cast<os_access_obj_t *>(std::malloc(sizeof(os_access_obj_t)));

            if (obj == NULL) {
                DeinitializeOls();
                return NULL;
            }

            memset(obj, 0, sizeof(os_access_obj_t));
            return obj;
        }
        case OLS_DLL_UNSUPPORTED_PLATFORM:
            DBG("WinRing0 Err: Unsupported Platform\n");
            break;
        case OLS_DLL_DRIVER_NOT_LOADED:
            DBG("WinRing0 Err: Driver not loaded\n");
            break;
        case OLS_DLL_DRIVER_NOT_FOUND:
            DBG("WinRing0 Err: Driver not found\n");
            break;
        case OLS_DLL_DRIVER_UNLOADED:
            DBG("WinRing0 Err: Driver unloaded\n");
            break;
        case OLS_DLL_DRIVER_NOT_LOADED_ON_NETWORK:
            DBG("WinRing0 Err: Driver not loaded on network\n");
            break;
        case OLS_DLL_UNKNOWN_ERROR:
            DBG("WinRing0 Err: unknown error\n");
            break;
        default:
            DBG("WinRing0 Err: unknown status code %lu\n", dllStatus);
            break;
    }

    return NULL;
}

void free_os_access_obj(os_access_obj_t *obj) {
    if (obj == NULL)
        return;

    DeinitializeOls();
    if (obj->inpoutDll) {
        obj->unmap(obj->physical_memory_handle, reinterpret_cast<uintptr_t>(obj->table_map));
        FreeLibrary(obj->inpoutDll);
    }
    free(obj);
}

int smn_reg_read(const os_access_obj_t *obj, uint32_t addr, uint32_t *data) {
    DWORD value;
    if (!WritePciConfigDwordEx(obj->pci_address, NB_PCI_REG_ADDR_ADDR, addr & (~0x3)) ||
        !ReadPciConfigDwordEx(obj->pci_address, NB_PCI_REG_DATA_ADDR, &value))
        return -1;
    *data = value;
    return 0;
}

int smn_reg_write(const os_access_obj_t *obj, uint32_t addr, uint32_t data) {
    return WritePciConfigDwordEx(obj->pci_address, NB_PCI_REG_ADDR_ADDR, addr) &&
           WritePciConfigDwordEx(obj->pci_address, NB_PCI_REG_DATA_ADDR, data) ? 0 : -1;
}

int init_mem_obj(os_access_obj_t *os_access, uintptr_t physAddr) {
    HINSTANCE hInpOutDll = LoadLibraryA("inpoutx64.DLL");

    if (hInpOutDll == NULL) {
        DBG("Could not load inpoutx64.DLL\n");
        return -1;
    }

    auto is_driver_open = reinterpret_cast<lpIsInpOutDriverOpen>(
        GetProcAddress(hInpOutDll, "IsInpOutDriverOpen"));
    auto map = reinterpret_cast<lpMapPhysToLin>(GetProcAddress(hInpOutDll, "MapPhysToLin"));
    auto unmap = reinterpret_cast<decltype(os_access->unmap)>(
        GetProcAddress(hInpOutDll, "UnmapPhysicalMemory"));

    if (!is_driver_open || !map || !unmap || !is_driver_open()) {
        DBG("Could not open inpoutx64 driver\n");
        FreeLibrary(hInpOutDll);
        return -1;
    }

    os_access->table_map = map(physAddr, 0x1000, &os_access->physical_memory_handle);
    if (!os_access->table_map) {
        DBG("failed to map memory\n");
        FreeLibrary(hInpOutDll);
        return -1;
    }

    os_access->inpoutDll = hInpOutDll;
    os_access->unmap = unmap;

    return 0;
}

int copy_pm_table(const os_access_obj_t *obj, void *buffer, const size_t size) {
    if (!buffer || !obj->table_map || size > 0x1000)
        return -1;
    memcpy(buffer, obj->table_map, size);
    return 0;
}

bool is_using_smu_driver(const os_access_obj_t *) {
    return false;
}

#ifdef __cplusplus
}
#endif
