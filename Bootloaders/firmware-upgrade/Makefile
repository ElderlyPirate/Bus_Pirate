# SPDX-License-Identifier: Apache-2.0
# Build the firmware-upgrade package: current loaders, updater apps, host tests.
XC16 ?= xc16-
PYTHON ?= python

.PHONY: all loaders updaters test clean

all: updaters

loaders:
	$(MAKE) -C ../ v3 v4 "XC16=$(XC16)"

updaters: loaders
	$(MAKE) -C updaters/v3 "XC16=$(XC16)"
	$(MAKE) -C updaters/v4 "XC16=$(XC16)"

test: updaters
	$(MAKE) -C host test "PYTHON=$(PYTHON)"
	$(PYTHON) updaters/v3/tests/test_firmware.py

clean:
	$(MAKE) -C updaters/v3 clean
	$(MAKE) -C updaters/v4 clean
