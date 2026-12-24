# Tests the PC program without Outlook or Bluetooth. Usage: pwsh test.ps1 <payload-file>
param([string]$Out, [string]$Prayers)   # $Prayers: write a year of times here, to compare elsewhere
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/../pc/desk-display.ps1"
function Check($ok, $what) { if (-not $ok) { throw "FAILED: $what" } }
$errors = $null
[void][Management.Automation.Language.Parser]::ParseFile("$PSScriptRoot/../pc/desk-display.ps1", [ref]$null, [ref]$errors)
Check (-not $errors) 'syntax'

Check ((Get-Crc32 ([Text.Encoding]::ASCII.GetBytes('123456789'))) -eq 0xCBF43926L) 'checksum'
Check ((Format-Title " a`tb`r`nc $([char]0xD83D)$([char]0xDE00) ") -eq 'a b c') 'title cleaned'
Check ((Format-Title $null) -eq '(no title)') 'empty title'
Check ((Format-Title ('x' * 200)).Length -eq 70) 'title cut'
Check ((ConvertTo-Stamp ([datetime]'1970-01-02')) -eq 86400) 'time'

$now = [datetime]'2026-12-23 10:35'
$ar = -join [char[]](0x627,0x62C,0x62A,0x645,0x627,0x639)      # "meeting" in Arabic
$r = @(1..25 | ForEach-Object { [pscustomobject]@{ Due = $null; Mail = $true; Title = "Flagged email $_" } })
$r += [pscustomobject]@{ Due = $now.Date; Mail = $true; Title = 'Email due today' }
$r += [pscustomobject]@{ Due = $now.Date; Mail = $false; Title = 'Task due today' }
$r += [pscustomobject]@{ Due = $now.Date.AddDays(-2); Mail = $false; Title = 'Late task' }
$day = @{ Updated = $now; Note = ''; Reminders = $r; Events = @(
    [pscustomobject]@{ Start = $now.Date.AddDays(1).AddHours(9); End = $now.Date.AddDays(1).AddHours(10); AllDay = $false; Title = 'Tomorrow first thing' }
    [pscustomobject]@{ Start = $now.Date.AddHours(16); End = $now.Date.AddHours(17); AllDay = $false; Title = $ar }
    [pscustomobject]@{ Start = $now.Date.AddHours(11); End = $now.Date.AddHours(12); AllDay = $false; Title = 'Private' }) }
$p = ConvertTo-Payload $day
$text = [Text.Encoding]::UTF8.GetString($p)
$titles = @($text -split "`n" | Where-Object { $_ -match '^R' } | ForEach-Object { ($_ -split "`t")[3] })
Check ($titles.Count -eq 12 -and ($titles[0..2] -join '|') -eq 'Late task|Task due today|Email due today') "reminder order: $titles"
Check ($text -match "`nC`t28`n") 'total count'
if ($Out) { [IO.File]::WriteAllBytes($Out, $p) }
$one = @{ Updated = $now; Note = ''; Events = @(); Reminders = @($r[0]) }
Check ([Text.Encoding]::UTF8.GetString((ConvertTo-Payload $one)) -match "`nC`t1`n") 'single reminder'
$none = @{ Updated = $now; Note = 'Outlook is closed'; Events = @(); Reminders = @() }
Check ([Text.Encoding]::UTF8.GetString((ConvertTo-Payload $none)) -match "`nC`t0`nN`tOutlook is closed`n$") 'empty day'
# The biggest possible day fits the display's 6144 bytes, even with every title in Arabic
$long = $ar * 20
$big = @{ Updated = $now; Note = $long; Events = @(1..20 | ForEach-Object { [pscustomobject]@{ Start = $now; End = $now; AllDay = $true; Title = $long } })
    Reminders = @(1..20 | ForEach-Object { [pscustomobject]@{ Due = $now; Mail = $true; Title = $long } }) }
Check ((ConvertTo-Payload $big).Length -le 6144) "biggest day: $((ConvertTo-Payload $big).Length)"
$parts = Split-Payload $p 20
Check (($parts | Measure-Object Length -Maximum).Maximum -le 20) 'chunk size'
$joined = @($parts | Select-Object -Skip 1 | Select-Object -SkipLast 1 | ForEach-Object { $_[1..($_.Length - 1)] })
Check ([Convert]::ToBase64String([byte[]]$joined) -eq [Convert]::ToBase64String($p)) 'chunks join up again'

# Prayer times
$clock = [Diagnostics.Stopwatch]::StartNew()
$table = ConvertTo-PrayerTable 'Riyadh' ([datetime]'2026-12-23') 3
"prayer table: $($table.Length) bytes in $($clock.ElapsedMilliseconds) ms"
$rows = [Text.Encoding]::UTF8.GetString($table) -split "`n"
Check ($rows[0] -eq 'pray1' -and $rows[1] -eq '20809' -and $rows.Count -eq 51) 'prayer table'
if ($Out) { [IO.File]::WriteAllBytes("$Out.prayers", $table) }
# Riyadh, 24 December 2026, worked out separately with the 'adhan' library
$known = '05:11 06:35 11:53 14:51 17:11 18:41'
Check (((Get-PrayerDay ([datetime]'2026-12-24') 24.7136 46.6753 3 | ForEach-Object { $_.At.ToString('HH:mm') }) -join ' ') -eq $known) 'known day'
$isha = { param($d) $p = Get-PrayerDay ([datetime]$d) 24.7136 46.6753 3; ($p[5].At - $p[4].At).TotalMinutes }
Check ((& $isha '2026-03-01') -eq 120 -and (& $isha '2026-12-24') -eq 90) 'Isha in and outside Ramadan'
if ($Prayers) {
    $rows = foreach ($c in 'Riyadh', 'Jeddah', 'Dammam', 'Tabuk', 'Jazan') { for ($i = 0; $i -lt 365; $i += 7) {
        $d = ([datetime]'2027-01-01').AddDays($i)
        "$c,$($cities[$c][0]),$($cities[$c][1]),$($d.ToString('yyyy-MM-dd')),$((Get-PrayerDay $d $cities[$c][0] $cities[$c][1] 3 | ForEach-Object { [int]($_.At - $d).TotalMinutes }) -join ',')" } }
    [IO.File]::WriteAllLines($Prayers, [string[]]$rows)
}

