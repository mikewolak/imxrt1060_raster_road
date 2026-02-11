#!/usr/bin/env python3
"""
Send raw SD boot image to target board.
Uses a simple protocol: "RAW!" + 4-byte size + data
"""

import socket
import struct
import sys

PORT = 5555
RAW_MAGIC = b'RAW!'

def send_raw_image(ip, image_path):
    # Read image
    with open(image_path, 'rb') as f:
        data = f.read()

    print(f"Sending {len(data)} bytes to {ip}...")

    # Connect
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.settimeout(30)
    sock.connect((ip, PORT))

    # Send header: "RAW!" + size (little-endian)
    header = RAW_MAGIC + struct.pack('<I', len(data))
    sock.sendall(header)

    # Send data
    sock.sendall(data)

    # Wait for response
    try:
        response = sock.recv(256)
        print(f"Response: {response.decode('utf-8', errors='replace')}")
    except socket.timeout:
        print("Timeout waiting for response")

    sock.close()
    print("Done!")

if __name__ == '__main__':
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <ip_address> <image.bin>")
        sys.exit(1)
    send_raw_image(sys.argv[1], sys.argv[2])
