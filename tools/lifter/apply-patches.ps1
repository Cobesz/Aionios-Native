# SPDX-License-Identifier: GPL-3.0-or-later
# Apply this project's patches to the recompiler checkout (third_party/nxrecomp).
#
#   pwsh -File tools/lifter/apply-patches.ps1            # apply what is missing, idempotent
#   pwsh -File tools/lifter/apply-patches.ps1 -Check     # report only, exit 1 if something is missing
#
# Why patches and not a fork: third_party/nxrecomp is a git-ignored checkout of the upstream recompiler at the
# commit the build needs (e7a5a54, see docs/BUILD.md section 2). This project carries changes to it - the retail
# 3.0.1 instruction families and the local build setup - and before these files existed they
# lived only in that checkout and were shipped by repacking the release tarball. As patches they are reviewable,
# diffable and reproducible, and adding the next one (register localization) is a normal pull request.
param(
    [string]$Nx = "",
    [switch]$Check
)
$ErrorActionPreference = "Stop"
# The patch application lives in apply_patches.py so Windows, Linux and the release build use the same code and a
# checkout without .git applies the diffs too (git apply in a subdirectory skipped paths that were git-ignored).
$py = if ($env:XC2_PYTHON) { $env:XC2_PYTHON } else { "python" }
$argList = @((Join-Path $PSScriptRoot "apply_patches.py"))
if ($Nx) { $argList += @("--nx", $Nx) }
if ($Check) { $argList += "--check" }
& $py @argList
$rc = $LASTEXITCODE
if ($rc -ne 0) { exit $rc }
