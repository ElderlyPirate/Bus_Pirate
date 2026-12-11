# SPDX-License-Identifier: Apache-2.0
"""Exception hierarchy for the legacy bootloader migration tool."""


class MigrationError(Exception):
    """Base class for expected migration failures."""


class ImageError(MigrationError):
    """The updater image or manifest is malformed or does not match."""


class ManifestError(ImageError):
    """The build manifest is missing, stale or inconsistent."""


class TransportError(MigrationError):
    """The serial port could not be opened or used."""


class ProtocolError(MigrationError):
    """The legacy loader or the new loader rejected a frame."""


class ProtectedError(ProtocolError):
    """The legacy loader refused a write because it overlaps a protected page."""


class ChecksumError(ProtocolError):
    """The legacy loader reported a bad frame checksum."""


class VerificationError(MigrationError):
    """Post-migration verification failed or could not be performed."""
