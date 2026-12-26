# Presses "Install mods" in a running Overstrike window (UI Automation).
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$p = Get-Process Overstrike -ErrorAction Stop | Select-Object -First 1
$root = [System.Windows.Automation.AutomationElement]::FromHandle($p.MainWindowHandle)
$c = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, "Install mods")
$b = $root.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $c)
if (-not $b) { "no button"; exit 1 }
$b.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
"invoked"
