# NanoPi M6 V1 UEFI

- Read [project design and roadmap](phase0/PROJECT.md), [upstream decision](phase0/UPSTREAM.md), and [build guide](phase0/BUILD.md) before changing firmware.
- Keep board-specific behavior in platform modules. Use the upstream UEFI protocols, EDK2 coding conventions and pinned gitlinks.
- Report source findings, offline build results, simulation and hardware validation separately.
- The active TF is unreliable. Phase 2A permits development, offline builds, simulation and read-only device checks. Leave the board online. Changes to boot media, firmware variables or the boot chain, reboots, power cycling, and irreversible hardware provisioning require separate authorization.
- Keep `.local/` private and out of Git. For recovery references in another worktree, use the primary checkout's archive explicitly. See [archive index](phase0/ARCHIVE.md).
- Keep local commits scoped and use Conventional Commits. Publish custom changes only with authorization.
- When interacting with Cloudflare, use the cf CLI unless the project has a Wrangler configuration file.
- See [Phase 1A acceptance](phase1a/RESULTS.md) for the current firmware and [Phase 1B](phase1a/PHASE1B.md) for the separate hardware test plan.
- Start follow-up work with [the handoff](NEXT-SESSION.md) and [development status](STATUS.md). Current offline Setup evidence is in [Phase 2A.1](phase2a/POLISH.md), with the baseline in [Phase 2A](phase2a/RESULTS.md). Mac virtualization is authorized for the dedicated UEFI-only QEMU/HVF harness. Use the isolated Debian build environment for full builds. Real-board Phase 1B and Phase 2B need separate authorization.
