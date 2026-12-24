<#
Desk Display: sends today's Outlook events, tasks and flagged emails to the display over Bluetooth.

- Reads Outlook only. Changes nothing in it, writes no files, uses no internet.
- Locking the PC removes your events and reminders from the display at once. The clock and prayer
  times stay, and in the 5 minutes before a meeting its time, never its name. If this program stops for any reason,
  the display removes them itself after 5 seconds.
- Needs Windows PowerShell 5.1 (the one built into Windows), not PowerShell 7.

First pair the display: Windows Settings > Bluetooth > Add device > Desk Display.
Stop with Ctrl+C or by closing the window.

  -City      your city, for the prayer times, such as Riyadh or Jeddah. Without it none are shown.
  -Preview   show what would be sent, without Bluetooth
#>
param([string]$City = '', [switch]$Preview, [int]$RefreshSeconds = 60)
$ErrorActionPreference = 'Stop'

# ---- What gets sent ---------------------------------------------------------------------------

# One line of plain text: no tabs or line breaks, no emoji (the display has no pictures for them)
function Format-Title([string]$text, [int]$max = 70) {
    $t = $text -replace '[\uD800-\uDFFF\u200B-\u200F\u202A-\u202E\u2060-\u2069\uFE00-\uFE0F\uFEFF\u2600-\u27BF]', ''
    $t = ($t -replace '[\x00-\x1F\x7F\s]+', ' ').Trim()
    if ($t.Length -gt $max) { $t = $t.Substring(0, $max).Trim() }
    if ($t) { $t } else { '(no title)' }
}

# Seconds since 1970 in this PC's local time. Works whatever calendar Windows shows.
function ConvertTo-Stamp([datetime]$d) { [long][math]::Floor(($d.Ticks - 621355968000000000) / 10000000) }

# ---- Prayer times (Umm al-Qura method, worked out here, no internet) ----

$cities = @{    # latitude, longitude
    Riyadh = 24.7136, 46.6753; Jeddah = 21.4858, 39.1925; Makkah = 21.4225, 39.8262; Madinah = 24.4672, 39.6024
    Dammam = 26.4207, 50.0888; Khobar = 26.2172, 50.1971; Dhahran = 26.2361, 50.0393; Jubail = 27.0046, 49.6460
    Hofuf = 25.3800, 49.5888; Taif = 21.2703, 40.4158; Tabuk = 28.3838, 36.5550; Buraydah = 26.3260, 43.9750
    Hail = 27.5114, 41.7208; Yanbu = 24.0895, 38.0618; Abha = 18.2465, 42.5117; Jazan = 16.8892, 42.5511; Najran = 17.5656, 44.2289
}

# Where the sun is at a moment, given in days since noon on 1 January 2000 (UTC)
function Get-Sun([double]$d) {
    $rad = [math]::PI / 180
    $g = (357.529 + 0.98560028 * $d) * $rad
    $q = 280.459 + 0.98564736 * $d
    $l = ($q + 1.915 * [math]::Sin($g) + 0.020 * [math]::Sin(2 * $g)) * $rad
    $e = (23.439 - 0.00000036 * $d) * $rad
    $ra = [math]::Atan2([math]::Cos($e) * [math]::Sin($l), [math]::Cos($l)) / $rad
    $eq = ($q - $ra) / 15 % 24
    if ($eq -gt 12) { $eq -= 24 } elseif ($eq -lt -12) { $eq += 24 }
    @{ Declination = [math]::Asin([math]::Sin($e) * [math]::Sin($l)); EquationHours = $eq }
}

