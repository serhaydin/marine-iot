# Marine IoT hardware bench runner, Windows PowerShell 5.1.
# Existing bench firmware only. No upload, format, provisioning, key or Git changes.
$ErrorActionPreference = 'Stop'
$script:links = @{}
$script:rolePorts = @{}
$script:events = New-Object 'System.Collections.Generic.List[object]'
$script:results = New-Object 'System.Collections.Generic.List[object]'
$script:stage = 'CONNECT'
$script:logPath = Join-Path $env:USERPROFILE ("Downloads\marine-hardware-results-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + ".txt")
$script:writer = [System.IO.StreamWriter]::new($script:logPath, $false, [Text.Encoding]::UTF8)
$script:writer.AutoFlush = $true

function Log([string]$Message) {
    $script:writer.WriteLine(('[{0:HH:mm:ss.fff}] {1}' -f (Get-Date), $Message))
}
function Result([string]$Name, [string]$State, [string]$Detail) {
    $line = "RESULT $Name $State | $Detail"
    $script:results.Add($line)
    Log $line
    Write-Host $line
}
function Assert-True([bool]$Condition, [string]$Why) {
    if (!$Condition) { throw $Why }
}
function Close-Ports {
    foreach ($link in @($script:links.Values)) {
        try { $link.Serial.Close() } catch {}
        try { $link.Serial.Dispose() } catch {}
    }
    $script:links = @{}
    $script:rolePorts = @{}
}
function Open-Port([string]$Name) {
    $s = [System.IO.Ports.SerialPort]::new($Name, 115200, [System.IO.Ports.Parity]::None, 8, [System.IO.Ports.StopBits]::One)
    $s.Handshake = [System.IO.Ports.Handshake]::None
    $s.DtrEnable = $false
    $s.RtsEnable = $false
    $s.NewLine = "`n"
    $s.ReadTimeout = 300
    $s.WriteTimeout = 2000
    $s.ReadBufferSize = 16384
    try { $s.Open() } catch { $s.Dispose(); throw "Cannot open $Name. Close all Arduino Serial Monitors and IDE windows. $($_.Exception.Message)" }
    $script:links[$Name] = [pscustomobject]@{ Serial = $s; Buffer = ''; Role = '?' }
    Log "OPEN $Name"
}
function Pump {
    foreach ($portName in @($script:links.Keys | Sort-Object)) {
        $link = $script:links[$portName]
        $chunk = $link.Serial.ReadExisting()
        if (!$chunk) { continue }
        $link.Buffer += $chunk
        while (($end = $link.Buffer.IndexOf("`n")) -ge 0) {
            $line = $link.Buffer.Substring(0, $end).Trim()
            $link.Buffer = $link.Buffer.Substring($end + 1)
            if (!$line) { continue }
            $event = [pscustomobject]@{ Index = $script:events.Count; Port = $portName; Line = $line }
            $script:events.Add($event)
            Log "$portName $($link.Role) RX $line"
        }
        if ($link.Buffer.Length -gt 16384) { throw "Unexpected oversized serial line on $portName" }
    }
}
function Pump-For([double]$Seconds) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    do { Pump; Start-Sleep -Milliseconds 50 } while ($sw.Elapsed.TotalSeconds -lt $Seconds)
    Pump
}
function Wait-Port([string]$Name, [string]$Pattern, [int]$From, [double]$Seconds) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $cursor = $From
    do {
        Pump
        while ($cursor -lt $script:events.Count) {
            $e = $script:events[$cursor]
            $cursor++
            if ($e.Port -eq $Name -and $e.Line -match $Pattern) { return $e }
        }
        Start-Sleep -Milliseconds 50
    } while ($sw.Elapsed.TotalSeconds -lt $Seconds)
    throw "Timeout: $Name did not produce pattern $Pattern within $Seconds seconds"
}
function Wait-Role([string]$Role, [string]$Pattern, [int]$From, [double]$Seconds) {
    return (Wait-Port ($script:rolePorts[$Role]) $Pattern $From $Seconds)
}
function Events-Since([string]$Role, [string]$Pattern, [int]$From) {
    $name = $script:rolePorts[$Role]
    foreach ($e in $script:events) {
        if ($e.Index -ge $From -and $e.Port -eq $name -and $e.Line -match $Pattern) { $e }
    }
}
function Send([string]$Role, [string]$Command) {
    Pump
    $from = $script:events.Count
    $name = $script:rolePorts[$Role]
    if (!$name) { throw "Unknown device role $Role" }
    Log "$name $Role CMD $Command"
    $script:links[$name].Serial.WriteLine($Command)
    return $from
}
function Expect([string]$Role, [string]$Command, [string]$Pattern, [double]$Seconds = 6) {
    $from = Send $Role $Command
    return (Wait-Role $Role $Pattern $from $Seconds)
}
function Connect-Both {
    $names = @([System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object)
    if ($names.Count -lt 2) {
        Write-Host "Waiting for both ESP32 serial ports to enumerate..."
        $enumeration = [Diagnostics.Stopwatch]::StartNew()
        do {
            Start-Sleep -Milliseconds 500
            $names = @([System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object)
        } while ($names.Count -lt 2 -and $enumeration.Elapsed.TotalSeconds -lt 45)
    }
    if ($names.Count -lt 2) { throw "Two serial ports required; detected: $($names -join ', ')" }
    if ($names.Count -gt 2) {
        Write-Host "Available ports: $($names -join ', ')"
        $selection = Read-Host "Enter only the two ESP32 COM port names (separated by spaces)"
        $chosen = @($selection.ToUpperInvariant() -split '[,\s]+' | Where-Object { $_ })
        Assert-True ($chosen.Count -eq 2 -and $chosen[0] -ne $chosen[1] -and $names -contains $chosen[0] -and $names -contains $chosen[1]) 'Invalid port selection'
        $names = $chosen
    }
    foreach ($name in $names) { Open-Port $name }
    Pump-For 3
    # Query both roles, rather than trusting COM numbering or IDE sketch names.
    foreach ($name in $names) {
        $from = $script:events.Count
        Log "$name ? CMD STATUS"
        $script:links[$name].Serial.WriteLine('STATUS')
        $e = Wait-Port $name '^(BUOY|GATEWAY) [A-Z_]+ ' $from 8
        $role = ($e.Line -split ' ')[0]
        Assert-True (!$script:rolePorts.ContainsKey($role)) "Two devices claim role $role"
        Assert-True ($e.Line -match "^$role READY ") "Device not ready: $($e.Line)"
        $script:rolePorts[$role] = $name
        $script:links[$name].Role = $role
    }
    Assert-True ($script:rolePorts.ContainsKey('BUOY') -and $script:rolePorts.ContainsKey('GATEWAY')) 'One buoy and one gateway required'
    Write-Host "Detected GATEWAY=$($script:rolePorts['GATEWAY']) BUOY=$($script:rolePorts['BUOY'])"
    Log "ROLE_MAP GATEWAY=$($script:rolePorts['GATEWAY']) BUOY=$($script:rolePorts['BUOY'])"
}
function Status([string]$Role) {
    return (Expect $Role 'STATUS' "^$Role [A-Z_]+ " 8)
}
function Number([string]$Line, [string]$Field) {
    $m = [regex]::Match($Line, "(?:^|\s)$([regex]::Escape($Field))=(\d+)(?:\s|$)")
    if (!$m.Success) { throw "Missing numeric field $Field in: $Line" }
    return [uint64]::Parse($m.Groups[1].Value)
}
function Ready-Status([string]$Role) {
    $e = Status $Role
    Assert-True ($e.Line -match "^$Role READY ") "Device no longer ready: $($e.Line)"
    return $e
}
function Records {
    $e = Ready-Status 'GATEWAY'
    return (Number $e.Line 'records')
}
function Pending {
    $e = Ready-Status 'BUOY'
    return (Number $e.Line 'pending')
}
function Wait-Empty([double]$Seconds = 75) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    do {
        $n = Pending
        if ($n -eq 0) { return }
        Pump-For 1.5
    } while ($sw.Elapsed.TotalSeconds -lt $Seconds)
    throw "Queue did not drain within $Seconds seconds (pending=$n)"
}
function New-Sample {
    Pump-For 1.2
    $from = Send 'BUOY' 'SAMPLE'
    $e = Wait-Role 'BUOY' '^(ENQUEUED |ENQUEUE_FAILED$|SAMPLE_WAIT$)' $from 8
    Assert-True ($e.Line -match '^ENQUEUED ') "Sample failed: $($e.Line)"
    return [pscustomobject]@{ From = $from; Event = $e }
}
function Delivered($Sample, [double]$Seconds = 25) {
    $ack = Wait-Role 'BUOY' '^ACK_COMMITTED pending=0$' $Sample.From $Seconds
    $txs = @(Events-Since 'BUOY' '^TX type=1 seq=\d+ bytes=56$' $Sample.From)
    Assert-True ($txs.Count -ge 1) 'No 56-byte DATA TX observed'
    Assert-True ((Pending) -eq 0) 'Queue was not empty after ACK'
    return [pscustomobject]@{ Ack = $ack; Txs = $txs; Sequence = (Number $txs[0].Line 'seq') }
}
function Snapshot {
    $from = Send 'GATEWAY' 'DUMP'
    $begin = Wait-Role 'GATEWAY' '^CSV_BEGIN$' $from 8
    $end = Wait-Role 'GATEWAY' '^CSV_(END|FAILED)$' ($begin.Index + 1) 75
    Assert-True ($end.Line -eq 'CSV_END') 'Gateway CSV export failed'
    $all = @($script:events | Where-Object {
        $_.Port -eq $script:rolePorts['GATEWAY'] -and $_.Index -gt $begin.Index -and $_.Index -lt $end.Index
    } | ForEach-Object { $_.Line })
    $header = 'network_id,source_id,destination_id,key_id,sequence,measurement_id,timestamp,time_status,temperature_status,temperature_centi_c,water_level_status,water_level_adc,ph_status,ph_mv,turbidity_status,turbidity_mv'
    Assert-True ($all.Count -ge 1 -and $all[0] -eq $header) 'Unexpected CSV schema'
    $rows = @($all | Select-Object -Skip 1)
    foreach ($row in $rows) { Assert-True ($row -match '^-?\d+(,-?\d+){15}$') "Malformed CSV row: $row" }
    $objects = @($all | ConvertFrom-Csv)
    Assert-True ($objects.Count -eq $rows.Count) 'CSV parsed row count mismatch'
    $seen = @{}
    foreach ($obj in $objects) {
        $id = "$($obj.network_id)/$($obj.source_id)/$($obj.measurement_id)"
        Assert-True (!$seen.ContainsKey($id)) "Duplicate logical measurement in CSV: $id"
        $seen[$id] = $true
    }
    return [pscustomobject]@{ Rows = $rows; Data = $objects; Header = $header }
}
function Next-Block([uint64]$Id) {
    Assert-True ($Id -gt 0 -and $Id -lt 9007199254740000) "Counter outside supported bench comparison range: $Id"
    return [uint64]([Math]::Floor(([double]$Id - 1) / 256) * 256 + 257)
}
function Set-Gateway-Time {
    $epoch = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
    $null = Expect 'GATEWAY' "TIME $epoch" '^TIME_SET$' 8
}
function Wait-Clock([double]$Seconds = 55) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    do {
        $s = Ready-Status 'BUOY'
        $epoch = Number $s.Line 'epoch'
        if ($epoch -gt 0) {
            $pcEpoch = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
            $diff = [Math]::Abs([double]$epoch - [double]$pcEpoch)
            Assert-True ($diff -le 10) "Buoy clock is not within 10 seconds of PC UTC (delta=$diff)"
            return $epoch
        }
        Pump-For 2
    } while ($sw.Elapsed.TotalSeconds -lt $Seconds)
    throw 'Time synchronization timed out'
}

