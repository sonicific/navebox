# $Id$
"""Check Makefile dispatch, build/run boundaries and matching app runtimes."""
#
# Copyright (C) 2026 Oracle and/or its affiliates.
#
# This file is part of VirtualBox base platform packages, as
# available from https://www.virtualbox.org.
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation, in version 3 of the
# License.
#
# This program is distributed in the hope that it will be useful, but
# WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
# General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, see <https://www.gnu.org/licenses>.
#
# SPDX-License-Identifier: GPL-3.0-only
#

from contextlib import ExitStack, redirect_stderr
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import app_runtime
import build


class CommandTests(unittest.TestCase):
    """Keep failed builds, missing runtimes and profile selection predictable."""

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='navebox commands ')
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.stack = ExitStack()
        self.addCleanup(self.stack.close)
        self.stack.enter_context(patch.object(build, 'ROOT', self.root))
        self.stack.enter_context(patch.object(build, 'os', SimpleNamespace(name='nt', cpu_count=lambda: 4)))

    def mock_pipeline(self):
        """Replace build side effects without replacing command sequencing."""
        data = {'local_config': self.root / 'release.kmk', 'debug_local_config': self.root / 'debug.kmk'}
        self.stack.enter_context(patch.object(build, 'load_settings', return_value=data))
        self.stack.enter_context(patch.object(build, 'required_files', return_value={}))
        self.stack.enter_context(patch.object(build, 'environment', return_value={'PATH': 'test tools'}))
        arguments = self.stack.enter_context(patch.object(build, 'build_arguments', return_value=['kmk']))
        compile_call = self.stack.enter_context(patch.object(build, 'run_logged'))
        deployment = self.stack.enter_context(patch.object(build, 'stage_qt'))
        launch = self.stack.enter_context(patch.object(build, 'launch_app', return_value=0))
        return data, arguments, compile_call, deployment, launch

    def test_dev_and_prod_use_matching_profiles_before_launch(self):
        for action, build_type in (('dev', 'debug'), ('prod', 'release')):
            with self.subTest(action=action), ExitStack() as scoped:
                data = {'local_config': self.root / 'release.kmk', 'debug_local_config': self.root / 'debug.kmk'}
                scoped.enter_context(patch.object(build, 'load_settings', return_value=data))
                scoped.enter_context(patch.object(build, 'required_files', return_value={}))
                scoped.enter_context(patch.object(build, 'environment', return_value={}))
                arguments = scoped.enter_context(patch.object(build, 'build_arguments', return_value=['kmk']))
                events = []
                scoped.enter_context(patch.object(build, 'run_logged', side_effect=lambda *args: events.append('build')))
                scoped.enter_context(patch.object(build, 'stage_qt', side_effect=lambda *args: events.append('deploy')))
                launch = scoped.enter_context(patch.object(build, 'launch_app',
                                                          side_effect=lambda *args: events.append('launch') or 0))
                self.assertEqual(build.main([action, '--jobs', '3']), 0)
                self.assertEqual(events, ['build', 'deploy', 'launch'])
                self.assertEqual(data['local_config'], self.root / (build_type + '.kmk'))
                self.assertEqual(arguments.call_args.args[-1], build_type)
                launch.assert_called_once_with(self.root, build_type)

    def test_failed_build_does_not_deploy_or_launch(self):
        data, arguments, compile_call, deployment, launch = self.mock_pipeline()
        compile_call.side_effect = RuntimeError('compiler failed')
        with self.assertRaisesRegex(RuntimeError, 'compiler failed'):
            build.main(['dev'])
        deployment.assert_not_called()
        launch.assert_not_called()

    def test_unchanged_runtime_is_not_rewritten(self):
        source, target = self.root / 'plugin-source.dll', self.root / 'plugin-target.dll'
        source.write_bytes(b'current runtime')
        target.write_bytes(source.read_bytes())
        with patch.object(build.shutil, 'copy2') as copy:
            build.stage_runtime_file(source, target)
        copy.assert_not_called()

    def test_changed_runtime_with_same_size_is_replaced(self):
        source, target = self.root / 'plugin-source.dll', self.root / 'nested/plugin-target.dll'
        source.write_bytes(b'version2')
        target.parent.mkdir()
        target.write_bytes(b'version1')
        build.stage_runtime_file(source, target)
        self.assertEqual(target.read_bytes(), source.read_bytes())

    def test_run_does_not_load_sdk_configuration(self):
        with patch.object(build, 'load_settings') as settings, \
                patch.object(build, 'launch_app', return_value=0) as launch:
            self.assertEqual(build.main(['run', '--build-type', 'debug']), 0)
        settings.assert_not_called()
        launch.assert_called_once_with(self.root, 'debug')

    def test_fixed_modes_reject_conflicting_build_types(self):
        for action, build_type in (('dev', 'release'), ('prod', 'debug'), ('package', 'debug'), ('release', 'debug')):
            with self.subTest(action=action), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                build.main([action, '--build-type', build_type])
            self.assertEqual(error.exception.code, 2)

    def test_runtime_must_be_complete_before_start(self):
        with patch.object(app_runtime.subprocess, 'Popen') as start:
            with self.assertRaisesRegex(ValueError, 'make build-dev'):
                app_runtime.launch_app(self.root, 'debug')
        start.assert_not_called()

    def test_runtime_launch_preserves_profile_and_uses_matching_dll_path(self):
        binary = self.root / 'out/win.amd64/debug/bin'
        for name in ('Navebox.exe', 'NaveboxVM.exe', 'UICommon.dll', 'VBoxRT.dll',
                     'VBoxC.dll', 'VBoxSVC.exe', 'platforms/qwindows.dll'):
            path = binary / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        with patch.dict(os.environ, {'VBOX_USER_HOME': 'private profile', 'PATH': 'original tools'}), \
                patch.object(app_runtime.subprocess, 'Popen') as start:
            self.assertEqual(app_runtime.launch_app(self.root, 'debug'), 0)
            arguments, keywords = start.call_args
            self.assertEqual(arguments[0], [str(binary / 'Navebox.exe')])
            self.assertEqual(keywords['cwd'], binary)
            self.assertEqual(keywords['env']['VBOX_USER_HOME'], 'private profile')
            self.assertEqual(keywords['env']['PATH'], str(binary) + os.pathsep + 'original tools')
            self.assertEqual(os.environ['PATH'], 'original tools')
            if os.name == 'nt':
                self.assertTrue(keywords['startupinfo'].dwFlags & subprocess.STARTF_USESHOWWINDOW)
                self.assertEqual(keywords['startupinfo'].wShowWindow, 1)
            self.assertNotIn('shell', keywords)