# The six times of one day: Kind (f s d a m i) and At, in local time $offset hours ahead of UTC
function Get-PrayerDay([datetime]$date, [double]$lat, [double]$lon, [double]$offset) {
    $rad = [math]::PI / 180
    $phi = $lat * $rad
    $day0 = ($date.Date - [datetime]'2000-01-01').TotalDays - 0.5 - $offset / 24
    # Negative numbers need the brackets below: without them PowerShell passes them as text.
    # Hour of the day when the sun passes a height. $side: -1 morning, 1 afternoon, 0 noon
    $at = {
        param([double]$guess, [int]$side, $height)
        $h = $guess
        foreach ($k in 1..4) {
            $sun = Get-Sun ($day0 + $h / 24)
            $h = 12 + $offset - $lon / 15 - $sun.EquationHours
            if ($side) {
                $alt = if ($height -eq 'asr') { [math]::Atan(1 / (1 + [math]::Tan([math]::Abs($phi - $sun.Declination)))) } else { $height * $rad }
                $cos = ([math]::Sin($alt) - [math]::Sin($phi) * [math]::Sin($sun.Declination)) / ([math]::Cos($phi) * [math]::Cos($sun.Declination))
                $h += $side * [math]::Acos($cos) / $rad / 15
            }
        }
        $date.Date.AddMinutes([math]::Floor($h * 60 + 0.5))
    }
    $maghrib = & $at 18 1 (-0.833)
    # Isha is 90 minutes after Maghrib, 120 in Ramadan
    $wait = if ((New-Object Globalization.UmAlQuraCalendar).GetMonth($date) -eq 9) { 120 } else { 90 }
    [pscustomobject]@{ Kind = 'f'; At = & $at 5 (-1) (-18.5) }
    [pscustomobject]@{ Kind = 's'; At = & $at 6 (-1) (-0.833) }
    [pscustomobject]@{ Kind = 'd'; At = & $at 12 0 0 }
    [pscustomobject]@{ Kind = 'a'; At = & $at 15 1 'asr' }
    [pscustomobject]@{ Kind = 'm'; At = $maghrib }
    [pscustomobject]@{ Kind = 'i'; At = $maghrib.AddMinutes($wait) }
}

# 48 days of times from yesterday on, which the display keeps so it can go on without the PC
function ConvertTo-PrayerTable([string]$name, [datetime]$today, [double]$offset) {
    $lat, $lon = $cities[$name]
    $first = $today.Date.AddDays(-1)
    $lines = @('pray1', "$([long]((ConvertTo-Stamp $first) / 86400))")
    foreach ($i in 0..47) {
        $d = $first.AddDays($i)
        $lines += (Get-PrayerDay $d $lat $lon $offset | ForEach-Object { [int]($_.At - $d).TotalMinutes }) -join "`t"
    }
    [Text.Encoding]::UTF8.GetBytes(($lines -join "`n") + "`n")
}

# $day: Updated, Events (Start, End, AllDay, Title), Reminders (Due or $null, Mail, Title), Note
function ConvertTo-Payload($day) {
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add('desk1')
    $lines.Add("U`t$(ConvertTo-Stamp $day.Updated)")
    $lines.Add("C`t$(@($day.Reminders).Count)")
    if ($day.Note) { $lines.Add("N`t$(Format-Title $day.Note)") }
    foreach ($e in @($day.Events | Sort-Object { $_.Start.Ticks }, Title | Select-Object -First 12)) {
        $kind = if ($e.AllDay) { 'a' } else { '-' }
        $lines.Add("E`t$(ConvertTo-Stamp $e.Start)`t$(ConvertTo-Stamp $e.End)`t$kind`t$(Format-Title $e.Title)")
    }
    # Earliest due date first, "no date" last, tasks before emails on the same day
    $sorted = $day.Reminders | Sort-Object { if ($_.Due) { $_.Due.Date.Ticks } else { [long]::MaxValue } }, { [int]$_.Mail }, Title
    foreach ($r in @($sorted | Select-Object -First 12)) {
        $due = if ($r.Due) { ConvertTo-Stamp $r.Due.Date } else { 0 }
        $kind = if ($r.Mail) { 'm' } else { 't' }
        $lines.Add("R`t$due`t$kind`t$(Format-Title $r.Title)")
    }
    [Text.Encoding]::UTF8.GetBytes(($lines -join "`n") + "`n")
}

