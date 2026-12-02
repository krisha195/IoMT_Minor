# ESP32 Hardware Integration Guide (MAX30102 + LM35)

This guide explains how to connect your ESP32 with **MAX30102** and **LM35** sensors and stream live telemetry into this IoMT software system in real time.

---

## 1. Pin Wiring Diagram

### Sensor 1: MAX30102 (Heart Rate & SpO₂)
| MAX30102 Pin | Connect to ESP32 Pin | Note |
| :--- | :--- | :--- |
| **SDA** | **GPIO 21** | I2C Data line |
| **SCL** | **GPIO 22** | I2C Clock line |
| **GND** | **GND** | Ground |
| **VIN / VCC** | **3V3** | 3.3V Power |

---

### Sensor 2: LM35 (Body / Ambient Temperature)
Looking at the flat face of the LM35 (with "LM35" text facing you):
```
    +--------+
    |  LM35  |
    +--------+
     |   |   |
     1   2   3
    VCC Data GND
```
| LM35 Pin | Description | Connect to ESP32 Pin |
| :--- | :--- | :--- |
| **Pin 1 (Left)** | **VCC** | **3V3** (or **VIN 5V** from USB) |
| **Pin 2 (Middle)**| **Data / Vout** | **GPIO 34** (ADC1 Channel 6) |
| **Pin 3 (Right)** | **GND** | **GND** |

---

## 2. Arduino IDE Setup

1. Open **Arduino IDE**.
2. Go to **Tools > Board > esp32 > DOIT ESP32 DEVKIT V1** (or your ESP32 board model).
3. Open **Sketch > Include Library > Manage Libraries...**
4. Search for **SparkFun MAX3010x Pulse and Proximity Sensor Library** by SparkFun and install it.
   *(Wi-Fi setup, LM35, and HTTP POST use the ESP32 Arduino core.)*

## 3. Start the local application

For local testing, the computer running the backend and the ESP32 must be on the same trusted Wi-Fi/LAN.

1. Configure PostgreSQL and `backend/.env` using the root project README.
2. From the `backend` directory, start the API:
   ```powershell
   py -3.11 -m uvicorn main:app --host 0.0.0.0 --port 8001
   ```
3. In a second terminal, start the frontend:
   ```powershell
   cd frontend
   npm run dev -- --host 0.0.0.0
   ```
4. Add the exact dashboard origin (for example `http://192.168.1.20:5173`) to `CORS_ORIGINS` in `backend/.env`, then restart the API. Allow ports 8001 and 5173 through Windows Firewall for **Private** networks only.
5. Find the backend computer's IPv4 address with `ipconfig`. Do not use `localhost` as the ESP32's backend host; on the ESP32, `localhost` refers to the board itself.

## 4. Flash and provision the ESP32

1. Open [`esp32_vitals.ino`](./esp32_vitals.ino), select the correct ESP32 board and COM port, and upload the sketch. No Wi-Fi password or backend address needs to be edited into the source.
2. Open **Tools > Serial Monitor** at **115200 baud**. On first setup, the ESP32 prints a unique setup-network name, temporary password, and setup-page address.
3. From a phone or computer, join that `PulseNet-Setup-...` Wi-Fi network. The password is shown only in the USB Serial Monitor. Open the printed address (usually `http://192.168.4.1`) in a browser.
4. Enter:
   - The owner's Wi-Fi name and password (use a 2.4 GHz network).
   - `http://<backend-computer-LAN-IP>:8001/api/vitals`
   - The patient's actual database ID. Do not assume it is `2`; check the database or login response.
   - A device token created for that patient with `python backend/provision_device.py create <patient-id>`.
5. Save the settings. The ESP32 stores Wi-Fi and device settings in its non-volatile preferences and reconnects on later boots. To change them, send `C` in the Serial Monitor to reopen setup.
6. Place a finger on the MAX30102 and check Serial Monitor for successful HTTP uploads. Open the frontend on the same LAN and log into the matching patient account.

For an already configured device running the updated firmware, send `U` in the
Serial Monitor to change only the patient ID, backend URL, and device token.
Enter each value when prompted; the existing Wi-Fi name and password remain
unchanged. In the setup portal, an empty device-token field preserves the
currently saved token, allowing an already-provisioned device to be joined to
Wi-Fi without reissuing its token. Create a one-time token with
`python backend/provision_device.py create <patient-id>` from an environment
configured for the backend database. Do not paste tokens into screenshots,
source files, or chat messages.

Stop `backend/simulator.py` while validating physical readings; it sends synthetic readings to the same API. For direct Wi-Fi uploads, do not also run `hardware/serial_bridge.py`.

## 5. Network and sensor limitations

- For global deployments, use the backend's HTTPS URL and a per-device token. The firmware validates server certificates using the ESP32 trust bundle. Create/revoke tokens with `backend/provision_device.py`; never put tokens in source control or share them in screenshots/logs.
- Plain HTTP is only for a trusted private LAN pilot. Do not forward the local backend port from your router.
- The setup portal's temporary password is printed over USB Serial. Treat access to the board/serial connection as physical access to its network setup.
- Device settings, including the upload token, are stored in ESP32 NVS. Anyone with physical access and suitable hardware tools may be able to extract flash contents.
- MAX30102 readings depend on finger contact and motion. The LM35 measures its local sensor temperature, not core body temperature; the firmware also uses a fallback when its reading is outside its configured range. Validate readings against appropriate reference equipment.
- This prototype is not a medical diagnostic or emergency-monitoring device.