@unittest.skipUnless(shutil.which('make'), 'GNU Make is not available')
class MakefileTests(unittest.TestCase):
    """Execute recipes with an argument recorder instead of a real build."""

    def test_targets_preserve_config_paths_and_dispatch(self):
        root = Path(__file__).resolve().parents[2]
        with tempfile.TemporaryDirectory(prefix='navebox make ') as temporary:
            work = Path(temporary)
            recorder = work / 'record.py'
            output = work / 'arguments.json'
            recorder.write_text('import json, os, sys\n'
                                'with open(os.environ["NAVEBOX_MAKE_TEST_OUTPUT"], "w") as stream:\n'
                                '    json.dump(sys.argv[1:], stream)\n', encoding='utf-8')
            env = dict(os.environ, NAVEBOX_MAKE_TEST_OUTPUT=str(output))
            targets = {'dev': ['dev'], 'prod': ['prod'], 'build': ['compile', '--build-type', 'release'],
                       'build-dev': ['compile', '--build-type', 'debug'], 'doctor': ['doctor'], 'check': ['check'],
                       'package': ['package'], 'release': ['release'],
                       'run-dev': ['run', '--build-type', 'debug'], 'run-prod': ['run', '--build-type', 'release']}
            config = str(work / 'config with spaces.json')
            for target, expected in targets.items():
                with self.subTest(target=target):
                    subprocess.run([shutil.which('make'), '-f', 'Makefile', target,
                                    f'VBOX_PYTHON="{sys.executable}" "{recorder}"',
                                    'VBOX_BUILD_CONFIG=' + config, 'VBOX_JOBS=3'],
                                   cwd=root, env=env, check=True, capture_output=True, text=True)
                    arguments = json.loads(output.read_text(encoding='utf-8'))
                    suffix = [] if target.startswith('run-') else ['--config', config, '--jobs', '3']
                    self.assertEqual(arguments, ['tools/navebox/build.py', *expected, *suffix])


if __name__ == '__main__':
    unittest.main(verbosity=2)