$script:crcTable = $null
function Get-Crc32([byte[]]$bytes) {
    if (-not $script:crcTable) {
        $script:crcTable = New-Object 'long[]' 256
        for ($i = 0; $i -lt 256; $i++) {
            [long]$c = $i
            for ($k = 0; $k -lt 8; $k++) { if ($c -band 1) { $c = ($c -shr 1) -bxor 3988292384L } else { $c = $c -shr 1 } }
            $script:crcTable[$i] = $c
        }
    }
    [long]$crc = 4294967295L
    foreach ($b in $bytes) { $crc = ($crc -shr 8) -bxor $script:crcTable[($crc -bxor $b) -band 255] }
    $crc -bxor 4294967295L
}

function New-Message([int]$kind, [long]$value) {
    [byte[]]@($kind, ($value -band 255), (($value -shr 8) -band 255), (($value -shr 16) -band 255), (($value -shr 24) -band 255))
}

function New-Notice([datetime]$start, [datetime]$now) {
    [byte[]]((New-Message 6 (ConvertTo-Stamp $start)) + (New-Message 0 (ConvertTo-Stamp $now))[1..4])
}

# The first meeting that starts within 5 minutes, or nothing
function Get-NextStart($starts, [datetime]$now) {
    $starts | Where-Object { $_ -and $_ -gt $now.AddSeconds(1) -and $_ -le $now.AddMinutes(5) } | Select-Object -First 1
}

# Splits a payload into Bluetooth writes of at most $size bytes
function Split-Payload([byte[]]$payload, [int]$size) {
    $out = New-Object System.Collections.Generic.List[byte[]]
    $out.Add((New-Message 3 $payload.Length))
    for ($i = 0; $i -lt $payload.Length; $i += $size - 1) {
        $n = [math]::Min($size - 1, $payload.Length - $i)
        $b = New-Object byte[] ($n + 1)
        $b[0] = 4
        [Array]::Copy($payload, $i, $b, 1, $n)
        $out.Add($b)
    }
    $out.Add((New-Message 5 (Get-Crc32 $payload)))
    , $out
}

# ---- Reading Outlook --------------------------------------------------------------------------
# Runs beside the main loop, so a slow Outlook never delays the lock or the "still here" signal.

$reader = {
    param($shared)
    function Read-Outlook {
        $app = New-Object -ComObject Outlook.Application
        $mapi = $app.GetNamespace('MAPI')
        $now = Get-Date
        $events = New-Object System.Collections.ArrayList
        $reminders = New-Object System.Collections.ArrayList

        $items = $mapi.GetDefaultFolder(9).Items            # 9 = Calendar
        $items.Sort('[Start]')                              # must come before IncludeRecurrences
        $items.IncludeRecurrences = $true
        $to = $now.Date.AddDays(7)
        # Outlook expects dates in this PC's own regional format
        $found = $items.Restrict("[Start] < '$($to.ToString('g'))' AND [End] > '$($now.ToString('g'))'")
        $e = $found.GetFirst()
        while ($e -and $events.Count -lt 40) {
            if ($e.MeetingStatus -notin 5, 7) {             # 5 and 7 = cancelled
                $title = if ($e.Sensitivity -ge 2) { 'Private' } else { [string]$e.Subject }
                [void]$events.Add([pscustomobject]@{ Start = $e.Start; End = $e.End; AllDay = [bool]$e.AllDayEvent; Title = $title })
            }
            $e = $found.GetNext()
        }

        foreach ($i in $mapi.GetDefaultFolder(28).Items) {  # 28 = To-Do list: tasks and flagged emails
            if ($i.Class -eq 48 -and -not $i.Complete) {
                $due = $i.DueDate; $title = $i.Subject; $mail = $false; $private = $i.Sensitivity -ge 2
            } elseif ($i.Class -eq 43 -and $i.FlagStatus -eq 2) {
                $due = $i.TaskDueDate; $title = $i.TaskSubject; $mail = $true; $private = $i.Sensitivity -ge 2
                if (-not $title) { $title = $i.Subject }
            } else { continue }
            if ($due.Year -ge 4000) { $due = $null }        # Outlook uses 4501 for "no date"
            if ($private) { $title = 'Private' }
            [void]$reminders.Add([pscustomobject]@{ Due = $due; Mail = $mail; Title = [string]$title })
        }
        @{ Updated = $now; Events = $events; Reminders = $reminders; Note = '' }
    }
    while (-not $shared.Stop) {
        $note = ''
        try {
            # Never start Outlook by ourselves
            $me = (Get-Process -Id $PID).SessionId
            if (Get-Process OUTLOOK -ErrorAction SilentlyContinue | Where-Object { $_.SessionId -eq $me }) {
                $day = Read-Outlook
                $shared.Starts = @($day.Events | Where-Object { -not $_.AllDay } | ForEach-Object { $_.Start } | Sort-Object)
                if (-not $shared.Locked) { $shared.Day = $day; $shared.Version++ }
                $day = $null
            } else { $note = 'Outlook is closed' }
        } catch { $note = 'Outlook did not answer'; $shared.Error = $_.Exception.Message }
        [GC]::Collect(); [GC]::WaitForPendingFinalizers()   # lets go of Outlook's objects
        if ($note -and $shared.Day.Note -ne $note) {
            $old = $shared.Day
            $shared.Day = @{ Updated = $old.Updated; Events = $old.Events; Reminders = $old.Reminders; Note = $note }
            $shared.Version++
        }
        for ($s = 0; $s -lt $shared.Refresh -and -not $shared.Stop -and -not $shared.ReadNow; $s++) { Start-Sleep 1 }
        $shared.ReadNow = $false
    }
}

