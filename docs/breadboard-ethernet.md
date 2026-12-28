---
title: Breadboard: W5500 Ethernet module on an ESP32-S3 dev board
---

# Breadboard: W5500 Ethernet module on an ESP32-S3 dev board

This wires a W5500 SPI Ethernet module (WIZ850io, or the common blue or
black boards with an HR911105A RJ45 jack) to an ESP32-S3 DevKitC-1 (or
clone). The pins match `main/board_pins.h` and `main/eth.c`.

**Only for a W5500.** Modules with the same RJ45 jack also come with an
ENC28J60 chip: the firmware has no driver for it. Read the chip's marking
before wiring.

![Breadboard wiring: W5500 module to a DevKitC-1](images/breadboard-ethernet.png)

## Build setting

Turn on `CONFIG_ALLSTAR_ETH_POLL` (`idf.py menuconfig` > *AllStar node: dev
board testing* > *Ethernet without INT and RST lines*). On the PCB the
W5500 INT and RST lines use GPIO44 and GPIO43, but on a DevKitC those pins
go to the USB-UART chip, which would fight them. With the option on, the
firmware polls the W5500 every 10 ms and resets it in software. The
option is off by default; turn it off again for the PCB.

The firmware drives SCLK, MOSI and CS more softly than the chip's default, to
keep radio noise down. If the module is found but drops out over long jumper
wires, raise `CONFIG_ALLSTAR_ETH_SPI_DRIVE` (*AllStar node: radio emissions*)
from 1 to 2.

## Wiring

Module pin names vary, so match by signal (other common names in brackets).

| Module pin | Connect to | Notes |
|---|---|---|
| 3V3 (3.3V, V) | dev board 3V3 | Any 3.3 V pin on the module |
| GND | GND | All GND pins |
| MISO (SO, MI) | GPIO42 | |
| MOSI (SI, MO) | GPIO48 | DevKitC v1.0: the RGB LED is on this pin and may flicker with traffic |
| SCLK (SCK, CLK) | GPIO47 | 20 MHz |
| CS (SCS, SCSn, NSS) | GPIO3, plus 10k to 3V3 | The pull-up keeps the W5500 deselected at boot, as on the PCB |
| INT (INTn) | nothing | Polled instead |
| RST (RSTn, nRST) | 10k to 3V3 | Or straight to 3V3. Many modules have their own pull-up; the resistor does no harm |
| 5V | nothing | Only if the module has no 3.3 V input: then feed 5V from the dev board's 5V pin, and its regulator makes 3.3 V |

Keep the SPI wires short (under about 10 cm) with a GND wire alongside.
If you see SPI errors on a long breadboard run, that is the first thing
to shorten.

## Power

The W5500 draws about 130 mA with a 100 Mbit link (less at 10 Mbit). The
dev board's 3.3 V regulator handles that together with WiFi and the codec
modules when the board runs from a USB port.

## Test

1. Set Settings > Network > **Connection** to *Ethernet, with WiFi as
   backup* (the default is WiFi, which leaves the module unused).
2. Plug in a network cable with DHCP, flash, open the serial monitor.
   Expect `W5500 found, MAC ...` and then `link up`. "no Ethernet module
   found, using WiFi" means the SPI wiring, power or chip is wrong.
3. The link and activity LEDs on the jack light up, and the dashboard
   shows the Ethernet address.
4. Unplug the cable: the node falls back to WiFi.
