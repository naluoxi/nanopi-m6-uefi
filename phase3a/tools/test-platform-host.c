/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>

#define IN
#define OUT
#define CONST const
#define STATIC static
#define VOID void
#define EFIAPI
#define TRUE true
#define FALSE false
#define BIT0 1
#define BIT1 2
#define BIT2 4
#define BIT3 8
#define BIT4 16
#define BIT5 32
#define EFI_SUCCESS 0
#define EFI_NOT_FOUND 1
#define EFI_UNSUPPORTED 2
#define EFI_INVALID_PARAMETER 3
#define EFI_DEVICE_ERROR 4
#define EFI_ABORTED 5
#define EFI_NOT_READY 6
#define EFI_ERROR(status) ((status) != EFI_SUCCESS)
#define FREQ_1_MHZ 1000000
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#define DEBUG(...)
#define ZeroMem(ptr, len) memset(ptr, 0, len)
#define MultU64x32(value, multiplier) ((uint64_t)(value) * (multiplier))
typedef bool BOOLEAN;
typedef char CHAR8;
typedef uint16_t CHAR16;
typedef uint8_t UINT8;
typedef uint16_t UINT16;
typedef uint32_t UINT32;
typedef uint64_t UINT64;
typedef size_t UINTN;
typedef int EFI_STATUS;
typedef int EFI_GUID;
typedef void *EFI_HANDLE;
#include <M6Settings.h>
typedef int32_t INT32;
#include <M6Monitor.h>
EFI_GUID gM6MonitorProtocolGuid;
static void M6Sample(M6_SENSORS *s) {}

/* FDT_IMPL */

static void *tree(const char *path)
{
  FILE *file = fopen(path, "rb");
  assert(file);
  assert(fseek(file, 0, SEEK_END) == 0);
  long size = ftell(file);
  assert(size > 0 && size < 1000000);
  rewind(file);
  void *input = malloc(size), *copy = malloc(size + 4096);
  assert(input && copy);
  assert(fread(input, 1, size, file) == (size_t)size);
  fclose(file);
  assert(fdt_open_into(input, copy, size + 4096) == 0);
  free(input);
  return copy;
}

static const char *prop(void *fdt, const char *path, const char *name)
{
  const char *value = fdt_getprop(fdt, fdt_path_offset(fdt, path), name, NULL);
  assert(value);
  return value;
}

static void test_fdt(const char *path, bool mainline)
{
  void *fdt = tree(path);
  const char *usb = mainline ? "/usb@fc000000" : "/usbdrd3_0/usb@fc000000";
  const char *compatible = mainline ? "friendlyarm,nanopi-m6" : "friendlyelec,nanopi-m6";
  assert(M6PatchDeviceFdt(fdt, M6_USB_HOST | M6_USB_OTG) == -FDT_ERR_BADVALUE);
  assert(M6PatchDeviceFdt(fdt, BIT5 << 1) == -FDT_ERR_BADVALUE);
  assert(M6SetEmmcVisibility(fdt, false) == 0);
  assert(!strcmp(prop(fdt, "/mmc@fe2e0000", "status"), "disabled"));
  assert(M6SetEmmcVisibility(fdt, true) == 0);
  assert(!strcmp(prop(fdt, "/mmc@fe2e0000", "status"), "okay"));
  assert(M6PatchDeviceFdt(fdt, M6_EMMC_VISIBLE) == 0);
  assert(M6PatchDeviceFdt(fdt, 0) == 0);
  assert(!strcmp(prop(fdt, usb, "dr_mode"), mainline ? "host" : "otg"));
  assert(M6PatchDeviceFdt(fdt, M6_USB_HOST | M6_GPU_DISABLED | M6_NPU_DISABLED) == 0);
  assert(!strcmp(prop(fdt, usb, "dr_mode"), "host"));
  assert(!strcmp(prop(fdt, "/gpu@fb000000", "status"), "disabled"));
  assert(!strcmp(prop(fdt, "/npu@fdab0000", "status"), "disabled"));
  if (mainline) {
    assert(!strcmp(prop(fdt, "/npu@fdac0000", "status"), "disabled"));
    assert(!strcmp(prop(fdt, "/npu@fdad0000", "status"), "disabled"));
  }
  assert(M6PatchDeviceFdt(fdt, M6_USB_OTG) == 0);
  assert(!strcmp(prop(fdt, usb, "dr_mode"), "otg"));
  assert(!strcmp(prop(fdt, "/", "compatible"), compatible));
  int node = fdt_path_offset(fdt, "/gpu@fb000000");
  assert(fdt_delprop(fdt, node, "compatible") == 0);
  assert(M6PatchDeviceFdt(fdt, M6_GPU_DISABLED) == -FDT_ERR_BADVALUE);
  assert(fdt_del_node(fdt, fdt_path_offset(fdt, usb)) == 0);
  assert(M6PatchDeviceFdt(fdt, M6_USB_HOST) == -FDT_ERR_NOTFOUND);
  assert(fdt_setprop_string(fdt, 0, "compatible", "other-board") == 0);
  assert(M6PatchDeviceFdt(fdt, M6_NPU_DISABLED) == -FDT_ERR_BADVALUE);
  free(fdt);
}

