<!-- SPDX-License-Identifier: Apache-2.0 -->
# Required Licensing

This package is not uniformly Apache-2.0. Embedded images retain their own terms.

| Component | Terms |
| --- | --- |
| Python host, host tests, image-generation scripts | Original Apache-2.0 code. The host implements protocol facts independently and does not import GPL host code. See `../../LICENSES/Apache-2.0.txt`. |
| V3 updater | GPL-3.0-or-later as a combined work, including its embedded P24QP loader. The updater's new code is offered under the same terms. See `../v3/COPYING.txt` and `../NOTICE`. |
| V4 updater | New updater code is Apache-2.0. Its embedded DFU loader includes CC0-1.0 board material, CC-BY-3.0 Honken/JTR USB material and Apache-2.0 contributions. Preserve `../v4/COPYING-USB.txt` and `../NOTICE` with distributions. |
| Linker scripts and linked XC16 support | Preserve the Microchip notices in the scripts and the terms of actual compiler/runtime objects; the package does not certify every binary redistribution right. |
| Owner-supplied application images | Remain under their own terms; migration does not relicense application code. |

The image generator records the production loader HEX SHA-256 and embedded CRC
in build manifests. Generated arrays are data from those images, not newly
Apache-licensed firmware. V3 GPL code/images must not be copied into the
Apache-only host or V4 implementation.
