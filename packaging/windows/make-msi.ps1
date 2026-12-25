# Builds a per-user MSI (no admin, installs under %LOCALAPPDATA%\Programs\ECCE)
# from a finished install tree, i.e. the one the zip is made from.
#   make-msi.ps1 -Tree stage\ecce -Version 9.0.0-alpha.6 -Out dist\ECCE-windows-9.0.0-alpha.6.msi
# Needs the .NET tool "wix" (v5) and its Util and UI extensions; see build.yml.
# WiX is run directly: CPack's WiX generator wants to do the install step
# itself, but this tree is completed afterwards by the bundle scripts.
param([string]$Tree, [string]$Version, [string]$Out)
$ErrorActionPreference = "Stop"
$Tree = (Resolve-Path $Tree).Path

# MSI wants a.b.c.d numbers.  alpha.N -> a.b.c.N, beta.N -> a.b.c.(100+N),
# rc.N -> a.b.c.(200+N), a release -> a.b.c.1000, so Apps & Features shows
# them in release order.  Windows Installer ignores the 4th field when
# comparing, hence AllowSameVersionUpgrades below.
if ($Version -notmatch '^(\d+)\.(\d+)\.(\d+)(?:-([A-Za-z]+)\.?(\d+))?') { throw "version $Version" }
$n = if (-not $Matches[5]) { 1000 }
     else { @{ alpha = 0; beta = 100; rc = 200 }[$Matches[4].ToLower()] + [int]$Matches[5] }
$msiVer = "$($Matches[1]).$($Matches[2]).$($Matches[3]).$n"