typedef struct { UINT64 Hz; } POINT;
typedef struct { UINT32 ClockId; CONST POINT *Opp; UINTN OppCount; } SCMI_OPP_TABLE;
static const POINT points[] = { {408000000}, {600000000}, {816000000} };
static const SCMI_OPP_TABLE mScmiOppTable[] = { {0, points, 3}, {1, points, 3}, {2, points, 3} };
static M6_CLUSTER mM6Clusters[M6_CLUSTER_COUNT];
static BOOLEAN mM6ClockOverride[M6_CLUSTER_COUNT];
static M6_CPU_POLICY request;
static UINT64 active[3];
static bool fail_rate, fail_restore, malformed;
static UINT32 device_policy;
static unsigned writes;
EFI_GUID gM6SettingsGuid, gM6CpuInfoProtocolGuid;
static EFI_STATUS M6ReadCluster(UINTN index, M6_CLUSTER *info) { return 0; }
static EFI_STATUS install(EFI_HANDLE *handle, ...) { return 0; }
static struct { EFI_STATUS (*InstallMultipleProtocolInterfaces)(EFI_HANDLE *, ...); } bs = {install}, *gBS = &bs;
static EFI_STATUS variable(const void *name, EFI_GUID *guid, void *attrs, UINTN *size, void *out)
{
  if (malformed) {
    *size = 1;
    return 0;
  }
  if (*size == sizeof(device_policy)) {
    memcpy(out, &device_policy, sizeof(device_policy));
    return 0;
  }
  memcpy(out, &request, sizeof(request));
  return 0;
}

#define EFI_UNSPECIFIED_TIMEZONE 2047
typedef struct {
  UINT16 Year;
  UINT8 Month, Day, Hour, Minute, Second;
  UINT32 Nanosecond;
  int TimeZone;
} EFI_TIME;
typedef struct { UINT8 RtcEdits; EFI_TIME RtcPending; } SETUP;
#define RTC_EDIT_DATE BIT0
#define RTC_EDIT_TIME BIT1
static EFI_TIME now;
static EFI_STATUS get_error, set_error;
static bool bad_readback;
static EFI_STATUS get_time(EFI_TIME *out, void *cap) { *out = now; return get_error; }
static EFI_STATUS set_time(EFI_TIME *in) {
  if (set_error) return set_error;
  now = *in;
  get_error = bad_readback ? EFI_DEVICE_ERROR : EFI_SUCCESS;
  return 0;
}
static struct {
  EFI_STATUS (*GetVariable)(const void *, EFI_GUID *, void *, UINTN *, void *);
  EFI_STATUS (*GetTime)(EFI_TIME *, void *);
  EFI_STATUS (*SetTime)(EFI_TIME *);
} rt = {variable, get_time, set_time}, *gRT = &rt;

#define FixedPcdGetBool(token) true
#define FreePool(ptr) free(ptr)
static bool fail_copy;
static EFI_STATUS FdtOpenIntoAlloc(void **source, void **copy, UINTN size)
{
  if (fail_copy) return EFI_DEVICE_ERROR;
  *copy = malloc(size);
  assert(*copy);
  assert(fdt_open_into(*source, *copy, size) == 0);
  return 0;
}

static BOOLEAN mEmmcVisible, mNativeKms;
/* FDT_TRANSACTION */

static void test_publish_policy(const char *path)
{
  void *fdt = tree(path);
  void *original = fdt;
  device_policy = M6_GPU_DISABLED | M6_NPU_DISABLED;
  fail_copy = true;
  ApplyM6DevicePolicy(&fdt);
  assert(fdt == original);
  fail_copy = false;
  // Make the second part of the policy fail after it edits the GPU in its copy.
  assert(fdt_del_node(fdt, fdt_path_offset(fdt, "/npu@fdac0000")) == 0);
  ApplyM6DevicePolicy(&fdt);
  assert(fdt == original && strcmp(prop(fdt, "/gpu@fb000000", "status"), "okay") == 0);
  device_policy = M6_GPU_DISABLED | M6_NATIVE_KMS;
  ApplyM6DevicePolicy(&fdt);
  assert(mNativeKms && !mEmmcVisible);
  assert(strcmp(prop(fdt, "/gpu@fb000000", "status"), "disabled") == 0);
  free(fdt);
}

