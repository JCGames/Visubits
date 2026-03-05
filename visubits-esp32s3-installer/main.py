import subprocess
import serial.tools.list_ports
import os
import esptool

BOOTLOADER_FILE = "bootloader.bin"
PARTITIONS_FILE = "partitions.bin"
FIRMWARE_FILE = "firmware.bin"
BAUD_RATE = "460800"
CHIP_TYPE = "esp32s3"

def find_esp32_port():
    ports = serial.tools.list_ports.comports()
    for port in ports:
        if "USB" in port.description or "CP210" in port.description:
            return port.device
    raise Exception("ESP32-S3 device not found.")

def flash_firmware(port):
    if not os.path.exists(BOOTLOADER_FILE):
        raise Exception(f"Missing firmware file: {FIRMWARE_FILE}")
    if not os.path.exists(PARTITIONS_FILE):
        raise Exception(f"Missing firmware file: {FIRMWARE_FILE}")
    if not os.path.exists(FIRMWARE_FILE):
        raise Exception(f"Missing firmware file: {FIRMWARE_FILE}")
    
    esptool.main([
        "--chip", CHIP_TYPE,
        "--port", port,
        "--baud", BAUD_RATE,
        "write-flash", "-z",
        "0x0", BOOTLOADER_FILE,
        "0x8000", PARTITIONS_FILE,
        "0x10000", FIRMWARE_FILE
    ])

if __name__ == "__main__":
    try:
        port = find_esp32_port()
        print(f"Found possible ESP32-S3 on {port}")
        flash_firmware(port)
        print("Flash complete.")
    except Exception as e:
        print(f"Error: {e}")