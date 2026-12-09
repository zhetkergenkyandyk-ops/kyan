# «Иллюзия тени» — запуск игры с озвучкой.
# В Quanta Engine нет звукового API: игра печатает «@VOICE <файл> <громкость> <канал>»,
# а этот скрипт проигрывает mp3 (нейроголоса Microsoft) через Windows Media (PresentationCore).
$ErrorActionPreference = 'SilentlyContinue'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Add-Type -AssemblyName PresentationCore
$inv = [Globalization.CultureInfo]::InvariantCulture

$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = Join-Path $root 'Quanta.exe'
$psi.Arguments = '--run game'
$psi.WorkingDirectory = $root
$psi.UseShellExecute = $false
$psi.RedirectStandardOutput = $true
$psi.StandardOutputEncoding = [System.Text.Encoding]::UTF8
$game = [System.Diagnostics.Process]::Start($psi)

$channels = @{}
$log = Join-Path $root 'game_log.txt'
$w = New-Object System.IO.StreamWriter($log, $false, [System.Text.Encoding]::UTF8)
while ($null -ne ($line = $game.StandardOutput.ReadLine())) {
  if ($line.StartsWith('@VOICE_STOP')) {
    $c = $line.Substring(11).Trim()
    foreach ($k in @($channels.Keys)) {
      if ($c -eq 'all' -or $k -eq $c) { $channels[$k].Stop(); $channels[$k].Close(); $channels.Remove($k) }
    }
    continue
  }
  if ($line.StartsWith('@VOICE ')) {
    $a = $line.Split(' ')
    $file = Join-Path $root ('game\assets\' + $a[1].Replace('/', '\'))
    if (Test-Path $file) {
      $c = $a[3]
      if ($channels.ContainsKey($c)) { $channels[$c].Stop(); $channels[$c].Close() }
      $mp = New-Object System.Windows.Media.MediaPlayer
      $mp.Open([Uri]$file)
      $mp.Volume = [double]::Parse($a[2], $inv)
      $mp.Play()
      $channels[$c] = $mp
    }
    continue
  }
  $w.WriteLine($line); $w.Flush()
}
$w.Close()
