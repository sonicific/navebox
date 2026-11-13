# $Id$
"""Launch matching Navebox build output without changing host configuration."""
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

import os
import subprocess


def launch_app(root, build_type):
    """Start the selected output with its own working directory and DLL path."""
    if build_type not in ('debug', 'release'):
        raise ValueError('App build type must be debug or release.')
    binary = root / 'out/win.amd64' / build_type / 'bin'
    required = ('Navebox.exe', 'NaveboxVM.exe', 'UICommon.dll', 'VBoxRT.dll',
                'VBoxC.dll', 'VBoxSVC.exe', 'platforms/qwindows.dll')
    missing = [str(binary / name) for name in required if not (binary / name).is_file()]
    if missing:
        target = 'build-dev' if build_type == 'debug' else 'build'
        raise ValueError(f'Incomplete {build_type} runtime. Run make {target} first. Missing:\n'
                         + '\n'.join(missing))
    env = os.environ.copy()
    env['PATH'] = str(binary) + os.pathsep + env.get('PATH', '')
    startup = None
    if os.name == 'nt':
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = 1  # SW_SHOWNORMAL, including when the build shell is hidden.
    process = subprocess.Popen([str(binary / 'Navebox.exe')], cwd=binary, env=env, startupinfo=startup)
    print(f'Started Navebox {build_type} (PID {process.pid}): {binary / "Navebox.exe"}')
    return 0
