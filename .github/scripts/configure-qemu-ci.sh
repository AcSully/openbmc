#!/usr/bin/env bash

# Shared QEMU CI configuration used by the quick metadata check and full build.
# This file must be sourced from the OpenBMC repository root.
set -eo pipefail

source ./setup qemuarm64 build-qemuarm64
bitbake-layers add-layer ../meta-atk/meta-atk-stm32

cache_root="${CI_YOCTO_CACHE_ROOT:-${HOME}/.cache/openbmc-yocto}"
mkdir -p "${cache_root}/downloads" "${cache_root}/sstate"
cat >> conf/local.conf <<EOF

BB_NUMBER_THREADS = "$(nproc)"
BB_NUMBER_PARSE_THREADS = "$(nproc)"
PARALLEL_MAKE = "-j 1"
DL_DIR = "${cache_root}/downloads"
SSTATE_DIR = "${cache_root}/sstate"

# Use the ATK-provided Node.js binary for the WebUI build.
PREFERRED_PROVIDER_nodejs-native = "nodejs-bin-native"
BBMASK += "meta-atk/meta-atk-stm32/recipes-bsp/trusted-firmware-a/"
BBMASK += "meta-atk/meta-atk-stm32/recipes-bsp/u-boot/"
BBMASK += "meta-atk/meta-atk-stm32/recipes-kernel/linux/"
BBMASK += "meta-atk/meta-atk-stm32/recipes-security/optee/"

# QEMU-only credentials for the Robot SSH and Redfish smoke tests.
INHERIT += "extrausers"
EXTRA_USERS_PARAMS = "usermod -P '0penBmc' root;"

# Enable generic network IPMI and ATK inventory plus QEMU LED configuration.
IMAGE_INSTALL:append = " phosphor-ipmi-net atk-inventory-data qemu-empty-led-config"

# QEMU has no bootloader environment for trace-enable to update.
SYSTEMD_AUTO_ENABLE:pn-trace-enable = "disable"

QB_MEM = "-m 1024"
QB_SLIRP_OPT = "-netdev user,id=net0,hostfwd=tcp:127.0.0.1:2222-:22,hostfwd=tcp:127.0.0.1:8443-:443,hostfwd=udp:127.0.0.1:16230-:623"
EOF

if [ -n "${CI_YOCTO_SSTATE_MIRROR_URL:-}" ]; then
    printf 'SSTATE_MIRRORS = "file://.* %s/PATH;downloadfilename=PATH"\n' \
        "${CI_YOCTO_SSTATE_MIRROR_URL}" >> conf/local.conf
fi

if [ -e /proc/sys/kernel/apparmor_restrict_unprivileged_userns ]; then
    sudo sysctl -w kernel.apparmor_restrict_unprivileged_userns=0
fi
