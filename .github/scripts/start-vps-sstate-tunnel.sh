#!/usr/bin/env bash

# Source this script from the same step that runs BitBake so the SSH tunnel
# stays alive for the full build. Missing secrets are expected on PR jobs.
CI_YOCTO_SSTATE_MIRROR_URL=
if [[ -z "${YOCTO_VPS_SSH_KEY:-}" || -z "${YOCTO_VPS_KNOWN_HOSTS:-}" ]]; then
    echo "VPS sstate credentials are unavailable; using the GitHub Actions cache only."
    return 0
fi

ssh_dir="${RUNNER_TEMP}/yocto-vps-ssh"
mkdir -p "${ssh_dir}"
ssh_key="${ssh_dir}/id_ed25519"
known_hosts="${ssh_dir}/known_hosts"
printf '%s\n' "${YOCTO_VPS_SSH_KEY}" > "${ssh_key}"
printf '%s\n' "${YOCTO_VPS_KNOWN_HOSTS}" > "${known_hosts}"
chmod 600 "${ssh_key}" "${known_hosts}"

ssh -i "${ssh_key}" \
    -o IdentitiesOnly=yes \
    -o BatchMode=yes \
    -o StrictHostKeyChecking=yes \
    -o UserKnownHostsFile="${known_hosts}" \
    -o ExitOnForwardFailure=yes \
    -o ServerAliveInterval=30 \
    -o ServerAliveCountMax=3 \
    -N -L 127.0.0.1:18080:127.0.0.1:18080 \
    yocto-cache@117.55.237.11 \
    > "${ssh_dir}/tunnel.log" 2>&1 &
CI_YOCTO_SSTATE_TUNNEL_PID=$!
trap 'kill "${CI_YOCTO_SSTATE_TUNNEL_PID}" 2>/dev/null || true' EXIT

for attempt in $(seq 1 20); do
    if curl --fail --silent --show-error --max-time 2 \
        http://127.0.0.1:18080/ -o /dev/null 2>/dev/null; then
        CI_YOCTO_SSTATE_MIRROR_URL="http://127.0.0.1:18080"
        echo "VPS sstate mirror is available through the SSH tunnel."
        return 0
    fi
    if ! kill -0 "${CI_YOCTO_SSTATE_TUNNEL_PID}" 2>/dev/null; then
        cat "${ssh_dir}/tunnel.log" >&2
        echo "Could not establish the VPS sstate SSH tunnel." >&2
        return 1
    fi
    sleep 1
done

cat "${ssh_dir}/tunnel.log" >&2
echo "VPS sstate mirror did not respond through the SSH tunnel." >&2
return 1
