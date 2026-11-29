<#
  .SYNOPSIS
  Use run-clang-tidy to scan the entire project. Requires a succesful configuratin to generate compile_commands.json
#>
param
(
   [string] $BuildDir = "build\ci-static-analysis\",
   [string] $RunClangTidyPath = "$env:ProgramFiles\LLVM\bin\run-clang-tidy",
   [int] $Jobs = 16,
   [switch] $Fix
)

$ErrorActionPreference = 'Stop'

$RepoDir = Split-Path $PSScriptRoot
$saved_location = Get-Location
Write-Host "current directory: $saved_location"
Write-Host "changing to $RepoDir"
Set-Location $RepoDir

try
{
   if ($Fix)
   {
      Write-Host "Running clang-tidy with fix enabled for $BuildDir ..." -ForegroundColor Cyan
      $FixArg = "-fix"
   }
   else
   {
      Write-Host "Running clang-tidy for $BuildDir ..." -ForegroundColor Cyan
      $FixArg = ""
   }
   # run-clang-tidy looks up clang-tidy on PATH by default, which may find a different LLVM version (e.g. the one bundled with
   # Visual Studio) than the compiler that built the PCH files. Always use the tools that sit next to run-clang-tidy.
   $LlvmBinDir    = Split-Path $RunClangTidyPath
   $ClangTidyPath = Join-Path $LlvmBinDir 'clang-tidy.exe'
   $ApplyReplPath = Join-Path $LlvmBinDir 'clang-apply-replacements.exe'
   if (-not (Test-Path $ClangTidyPath))
   {
      throw "clang-tidy not found at '$ClangTidyPath'"
   }
   Write-Host "Using clang-tidy at $ClangTidyPath"

   $JobsArg = "-j $Jobs"
   python "$RunClangTidyPath" -clang-tidy-binary "$ClangTidyPath" -clang-apply-replacements-binary "$ApplyReplPath" -source-filter '.*ctBrowse.*\.cpp' -quiet -use-color $JobsArg $FixArg -p $BuildDir
}
finally
{
   Set-Location $saved_location
}
