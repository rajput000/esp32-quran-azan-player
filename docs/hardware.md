# Hardware and pins

Board: Waveshare ESP32-S3-ePaper-1.54 (V2). Pin numbers are GPIO numbers.

## E-paper screen (200 x 200)

| Signal | GPIO |
| --- | --- |
| Power (active low) | 6 |
| BUSY | 8 |
| RST | 9 |
| DC | 10 |
| CS | 11 |
| SCK | 12 |
| MOSI | 13 |

## Audio (ES8311 codec)

| Signal | GPIO |
| --- | --- |
| Codec power rail (active low) | 42 |
| Amplifier enable | 46 |
| I2C SDA / SCL | 47 / 48 |
| I2S MCLK | 14 |
| I2S BCLK | 15 |
| I2S WS | 38 |
| I2S DOUT | 45 |

The ES8311 I2C address is `0x18`.

## Buttons, power and other

| Function | GPIO |
| --- | --- |
| BOOT button | 0 |
| PWR button | 18 |
| Battery hold (keep HIGH) | 17 |
| Battery voltage (ADC) | 4 |
| LED | 3 |

## SD card (1-bit SD_MMC)

| Signal | GPIO |
| --- | --- |
| CLK | 39 |
| CMD | 41 |
| D0 | 40 |

## Sensor

SHTC3 temperature and humidity sensor at I2C address `0x70`.
