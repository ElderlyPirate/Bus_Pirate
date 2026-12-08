# CMSIS-DAP — licensing and attribution

Part of the CMSIS-DAP documentation set.  This page summarises the terms that
apply to the probe.  It is not legal advice; the per-file notices and the
repository licence files are authoritative.

## The three layers

| Layer | Licence | Notes |
|---|---|---|
| Bus Pirate SWD port, USB/build integration, host checks | Apache-2.0 | the Bus Pirate-authored work for this personality |
| imported Free-DAP core | BSD-3-Clause | Copyright Alex Taradov; imported unmodified |
| existing Bus Pirate components | their own terms | not relicensed by this personality |

## Bus Pirate-authored work

The SWD physical layer, the CMSIS-DAP wrapper, the atomic command support, the
SWO command surface and capture, the USB bulk transport, the entry
integration and the CMSIS-DAP/SWD host checks are Apache-2.0.  The `0x0A`
entry and the feature-switch integration added to existing Bus Pirate files
are Apache-2.0; those files keep their own file-level terms for the inherited
material.

## Imported Free-DAP

The imported Free-DAP core is BSD-3-Clause.  It keeps Alex Taradov's
copyright notice and the BSD three-clause text.  The Bus Pirate port supplies
the configuration and the SWD physical layer; the imported core is not edited,
so a future upstream update stays a straight copy.

## Existing components

The combined image is **not uniformly Apache-2.0**.  Existing components keep
their own terms, including:

| Component | Terms |
|---|---|
| AVRISP-MKII / LUFA-derived code | MIT-style permissive; see [the AVRISP licence page](../avrisp/license.md) |
| Bus Pirate v4 USB stack | CC BY 3.0, per its file headers |
| Bus Pirate base firmware | CC0 where noted in the file headers |
| v3/v4 bootloaders | GPL; separate images, not part of this personality |

## Distribution

If you redistribute a combined image, keep the notices for every component.
The repository [NOTICE](../../../NOTICE), [COMBINED.md](../../../COMBINED.md)
and the per-file SPDX headers are the authoritative record; this page does not
replace them.

## Related docs

- [the AVRISP licence page](../avrisp/license.md) — the sibling v4
  personality's imported component.
- [docs/SPEC.md](../../SPEC.md) — the capability index.