# ---- Lock -------------------------------------------------------------------------------------

# Windows runs LogonUI in this session while the lock screen shows. If in doubt: locked.
function Test-Locked {
    try { [bool](Get-Process LogonUI -ErrorAction SilentlyContinue | Where-Object { $_.SessionId -eq $script:session }) }
    catch { $true }
}

# ---- Bluetooth --------------------------------------------------------------------------------

$serviceId = [guid]'5d1c0001-7a3e-4c57-9b1d-2f6e8a40c3b2'
$inboxId = [guid]'5d1c0002-7a3e-4c57-9b1d-2f6e8a40c3b2'
$statusId = [guid]'5d1c0003-7a3e-4c57-9b1d-2f6e8a40c3b2'

function Initialize-Bluetooth {
    Add-Type -AssemblyName System.Runtime.WindowsRuntime
    $types = @{
        'Windows.Devices.Bluetooth' = 'BluetoothLEDevice', 'BluetoothCacheMode'
        'Windows.Devices.Bluetooth.GenericAttributeProfile' = 'GattSession', 'GattProtectionLevel', 'GattDeviceServicesResult',
            'GattCharacteristicsResult', 'GattWriteResult', 'GattReadResult'
        'Windows.Devices.Enumeration' = 'DeviceInformation', 'DeviceInformationCollection'
        'Windows.Storage.Streams' = 'DataReader', 'IBuffer'
    }
    foreach ($ns in $types.Keys) { foreach ($t in $types[$ns]) { [void][type]::GetType("$ns.$t, $ns, ContentType=WindowsRuntime", $true) } }
    $script:asTask = [WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
    } | Select-Object -First 1
}

# Waits for a Windows Bluetooth call, but never longer than $ms
function Wait-For($operation, [type]$type, [int]$ms = 2000) {
    $task = $script:asTask.MakeGenericMethod($type).Invoke($null, @($operation))
    if (-not $task.Wait($ms)) { throw 'Bluetooth did not answer in time' }
    $task.Result
}

