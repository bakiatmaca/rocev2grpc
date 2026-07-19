#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 1 ]]; then
    echo "RDMA interface configure script" >&2
    echo "Usage: $0 <IP_ADDRESS/CIDR>" >&2
    echo "Example: $0 10.10.8.30/24" >&2
    exit 1
fi

IP_ADDR="$1"

MTU="9000"

if [[ $EUID -ne 0 ]]; then
    echo "This script must be run as root (use sudo)." >&2
    exit 1
fi

RDMA_OUTPUT=$(rdma link show)
if [[ -z "$RDMA_OUTPUT" ]]; then
    echo "ERROR: 'RDMA link show' returned no output." >&2
    exit 1
fi
echo "$RDMA_OUTPUT"

IFACE=$(echo "$RDMA_OUTPUT" | awk '{for(i=1;i<=NF;i++) if ($i=="netdev") print $(i+1)}' | head -n1)

if [[ -z "$IFACE" ]]; then
    echo "ERROR: Could not determine interface name from 'RDMA link show' output." >&2
    exit 1
fi
echo "Detected interface: $IFACE"

if ! ip link show "$IFACE" &>/dev/null; then
    echo "ERROR: Interface $IFACE not found." >&2
    exit 1
fi

ethtool -A "$IFACE" rx on tx on
ethtool -a "$IFACE"

ip addr flush dev "$IFACE"
ip addr add "$IP_ADDR" dev "$IFACE"
ip link set "$IFACE" mtu "$MTU"

ip addr show "$IFACE"

echo ""
echo "Checking ulimit"
ulimit -l
echo "for using huge buffer change ulimit"

# cat >> /etc/security/limits.conf << EOF
# * soft memlock unlimited
# * hard memlock unlimited
# EOF'

echo ""
echo $IFACE "RDMA interface configured."
echo ""