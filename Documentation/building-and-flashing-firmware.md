# Prerequisites

Before we can build the firmware, we need to download and install XC16 and MPLAB-X, the toolchain and IDE used to compile firmware for the Bus Pirate's PIC24 microcontroller. 

## XC16

XC16 is freely available from [Microchip's website](http://www.microchip.com/mplab/compilers).  Open the page, Scroll down, Click on the Downloads tab, and download **XC16** (not XC8 or XC32) for your platform.

On Linux, you may have to make the file executable and run it from the command line

```bash
chmod +x xc16-*.run
./xc16-*.run
```

Follow the prompts and select the option to Add XC16 to the PATH environment variable.  If you accidentally forget to select said option, you can let the IDE know where the toolchain is located.  Keep in mind that right before the end of the installation you will be prompted to choose a particular edition of the toolchain - select the **free** edition, unless you happen to have a licence for the compiler itself.

## MPLAB-X

MPLAB-X is freely available from [Microchip's website](http://www.microchip.com/mplab/mplab-x-ide) as well.  Open the page, Scroll down, Click on the Downloads tab, and download MPLAB-X for your platform.

On Linux, you have to un-tar the installation script and make it executable before you can run it

```bash
tar xf MPLABX-*.tar
chmod +x MPLABX-*.sh 
./MPLABX-*.sh
```

Follow the prompts to install MPLAB-X.

# Configuration

If you selected to add the XC16 toolchain to your PATH variable you can safely skip this step.

Open the preferences dialog, click on the Embedded icon, then open the Build Tools tab.  Click on the Scan for Build Tools button and make sure it automatically adds a toolchain to your IDE.  If it doesn't then you have to click on the Add button and navigate to the root directory of your XC16 installation, then click OK.

# Building

Open MPLAB-X.

Click File &rarr; Open Project and navigate to `Bus_Pirate/Firmware/busPirate.X`.

Select `BusPirate_v3` or `BusPirate_v4` from the dropdown menu in the toolbar.

Click the hammer in the toolbar.

The firmware will be saved in `/Firmware/busPirate.X/dist/BusPirate_v3/production/busPirate.X.production.hex` or `/Firmware/busPirate.X/dist/BusPirate_v4/production/busPirate.X.production.hex`, depending on which hardware version you chose to build the firmware for.

## Building Loaders

The maintained loader tree and build entry point are
[Bootloaders/README.md](../Bootloaders/README.md). Build the production images
with `make -C Bootloaders`, then run `make -C Bootloaders test` before hardware
access. Images and maps are under `Bootloaders/v3/build/` and
`Bootloaders/v4/build/`; MPLAB X source lists live beside each loader.

# Flashing Applications

Loader 5.0 uses two different transports:

* [V3 AN1157/P24QP](../Bootloaders/v3/host/README.md): the historical Python
  host ported to Python 3, with host-side YAML metadata.
* [V4 USB DFU 1.1](../Bootloaders/v4/README.md): convert the application HEX
  with `Bootloaders/host/dfu_image.py`, then use standard `dfu-util` block
  download and raw upload/readback on Windows or Linux.

Follow the board-specific guide, including its qualification limits. Do not
use superseded host binaries, old source paths, or treat a reported update
failure as success. The application partition and `$` signature-based entry
remain unchanged; the V4 loader is a DFU USB device, not a COM port.

Installing these loaders initially requires ICSP, not an old-loader software
upgrade. Preserve a fresh full target image/hash and recovery method first.
Follow the programmer's power/voltage and pin-1 instructions; do not assume a
programmer should power an already USB-powered target. **Never run ICSP with
the PGC/PGD entry jumper fitted.** Power loss while page zero is erased can
still require ICSP recovery on either fixed layout.
