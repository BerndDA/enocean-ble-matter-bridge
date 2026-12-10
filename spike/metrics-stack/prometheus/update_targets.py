#!/usr/bin/env python3
"""Write targets/gateways.yml from gateways.hosts with each gateway's current IPv6 address.

Prometheus can't resolve mDNS names (`<node>.local`), and the gateways' addresses change: the
Thread network's routable prefix (OMR) is either taken from the ISP prefix, which changes, or a ULA
that a border router makes up when it has none (seen after a HomePod restart). This resolves the
names through the system resolver (nss-mdns: `mdns_minimal` in /etc/nsswitch.conf; macOS does it by
itself) and rewrites the file only when an address changed; Prometheus reads it again within a
minute. Of several addresses it takes one that accepts a connection on port 80, the current one if
it still does. A gateway that doesn't resolve keeps its last address.

    update_targets.py [--hosts gateways.hosts] [--out targets/gateways.yml]
"""

import argparse
import ipaddress
import os
import re
import socket
import sys

ULA = ipaddress.IPv6Network("fc00::/7")
HERE = os.path.dirname(os.path.abspath(__file__))

HEADER = """\
# Written by update_targets.py from gateways.hosts: don't edit, change gateways.hosts.
# One entry per gateway: its IPv6 address (resolved from <node>.local) and port 80.
# `instance` replaces the address in the series, `node` is the Matter hostname.
# Gateways with firmware older than the metrics answer 404 (up == 0).
"""


def read_hosts(path):
    hosts = []
    with open(path) as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if line:
                node, instance = line.split()
                hosts.append((node.upper(), instance))
    return hosts


def previous_addresses(path):
    """node -> address from the file as last written."""
    try:
        text = open(path).read()
    except FileNotFoundError:
        return {}
    found = {}
    for addr, node in re.findall(r'targets: \["\[([0-9a-fA-F:]+)\]:80"\].*?node: (\w+)', text, re.S):
        found[node.upper()] = addr
    return found


def resolve(node):
    """The node's routable IPv6 addresses (global and ULA, not link-local), or [] if it doesn't resolve."""
    try:
        infos = socket.getaddrinfo(f"{node.lower()}.local", 80, socket.AF_INET6, socket.SOCK_STREAM)
    except socket.gaierror:
        return []
    addrs = []
    for *_, sockaddr in infos:
        ip = ipaddress.IPv6Address(sockaddr[0].split("%")[0])
        if (ip.is_global or ip in ULA) and str(ip) not in addrs:
            addrs.append(str(ip))
    return addrs


def reachable(addr, timeout=5):
    try:
        socket.create_connection((addr, 80), timeout=timeout).close()
        return True
    except OSError:
        return False


def pick(addrs, current):
    """The current address if it still resolves and answers, else the first that answers, else the first."""
    ordered = ([current] if current in addrs else []) + [a for a in addrs if a != current]
    for addr in ordered:
        if reachable(addr):
            return addr
    return current if current in addrs else addrs[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--hosts", default=os.path.join(HERE, "gateways.hosts"))
    ap.add_argument("--out", default=os.path.join(HERE, "targets", "gateways.yml"))
    args = ap.parse_args()

    old = previous_addresses(args.out)
    entries = []
    for node, instance in read_hosts(args.hosts):
        addrs = resolve(node)
        if addrs:
            addr = pick(addrs, old.get(node))
            if addr != old.get(node):
                print(f"{instance} ({node}): {old.get(node, 'new')} -> {addr}")
        elif node in old:
            addr = old[node]
            print(f"{instance} ({node}): doesn't resolve, keeping {addr}", file=sys.stderr)
        else:
            print(f"{instance} ({node}): doesn't resolve, left out", file=sys.stderr)
            continue
        entries.append(f'- targets: ["[{addr}]:80"]\n  labels:\n    instance: {instance}\n    node: {node}\n')

    text = HEADER + "".join("\n" + e for e in entries)
    try:
        if open(args.out).read() == text:
            return
    except FileNotFoundError:
        pass
    tmp = args.out + ".tmp"
    with open(tmp, "w") as f:
        f.write(text)
    os.replace(tmp, args.out)  # Prometheus never sees a half-written file
    print(f"wrote {args.out}")


if __name__ == "__main__":
    main()
