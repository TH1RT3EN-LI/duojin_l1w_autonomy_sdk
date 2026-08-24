#!/usr/bin/env bash

set -e

# docker run uses the host UID/GID so that settings and screenshots remain
# writable.  Ubuntu's runtime image does not necessarily have that UID in
# /etc/passwd, while OpenSSH requires getpwuid() to succeed before connecting.
runtime_uid="$(id -u)"
runtime_gid="$(id -g)"
if ! getent passwd "${runtime_uid}" >/dev/null 2>&1; then
    runtime_passwd="/tmp/l1w-passwd-${runtime_uid}"
    runtime_group="/tmp/l1w-group-${runtime_gid}"

    cp /etc/passwd "${runtime_passwd}"
    cp /etc/group "${runtime_group}"
    printf 'l1w-console:x:%s:%s:L1W Console:/tmp:/bin/bash\n' \
        "${runtime_uid}" "${runtime_gid}" >> "${runtime_passwd}"
    if ! getent group "${runtime_gid}" >/dev/null 2>&1; then
        printf 'l1w-console:x:%s:\n' "${runtime_gid}" >> "${runtime_group}"
    fi

    export NSS_WRAPPER_PASSWD="${runtime_passwd}"
    export NSS_WRAPPER_GROUP="${runtime_group}"
    export LD_PRELOAD="libnss_wrapper.so${LD_PRELOAD:+:${LD_PRELOAD}}"
    export USER=l1w-console
    export LOGNAME=l1w-console
fi

source /opt/ros/humble/setup.bash
source /opt/duojin-ros/setup.bash

export RMW_IMPLEMENTATION="${RMW_IMPLEMENTATION:-rmw_zenoh_cpp}"
export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-24}"
export ROS_LOCALHOST_ONLY=0

# Keep the normal image command focused on the GUI, while allowing runtime
# diagnostics such as `docker run IMAGE ssh -V` through the same user setup.
if [[ $# -gt 0 && "$1" != -* ]]; then
    exec "$@"
fi

exec /opt/duojin-l1w/duojin_l1w_console "$@"