$ids = @{}; $nid = 0
$sb = New-Object System.Text.StringBuilder
function Esc($s) { [Security.SecurityElement]::Escape($s) }
# Stable per path, so upgrades see the same component.
function DirGuid($d) {
  $rel = $d.Substring($Tree.Length).ToLowerInvariant()
  $h = [Security.Cryptography.MD5]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes("ecce-dir:$rel"))
  (New-Object Guid (,$h)).ToString().ToUpper()
}
function Emit($dir, $indent) {
  # Empty directories (the shell's tmp) are not installed unless something creates them.
  if (-not (Get-ChildItem -LiteralPath $dir -Force)) {
    $script:nid++
    [void]$sb.AppendLine("$indent<Component Id=`"c$nid`" Guid=`"$(DirGuid $dir)`"><CreateFolder /></Component>")
  }
  # One component per directory, not per file: Windows Installer registers
  # and unregisters each component (#257).  The major upgrade removes the
  # old product first, so a directory's file list may change between versions.
  $files = @(Get-ChildItem -LiteralPath $dir -File)
  if ($files.Count) {
    $script:nid++
    [void]$sb.AppendLine("$indent<Component Id=`"c$nid`" Guid=`"$(DirGuid $dir)`">")
    $key = " KeyPath=`"yes`""
    foreach ($f in $files) {
      $script:nid++
      [void]$sb.AppendLine("$indent  <File Id=`"f$nid`" Source=`"$(Esc $f.FullName)`"$key />")
      $key = ""
    }
    [void]$sb.AppendLine("$indent</Component>")
  }
  foreach ($d in Get-ChildItem -LiteralPath $dir -Directory) {
    $script:nid++
    [void]$sb.AppendLine("$indent<Directory Id=`"d$nid`" Name=`"$(Esc $d.Name)`">")
    Emit $d.FullName "$indent  "
    [void]$sb.AppendLine("$indent</Directory>")
  }
}
Emit $Tree "      "

$refs = New-Object System.Text.StringBuilder
foreach ($m in [regex]::Matches($sb.ToString(), 'Component Id="(c\d+)"')) {
  [void]$refs.AppendLine("      <ComponentRef Id=`"$($m.Groups[1].Value)`" />")
}

# Fixed: the same product line must keep the same UpgradeCode.
$upgrade = "6b1f5d0e-3c52-4c0a-9a43-2f6f3c1e9d17"
$wxs = @"
<Wix xmlns="http://wixtoolset.org/schemas/v4/wxs" xmlns:ui="http://wixtoolset.org/schemas/v4/wxs/ui">
  <Package Name="ECCE" Manufacturer="FriendsofECCE" Version="$msiVer" UpgradeCode="$upgrade"
           Scope="perUser" InstallerVersion="500" Language="1033">
    <MajorUpgrade AllowSameVersionUpgrades="yes" Schedule="afterInstallValidate"
      DowngradeErrorMessage="A newer version of ECCE is already installed." />
    <MediaTemplate EmbedCab="yes" CompressionLevel="high" />
    <!-- Start menu icon: bitmap frames at the small sizes (ecce.ico, PNG frames, is the programs' own). -->
    <Icon Id="ecce.ico" SourceFile="$(Esc (Join-Path $PSScriptRoot "ecce-menu.ico"))" />
    <Property Id="ARPPRODUCTICON" Value="ecce.ico" />
    <Property Id="ARPCOMMENTS" Value="ECCE $Version (Windows client, experimental)" />
    <Property Id="INSTALLFOLDER_PATH">
      <RegistrySearch Id="InstDir" Root="HKCU" Key="Software\FriendsofECCE\ECCE" Name="InstallDir" Type="directory" />
    </Property>

    <!-- The folder to clear at uninstall; the search finds nothing in an install that lost its registry value. -->
    <SetProperty Id="INSTALLFOLDER_PATH" Value="[LocalAppDataFolder]Programs\ECCE\" Sequence="execute" After="AppSearch"
                 Condition="NOT INSTALLFOLDER_PATH" />

    <!-- No restore point, short costing, fewer progress messages (#815). -->
    <Property Id="MSIFASTINSTALL" Value="7" />

    <!-- The picture helper has no window; while it runs, Windows Installer stops
         at a "files in use" question the user cannot answer by closing anything (#815). -->
    <SetProperty Action="SetStopHelper" Id="WixQuietExecCmdLine" Sequence="execute" Before="StopHelper"
                 Value="&quot;[System64Folder]taskkill.exe&quot; /F /IM vizthumbnail.exe" />
    <CustomAction Id="StopHelper" BinaryRef="Wix4UtilCA_X64" DllEntry="WixQuietExec" Execute="immediate" Return="ignore" />

    <!-- The whole program folder in one go, with the files the program wrote into it, before
         Windows Installer's own pass: that takes up to 20 ms for a file that is there and
         under 1 ms for one that is gone.  ecce-local and ~/.ECCE are elsewhere.
         Not util:RemoveFolderEx: its wildcards make a second pass over every file. -->
    <SetProperty Id="ClearFolder" Sequence="execute" Before="ClearFolder"
                 Value="&quot;[System64Folder]cmd.exe&quot; /D /C rmdir /S /Q &quot;[INSTALLFOLDER_PATH]&quot;" />
    <CustomAction Id="ClearFolder" BinaryRef="Wix4UtilCA_X64" DllEntry="WixQuietExec" Execute="deferred" Impersonate="yes" Return="ignore" />
    <InstallExecuteSequence>
      <Custom Action="StopHelper" Before="InstallValidate" />
      <!-- Rollback keeps a copy of each file still there until the end.  An upgrade keeps it. -->
      <DisableRollback After="InstallInitialize" Condition="REMOVE=&quot;ALL&quot; AND NOT UPGRADINGPRODUCTCODE" />
      <!-- Only a folder of its own: in one the user shares with other programs Windows Installer
           removes ECCE's files and nothing else. -->
      <Custom Action="ClearFolder" Before="RemoveFiles" Condition="REMOVE=&quot;ALL&quot; AND INSTALLFOLDER_PATH ~&gt;&gt; &quot;\ECCE\&quot;" />
    </InstallExecuteSequence>

    <!-- Welcome, progress and exit pages; Repair/Remove when run again.  The
         licence and folder pages are skipped: the location is fixed and per-user. -->
    <Property Id="WIXUI_EXITDIALOGOPTIONALTEXT"
      Value="ECCE is installed for your user only, in %LOCALAPPDATA%\Programs\ECCE. Start it from the Start menu: ECCE." />
    <Property Id="WIXUI_EXITDIALOGOPTIONALCHECKBOXTEXT" Value="Launch ECCE" />
    <CustomAction Id="LaunchEcce" Directory="INSTALLFOLDER" Impersonate="yes" Return="asyncNoWait"
      ExeCommand="&quot;[SystemFolder]wscript.exe&quot; //B //Nologo &quot;[INSTALLFOLDER]ecce.vbs&quot;" />
    <UI>
      <!-- Without an ActionText row the progress page prints the default template, 'File: [1], Directory: [9], Size: [6]'; a row with no Template prints only the Message. -->
      <ProgressText Action="InstallFiles" Message="Copying files" />
      <ProgressText Action="RemoveFiles" Message="Removing files" />
      <ProgressText Action="CreateShortcuts" Message="Creating shortcuts" />
      <ProgressText Action="RemoveShortcuts" Message="Removing shortcuts" />
      <ProgressText Action="WriteRegistryValues" Message="Writing registry values" />
      <ProgressText Action="RemoveRegistryValues" Message="Removing registry values" />
      <ProgressText Action="CreateFolders" Message="Creating folders" />
      <ProgressText Action="RemoveFolders" Message="Removing folders" />
      <ProgressText Action="RegisterProduct" Message="Registering product" />
      <ProgressText Action="PublishFeatures" Message="Publishing features" />
      <ProgressText Action="UnpublishFeatures" Message="Unpublishing features" />
      <ProgressText Action="RemoveExistingProducts" Message="Removing the previous version" />
      <ui:WixUI Id="WixUI_InstallDir" InstallDirectory="INSTALLFOLDER" />
      <Publish Dialog="WelcomeDlg" Control="Next" Event="NewDialog" Value="VerifyReadyDlg" Order="5" Condition="NOT Installed" />
      <Publish Dialog="VerifyReadyDlg" Control="Back" Event="NewDialog" Value="WelcomeDlg" Order="5" Condition="NOT Installed" />
      <Publish Dialog="ExitDialog" Control="Finish" Event="DoAction" Value="LaunchEcce" Order="999"
               Condition="WIXUI_EXITDIALOGOPTIONALCHECKBOX = 1 AND NOT Installed" />
    </UI>

    <StandardDirectory Id="LocalAppDataFolder">
      <Directory Id="ProgramsDir" Name="Programs">
        <Directory Id="INSTALLFOLDER" Name="ECCE">
$($sb.ToString())
        </Directory>
      </Directory>
    </StandardDirectory>
    <StandardDirectory Id="ProgramMenuFolder">
      <Directory Id="MenuDir" Name="ECCE">
        <Component Id="MenuShortcut" Guid="*">
          <Shortcut Id="EcceShortcut" Name="ECCE" Description="ECCE computational chemistry"
                    Target="[SystemFolder]wscript.exe"
                    Arguments="//B //Nologo &quot;[INSTALLFOLDER]ecce.vbs&quot;"
                    WorkingDirectory="INSTALLFOLDER" Icon="ecce.ico" IconIndex="0" />
          <RemoveFolder Id="RmMenu" On="uninstall" />
          <RegistryValue Root="HKCU" Key="Software\FriendsofECCE\ECCE" Name="InstallDir"
                         Type="string" Value="[INSTALLFOLDER]" KeyPath="yes" />
        </Component>
      </Directory>
    </StandardDirectory>
    <!-- "Open with ECCE" for structure files (#1069).  A ProgId of ECCE's own; .mvm
         is ECCE's format and defaults to it, while .xyz/.pdb/.cif belong to other
         programs too and only get ECCE in their Open with list. -->
    <Component Id="FileTypes" Directory="MenuDir" Guid="*">
      <RegistryValue Root="HKCU" Key="Software\Classes\ECCE.Structure" Type="string" Value="ECCE structure" KeyPath="yes" />
      <RegistryValue Root="HKCU" Key="Software\Classes\ECCE.Structure\shell\open" Type="string" Value="Open with ECCE" />
      <RegistryValue Root="HKCU" Key="Software\Classes\ECCE.Structure\shell\open\command" Type="string"
        Value="&quot;[SystemFolder]wscript.exe&quot; //B //Nologo &quot;[INSTALLFOLDER]ecce.vbs&quot; &quot;%1&quot;" />
      <RegistryValue Root="HKCU" Key="Software\Classes\.mvm" Type="string" Value="ECCE.Structure" />
      <RegistryValue Root="HKCU" Key="Software\Classes\.mvm\OpenWithProgids" Name="ECCE.Structure" Type="string" Value="" />
      <RegistryValue Root="HKCU" Key="Software\Classes\.xyz\OpenWithProgids" Name="ECCE.Structure" Type="string" Value="" />
      <RegistryValue Root="HKCU" Key="Software\Classes\.pdb\OpenWithProgids" Name="ECCE.Structure" Type="string" Value="" />
      <RegistryValue Root="HKCU" Key="Software\Classes\.cif\OpenWithProgids" Name="ECCE.Structure" Type="string" Value="" />
    </Component>
    <Feature Id="Main" Title="ECCE" Level="1">
      <ComponentRef Id="MenuShortcut" />
      <ComponentRef Id="FileTypes" />
$($refs.ToString())    </Feature>
  </Package>
</Wix>
"@
$work = Join-Path ([IO.Path]::GetTempPath()) "ecce-msi"
New-Item -ItemType Directory -Force $work | Out-Null
$wxsFile = "$work\ecce.wxs"
[IO.File]::WriteAllText($wxsFile, $wxs, (New-Object Text.UTF8Encoding $false))
New-Item -ItemType Directory -Force (Split-Path -Parent $Out) | Out-Null
# (wix build does no ICE validation; per-user files would trip ICE38/64/91.)
wix build -arch x64 -ext WixToolset.Util.wixext -ext WixToolset.UI.wixext -o $Out $wxsFile
if ($LASTEXITCODE -ne 0) { throw "wix build failed" }
"{0}: {1:N1} MB, ProductVersion {2}" -f $Out, ((Get-Item $Out).Length / 1MB), $msiVer
