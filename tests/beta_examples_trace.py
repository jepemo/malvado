#!/usr/bin/env python3
"""Check that the lesson trace verifier rejects extra trace entries."""
# Malvado 2; SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import sys
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from test_beta_examples import check_trace, TRACES


class TraceTests(unittest.TestCase):
    def test_diagnostics_do_not_count_as_window_trace(self):
        check_trace('window: 320x240\nwindow state: normal\nwindow: 640x360\n',
                    TRACES['window-resize'])

    def test_extra_entries_are_rejected(self):
        for topic, extra in [('window-resize', 'window: 500x400'),
                             ('processes', 'first: 99')]:
            with self.subTest(topic=topic), self.assertRaises(RuntimeError):
                expected = TRACES[topic]
                check_trace('\n'.join([expected[0], extra, *expected[1:]]), expected)


if __name__ == '__main__':
    unittest.main()