$ok = $false
try {
    Write-Host "MARINE HARDWARE SUITE | base 8dc5a0c"
    Write-Host "No firmware upload or storage reset. Close Arduino IDE before running."
    Log 'START'
    Connect-Both
    $null = Expect 'BUOY' 'STOP' '^SAMPLING_STOPPED$'
    $null = Expect 'BUOY' 'RESUME_TX' '^TX_RESUMED$'
    Wait-Empty 90
    $gs = Ready-Status 'GATEWAY'
    Assert-True ((Number $gs.Line 'remaining') -ge 10) 'Not enough gateway journal capacity for suite'
    $baseline = Number $gs.Line 'records'
    Result 'CONNECT' 'PASS' "both READY; baseline records=$baseline"

    $script:stage = 'SECURE_DATA'
    $sample = New-Sample
    $delivery = Delivered $sample
    $count = Records
    Assert-True ($count -eq ($baseline + 1)) "Expected exactly one new gateway receipt; actual records=$count"
    Result $script:stage 'PASS' "56-byte DATA seq=$($delivery.Sequence); ACK committed; records=$count; $($sample.Event.Line)"

    $script:stage = 'DATA_LOSS_RETRY'
    $null = Expect 'BUOY' 'DROP_DATA' '^DROP_DATA_ARMED$'
    $sample = New-Sample
    $null = Wait-Role 'BUOY' '^TEST_DROP_DATA$' $sample.From 15
    $null = Wait-Role 'BUOY' '^TX_SEND_FAILED$' $sample.From 5
    $delivery = Delivered $sample
    $newCount = Records
    Assert-True ($newCount -eq ($count + 1)) 'Dropped DATA recovery should add one gateway receipt'
    $count = $newCount
    Result $script:stage 'PASS' "intentional first DATA drop, retry seq=$($delivery.Sequence), ACK, records=$count"

    $script:stage = 'ACK_LOSS_DEDUP'
    $null = Expect 'GATEWAY' 'DROP_ACK' '^DROP_ACK_ARMED$'
    $sample = New-Sample
    $null = Wait-Role 'GATEWAY' '^TEST_DROP_ACK$' $sample.From 20
    $delivery = Delivered $sample
    Assert-True ($delivery.Txs.Count -ge 2) 'Expected at least two DATA transmissions after lost ACK'
    foreach ($tx in $delivery.Txs) {
        Assert-True ((Number $tx.Line 'seq') -eq $delivery.Sequence) 'Retry changed DATA sequence'
    }
    $preDataSeq = $delivery.Sequence
    $newCount = Records
    Assert-True ($newCount -eq ($count + 1)) 'Lost ACK retransmission produced an extra gateway receipt or none'
    $count = $newCount
    Result $script:stage 'PASS' "same seq=$preDataSeq sent $($delivery.Txs.Count) times; one durable receipt"

    $script:stage = 'EXACT_REPLAY'
    $null = Expect 'BUOY' 'PAUSE_TX' '^TX_PAUSED$'
    Pump-For 2.2
    $from = Send 'BUOY' 'REPLAY'
    $null = Wait-Role 'BUOY' '^TEST_REPLAY$' $from 6
    $reply = Wait-Role 'GATEWAY' '^TX type=2 seq=\d+ bytes=45$' $from 15
    $preAckSeq = Number $reply.Line 'seq'
    $null = Wait-Role 'GATEWAY' '^RX_ACCEPTED$' $from 8
    Assert-True ((Records) -eq $count) 'Exact replay inserted an extra gateway receipt'
    Result $script:stage 'PASS' "replayed recent DATA re-ACKed; no new receipt; ACK seq=$preAckSeq"

    $script:stage = 'TAMPER_REJECTION'
    Pump-For 2.2
    $from = Send 'BUOY' 'TAMPER'
    $null = Wait-Role 'BUOY' '^TEST_TAMPER$' $from 6
    $null = Wait-Role 'GATEWAY' '^RX_REJECTED$' $from 15
    Pump-For 2
    $acks = @(Events-Since 'GATEWAY' '^TX type=2 ' $from)
    Assert-True ($acks.Count -eq 0) 'Gateway ACKed a tampered frame'
    Assert-True ((Records) -eq $count) 'Tampered frame changed journal count'
    Result $script:stage 'PASS' 'modified authentication tag rejected; no ACK or journal append'

    $script:stage = 'OFFLINE_QUEUE'
    $beforePower = Snapshot
    Assert-True ($beforePower.Rows.Count -gt 0) 'No existing CSV records to validate across power loss'
    $sample1 = New-Sample
    $sample2 = New-Sample
    Assert-True ((Pending) -eq 2) 'Expected two queued unsent measurements'
    Assert-True ((Records) -eq $count) 'Paused buoy sent measurements unexpectedly'
    $prePowerRecords = $count
    Result $script:stage 'PASS' "2 queued samples while TX paused; gateway unchanged; CSV rows=$($beforePower.Rows.Count)"

    $script:stage = 'POWER_LOSS_RECOVERY'
    $oldPorts = @($script:links.Keys)
    Close-Ports
    Write-Host ""
    Write-Host "PHYSICAL STEP: UNPLUG BOTH ESP32 USB cables (and any other power source)."
    Write-Host "Do NOT plug them back until this window says RECONNECT."
    $sw = [Diagnostics.Stopwatch]::StartNew()
    do {
        $present = @([System.IO.Ports.SerialPort]::GetPortNames())
        $stillPresent = @($oldPorts | Where-Object { $present -contains $_ })
        if ($stillPresent.Count -eq 0) { break }
        Start-Sleep -Milliseconds 250
    } while ($sw.Elapsed.TotalSeconds -lt 120)
    Assert-True ($stillPresent.Count -eq 0) 'Both USB disconnects were not observed'
    Log 'BOTH_PORTS_DISCONNECTED'
    Start-Sleep -Seconds 5
    Write-Host "RECONNECT: connect GATEWAY first, then BUOY. Wait for both USB ports."
    $null = Read-Host 'Press Enter after both boards are connected again'
    Connect-Both
    $null = Expect 'BUOY' 'STOP' '^SAMPLING_STOPPED$'
    $null = Expect 'BUOY' 'RESUME_TX' '^TX_RESUMED$'
    Set-Gateway-Time
    Wait-Empty 115
    $afterPower = Snapshot
    foreach ($row in $beforePower.Rows) {
        Assert-True ($afterPower.Rows -contains $row) 'A pre-power-loss CSV row disappeared or changed'
    }
    $newRows = @($afterPower.Rows | Where-Object { $beforePower.Rows -notcontains $_ })
    Assert-True ($newRows.Count -eq 2 -and $afterPower.Rows.Count -eq ($beforePower.Rows.Count + 2)) "Expected both queued logical measurements after restart; new CSV rows=$($newRows.Count)"
    $afterPowerRecords = Records
    Assert-True ($afterPowerRecords -ge ($prePowerRecords + 2)) 'Gateway durable receipts did not survive restart'
    $newObjects = @((@($afterPower.Header) + $newRows) | ConvertFrom-Csv)
    $minNextData = Next-Block $preDataSeq
    foreach ($obj in $newObjects) { Assert-True ([uint64]$obj.sequence -ge $minNextData) "Data sequence did not advance into a new reserved range: $($obj.sequence)" }
    $maxQueuedId = [uint64](($newObjects | ForEach-Object { [uint64]$_.measurement_id } | Measure-Object -Maximum).Maximum)
    Result $script:stage 'PASS' "both USB disconnects observed; old CSV rows retained; 2 queued measurements delivered; DATA seq >= $minNextData; receipts=$afterPowerRecords"

    $script:stage = 'TIME_SYNC'
    $epoch = Wait-Clock 55
    Result $script:stage 'PASS' "buoy epoch=$epoch within 10 seconds of PC UTC; set by gateway"

    $script:stage = 'COUNTERS_AND_CSV'
    $sample = New-Sample
    Assert-True ((Number $sample.Event.Line 'time_status') -eq 2) 'New sample lacks synchronized time status'
    $delivery = Delivered $sample
    $reply = Wait-Role 'GATEWAY' '^TX type=2 seq=\d+ bytes=45$' $sample.From 10
    $postAckSeq = Number $reply.Line 'seq'
    Assert-True ($postAckSeq -ge (Next-Block $preAckSeq)) 'Gateway ACK sequence did not advance into a new reserved range'
    $null = Expect 'BUOY' 'PAUSE_TX' '^TX_PAUSED$'
    Pump-For 2
    $finalCsv = Snapshot
    foreach ($row in $afterPower.Rows) {
        Assert-True ($finalCsv.Rows -contains $row) 'Stored CSV row missing in final export'
    }
    $finalNew = @($finalCsv.Rows | Where-Object { $afterPower.Rows -notcontains $_ })
    Assert-True ($finalNew.Count -eq 1) 'Expected exactly one additional logical CSV row'
    $finalObjects = @((@($finalCsv.Header) + $finalNew) | ConvertFrom-Csv)
    $obj = $finalObjects[0]
    Assert-True ([uint64]$obj.sequence -eq $delivery.Sequence) 'Final CSV sequence differs from observed TX'
    Assert-True ([uint64]$obj.measurement_id -ge (Next-Block $maxQueuedId)) 'Measurement ID did not advance into a new reserved range'
    Assert-True ([uint64]$obj.time_status -eq 2 -and [uint64]$obj.timestamp -gt 0) 'Final CSV has no synchronized timestamp'
    $pcEpoch = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
    $clockDelta = [Math]::Abs([double]$obj.timestamp - [double]$pcEpoch)
    Assert-True ($clockDelta -le 45) "Final CSV timestamp unexpectedly far from PC UTC: $clockDelta"
    $finalRecords = Records
    Assert-True ($finalRecords -ge ($afterPowerRecords + 1)) 'Additional gateway receipt missing'
    Assert-True ((Pending) -eq 0) 'Pending queue is not empty at finish'
    $csvPath = [IO.Path]::ChangeExtension($script:logPath, '.csv')
    (@($finalCsv.Header) + $finalCsv.Rows) | Set-Content -LiteralPath $csvPath -Encoding ASCII
    Log "CSV_FILE $csvPath"
    Result $script:stage 'PASS' "gateway ACK seq=$postAckSeq; measurement id=$($obj.measurement_id); final unique CSV rows=$($finalCsv.Rows.Count); records=$finalRecords; pending=0"
    $ok = $true
}
catch {
    Result $script:stage 'FAIL' $_.Exception.Message
    Write-Host "Stopped at $($script:stage). No further tests attempted."
    Write-Host "Recent serial lines:"
    $script:events | Select-Object -Last 30 | ForEach-Object { Write-Host ("{0}: {1}" -f $_.Port,$_.Line) }
}
finally {
    Close-Ports
    Write-Host ""
    Write-Host "=== MARINE_TEST_RESULTS ==="
    foreach ($r in $script:results) { Write-Host $r }
    if ($ok) {
        Write-Host "SUITE_PASS"
        Write-Host "Buoy sampling stopped and TX paused; pending=0."
        Write-Host "CSV: $csvPath"
        Log 'SUITE_PASS'
    } else {
        Write-Host "SUITE_INCOMPLETE"
        Log 'SUITE_INCOMPLETE'
    }
    Write-Host "LOG: $script:logPath"
    Write-Host "=== END_MARINE_TEST_RESULTS ==="
    $script:writer.Dispose()
}
if (!$ok) { exit 1 }
