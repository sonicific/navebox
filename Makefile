# $Id$
## @file
# Navebox developer shortcuts for GNU Make; product builds still use kBuild.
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

.DEFAULT_GOAL := help

VBOX_PYTHON ?= python
VBOX_BUILD_CONFIG ?= navebox-build.local.json
VBOX_JOBS ?= 8
VBOX_BUILD_OPTIONS = --config "$(VBOX_BUILD_CONFIG)" --jobs "$(VBOX_JOBS)"

.PHONY: help dev prod build build-dev run-dev run-prod doctor check package release

help:
	@echo make dev        - Build debug, deploy Qt and launch Navebox
	@echo make prod       - Build release, deploy Qt and launch Navebox
	@echo make build      - Build release and deploy Qt
	@echo make build-dev  - Build debug and deploy Qt
	@echo make run-dev    - Launch existing debug output
	@echo make run-prod   - Launch existing release output
	@echo make doctor     - Check Windows toolchain and packaging prerequisites
	@echo make check      - Run checks without SDKs or a running VM
	@echo make package    - Package existing release output
	@echo make release    - Build, package and verify release artifacts
	@echo Options: VBOX_JOBS=8 VBOX_BUILD_CONFIG=navebox-build.local.json VBOX_PYTHON=python

dev prod doctor check package release:
	$(VBOX_PYTHON) tools/navebox/build.py $@ $(VBOX_BUILD_OPTIONS)

build:
	$(VBOX_PYTHON) tools/navebox/build.py compile --build-type release $(VBOX_BUILD_OPTIONS)

build-dev:
	$(VBOX_PYTHON) tools/navebox/build.py compile --build-type debug $(VBOX_BUILD_OPTIONS)

run-dev:
	$(VBOX_PYTHON) tools/navebox/build.py run --build-type debug

run-prod:
	$(VBOX_PYTHON) tools/navebox/build.py run --build-type release
