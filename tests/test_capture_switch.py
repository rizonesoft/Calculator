"""The local window walk sends nothing that takes the real mouse pointer of the computer it runs on."""
from pathlib import Path
import re
import unittest
from unittest import mock

import capture_switch as walk

TESTS = Path(walk.__file__).resolve().parent


class Harmless(unittest.TestCase):
    def test_move_and_size_are_refused_before_they_are_sent(self):
        # The refused SC_MOVE and SC_SIZE. real pointer: hosted
        refused = [(0x112, 0xf010), (0x112, 0xf012), (0x112, 0xf000), (0x112, 0xf008),
                   *((message, ord(key)) for message in (0x100, 0x102, 0x104, 0x106) for key in 'MSms'),
                   *((0xa1, part) for part in (2, 4, *range(10, 18)))]
        with mock.patch.object(walk.ct, 'windll', create=True) as windll:
            for act in (walk.post, walk.send):
                for message, key in refused:
                    with self.subTest(message=hex(message), key=hex(key)), self.assertRaises(PermissionError):
                        act(1, message, key, 0)
            self.assertEqual(windll.mock_calls, [])
            walk.post(1, 0x104, 32, 0)  # Alt+Space only opens the menu.
            walk.send(1, 0x112, 0xf020, 0)  # SC_MINIMIZE
            self.assertEqual(len(windll.mock_calls), 2)

    def test_every_message_goes_through_the_refusal(self):
        text = (TESTS / 'capture_switch.py').read_text(encoding='utf-8')
        self.assertEqual(re.findall(r'(\w*Message\w*)\(window, (.{10})', text),
                         [('PostMessageW', '*harmless('), ('SendMessageW', '*harmless(')])
        self.assertNotRegex(text, r'SendInput|mouse_event|keybd_event|SetCursorPos|InjectSynthetic|InjectTouch')


if __name__ == '__main__':
    unittest.main()
