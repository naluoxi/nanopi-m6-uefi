# Phase 6.11 Hardware Monitor

Open Advanced → Hardware Monitor. Use Enter for Voltage Setpoints or NVMe Health Information, F7 for zoom and Esc to return. No settings or persistent variables are created. The refresh timer runs on monitor pages only. The input loop samples once per second and polls storage every fifth tick. The GOP renderer updates changed cells. An unavailable or invalid sample displays N/A.

## What the readings mean

| Display | Source | Interpretation |
| --- | --- | --- |
| SoC Package, CPU Little, CPU Big 0, CPU Big 1, SoC Center, GPU, NPU | RK3588 TSADC channels 0, 3, 1, 2, 4, 5, 6 | Rounded °C. Red at 85 °C is advisory and has no effect on thermal policy. |
| Three CPU domains | Platform CPU protocol, SCMI | Firmware clock readback. Linux selects its own operating points. |
| GPU and NPU | SCMI clock IDs 5 and 6 | Programmed rates. A gated domain can still report a rate. |
| Little, Big 0, Big 1, GPU, logic, DDR | RK806 BUCK2, two RK860x regulators, RK806 BUCK1, BUCK3, BUCK5 | Voltage selector settings. No analog voltage measurement, current or power estimate. |
| NVMe | First EFI NVM Express Pass Thru controller, SMART / Health log 02h | Controller-wide temperature, warning mask, spare and threshold, percentage used, power-on hours, cycles, unsafe shutdowns, media errors and error log entries. No namespace writes. |

The platform provider uses the [RK3588 transfer curve](https://github.com/torvalds/linux/blob/master/drivers/thermal/rockchip_thermal.c) with piecewise interpolation from codes 215 to 395. It skips gated or reset hardware and only reads active channels on an already running converter. On an idle converter it first checks the clock selection, source and alarm masks. With the expected 2 MHz configuration it saves the period, sets 5000, enables seven sources and automatic conversion for 25 ms, then restores the controls. No clock, reset or thermal trip programming occurs. See [M6Thermal.h](../edk2-rockchip/Silicon/Rockchip/RK3588/Drivers/RK3588Dxe/M6Thermal.h).

[Monitor.c](../edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/Setup/Monitor.c) requests 512 bytes with retain-asynchronous-event set. It checks completion, size and data, and declines to truncate counters larger than 64 bits. The synchronous command timeout is two seconds. Slow or faulty controllers can delay input during a poll. The board has one NVMe slot. Multi-controller selection, Wi-Fi peripherals and fan control are outside this scope.

## Verification on 2026-12-14

- Host [thermal test](tools/test-thermal.c) covered interpolation, invalid codes, existing sampling, armed protection, clock gating and restoration.
- QEMU/HVF [monitor test](../phase2a/tools/test_monitor.py) used the release apps. The virtual NVMe needed a boot index for driver connection. With the controller attached, QEMU traced the SMART command and Setup reported 50 °C. Absent platform channels remained N/A. Navigation, timers, virtualization, compact dialogs and GOP checks passed.
- CT 101 built RELEASE `fa935e44`, 6,915,584 bytes, SHA-256 `02d287a406a6d1b0293a05b234f2e1eb6ed0ffa0c1791baca126eb4c6517001a`. BL33 headroom was 0x35c4c8 bytes.
- F11 Recovery verified the eMMC layout and an unmounted NVMe with zero write and discard sectors. Only the FIT header and BL33 range [1048576, 6294016) changed. Independent direct readback matched. Surrounding bytes including variables, GPT layout, logo partition and live SquashFS checks passed.
- NanoPi M6 V1 Setup reported CPU rates of 1800/2400/2400 MHz, GPU/NPU settings of 702/750 MHz and voltage settings of 0.75/0.80/0.80/0.75/0.75/0.85 V in table order. These values are observations from one boot. Linux samples were collected separately. No stress load or external calibration was used.
- The idle window lasted 312 seconds with no input. Package temperature rose from 29 to 30 °C and composite SSD temperature from 37 to 39 °C. F7, submenu navigation and return to Shell worked. Shell read back the same TSADC register values at offsets 0x04, 0x0c, 0x154, 0x18 and 0x1c as in the preflight boot (0, 0, 0x10000, 0, 0).
- Private build logs, hardware captures, pre/post checks and rollback bytes are under `.local/artifacts/hil/phase6/611/`. The release build took 45.23 s. BaseTools passed 303 tests. FDT, platform settings and logo host regressions passed.

## Storage follow-up

| Observation | Power cycles | Unsafe shutdowns | Media errors |
| --- | ---: | ---: | ---: |
| Debian baseline before the maintenance boots | 16500 | 187 | 0 |
| Setup before and after the idle window | 16502 | 189 | 0 |
| Debian after leaving Setup via GRUB, repeated over SSH | 16503 | 190 | 0 |

There was no external power cut between the last two observations. The increase spans the firmware-to-OS transition. No attribution to a particular reset or driver is established. Monitor this separately on future boots. SMART critical warnings and error log entries remained zero. The two EFI executables and GRUB configuration matched their baseline hashes. Wired SSH and Docker were active, with Clash and BuildKit running.
