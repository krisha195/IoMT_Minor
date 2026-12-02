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

1. Open [`esp32_vitals.ino`](./esp32_vitals.ino), select the correct ESP32 board and COM port, and upload the sketch.
2. A doctor signs in to the dashboard, selects the patient, and chooses **Connect Sensor**. The modal displays the one-time upload token and a QR code for that device's setup Wi-Fi. Keep the token and QR private; the QR does not contain the home Wi-Fi password or upload token.
3. Connect the ESP32 to a desktop computer by USB, close Serial Monitor, and click **Provision ESP32 over USB** in the dashboard. In Chrome or Edge, select the board's COM port. The dashboard sends the patient assignment, upload token, and setup-network credentials automatically.
4. Give the prepared device and its downloaded QR code to the recipient. They scan the QR with their phone to join the sensor setup Wi-Fi, then browse to `http://192.168.4.1`. The QR can also be printed from the downloaded image.
5. On the phone, enter the owner's home Wi-Fi name and password (2.4 GHz network). The backend URL and patient ID are prefilled; leave the device-token field blank. Save and allow the device to connect.
6. Place a finger on the MAX30102 and verify successful uploads in Serial Monitor/dashboard. Device settings persist across restarts. To reopen setup from Serial Monitor, send `C`.

The QR and token are shown only when the doctor creates the device credential.
Download the QR before closing the modal. If the dashboard and recipient use
the same phone, display the QR on another screen or print it before handoff.
If Web Serial is unavailable, the installer can perform the same one-time
preparation through Serial Monitor by sending `U` and entering the prompts.
Do not paste tokens into screenshots, source files, or chat messages.

Stop `backend/simulator.py` while validating physical readings; it sends synthetic readings to the same API. For direct Wi-Fi uploads, do not also run `hardware/serial_bridge.py`.

## 5. Network and sensor limitations

- For global deployments, use the backend's HTTPS URL and a per-device token. The firmware validates server certificates using the ESP32 trust bundle. Create/revoke tokens with `backend/provision_device.py`; never put tokens in source control or share them in screenshots/logs.
- Plain HTTP is only for a trusted private LAN pilot. Do not forward the local backend port from your router.
- The setup Wi-Fi password is a one-time generated credential displayed with the QR on the doctor's dashboard and stored in ESP32 NVS during device preparation. Treat the QR as access to the local setup portal.
- Device settings, including the upload token, are stored in ESP32 NVS. Anyone with physical access and suitable hardware tools may be able to extract flash contents.
- MAX30102 readings depend on finger contact and motion. The LM35 measures its local sensor temperature, not core body temperature; the firmware also uses a fallback when its reading is outside its configured range. Validate readings against appropriate reference equipment.
- This prototype is not a medical diagnostic or emergency-monitoring device.
