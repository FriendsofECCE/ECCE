#!/usr/bin/env python3
"""Exercise the probe's failure paths and a real default/keyword distinction."""
import contextlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

import codes
import inventory
import probe


class ProbeTest(unittest.TestCase):
    def setUp(self):
        self.code = next(c for c in codes.checkableCodes() if c.name == 'CP2K')
        self.key = 'ES.Runtype.GPW.Optimizer'
        self.offer = inventory.Offer(self.key)
        context = 'QS/GPW/Geometry'
        self.offer.add(['BFGS', 'LBFGS', 'LBFSG'], context, 'Optimizer', 'test')
        self.offer.samples[context] = {}
        (probe.REPO / '.test-cache').mkdir(exist_ok=True)

    def test_real_generator_and_typo(self):
        rows = probe.check(self.code, {self.key: self.offer})
        self.assertEqual([(r['value'], r['unmapped']) for r in rows],
                         [('BFGS', True), ('LBFGS', False), ('LBFSG', True)])

    def test_suite_rejects_typo_and_stale_allowance(self):
        import run_tests
        with mock.patch.object(run_tests.inventory, 'collect',
                               return_value=({self.key: self.offer}, [], set(), [])):
            with mock.patch.dict(run_tests.CASEDEFS.KNOWN_UNMAPPED,
                                 {(self.code.name, self.key): {'BFGS': 'default', 'LBFGS': 'deliberately stale'}}, clear=True):
                results = run_tests.Results()
                run_tests.checkCode(None, self.code, results)
                run_tests.checkStaleAllowlists(results, skipCodes={c.name for c in codes.checkableCodes()} - {self.code.name})
        self.assertTrue(any('LBFSG' in failure for failure in results.failures))
        self.assertTrue(any('stale KNOWN_UNMAPPED' in failure and 'LBFGS' in failure for failure in results.failures))
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(run_tests.report(results, False), 1)

    def test_stderr_and_fresh_directories(self):
        with tempfile.TemporaryDirectory(dir=probe.REPO / '.test-cache') as work:
            script = Path(work) / 'ai.fake'
            script.write_text('#!' + sys.executable + '\n'
                              'from pathlib import Path\nimport os, sys\n'
                              'assert Path.home() == Path.cwd()\n'
                              'assert os.environ["ECCE_REALUSERHOME"] == str(Path.cwd())\n'
                              'assert not Path("marker").exists()\nPath("marker").touch()\n'
                              'data = Path("x.param").read_text()\n'
                              'Path("deck.tpl").write_bytes(b"constant deck")\n'
                              'if "LBFGS" in data: sys.stderr.write("accepted\\n")\n')
            rows = probe.check(self.code, {self.key: self.offer}, script)
            self.assertEqual([r['unmapped'] for r in rows], [True, False, True])

    def test_failed_generator_is_not_unmapped(self):
        with tempfile.TemporaryDirectory(dir=probe.REPO / '.test-cache') as work:
            script = Path(work) / 'ai.fake'
            script.write_text('#!' + sys.executable + '\nraise SystemExit(9)\n')
            with self.assertRaisesRegex(RuntimeError, 'generator exited 9'):
                probe.check(self.code, {self.key: self.offer}, script)

    def test_empty_selection_fails(self):
        with self.assertRaisesRegex(RuntimeError, 'no dialog choices'):
            probe.check(self.code, {})
        with self.assertRaisesRegex(RuntimeError, 'no selected dialog choices'):
            probe.check(self.code, {self.key: self.offer}, only_value='absent')

    def test_missing_original_ref_fails(self):
        with mock.patch.dict(probe.PORTS, {}, clear=True):
            with self.assertRaisesRegex(RuntimeError, 'missing original-Perl port ref'):
                probe.original_script(self.code, probe.REPO / '.test-cache')


def check():
    result = unittest.TextTestRunner(verbosity=0).run(
        unittest.defaultTestLoader.loadTestsFromTestCase(ProbeTest))
    return result.wasSuccessful()


if __name__ == '__main__':
    unittest.main()