static EFI_STATUS ScmiGetClockRate(UINT32 id, UINT64 *value) { *value = active[id]; return 0; }
static EFI_STATUS ScmiSetClockRate(UINT32 id, UINT64 value)
{
  writes++;
  if (fail_rate && (value == 408000000 || fail_restore)) {
    active[id] = 600000000;
    return EFI_DEVICE_ERROR;
  }
  active[id] = value;
  return 0;
}

/* CPU_IMPL */

static void reset_cpu(void)
{
  memset(mM6Clusters, 0, sizeof(mM6Clusters));
  memset(mM6ClockOverride, 0, sizeof(mM6ClockOverride));
  memset(&request, 0, sizeof(request));
  active[0] = 816000000;
  active[1] = 600000000;
  active[2] = 816000000;
  writes = 0;
}

static void test_cpu(void)
{
  reset_cpu();
  ApplyM6CpuPolicy();
  assert(writes == 0);
  assert(mM6Clusters[1].Count == 2);
  reset_cpu();
  request = (M6_CPU_POLICY){{M6_CPU_MINIMUM, 816, 600}};
  ApplyM6CpuPolicy();
  assert(active[0] == 408000000 && active[1] == 600000000 && active[2] == 600000000);
  assert(writes == 2);
  assert(mM6Clusters[1].ApplyStatus == EFI_INVALID_PARAMETER && !mM6ClockOverride[1]);
  reset_cpu();
  request.Mhz[1] = M6_CPU_MAXIMUM;
  ApplyM6CpuPolicy();
  assert(writes == 0 && active[1] == 600000000);
  reset_cpu();
  malformed = true;
  request.Mhz[0] = M6_CPU_MINIMUM;
  ApplyM6CpuPolicy();
  assert(writes == 0);
  malformed = false;
  reset_cpu();
  fail_rate = true;
  request.Mhz[0] = M6_CPU_MINIMUM;
  ApplyM6CpuPolicy();
  assert(writes == 2 && active[0] == 816000000 && mM6Clusters[0].ApplyStatus == EFI_DEVICE_ERROR);
  reset_cpu();
  fail_restore = true;
  request.Mhz[0] = M6_CPU_MINIMUM;
  ApplyM6CpuPolicy();
  assert(mM6Clusters[0].ApplyStatus == EFI_ABORTED);
}

/* DaysInMonth */
/* ValidDate */
/* ValidClock */
/* ReadSetupTime */
/* ParseFields */
/* CopyFields */
/* SecondsInCentury */
/* SaveSetupTime */

static void test_rtc(void)
{
  EFI_TIME parsed = {0};
  assert(ParseFields(u"2028-02-29", true, &parsed));
  assert(!ParseFields(u"2027-02-29", true, &parsed));
  assert(!ParseFields(u"2100-01-01", true, &parsed));
  assert(!ParseFields(u"2000-13-01", true, &parsed));
  assert(!ParseFields(u"2028-02-29a", true, &parsed));
  assert(!ParseFields(u"24:01:00", false, &parsed));
  assert(!ParseFields(u"14:01:60", false, &parsed));
  assert(ParseFields(u"12:34:56", false, &parsed));
  now = (EFI_TIME){.Year=2030,.Month=12,.Day=31,.Hour=23,.Minute=59,.Second=59};
  EFI_TIME next = {.Year=2031,.Month=1,.Day=1};
  assert(SecondsInCentury(&next) - SecondsInCentury(&now) == 1);
  SETUP state = {.RtcEdits = RTC_EDIT_DATE,.RtcPending = {.Year=2028,.Month=2,.Day=29}};
  assert(SaveSetupTime(&state) == 0 && now.Day == 29 && now.Hour == 23 && state.RtcEdits == 0);
  state.RtcEdits = RTC_EDIT_TIME;
  get_error = EFI_NOT_READY;
  assert(SaveSetupTime(&state) == EFI_NOT_READY && state.RtcEdits != 0);
  state.RtcEdits |= RTC_EDIT_DATE;
  assert(SaveSetupTime(&state) == 0 && now.Hour == 0 && now.Day == 29);
  state.RtcEdits = RTC_EDIT_TIME;
  set_error = EFI_UNSUPPORTED;
  assert(SaveSetupTime(&state) == EFI_UNSUPPORTED && state.RtcEdits != 0);
  set_error = 0;
  bad_readback = true;
  assert(SaveSetupTime(&state) == EFI_ABORTED && state.RtcEdits != 0);
}

int main(int argc, char **argv)
{
  assert(argc == 3);
  test_fdt(argv[1], true);
  test_fdt(argv[2], false);
  test_publish_policy(argv[1]);
  test_cpu();
  test_rtc();
  puts("PASS: production Mainline/Vendor fixups, missing/wrong nodes and all-or-none publication, SCMI ceiling and failed restore, RTC leap day, readback and error paths.");
}
