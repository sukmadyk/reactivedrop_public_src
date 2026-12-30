<#
.SYNOPSIS
Runs split-screen checks in a test copy of the game.

.DESCRIPTION
Starts the game with rd_ss_autotest and waits for the results in console.log. Checks that need the same map and
number of players share one run of the game. Exit codes: 0 all checks passed, 1 a check failed, 2 no result.

.EXAMPLE
utils/splitscreen_test.ps1 -Check aim
#>
[CmdletBinding()]
param(
	[string]$GameDir = $env:RD_SPLIT_TEST_DIR,
	[Parameter( Mandatory )][string[]]$Check,
	[int]$TimeoutSeconds = 180,
	[string]$Language,
	[int]$Width = 1280,
	[int]$Height = 720
)

$ErrorActionPreference = 'Stop'

# Name, number of local players, map, how the game is started (menu: the check finds the way through the main menu). ShouldFail: result expected with -Check all.
# Server: the server has to report a result too, not only the client. BlackSides: with 3 players, the screenshot has to be black next to the upper one.
$Checks = @(
	@{ Name = 'selftest_pass'; Server = $true; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'selftest_fail'; Server = $true; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'map'; ShouldFail = $true }
	@{ Name = 'bounds'; Server = $true; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'badcommands'; Server = $true; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'rumble'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'guestdata'; Server = $true; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'mouse'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'mouse_split'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'gamepad'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'aim'; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'autoaim'; Server = $true; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'farenemies'; Server = $true; Players = 4; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'view'; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'focus'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'briefing'; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'layout'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'layout_hud'; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'sounds'; Server = $true; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'windows'; Players = 3; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'shiftstep'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'aimstep'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'tooltips'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'sticks'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	# these two need a real controller and the window of the game in front, otherwise they are skipped
	@{ Name = 'hints'; Server = $true; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'pad_layout'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'guestpda'; Server = $true; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'hackboth'; Server = $true; Players = 2; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'hacking'; Server = $true; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	# ends the mission, so it has to stay behind the other checks with the same number of players
	@{ Name = 'results'; Server = $true; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'fade'; Server = $true; Players = 2; Map = 'asi-jac2-deima'; Start = 'map' }
	# localcoop and offline start a session from the main menu
	@{ Name = 'solo'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'offline' }
	@{ Name = 'session'; Server = $true; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'prompt_full'; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'guests'; Server = $true; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'guestnames'; Server = $true; Players = 4; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'assign'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'prompt_join'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'join'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'makeroom'; Server = $true; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'joinmission'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'latepad'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'leavehud'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'prompt_bot'; Players = 1; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'leave'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'prompt_leave'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'prompt_lost'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'pause'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'lost'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'reconnect'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'samepad'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'firstpad'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'padlist'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'lostpadtwice'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'promotion'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'padready'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'lostinbriefing'; Players = 2; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'forceready'; Server = $true; Players = 2; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'pickweapon'; Players = 4; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'pickmark'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'pickmenu'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'picksection'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'pickreopen'; Players = 4; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	# players join and leave in the next ones
	@{ Name = 'leavesounds'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'leavewindows'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'keepselection'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'nocommander'; Server = $true; Players = 1; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'resultsleave'; Server = $true; Players = 2; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'leavemission'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'leavecrouched'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'confirmleave'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'waitmenu'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'latereturn'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'prompt_nobot'; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	# ends the mission
	@{ Name = 'scores'; Server = $true; Players = 2; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'sides'; Players = 3; Alone = $true; BlackSides = $true; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'sides_join'; Players = 2; Alone = $true; BlackSides = $true; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'rejoin'; Players = 3; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	@{ Name = 'nextmission'; Players = 3; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	# goes to the second mission of the campaign
	@{ Name = 'campaign'; Server = $true; Players = 3; Alone = $true; BlackSides = $true; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
	# from the button in the main menu to the briefing
	@{ Name = 'menu_mouse'; Players = 1; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'menu mouse' }
	@{ Name = 'menu_pad'; Players = 1; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'menu pad' }
	@{ Name = 'menu_legacy'; Players = 1; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'menu legacy' }
	# a game for more players that isn't local co-op
	@{ Name = 'multiplayer'; Players = 1; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	# performance, not part of all. The window of the game has to be in front. Use with -Width 1920 -Height 1080.
	@{ Name = 'perf1'; Players = 1; Manual = $true; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'perf2'; Players = 2; Manual = $true; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	@{ Name = 'perf4'; Players = 4; Manual = $true; Map = 'asi-jac1-landingbay_01'; Start = 'map' }
	# ends the game
	@{ Name = 'afterlocal'; Players = 2; Alone = $true; Map = 'asi-jac1-landingbay_01'; Start = 'localcoop' }
)

if ( !$GameDir ) { $GameDir = [Environment]::GetEnvironmentVariable( 'RD_SPLIT_TEST_DIR', 'User' ) }
if ( !$GameDir ) { throw 'Pass -GameDir or set RD_SPLIT_TEST_DIR.' }
if ( !( Test-Path "$GameDir\reactivedrop\bin" ) ) { throw "Not a copy of the game: $GameDir" }
if ( $GameDir -match '[\\/]steamapps[\\/]' ) { throw "Refusing to run tests in a Steam installation: $GameDir" }
if ( Get-Process reactivedrop -ErrorAction SilentlyContinue ) { throw 'The game is already running.' }

$selected = @( $Checks | Where-Object { ( $Check -contains 'all' -and !$_.Manual ) -or $Check -contains $_.Name } )
if ( !$selected ) { throw "Unknown check: $( $Check -join ', ' ). Known checks: $( ( $Checks | ForEach-Object { $_.Name } ) -join ', ' )" }

$log = "$GameDir\reactivedrop\console.log"

function Read-Log
{
	if ( !( Test-Path $log ) ) { return @() }
	# the game keeps the file open
	$stream = [IO.File]::Open( $log, 'Open', 'Read', 'ReadWrite, Delete' )
	try { return ( New-Object IO.StreamReader $stream ).ReadToEnd() -split "`r?`n" }
	finally { $stream.Dispose() }
}

# Returns what is wrong with the areas to the left and right of the upper player, or nothing.
function Test-BlackSides( [string]$File )
{
	if ( !( Test-Path $File ) ) { return "no screenshot $File" }
	Add-Type -AssemblyName System.Drawing
	$bitmap = New-Object Drawing.Bitmap $File
	try
	{
		$brightest = 0
		foreach ( $left in 0, ( $bitmap.Width * 3 / 4 ) )
		{
			for ( $x = $left + 8; $x -lt $left + $bitmap.Width / 4 - 8; $x += 6 )
			{
				for ( $y = 8; $y -lt $bitmap.Height / 2 - 8; $y += 6 )
				{
					$color = $bitmap.GetPixel( $x, $y )
					$brightest = [Math]::Max( $brightest, [Math]::Max( $color.R, [Math]::Max( $color.G, $color.B ) ) )
				}
			}
		}
		# compression changes black a little
		if ( $brightest -gt 12 ) { return "the areas next to player 1 aren't black, brightest value $brightest" }
	}
	finally { $bitmap.Dispose() }
}

$exitCode = 0
foreach ( $group in $selected | Group-Object { "$( $_.Start ) $( $_.Map ) $( $_.Players )$( if ( $_.Alone ) { " " + $_.Name } )" } )
{
	$first = $group.Group[0]
	$names = @( $group.Group | ForEach-Object { $_.Name } )
	Remove-Item $log -ErrorAction SilentlyContinue
	$names | ForEach-Object { Remove-Item "$GameDir\reactivedrop\screenshots\ss_$_.jpg" -ErrorAction SilentlyContinue }

	# Controllers are disabled in the settings of the first player. Guests have to be able to use them anyway.
	# The engine passes only one argument to commands on the command line, so the command goes to a config file.
	$commands = "joystick 0`nrd_ss_autotest $( $first.Players ) $( $names -join ' ' )`n"
	$startMap = "+map $( $first.Map )"
	if ( $first.Start -like 'menu *' )
	{
		$commands += "rd_ss_test_$( $first.Start )`n"
		$startMap = ''
		Remove-Item "$GameDir\reactivedrop\screenshots\ss_menu_*.jpg" -ErrorAction SilentlyContinue
	}
	elseif ( $first.Start -ne 'map' )
	{
		$commands += "rd_ss_start_session jacob $( $first.Map ) $( $first.Start )`n"
		$startMap = ''
	}
	[IO.File]::WriteAllText( "$GameDir\reactivedrop\cfg\splitscreen_test.cfg", $commands )

	# -insecure, sv_cheats and cl_cloud_settings 0 keep test results and settings away from the Steam account.
	$gameArgs = "-game reactivedrop -insecure -rd_ss_nosave -override_vpk -condebug -novid -windowed -w $Width -h $Height +cl_cloud_settings 0 +sv_cheats 1 +exec splitscreen_test.cfg $startMap"
	if ( $Language ) { $gameArgs = "-language $Language $gameArgs" }
	$process = Start-Process "$GameDir\reactivedrop.exe" -WorkingDirectory $GameDir -ArgumentList $gameArgs -PassThru
	$watch = [Diagnostics.Stopwatch]::StartNew()
	$done = $false
	while ( !$done -and !$process.HasExited -and $watch.Elapsed.TotalSeconds -lt $TimeoutSeconds + 15 * $names.Count )
	{
		Start-Sleep -Milliseconds 500
		$done = @( Read-Log ) -contains '[SS-DONE]'
	}
	# The game quits on its own after the last check.
	if ( !$process.WaitForExit( 15000 ) ) { $process.Kill(); $process.WaitForExit() }

	$lines = @( Read-Log )
	foreach ( $c in $group.Group )
	{
		$name = [regex]::Escape( $c.Name )
		$results = @( $lines | Where-Object { $_ -match "^\[SS-(PASS|FAIL|NONE|SKIP)\] (client|server) $name(:|$)" } )
		$expected = if ( $c.Server ) { 'client', 'server' } else { @( 'client' ) }
		$missing = @( $expected | Where-Object { !( $results -match "^\[SS-(PASS|FAIL|SKIP)\] $_ " ) } )
		$failed = @( $results -match '^\[SS-FAIL\]' )
		$skipped = @( $results -match '^\[SS-SKIP\]' )
		if ( $c.BlackSides -and !$failed )
		{
			$failed = @( Test-BlackSides "$GameDir\reactivedrop\screenshots\ss_$( $c.Name ).jpg" )
		}
		$expectFail = $Check -eq 'all' -and $c.ShouldFail

		if ( $failed ) { $result = 'FAIL'; $code = 1 }
		elseif ( $missing ) { $result = 'NO RESULT'; $code = 2; $failed = @( "nothing from: $( $missing -join ', ' )" ) }
		elseif ( $skipped ) { $result = 'SKIPPED'; $code = 0; $failed = $skipped }
		else { $result = 'PASS'; $code = 0 }
		if ( $expectFail )
		{
			# both DLLs have to report the failure
			if ( $failed.Count -eq 2 ) { $result = 'PASS'; $code = 0; $failed = @( 'failed, as it should' ) }
			else { $result = 'FAIL'; $code = 1; $failed = @( 'should have failed' ) }
		}

		if ( $c.Manual ) { $lines -match '^\[SS\] frames' | Write-Output }
		Write-Output "$result $( $c.Name ) ($( [int]$watch.Elapsed.TotalSeconds ) s)"
		$failed | ForEach-Object { Write-Output "  $_" }
		$exitCode = [Math]::Max( $exitCode, $code )
	}
}
exit $exitCode
