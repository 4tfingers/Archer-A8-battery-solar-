# Archer-A8-battery-solar-
Off-grid Archer A8 12V buck-boost 24/7 in a 30%–80% via a 12.8V LiFePO4 Rover Elite 20A MPPT (LI mode, 13.5V daily cap / 14.4V monthly top-balance), and an ESP32-S3 (10.0.250.52) powered from RJ45 pins 7/8 (0.5A fuse + 12V-to-5V buck) reading RS485 pins 1/2 (RoverSolarMonitor.ino with NVS persistence + ArduinoOTA and webpage.h with daily tracking.


# Off-Grid TP-Link Archer A8 Solar & ESP32-S3 Monitor

24/7 off-grid solar power and telemetry build for a **TP-Link Archer A8** router running inside a **30%–80% LiFePO4 battery state-of-charge (SoC) window** using a **Renogy Rover Elite 20A MPPT** and an **ESP32-S3** web dashboard (`http://10.0.250.52`).

## 1. System Specs & Sizing
* **Router Load:** TP-Link Archer A8 (~4.1 W idle / ~6 W typical = **100–145 Wh/day**).
* **Battery Bank:** **12.8 V 30 Ah – 35 Ah LiFePO4** (~384–448 Wh total; ~192–224 Wh inside 30%–80% window).
* **Solar Array:** **100 W – 120 W 12 V Monocrystalline Panel**.
* **Charge Controller:** **Renogy Rover Elite 20A MPPT** (`RCC20RVRE`) in **`LI` mode**, capped at **13.5 V (~80% SoC)** daily and auto-bumped to **14.4 V (100% BMS top-balance)** on the 1st of each month.

## 2. Hardware & Fuse Shopping Checklist
* **Solar & Power:** 100–120 W 12 V Solar Panel, Renogy Rover Elite 20A MPPT, 12.8 V 30–35 Ah LiFePO4 Battery, 12 V DC-DC Buck-Boost Stabiliser (9–36 V in → 12 V 3 A out), 5.5 × 2.1 mm center-positive barrel plug.
* **Cables & Fuses:** 4 mm² solar cable + **15 A inline MC4 fuse/breaker**, 6 mm² battery cable (< 1.5 m) + **25 A inline blade fuse/breaker**, **3 A inline blade fuse** (router branch), **0.5 A (500 mA) M205 fast-blow glass fuse** (RJ45 power branch).
* **ESP32-S3 Parts:** ESP32-S3 DevKitC-1 (`10.0.250.52`), 3.3 V Auto-Direction TTL-to-RS485 module, Mini 12 V-to-5 V Buck Converter (≥ 16 V input, 5 V 1 A+ out), Cat5e/Cat6 patch cable.

## 3. End-to-End Wiring Map
* **Solar → Rover:** Panel `+` → **15 A Fuse** → `PV+` | Panel `-` → `PV-`
* **Battery → Rover:** Battery `+` → **25 A Fuse** → `BATT+` | Battery `-` → `BATT-` *(leave temp sensor unplugged in `LI` mode)*
* **Battery → Router:** Battery `+` → **3 A Fuse** → 12 V Buck-Boost `VIN+` | Battery `-` → `VIN-` | `VOUT+` (12.0 V) → Center Pin, `VOUT-` → Outer Sleeve

### RJ45 Cable Pinout (T568B → Rover `RS485` Port)

| RJ45 Wire | Rover Pin | Destination |
| :--- | :--- | :--- |
| **White/Orange** (Pin 1) | RS485 `B-` | 3.3 V RS485 Module `B-` |
| **Orange** (Pin 2) | RS485 `A+` | 3.3 V RS485 Module `A+` |
| **White/Green + Blue** (Pins 3 & 4) | `GND` | Twist → 12V-to-5V Buck `VIN-` + RS485 `GND` + ESP32 `GND` |
| **White/Brown + Brown** (Pins 7 & 8) | `+12–15 V` | Twist → **0.5 A Fast-Blow Fuse** → 12V-to-5V Buck `VIN+` |

### ESP32-S3 Connections
* **5 V Buck Out → ESP32 `5V` (or `VBUS`)** | **Buck `GND` → ESP32 `GND`**
* **RS485 `VCC` → ESP32 `3V3`** | **RS485 `GND` → ESP32 `GND`**
* **RS485 `TXD` → ESP32 `GPIO 18` (RX)** | **RS485 `RXD` → ESP32 `GPIO 17` (TX)**

## 4. Startup & Arduino IDE Setup
1. **Connect Battery First** (25 A fuse) → on Rover LCD hold **Right Arrow**, select **`LI`**, confirm **`12V`**, set **`CHG` to `13.5V`**, hold **Right Arrow** to save.
2. **Connect Solar Panel Second** (15 A fuse) → **Connect Router & ESP32 Third** (3 A & 0.5 A fuses).
3. Reserve **`10.0.250.52`** in your Archer A8 DHCP settings.
4. In Arduino IDE, install **`ModbusMaster`**, set Partition Scheme to **`Default 4MB with spiffs (1.2MB APP/1.5MB SPIFFS)`**, and put **`RoverSolarMonitor.ino`** + **`webpage.h`** in the same sketch folder.
