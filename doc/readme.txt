Display MAX7219:
cs GPIO22

SPI (display):
clk GPIO18
mosi GPIO23

-----------------------------

Temperature and pressure BMP280:
address 0x76

Time DS3231 (using the DS1307-compatible time library):
address 0x68
INT/SQW GPIO13 (open-drain output; pull up to 3.3 V, not 5 V)
The DS3231 must have VCC power for SQW with the current configuration.
Startup logs report the control register or an I2C error; INTCN=0 and
RS2:RS1=00 select a 1 Hz square wave.

I2C (DS3231 and BMP280):
scl GPIO16
sda GPIO17

-----------------------------

BUTTON: GPIO25 pullup

-----------------------------

LIGHT SENSOR: GPIO36

-----------------------------

Home Assistant (REST):

Reserve a fixed DHCP address for ESPClock and add this to configuration.yaml
(replace 192.168.1.50 with the clock's address):

rest:
  - resource: http://192.168.1.50/api/telemetry
    scan_interval: 30
    sensor:
      - name: "ESPClock Temperature"
        unique_id: espclock2_temperature
        value_template: "{{ value_json.temperature }}"
        unit_of_measurement: "°C"
        device_class: temperature
        state_class: measurement
      - name: "ESPClock Pressure"
        unique_id: espclock2_pressure
        value_template: "{{ value_json.pressure }}"
        unit_of_measurement: "hPa"
        device_class: atmospheric_pressure
        state_class: measurement
      - name: "ESPClock Humidity"
        unique_id: espclock2_humidity
        value_template: "{{ value_json.humidity }}"
        unit_of_measurement: "%"
        device_class: humidity
        state_class: measurement

The /api/telemetry endpoint returns numeric temperature in Celsius, pressure
in hPa and relative humidity in percent. It returns HTTP 503 until telemetry
has been read successfully. Restart Home Assistant after updating the config.

Firmware updates:

The PlatformIO ESP32 build increments build_number.txt and injects it as
VERSION_BUILD, producing a major.minor.build firmware version.

The web interface checks https://github.com/meatdeath/EspClock2Binaries for
firmware folders named major.minor.build (for example 2.0.1). Each folder must
contain firmware.bin and littlefs.bin for ESP32. A newer version can be
installed from the update button in the web interface. The device downloads
both images over HTTPS, verifies the server certificate and installs the
LittleFS image before the firmware. Replacing LittleFS erases telemetry history
stored on the device. While the web interface is open, it checks for updates
once per minute to show status. Automatic installation can be enabled in the
Setup tab; the device then checks and installs updates once per minute even
when the web interface is closed. Automatic installation is disabled by
default.
