ESP32 + BME280 + MQTT Example
This project demonstrates how to interface the BME280 sensor with the ESP32 over I2C, read temperature, humidity, and pressure data, and publish this data to an MQTT broker using the ESP-IDF framework.

Hardware Used
-------------
- ESP32 Dev Module
- BME280 Sensor (I2C Interface)
- MQTT Broker (e.g., Eclipse Mosquitto)
- Wi-Fi Network

Connections
-----------
- BME280 VCC  -> 3.3V
- BME280 GND  -> GND
- BME280 SDA  -> GPIO 22
- BME280 SCL  -> GPIO 21

Wi-Fi Credentials
-----------------
Set your Wi-Fi SSID and password in the code:

    #define WIFI_SSID "your_ssid"
    #define WIFI_PASS "your_password"

MQTT Broker
-----------
You can use a public broker like:

    mqtt://mqtt.eclipseprojects.io

Or configure your own MQTT broker.

MQTT Topics
-----------
The ESP32 publishes sensor readings to these topics:

- Temperature: `esp32/bme280/temperature`
- Humidity:    `esp32/bme280/humidity`
- Pressure:    `esp32/bme280/pressure`

Project Structure
-----------------
1. I2C Initialization**: Configures ESP32 as an I2C master to communicate with the BME280 sensor.
2. BME280 Communication**: Implements read/write/delay functions for BME280 over I2C.
3. MQTT Initialization**: Connects to the MQTT broker and registers an event handler.
4. Publisher Task:
   - Initializes BME280.
   - Configures sensor parameters.
   - Reads sensor data every 5 seconds.
   - Publishes data to MQTT topics.

Usage
-----
1. Flash the code to your ESP32 using ESP-IDF.
2. Connect to your Wi-Fi network.
3. Monitor logs using idf.py monitor.
4. Subscribe to the MQTT topics using any MQTT client (like MQTTX, Mosquitto, etc.) to see the published sensor data.


