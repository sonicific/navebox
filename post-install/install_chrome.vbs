Option Explicit

Dim adminShell, commandLine
Dim shell, fso, tempDir, installerPath, downloadUrl
Dim http, stream, exitCode, fileSize

If Not WScript.Arguments.Named.Exists("elevated") Then
    Set adminShell = CreateObject("Shell.Application")

    commandLine = "/k cscript.exe //nologo " & _
                  Chr(34) & WScript.ScriptFullName & Chr(34) & _
                  " /elevated"

    On Error Resume Next
    Err.Clear

    adminShell.ShellExecute _
        "cmd.exe", _
        commandLine, _
        "", _
        "runas", _
        1

    If Err.Number <> 0 Then
        MsgBox "Can't run as Administrator." & vbCrLf & _
               "You may have cancelled the UAC dialog." & vbCrLf & _
               "Error: " & Err.Description, _
               vbCritical, _
               "Chrome Installer"
    End If

    WScript.Quit
End If

On Error GoTo 0

Set shell = CreateObject("WScript.Shell")
Set fso = CreateObject("Scripting.FileSystemObject")

tempDir = shell.ExpandEnvironmentStrings("%TEMP%")
installerPath = fso.BuildPath(tempDir, "ChromeInstaller.exe")

downloadUrl = "https://dl.google.com/chrome/install/latest/chrome_installer.exe"

WScript.Echo "=================================================="
WScript.Echo "        GOOGLE CHROME INSTALLER"
WScript.Echo "=================================================="
WScript.Echo ""
WScript.Echo "[OK] Script is running with Administrator privileges."
WScript.Echo "[INFO] Temporary directory: " & tempDir
WScript.Echo "[INFO] Installation file: " & installerPath
WScript.Echo ""

If fso.FileExists(installerPath) Then
    WScript.Echo "[INFO] Deleting existing Chrome Installer..."

    On Error Resume Next
    Err.Clear
    fso.DeleteFile installerPath, True

    If Err.Number <> 0 Then
        WScript.Echo "[ERROR] Cannot delete existing file."
        WScript.Echo "[ERROR] " & Err.Description
        WScript.Quit 1
    End If

    On Error GoTo 0
End If

WScript.Echo "[1/4] Connecting to Google's server..."
WScript.Echo "[INFO] " & downloadUrl
WScript.Echo ""

On Error Resume Next
Err.Clear

Set http = CreateObject("MSXML2.XMLHTTP.6.0")
http.Open "GET", downloadUrl, False
http.Send

If Err.Number <> 0 Then
    WScript.Echo "[ERROR] Cannot connect to Google's server."
    WScript.Echo "[ERROR] " & Err.Description
    WScript.Quit 1
End If

If http.Status <> 200 Then
    WScript.Echo "[ERROR] Cannot download Chrome Installer."
    WScript.Echo "[ERROR] HTTP status: " & http.Status
    WScript.Quit 1
End If

On Error GoTo 0

WScript.Echo "[OK] Connection successful."
WScript.Echo "[2/4] Downloading Chrome Installer..."
WScript.Echo ""

On Error Resume Next
Err.Clear

Set stream = CreateObject("ADODB.Stream")
stream.Type = 1
stream.Open
stream.Write http.ResponseBody
stream.SaveToFile installerPath, 2
stream.Close

If Err.Number <> 0 Then
    WScript.Echo "[ERROR] Cannot save Chrome Installer."
    WScript.Echo "[ERROR] " & Err.Description
    WScript.Quit 1
End If

On Error GoTo 0

If Not fso.FileExists(installerPath) Then
    WScript.Echo "[ERROR] File not found after download."
    WScript.Quit 1
End If

fileSize = fso.GetFile(installerPath).Size

WScript.Echo "[OK] Download completed."
WScript.Echo "[INFO] File size: " & fileSize & " bytes"
WScript.Echo ""

If fileSize < 100000 Then
    WScript.Echo "[ERROR] Downloaded file is too small or invalid."

    On Error Resume Next
    fso.DeleteFile installerPath, True
    On Error GoTo 0

    WScript.Quit 1
End If

WScript.Echo "[3/4] Installing Google Chrome..."
WScript.Echo "[INFO] Please wait, do not close this window."
WScript.Echo ""

On Error Resume Next
Err.Clear

exitCode = shell.Run( _
    Chr(34) & installerPath & Chr(34) & " /silent /install", _
    1, _
    True _
)

If Err.Number <> 0 Then
    WScript.Echo "[ERROR] Cannot run Chrome Installer."
    WScript.Echo "[ERROR] " & Err.Description
    WScript.Quit 1
End If

On Error GoTo 0

WScript.Echo "[OK] Chrome Installer completed."
WScript.Echo "[INFO] Exit code: " & exitCode
WScript.Echo ""

WScript.Echo "[4/4] Cleaning up temporary files..."

If fso.FileExists(installerPath) Then
    On Error Resume Next
    Err.Clear

    fso.DeleteFile installerPath, True

    If Err.Number <> 0 Then
        WScript.Echo "[WARNING] Cannot delete temporary file:"
        WScript.Echo installerPath
    Else
        WScript.Echo "[OK] Temporary installation file deleted."
    End If

    On Error GoTo 0
End If

WScript.Echo ""
WScript.Echo "=================================================="

If exitCode = 0 Then
    WScript.Echo "[SUCCESS] GOOGLE CHROME INSTALLED SUCCESSFULLY."
Else
    WScript.Echo "[WARNING] INSTALLER RETURNED CODE: " & exitCode
    WScript.Echo "[WARNING] Please check if Chrome has been installed."
End If

WScript.Echo "You can close this window."
