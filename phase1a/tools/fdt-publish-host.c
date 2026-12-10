// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <assert.h>
#include <libfdt.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STATIC static
#define CONST const
#define VOID void
#define IN
#define OUT
#define OPTIONAL
#define EFIAPI
#define FALSE 0
#define EFI_STATUS int
#define UINT32 uint32_t
#define UINTN size_t
#define INT32 int32_t
#define INTN intptr_t
#define EFI_HANDLE void *
#define EFI_SYSTEM_TABLE void
#define EFI_EVENT void *
#define EFI_SUCCESS 0
#define EFI_OUT_OF_RESOURCES 9
#define EFI_LOAD_ERROR 1
#define EFI_INVALID_PARAMETER 2
#define EFI_UNSUPPORTED 3
#define EFI_BAD_BUFFER_SIZE 4
#define EFI_NOT_FOUND 14
#define EFI_ALREADY_STARTED 18
#define EFI_NOT_STARTED 19
#define EFI_ERROR(Status) ((Status) != 0)
#define EFI_SECTION_RAW 0x19
#define EfiACPIReclaimMemory 9
#define EVT_NOTIFY_SIGNAL 0x200
#define TPL_CALLBACK 8
#define SIZE_4KB 4096
#define MAX_INT32 INT32_MAX
#define ASSERT assert
#define ASSERT_EFI_ERROR(Status) assert(!EFI_ERROR(Status))
#define DEBUG(Message) do { } while (0)
#define FreePool free

/* SETTINGS */

typedef struct {
    uint32_t data1;
    uint16_t data2, data3;
    uint8_t data4[8];
} EFI_GUID;

static const EFI_GUID mainline = {
    0x8a768cf8, 0x6a87, 0x46d6, {0xb5, 0x15, 0x2e, 0x3a, 0x4e, 0xf3, 0xbd, 0x21}
};
static const EFI_GUID vendor = {
    0xd58b4028, 0x43d8, 0x4e97, {0x87, 0xd4, 0x4e, 0x37, 0x16, 0x13, 0x65, 0x80}
};
static const EFI_GUID gFdtTableGuid = {0xb1b621d5, 0xf19c, 0x41a5,
    {0x83, 0x0b, 0xd9, 0x15, 0x2c, 0x69, 0xaa, 0xe0}};
static const int gEfiEventReadyToBootGuid, gEfiEventExitBootServicesGuid;
static const void *NotifyReadyToBoot, *NotifyExitBootServices;
static UINT32 table_mode = CONFIG_TABLE_MODE_FDT;
static UINT32 compat_mode = FDT_COMPAT_MODE_MAINLINE;
static const char *mainline_path;
static const char *vendor_path;
static int truncate_raw, fail_install, fail_allocate;
static void *mPlatformFdt, *published, *mRecoveryFdt, *mPreviousFdt;
static int is_m6, registered;
static const EFI_GUID gM6RecoveryFdtProtocolGuid;

#define PcdConfigTableMode table_mode
#define PcdFdtCompatMode compat_mode
#define PcdFdtSupportOverrides 0
#define PcdGet32(Name) (Name)
#define PcdGet8(Name) (Name)
#define PcdNanoPiSetupUi is_m6
#define FixedPcdGetBool(Name) (Name)

static EFI_STATUS pool(int type, size_t size, void **out) {
    assert(type == EfiACPIReclaimMemory);
    if (fail_allocate)
        return EFI_OUT_OF_RESOURCES;
    *out = malloc(size);
    return *out == NULL ? EFI_OUT_OF_RESOURCES : EFI_SUCCESS;
}

static EFI_STATUS install(const EFI_GUID *guid, void *fdt) {
    assert(guid == &gFdtTableGuid);
    assert(fdt == NULL || fdt_check_header(fdt) == 0);
    if (fail_install)
        return EFI_LOAD_ERROR;
    published = fdt;
    return EFI_SUCCESS;
}

static EFI_STATUS EfiGetSystemConfigurationTable(const EFI_GUID *guid, void **fdt) {
    assert(guid == &gFdtTableGuid);
    if (!published)
        return EFI_NOT_FOUND;
    *fdt = published;
    return EFI_SUCCESS;
}

static EFI_STATUS install_protocol(void **handle, const EFI_GUID *guid, ...) {
    assert(guid == &gM6RecoveryFdtProtocolGuid);
    registered++;
    return EFI_SUCCESS;
}

static EFI_STATUS create_event(unsigned int type, unsigned int tpl, const void *notify,
                               void *context, const int *group, void **event) {
    assert(group == &gEfiEventExitBootServicesGuid);
    return EFI_SUCCESS;
}

static const struct {
    EFI_STATUS (*AllocatePool)(int, size_t, void **);
    EFI_STATUS (*InstallConfigurationTable)(const EFI_GUID *, void *);
    EFI_STATUS (*CreateEventEx)(unsigned int, unsigned int, const void *, void *, const int *, void **);
    EFI_STATUS (*InstallMultipleProtocolInterfaces)(void **, const EFI_GUID *, ...);
} boot_services = {pool, install, create_event, install_protocol}, *gBS = &boot_services;