# The lock, step by step, with a pretend display
$script:lock = $false; $script:sent = New-Object System.Collections.ArrayList; $script:has = $false; $script:lockAfter = -1
function Test-Locked { if ($script:lockAfter -ge 0 -and $script:sent.Count -ge $script:lockAfter) { $script:lock = $true }; $script:lock }
function Send-Bytes($link, [byte[]]$b) { [void]$script:sent.Add($b[0]); if ($b[0] -eq 5) { $script:has = $true }; if ($b[0] -eq 2) { $script:has = $false } }
function Get-DisplayState($link) { [int]$script:has + 2 * [int]$script:hasTable }
$script:hasTable = $true
function Write-Status { }
$link = @{ Session = @{ MaxPduSize = 247 } }
$shared = @{ Version = 1; Day = $day; ReadNow = $false; Locked = $false }
$state = New-State
Step-Display $link $shared $state
Check ($sent[0] -eq 3 -and $sent[-1] -eq 5) 'day sent at the start'
$sent.Clear(); Step-Display $link $shared $state
Check ($sent.Count -eq 0) 'nothing repeated'
Start-Sleep -Milliseconds 1010; Step-Display $link $shared $state
Check (($sent -join '') -eq '1') 'still-here signal each second'
$sent.Clear(); $script:lock = $true; Step-Display $link $shared $state
Check (($sent -join '') -eq '2' -and $shared.Locked -and $shared.Day.Events.Count -eq 0) 'lock blanks at once and drops the events'
Step-Display $link $shared $state; Check ($sent.Count -eq 1) 'no flood while locked'
Start-Sleep -Milliseconds 1010; Step-Display $link $shared $state; Check (($sent -join '') -eq '22') 'blank repeated'
# A meeting soon while locked: its time and nothing else
$soon = (Get-Date).AddMinutes(3)
$shared.Starts = @((Get-Date).AddMinutes(-10), $soon, (Get-Date).AddMinutes(4)); $sent.Clear()
Step-Display $link $shared $state; Check ($sent.Count -eq 0) 'no flood of notices'
Start-Sleep -Milliseconds 1010; Step-Display $link $shared $state; Check (($sent -join '') -eq '6') 'notice while locked'
$n = New-Notice $soon ([datetime]'2026-12-23 10:35')
Check ($n.Length -eq 9 -and [BitConverter]::ToUInt32($n, 1) -eq (ConvertTo-Stamp $soon) -and [BitConverter]::ToUInt32($n, 5) -eq 1798022100) 'notice holds two times only'
Check (-not (Get-NextStart @($now.AddMinutes(6), $now.AddMinutes(-1), $now) $now)) 'not too early, not after the start'
Check (-not (Get-NextStart @() $now) -and -not (Get-NextStart $null $now)) 'no meetings'
$other = New-State; $sent.Clear(); Step-Display $link $shared $other; Check (($sent -join '') -eq '2') 'locking blanks first, even with a meeting soon'
$shared.Starts = @(); Start-Sleep -Milliseconds 1010; $sent.Clear(); Step-Display $link $shared $state; Check (($sent -join '') -eq '2') 'dark again once it has started'
$state.SentVersion = -1                                          # the link was lost and came back
$sent.Clear(); $script:lock = $false; $state.Beat.Restart(); Step-Display $link $shared $state
Check ($sent.Count -eq 0 -and $shared.ReadNow) 'after unlocking: wait for a fresh read'
$shared.Day = $day; $shared.Version = 2; Step-Display $link $shared $state
Check ($sent[-1] -eq 5) 'day back after unlocking'
$City = 'Riyadh'; $script:hasTable = $false; Start-Sleep -Milliseconds 1010; $sent.Clear(); Step-Display $link $shared $state
Check ($sent[0] -eq 1 -and $sent[1] -eq 3 -and $sent[-1] -eq 5) 'prayer table sent when missing'
$script:hasTable = $true; $City = ''
$script:has = $false; Start-Sleep -Milliseconds 1010; $sent.Clear(); Step-Display $link $shared $state
Check ($sent[0] -eq 1 -and $sent[-1] -eq 5) 'sent again when the display lost it'
$shared.Version = 3; $sent.Clear(); $script:lockAfter = 2; Step-Display $link $shared $state
Check ($sent -notcontains 5 -and $sent -notcontains 2) 'stops halfway when locked'
Step-Display $link $shared $state; Check ($sent[-1] -eq 2) 'then blanks'
'all PC tests passed'