function Connect-Display {
    $selector = [Windows.Devices.Bluetooth.BluetoothLEDevice]::GetDeviceSelectorFromPairingState($true)
    $list = Wait-For ([Windows.Devices.Enumeration.DeviceInformation]::FindAllAsync($selector)) ([Windows.Devices.Enumeration.DeviceInformationCollection]) 10000
    $info = $list | Where-Object { $_.Name -eq 'Desk Display' } | Select-Object -First 1
    if (-not $info) { throw 'The display is not paired yet. Pair it in Windows Settings > Bluetooth > Add device.' }
    $link = @{}
    try {
        $link.Device = Wait-For ([Windows.Devices.Bluetooth.BluetoothLEDevice]::FromIdAsync($info.Id)) ([Windows.Devices.Bluetooth.BluetoothLEDevice]) 10000
        $link.Session = Wait-For ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattSession]::FromDeviceIdAsync($link.Device.BluetoothDeviceId)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattSession]) 10000
        $link.Session.MaintainConnection = $true
        $fresh = [Windows.Devices.Bluetooth.BluetoothCacheMode]::Uncached
        $r = Wait-For ($link.Device.GetGattServicesForUuidAsync($serviceId, $fresh)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattDeviceServicesResult]) 15000
        if ("$($r.Status)" -ne 'Success' -or $r.Services.Count -eq 0) { throw 'The display is out of reach or switched off' }
        $link.Service = $r.Services[0]
        foreach ($c in @(@('Inbox', $inboxId), @('Status', $statusId))) {
            $r = Wait-For ($link.Service.GetCharacteristicsForUuidAsync($c[1], $fresh)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattCharacteristicsResult]) 10000
            if ("$($r.Status)" -ne 'Success' -or $r.Characteristics.Count -eq 0) { throw 'The display answered in an unexpected way' }
            $link[$c[0]] = $r.Characteristics[0]
            $link[$c[0]].ProtectionLevel = [Windows.Devices.Bluetooth.GenericAttributeProfile.GattProtectionLevel]::EncryptionAndAuthenticationRequired
        }
        $link
    } catch { Disconnect-Display $link; throw }
}

function Disconnect-Display($link) {
    foreach ($k in 'Service', 'Session', 'Device') { if ($link -and $link[$k]) { try { $link[$k].Dispose() } catch { } } }
}

function Send-Bytes($link, [byte[]]$bytes) {
    $buffer = [System.Runtime.InteropServices.WindowsRuntime.WindowsRuntimeBufferExtensions]::AsBuffer($bytes)
    $r = Wait-For ($link.Inbox.WriteValueWithResultAsync($buffer)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattWriteResult]) 4000
    if ("$($r.Status)" -ne 'Success') { throw "The display did not accept a message ($($r.Status))" }
}

# Bit 0: the display has the day. Bit 1: it has enough prayer times.
function Get-DisplayState($link) {
    $fresh = [Windows.Devices.Bluetooth.BluetoothCacheMode]::Uncached
    $r = Wait-For ($link.Status.ReadValueAsync($fresh)) ([Windows.Devices.Bluetooth.GenericAttributeProfile.GattReadResult])
    if ("$($r.Status)" -ne 'Success') { throw "The display did not answer ($($r.Status))" }
    [Windows.Storage.Streams.DataReader]::FromBuffer($r.Value).ReadByte()
}

# ---- Main loop --------------------------------------------------------------------------------

function Write-Status([string]$text) {
    if ($text -ne $script:lastStatus) { Write-Host "$((Get-Date).ToString('HH:mm:ss'))  $text"; $script:lastStatus = $text }
}

function Get-ChunkSize($link) { [math]::Max(20, [math]::Min(500, $link.Session.MaxPduSize - 3)) }

# Worked out once a day, because it takes a moment
function Get-PrayerTable {
    $today = (Get-Date).Date
    if ($script:tableFor -ne $today) {
        $script:table = ConvertTo-PrayerTable $City $today ([TimeZoneInfo]::Local.GetUtcOffset($today).TotalHours)
        $script:tableFor = $today
    }
    $script:table
}

function New-State { @{ WasLocked = $false; SentVersion = -1; NeedAfter = 0; Beat = [Diagnostics.Stopwatch]::StartNew() } }

