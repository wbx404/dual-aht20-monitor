\# Dual-Node AHT20 Environmental Monitoring System



An IoT environmental monitoring system built on \*\*ESP32\*\* with two \*\*AHT20\*\* temperature and humidity sensors connected via \*\*dual independent I2C buses\*\*. Sensor data is transmitted wirelessly over \*\*Wi-Fi using the MQTT protocol\*\* and visualized in real time through a \*\*Python dashboard\*\*.



\## Features



\- Dual AHT20 sensors on two independent I2C buses (resolves fixed-address conflict at 0x38)

\- Real-time temperature and humidity acquisition at configurable intervals

\- Wireless data transmission via Wi-Fi + MQTT

\- Temperature gradient calculation between two nodes (ΔT, ΔH)

\- Real-time dual-channel visualization dashboard (matplotlib + paho-mqtt)

\- FreeRTOS task-based architecture



\## Hardware



| Component | Quantity |

|---|---|

| ESP32 DevKit V1 | 1 |

| AHT20 Temperature \& Humidity Sensor | 2 |

| Breadboard | 1 |



\## Wiring



| AHT20 Pin | Node A → ESP32 | Node B → ESP32 |

|---|---|---|

| VCC | 3.3V | 3.3V |

| GND | GND | GND |

| SDA | GPIO 21 | GPIO 25 |

| SCL | GPIO 22 | GPIO 26 |



Both sensors share the same I2C address (0x38). The conflict is resolved by assigning each sensor to a separate I2C peripheral (I2C\_NUM\_0 and I2C\_NUM\_1).



\## Project Structure

.

├── main/

│   ├── aht20.h       # AHT20 driver header

│   ├── aht20.c       # AHT20 driver (I2C, data parsing)

│   ├── main.c        # Wi-Fi, MQTT, FreeRTOS sensor task

│   └── CMakeLists.txt

├── dashboard/

│   └── dashboard.py  # Python real-time visualization

└── CMakeLists.txt

\## Build \& Flash



Requires ESP-IDF v5.5+. Configure Wi-Fi and MQTT broker IP in `main/main.c`, then build and flash via ESP-IDF Eclipse IDE or `idf.py build flash`.



\## Author



Boxuan Wang — M.Sc. Electronic Engineering, Politecnico di Torino

