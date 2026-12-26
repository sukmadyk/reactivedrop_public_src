<#
.SYNOPSIS
Builds client.dll and server.dll and copies them to a test copy of the game.

.DESCRIPTION
Both projects are built at the same time. Split-screen is enabled in rd_release_flags.h, and -FlagOff disables it on
the compiler command line. Each variant has its own intermediate directory, so switching
between them does not mix object files.

.EXAMPLE
utils/splitscreen_build.ps1 -GameDir M:\rd-split-test
#>
[CmdletBinding()]
param(
	[string]$GameDir = $env:RD_SPLIT_TEST_DIR,
	[string]$Configuration = 'Release',
	# Build without RD_SPLITSCREEN_ENABLED.
	[switch]$FlagOff,
	# Use whole program optimization, as release builds do. Links slowly, and needs the same compiler version that
	# built the static libraries in the repository (vpx_mt.lib).
	[switch]$WholeProgram,
	# Compiler processes per project.
	[int]$Jobs = [Math]::Max( 1, [int]( [Environment]::ProcessorCount * 5 / 12 ) )
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent

if ( !$GameDir ) { throw 'Pass -GameDir or set RD_SPLIT_TEST_DIR.' }
if ( !( Test-Path "$GameDir\reactivedrop\bin" ) ) { throw "Not a copy of the game: $GameDir" }
if ( $GameDir -match '[\\/]steamapps[\\/]' ) { throw "Refusing to modify a Steam installation: $GameDir" }

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -prerelease -version '[18.0,' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if ( !$msbuild ) { throw 'MSBuild from Visual Studio 2026 was not found.' }

$variant = if ( $FlagOff ) { 'nosplit' } else { 'split' }
if ( $WholeProgram ) { $variant += '_wpo' }
$intDir = "${Configuration}_swarm\$variant\"

# The source needs a newer steam_api.dll than some released versions of the game have.
$defines = @()
if ( $FlagOff ) { $defines += '/DRD_SPLITSCREEN_DISABLED' }
$steamApi = [Text.Encoding]::ASCII.GetString( [IO.File]::ReadAllBytes( "$GameDir\bin\steam_api.dll" ) )
if ( !$steamApi.Contains( 'SteamInternal_GameServer_Init_V2' ) )
{
	$defines += '/DRD_OLD_STEAMAPI'
	Write-Output 'The game has an older steam_api.dll: building with RD_OLD_STEAMAPI.'
}

$projects = @(
	@{ Name = 'client'; Path = "$repo\src\game\client\swarm_sdk_client.vcxproj" }
	@{ Name = 'server'; Path = "$repo\src\game\server\swarm_sdk_server.vcxproj" }
)

$oldCL = $env:CL
$old_CL_ = $env:_CL_
try
{
	$env:CL = "$defines $oldCL".Trim()
	if ( !$WholeProgram ) { $env:_CL_ = "$old_CL_ /GL-" }

	foreach ( $p in $projects )
	{
		$dir = Split-Path $p.Path -Parent
		$p.Out = Join-Path $dir $intDir
		New-Item -ItemType Directory -Force $p.Out | Out-Null
		$p.Log = Join-Path $p.Out 'build.log'
		# A trailing backslash would escape the closing quote, so these paths are passed unquoted.
		$buildArgs = "`"$($p.Path)`"", '-nologo', '-v:minimal', '-clp:Summary', '-nr:false', "-p:Configuration=$Configuration", '-p:Platform=Win32', "-p:IntDir=$intDir", "-p:OutDir=$intDir", "-p:CL_MPCount=$Jobs", '-p:PostBuildEventUseInBuild=false'
		$p.Process = Start-Process $msbuild -ArgumentList $buildArgs -WorkingDirectory $dir -RedirectStandardOutput $p.Log -NoNewWindow -PassThru
		$null = $p.Process.Handle # keeps ExitCode available after the process ends
		$p.Process.PriorityClass = 'BelowNormal'
	}
	foreach ( $p in $projects ) { $p.Process.WaitForExit() }
}
finally
{
	$env:CL = $oldCL
	$env:_CL_ = $old_CL_
}

$failed = $false
foreach ( $p in $projects )
{
	$errors = @( Select-String -Path $p.Log -Pattern '(: |^)(fatal )?error ' | ForEach-Object { $_.Line.Trim() } | Select-Object -Unique )
	Write-Output "$($p.Name): $( if ( $p.Process.ExitCode ) { 'FAILED' } else { 'ok' } ), $($errors.Count) Error(s), $( [int]( $p.Process.ExitTime - $p.Process.StartTime ).TotalSeconds ) s, log: $($p.Log)"
	$errors | Select-Object -First 20 | Write-Output
	if ( $p.Process.ExitCode ) { $failed = $true }
}
if ( $failed ) { exit 1 }

foreach ( $p in $projects )
{
	Copy-Item "$($p.Out)$($p.Name).dll", "$($p.Out)$($p.Name).pdb" "$GameDir\reactivedrop\bin\"
}

# Game files that differ from the upstream branch.
Push-Location $repo
try
{
	$base = git merge-base HEAD upstream/reactivedrop_beta
	$paths = 'reactivedrop/resource', 'reactivedrop/scripts'
	$resources = @( git diff --name-only --diff-filter=d $base -- $paths ) + @( git ls-files --others --exclude-standard -- $paths )
	foreach ( $file in $resources )
	{
		$target = Join-Path $GameDir $file
		New-Item -ItemType Directory -Force ( Split-Path $target -Parent ) | Out-Null
		Copy-Item $file $target
	}
}
finally
{
	Pop-Location
}
Write-Output "Copied to $GameDir ($variant, $($resources.Count) resource file(s))"
exit 0