# One step, about twice a second. $state carries what was sent so far.
function Step-Display($link, $shared, $state) {
    $locked = Test-Locked
    $shared.Locked = $locked
    if ($locked) {
        # Blank at once, then say it again every second in case one gets lost.
        # In the 5 minutes before a meeting, send its time instead: just the time, never the name.
        $soon = if ($state.WasLocked) { Get-NextStart $shared.Starts (Get-Date) }
        if ($soon) { if ($state.Beat.ElapsedMilliseconds -ge 1000) { Send-Bytes $link (New-Notice $soon (Get-Date)); $state.Beat.Restart() } }
        elseif (-not $state.WasLocked -or $state.Beat.ElapsedMilliseconds -ge 1000) { Send-Bytes $link ([byte[]]@(2)); $state.Beat.Restart() }
        if (-not $state.WasLocked) { $shared.Day = @{ Updated = Get-Date; Events = @(); Reminders = @(); Note = '' } }
        $state.WasLocked = $true
        $state.SentVersion = -1
        Write-Status 'PC locked, display private'
        return
    }
    if ($state.WasLocked) { $state.WasLocked = $false; $state.NeedAfter = $shared.Version; $shared.ReadNow = $true }
    if ($state.Beat.ElapsedMilliseconds -ge 1000) {
        $state.Beat.Restart()
        Send-Bytes $link (New-Message 1 (ConvertTo-Stamp (Get-Date)))
        $has = Get-DisplayState $link
        if (-not ($has -band 1)) { $state.SentVersion = -1 }
        if ($City -and -not ($has -band 2)) {
            foreach ($b in (Split-Payload (Get-PrayerTable) (Get-ChunkSize $link))) { Send-Bytes $link $b }
        }
    }
    $version = $shared.Version
    if ($version -gt $state.NeedAfter -and $version -ne $state.SentVersion) {
        foreach ($b in (Split-Payload (ConvertTo-Payload $shared.Day) (Get-ChunkSize $link))) {
            if (Test-Locked) { return }     # locked in the middle: the next step blanks it
            Send-Bytes $link $b
        }
        $state.SentVersion = $version
        Write-Status 'Connected, display is up to date'
    }
}

function Start-DeskDisplay {
    if ($City -and -not $cities.ContainsKey($City)) { throw "Unknown city '$City'. Known: $(($cities.Keys | Sort-Object) -join ', ')" }
    $script:session = (Get-Process -Id $PID).SessionId
    $shared = [hashtable]::Synchronized(@{ Stop = $false; ReadNow = $false; Locked = $false; Starts = @(); Version = 0; Error = ''; Refresh = $RefreshSeconds
        Day = @{ Updated = Get-Date; Events = @(); Reminders = @(); Note = '' } })
    $space = [runspacefactory]::CreateRunspace(); $space.ApartmentState = 'STA'; $space.Open()
    $ps = [powershell]::Create(); $ps.Runspace = $space
    [void]$ps.AddScript($reader.ToString()).AddArgument($shared)
    $job = $ps.BeginInvoke()
    $link = $null
    $state = New-State
    try {
        if ($Preview) {
            Write-Host 'Reading Outlook...'
            $wait = [Diagnostics.Stopwatch]::StartNew()
            while ($shared.Version -eq 0 -and $wait.Elapsed.TotalSeconds -lt 60) { Start-Sleep -Milliseconds 200 }
            if ($shared.Error) { Write-Host "Error: $($shared.Error)" -ForegroundColor Red }
            [Text.Encoding]::UTF8.GetString((ConvertTo-Payload $shared.Day))
            return
        }
        Initialize-Bluetooth
        if ($City) { [void](Get-PrayerTable) }
        Write-Host 'Desk Display is running. Keep this window open; Ctrl+C stops it.'
        while ($true) {
            try {
                if (-not $link) {
                    Write-Status 'Looking for the display...'
                    $link = Connect-Display
                    $state.SentVersion = -1
                }
                Step-Display $link $shared $state
                Start-Sleep -Milliseconds 400
            } catch {
                $why = $_.Exception; while ($why.InnerException) { $why = $why.InnerException }
                Write-Status $why.Message
                Disconnect-Display $link; $link = $null
                Start-Sleep 3
            }
        }
    } finally {
        $shared.Stop = $true
        if ($link) { try { Send-Bytes $link ([byte[]]@(2)) } catch { }; Disconnect-Display $link }
        [void]$job.AsyncWaitHandle.WaitOne(3000)
        $ps.Dispose(); $space.Dispose()
    }
}

if ($MyInvocation.InvocationName -ne '.') { Start-DeskDisplay }