static void *read_dtb(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    assert(file != NULL);
    assert(fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length > 0);
    rewind(file);
    void *bytes = malloc((size_t)length);
    assert(bytes != NULL);
    assert(fread(bytes, 1, (size_t)length, file) == (size_t)length);
    fclose(file);
    *size = truncate_raw ? (size_t)length - 1 : (size_t)length;
    return bytes;
}

static EFI_STATUS GetSectionFromAnyFv(const EFI_GUID *guid, int section, int index,
                                     void **fdt, size_t *size) {
    assert(section == EFI_SECTION_RAW && index == 0);
    if (memcmp(guid, &mainline, sizeof(*guid)) == 0)
        *fdt = read_dtb(mainline_path, size);
    else {
        assert(memcmp(guid, &vendor, sizeof(*guid)) == 0);
        *fdt = read_dtb(vendor_path, size);
    }
    return EFI_SUCCESS;
}

static EFI_STATUS FdtOpenIntoAlloc(void **fdt, void **destination, size_t size);

static EFI_STATUS ApplyPlatformFdtFixups(void **fdt) {
    return FdtOpenIntoAlloc(fdt, NULL, fdt_totalsize(*fdt) + SIZE_4KB);
}

/* SELECTOR */
static void ApplyM6DevicePolicy (void **fdt) { (void)fdt; }
/* REAL_FUNCTIONS */
static const struct {
    EFI_STATUS (*begin)(void);
    EFI_STATUS (*end)(void);
} mRecoveryFdtProtocol = {BeginRecoveryFdt, EndRecoveryFdt};
/* INITIALIZE */

static void expect_compatible(UINT32 mode, const char *expected) {
    compat_mode = mode;
    assert(FdtPlatformDxeInitialize(NULL, NULL) == EFI_SUCCESS);
    assert(published == mPlatformFdt && published != NULL);
    assert(fdt_node_check_compatible(published, 0, expected) == 0);
    free(published);
    published = mPlatformFdt = NULL;
}

int main(int argc, char **argv) {
    assert(argc == 3);
    mainline_path = argv[1];
    vendor_path = argv[2];
    expect_compatible(FDT_COMPAT_MODE_MAINLINE, "friendlyarm,nanopi-m6");
    expect_compatible(FDT_COMPAT_MODE_VENDOR, "friendlyelec,nanopi-m6");
    assert(PlatformGetDtbFileGuid(FDT_COMPAT_MODE_UNSUPPORTED) == NULL);
    compat_mode = FDT_COMPAT_MODE_MAINLINE;
    table_mode = 0;
    assert(FdtPlatformDxeInitialize(NULL, NULL) == EFI_UNSUPPORTED);
    assert(published == NULL);
    table_mode = CONFIG_TABLE_MODE_FDT;
    truncate_raw = 1;
    assert(FdtPlatformDxeInitialize(NULL, NULL) == EFI_SUCCESS);
    assert(published == NULL && mPlatformFdt == NULL);
    truncate_raw = 0;
    fail_allocate = 1;
    assert(FdtPlatformDxeInitialize(NULL, NULL) == EFI_OUT_OF_RESOURCES);
    assert(published == NULL && mPlatformFdt == NULL);
    fail_allocate = 0;
    fail_install = 1;
    assert(FdtPlatformDxeInitialize(NULL, NULL) == EFI_SUCCESS);
    assert(published == NULL && mPlatformFdt == NULL);
    puts("Mainline/Vendor GUID selection, RAW FDT bounds, reclaim pool and table installation: PASS");
    fail_install = 0;
    is_m6 = 1;
    table_mode = 0;
    assert(FdtPlatformDxeInitialize(NULL, NULL) == EFI_SUCCESS && registered == 1);
    assert(mRecoveryFdtProtocol.end() == EFI_NOT_STARTED);
    assert(mRecoveryFdtProtocol.begin() == EFI_SUCCESS);
    assert(mRecoveryFdtProtocol.begin() == EFI_ALREADY_STARTED);
    assert(fdt_node_check_compatible(published, 0, "friendlyarm,nanopi-m6") == 0);
    assert(mRecoveryFdtProtocol.end() == EFI_SUCCESS && published == NULL);
    table_mode = CONFIG_TABLE_MODE_FDT;
    compat_mode = FDT_COMPAT_MODE_VENDOR;
    assert(FdtPlatformDxeInitialize(NULL, NULL) == EFI_SUCCESS);
    void *previous = published;
    assert(fdt_node_check_compatible(previous, 0, "friendlyelec,nanopi-m6") == 0);
    fail_install = 1;
    assert(mRecoveryFdtProtocol.begin() == EFI_LOAD_ERROR && published == previous && !mRecoveryFdt);
    fail_install = 0;
    assert(mRecoveryFdtProtocol.begin() == EFI_SUCCESS && published != previous);
    assert(mRecoveryFdtProtocol.end() == EFI_SUCCESS && published == previous);
    free(previous);
    puts("Scoped Recovery Mainline publication, removal, and restoration to prior Vendor table: PASS");
}
