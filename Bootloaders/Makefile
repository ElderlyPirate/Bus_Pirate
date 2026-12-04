# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
#
# Original #214 bootloader build support. Native host tests do not open
# serial ports or program hardware. See NOTICE and
# ../LICENSES/Apache-2.0.txt for terms and provenance.
XC16 ?= xc16-
PYTHON ?= python
.PHONY: all v3 v4 test clean
all: v3 v4
v3 v4:
	$(MAKE) -C $@ "XC16=$(XC16)"
test:
	$(PYTHON) -m unittest discover -s tests -v
clean:
	$(MAKE) -C v3 clean
	$(MAKE) -C v4 clean
