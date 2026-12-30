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
