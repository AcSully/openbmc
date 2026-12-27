#!/usr/bin/env bash
set -euo pipefail

if [[ -z "${YOCTO_VPS_SSH_KEY:-}" || -z "${YOCTO_VPS_KNOWN_HOSTS:-}" ]]; then
    echo "VPS sstate credentials are unavailable; skipping mirror publish."
    exit 0
fi

sstate_dir="${HOME}/.cache/openbmc-yocto/sstate"
if [[ ! -d "${sstate_dir}" ]]; then
    echo "No local SSTATE_DIR exists; skipping mirror publish."
    exit 0
fi

ssh_dir="${RUNNER_TEMP}/yocto-vps-ssh"
mkdir -p "${ssh_dir}"
ssh_key="${ssh_dir}/id_ed25519"
known_hosts="${ssh_dir}/known_hosts"
printf '%s\n' "${YOCTO_VPS_SSH_KEY}" > "${ssh_key}"
printf '%s\n' "${YOCTO_VPS_KNOWN_HOSTS}" > "${known_hosts}"
chmod 600 "${ssh_key}" "${known_hosts}"

rsync --archive --no-owner --no-group --no-devices --no-specials \
    --ignore-existing --human-readable --info=stats2 \
    -e "ssh -i ${ssh_key} -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=yes -o UserKnownHostsFile=${known_hosts}" \
    "${sstate_dir}/" yocto-cache@117.55.237.11:/srv/yocto/sstate/
