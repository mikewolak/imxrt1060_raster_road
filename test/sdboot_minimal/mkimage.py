#!/usr/bin/env python3
"""
Create SD boot image for i.MX RT1060 - ITCM version (no DCD)

Layout:
  0x000 - 0x3FF: Padding (zeros)
  0x400 - 0x41F: IVT (Image Vector Table)
  0x420 - 0x42F: boot_data
  0x430 - 0xFFF: Padding
  0x1000+:       Application binary
"""

import struct
import sys

# Boot image layout
IVT_OFFSET = 0x400
BOOTDATA_OFFSET = 0x420
APP_OFFSET = 0x1000

# IVT header: tag=0xD1, length=0x0020, version=0x41
IVT_HEADER = 0x412000D1

def create_sd_boot_image(app_bin_path, output_path, load_addr=0x0):
    """Create SD boot image from application binary."""

    # Read application binary
    with open(app_bin_path, 'rb') as f:
        app_data = f.read()

    app_size = len(app_data)
    print(f"Application size: {app_size} bytes")

    # Parse vector table from app to get entry point
    if app_size < 8:
        print("Error: Application too small")
        return False

    initial_sp, reset_handler = struct.unpack('<II', app_data[:8])
    print(f"Initial SP: 0x{initial_sp:08X}")
    print(f"Reset Handler: 0x{reset_handler:08X}")

    # Entry point is the Reset Handler (already has thumb bit if needed)
    entry_point = reset_handler

    # Total image size (from start of SD to end of app)
    total_size = APP_OFFSET + app_size

    # boot_data structure:
    #   start: where to copy in RAM (0x0 = ITCM base)
    #   size: total bytes to copy from SD card
    #   plugin: 0
    #   placeholder: 0xFFFFFFFF
    boot_data_start = load_addr  # Load to ITCM at 0x0
    boot_data_size = total_size

    print(f"boot_data.start: 0x{boot_data_start:08X}")
    print(f"boot_data.size: 0x{boot_data_size:08X} ({boot_data_size} bytes)")
    print(f"Entry point: 0x{entry_point:08X}")

    # Create output image
    image = bytearray(total_size)

    # IVT at offset 0x400 (will be at RAM 0x400 after copy)
    # But IVT pointers should point to final RAM locations
    ivt = struct.pack('<IIIIIIII',
        IVT_HEADER,                    # hdr
        entry_point,                   # entry (Reset_Handler in ITCM)
        0,                             # reserved1
        0,                             # dcd (no DCD)
        load_addr + BOOTDATA_OFFSET,   # boot_data pointer (in ITCM)
        load_addr + IVT_OFFSET,        # self pointer (in ITCM)
        0,                             # csf (unsigned)
        0                              # reserved2
    )
    image[IVT_OFFSET:IVT_OFFSET+32] = ivt

    # boot_data at offset 0x420
    boot_data = struct.pack('<IIII',
        boot_data_start,    # start
        boot_data_size,     # size
        0,                  # plugin
        0xFFFFFFFF          # placeholder
    )
    image[BOOTDATA_OFFSET:BOOTDATA_OFFSET+16] = boot_data

    # Application at offset 0x1000
    image[APP_OFFSET:APP_OFFSET+app_size] = app_data

    # Write output
    with open(output_path, 'wb') as f:
        f.write(image)

    print(f"Created SD boot image: {output_path} ({len(image)} bytes)")

    # Show IVT for verification
    print("\nIVT contents:")
    print(f"  hdr:       0x{IVT_HEADER:08X}")
    print(f"  entry:     0x{entry_point:08X}")
    print(f"  dcd:       0x00000000 (none)")
    print(f"  boot_data: 0x{load_addr + BOOTDATA_OFFSET:08X}")
    print(f"  self:      0x{load_addr + IVT_OFFSET:08X}")

    return True

if __name__ == '__main__':
    if len(sys.argv) < 3:
        print(f"Usage: {sys.argv[0]} <input.bin> <output.bin> [load_addr]")
        print("  load_addr defaults to 0x0 (ITCM)")
        sys.exit(1)

    load_addr = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0x0

    if create_sd_boot_image(sys.argv[1], sys.argv[2], load_addr):
        sys.exit(0)
    else:
        sys.exit(1)
