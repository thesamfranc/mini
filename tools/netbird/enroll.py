"""Local USB Serial/JTAG provisioning. Requires pyserial."""
import argparse
import getpass
import ipaddress
import re
import sys
import time

import serial


def payload(args):
    if args.action != "join":
        return f"NB1 {args.action}\n".encode()
    if not sys.stdin.isatty():
        raise SystemExit("An interactive terminal is required")
    url = input("HTTPS management origin: ")
    peer = ipaddress.IPv4Address(input("Allowed NetBird client IPv4: "))
    if not re.fullmatch(r"https://[A-Za-z0-9.-]+(:[0-9]+)?", url) or len(url) >= 128:
        raise SystemExit("Invalid management origin")
    host, _, port = url[8:].partition(":")
    if len(host) >= 96 or re.fullmatch(r"[0-9.]+", host) or (port and not 1 <= int(port) <= 65535) or any(
        not re.fullmatch(r"[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?", label)
        for label in host.split(".")
    ):
        raise SystemExit("Use the DNS name from the TLS certificate and a valid port")
    key = getpass.getpass("One-use setup key: ")
    if not re.fullmatch(r"[a-zA-Z0-9-]{16,63}", key):
        raise SystemExit("Invalid key format")
    return f"NB1 join {url} {peer} {key}\n".encode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("action", choices=["join", "status", "forget"])
    args = parser.parse_args()
    msg = payload(args)
    with serial.Serial(port=None, baudrate=115200, timeout=0.5, write_timeout=3) as port:
        port.dtr = port.rts = False
        port.port = args.port
        port.open()
        port.reset_input_buffer()
        port.write(b"\n" + msg)
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            line = port.readline(512).strip()
            if re.fullmatch(
                rb"NB1 (saved=[01] wifi=[01] state=\d+ relay=[01] peers=\d+ rules=\d+ ip=[0-9./]*"
                rb"( signal=[01] visible=\d+ received=\d+ blocked=[01] mtu=\d+ reconnects=\d+( idle=\d+ dnsport=\d+)?)?"
                rb"|starting|removed|[a-z-]+-error|refused)", line
            ):
                print(line.decode())
                return int(line.endswith((b"-error", b"refused")))
    raise SystemExit("No acknowledgement. Check status before retrying.")


if __name__ == "__main__":
    sys.exit(main())
