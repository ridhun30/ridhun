# Checks whether a script can read classic Outlook on this PC.
# Read-only: it changes nothing, saves nothing and sends nothing anywhere.
# Have Outlook open first, then right-click this file > Run with PowerShell.

function Test-Step($name, [scriptblock]$step) {
    Write-Host "`n== $name ==" -ForegroundColor Cyan
    try { & $step } catch { Write-Host "FAILED: $($_.Exception.Message)" -ForegroundColor Red }
}

Write-Host "PowerShell $($PSVersionTable.PSVersion), mode: $($ExecutionContext.SessionState.LanguageMode)"
Write-Host "Region: $((Get-Culture).Name), calendar: $((Get-Culture).Calendar.GetType().Name)"

$script:mapi = $null
Test-Step "Outlook" {
    $app = New-Object -ComObject Outlook.Application -ErrorAction Stop
    $script:mapi = $app.GetNamespace("MAPI")
    Write-Host "OK: connected to Outlook $($app.Version)" -ForegroundColor Green
}

if ($script:mapi) {
    Test-Step "Today's events" {
        $items = $script:mapi.GetDefaultFolder(9).Items   # 9 = Calendar
        $items.Sort("[Start]")                            # must come before IncludeRecurrences
        $items.IncludeRecurrences = $true
        $from = (Get-Date).Date
        $to = $from.AddDays(1)
        # Outlook expects dates in this PC's own regional format.
        $found = $items.Restrict("[Start] < '$($to.ToString('g'))' AND [End] > '$($from.ToString('g'))'")
        $count = 0
        foreach ($e in $found) {
            $count++
            if ($count -gt 30) { Write-Host "(stopped after 30)"; break }
            $title = if ($e.Sensitivity -ge 2) { "Private" } else { $e.Subject }
            $when = if ($e.AllDayEvent) { "All day" } else { "$($e.Start.ToString('HH:mm'))-$($e.End.ToString('HH:mm'))" }
            Write-Host "  $when  $title"
        }
        Write-Host "OK: calendar read, $count shown" -ForegroundColor Green
    }

    Test-Step "Open tasks (To Do)" {
        $script:taskCount = 0
        function Show-Tasks($folder) {
            foreach ($t in $folder.Items) {
                if ($t.Class -ne 48 -or $t.Complete) { continue }   # 48 = task
                $script:taskCount++
                if ($script:taskCount -gt 30) { continue }
                # Outlook uses the year 4501 for "no date".
                $due = if ($t.DueDate.Year -ge 4000) { "no date" } else { $t.DueDate.ToString("d") }
                Write-Host "  [$($folder.Name)] $($t.Subject) ($due)"
            }
            foreach ($sub in $folder.Folders) { Show-Tasks $sub }
        }
        Show-Tasks $script:mapi.GetDefaultFolder(13)      # 13 = Tasks
        Write-Host "OK: tasks read, $($script:taskCount) open (at most 30 listed)" -ForegroundColor Green
    }
}

Test-Step "Bluetooth" {
    $radios = @(Get-PnpDevice -Class Bluetooth -Status OK -ErrorAction SilentlyContinue)
    if ($radios.Count) { Write-Host "OK: Bluetooth is present and on" -ForegroundColor Green }
    else { Write-Host "No working Bluetooth found" -ForegroundColor Yellow }
}

Write-Host "`nDone. Compare the lists above with what Outlook and To Do show."
Read-Host "Press Enter to close"
