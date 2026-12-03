#!/usr/bin/env python3
"""Small independent checks on the shared dictionary and tag contract."""
import os
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts/parsers'))
from ai_common import Generator, GeneratorError


class Engine(Generator):
    def Block(self, *args):
        self.output.write(b'raw\xff\n')
        self.line = b''
        return b''

    def Empty(self, *args):
        return b''

    def Drop(self, *args):
        self.line = b''
        return b''

    def Fail(self, *args):
        self.error(b'bad setting')

    def Parent(self, *args):
        return b'resolved'

    def Fallback(self, *args):
        return None


class CommonTest(unittest.TestCase):
    def test_dictionary(self):
        g = Generator('test')
        g.read_dict(b' A.B.C : \xff\xc2\xa0 ! note\nother: one:ignored\nempty:\n B.C: later\n')
        self.assertEqual(g.d, {b'A.B.C': b'\xff\xc2\xa0', b'B.C': b'later', b'C': b'later', b'other': b'one', b'empty': b''})

    def test_resolver_error(self):
        old = os.getcwd()
        with tempfile.TemporaryDirectory() as tmp:
            try:
                os.chdir(tmp)
                with self.assertRaises(GeneratorError) as error:
                    Engine('test').modify(b'##Fail##\n')
                self.assertEqual(error.exception.message, b'ai.test error: bad setting\n')
            finally:
                os.chdir(old)

    def test_undefined_fallback(self):
        g = Engine('test')
        g.d[b'Fallback'] = b'raw\xff'
        old = os.getcwd()
        with tempfile.TemporaryDirectory() as tmp:
            try:
                os.chdir(tmp)
                g.modify(b'##Fallback.Child##\n##Fallback##\n')
                self.assertEqual(Path('tmpfile').read_bytes(), b'raw\xff\nraw\xff\n')
            finally:
                os.chdir(old)

    def test_template(self):
        g = Engine('test')
        g.d = {b'raw': b'\xff', b'other': b'two'}
        old = os.getcwd()
        with tempfile.TemporaryDirectory() as tmp:
            try:
                os.chdir(tmp)
                g.modify(b'a ##raw## ##other##\n##Parent.Child##\n##Block##\n##Empty##\n##Drop##\n##missing##\nlast')
                self.assertEqual(Path('tmpfile').read_bytes(), b'a \xff ##other##\nresolved\nraw\xff\n##Empty##\nlast')
            finally:
                os.chdir(old)


if __name__ == '__main__':
    unittest.main()
