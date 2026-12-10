# Phase 4A accepted package versions

These are the complete ARM64 `dpkg-query` manifests from the two accepted Phase 4A Recovery media builds. The format is tab-separated binary package name and installed version. The Core and Desktop manifests contain 359 and 553 packages respectively. Both used Debian 13 trixie and `linux-image-arm64` version `7.3.4-1~bpo13+1` from trixie-backports.

The direct build inputs are [core.txt](../core.txt) and [desktop.txt](../desktop.txt). These manifests record the resolved dependency sets from the accepted builds. A build with `--snapshot` pins archive metadata to the selected timestamp. It can be compared with these manifests, but the rolling archives used by Phase 4A were not captured at one common snapshot timestamp.
