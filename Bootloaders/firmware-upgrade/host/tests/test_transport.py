# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import unittest
import sys
from types import SimpleNamespace
from unittest.mock import Mock, patch

from bp_bootloader_migrate.errors import TransportError
from bp_bootloader_migrate.transport import SerialTransport


class TransportTests(unittest.TestCase):
    def test_short_write_is_not_reported_as_a_complete_command(self):
        factory = Mock()
        serial = SimpleNamespace(Serial=factory, EIGHTBITS=8, PARITY_NONE="N", STOPBITS_ONE=1)
        with patch.dict(sys.modules, {"serial": serial}):
            factory.return_value.write.return_value = 1
            with SerialTransport("FAKE") as transport:
                with self.assertRaisesRegex(TransportError, "short serial write"):
                    transport.write(b"123")
            factory.return_value.flush.assert_not_called()
            factory.return_value.close.assert_called_once()
            self.assertEqual(factory.call_args.kwargs["bytesize"], 8)
            self.assertFalse(factory.call_args.kwargs["xonxoff"])


if __name__ == "__main__":
    unittest.main()
