# UWB-GPS Altitude Modifier (STM32 Bluepill)

[English Version](README_en.md) | [ÖÐÎÄ°æ](README.md)

This project is based on the STM32 Bluepill and the Arduino (STM32duino) framework. It is designed to receive and decode NMEA GPS information from the Nooploop UWB positioning module, negate the altitude data (Z-axis), recalculate the checksum, and publish the modified data to the flight controller (PX4).

The code features a non-blocking state machine design that decouples data reception from processing, effectively preventing serial data loss at high baud rates and refresh rates.

---

## 1. Hardware Wiring

*   **Main Controller**: STM32F103C8T6 (Bluepill)
*   **Communication Serial 1 (Serial1)**: Communicates with the UWB module and flight controller (Baud rate: `57600`)
    *   **PA10 (RX)**: Connect to the `TX` of the Nooploop UWB module (Receives raw GPS data)
    *   **PA9 (TX)**: Connect to the `GPS RX` of the PX4 flight controller (Sends modified GPS data)
*   **Debug Serial 2 (Serial2)**: Connect to a computer to monitor the system status (Baud rate: `115200`)
    *   **PA2 (TX)**: Connect to the `RX` of the USB-TTL module
    *   **PA3 (RX)**: Connect to the `TX` of the USB-TTL module (Optional)
*   **Common Ground (GND)**: Ensure the GND pins of the STM32, UWB module, flight controller, and USB-TTL module are all connected together.

---

## 2. Environment Configuration

This project is developed using the Arduino IDE and requires the STM32 support package:

1.  **Install Arduino IDE**: Using a recent version is recommended.
2.  **Add STM32duino Board Support**:
    *   Open Arduino IDE -> File -> Preferences.
    *   Add the following URL to "Additional Boards Manager URLs": `https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stmicroelectronics_index.json`
3.  **Install Core Library**:
    *   Open Tools -> Board -> Boards Manager.
    *   Search for `STM32 MCU based boards` (by STMicroelectronics) and install it.
4.  **Compilation Settings**:
    *   Board: `Generic STM32F1 series`
    *   Board part number: `BluePill F103C8`
    *   Upload method: Choose according to your programmer, such as `STM32CubeProgrammer (Serial)` or `STLink`.

---

## 3. PX4 Flight Controller Configuration

When using a drone with a magnetic compass, to ensure the flight controller can properly use the UWB position data, pay special attention to the following configurations in QGroundControl (QGC):

1.  **UWB Base Station Placement and Orientation**
    *   Please ensure that the **North** of the UWB coordinate system is roughly aligned with the actual **True North** of the physical world.
    *   **Reason**: The flight controller references both the magnetic compass heading and the GPS (UWB) motion trajectory. If there is a significant discrepancy between the UWB's North and True North, the motion direction detected by the compass will conflict with the position displacement reported by the UWB when the drone moves, leading to EKF errors (e.g., Velocity/Position innovation anomalies).
2.  **Disable EKF GPS Velocity Fusion**
    *   **Configuration**: Search for the parameter `EKF2_GPS_CTRL` (or `EKF2_AID_MASK` in older firmware versions).
    *   **Action**: Uncheck or disable the **GPS velocity** fusion option, retaining only the position fusion.
    *   **Reason**: In this pipeline, we only pass through and adjust the position items (altitude) and velocity items reported by the UWB. To prevent the instantaneous velocity calculation errors of the UWB itself from affecting the flight controller's attitude estimation, disabling velocity fusion will make the system run much more stably.

---

## 4. Core Code Description

*   `readGpsData()`: A non-blocking serial read function. It reads data from the UWB character by character, identifies `$` and `\n`, extracts the complete NMEA sentence, and stores it in the `nmeaSentence` buffer.
*   `processNmeaSentence()`: Responsible for NMEA sentence parsing. If a `$GPGGA` sentence is identified, it extracts the altitude value $h_1$, applies the formula $h_2 = (a \times h_1) + b$ (in the current code, $a=-1.0, b=0$, meaning negation), replaces the original altitude string with the new one, recalculates the checksum, and sends it to the flight controller. Other non-GPGGA sentences are passed through verbatim.
