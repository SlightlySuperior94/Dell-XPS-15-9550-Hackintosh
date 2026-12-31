-- Install XPS EFI.app - buttons in front of install-xps-efi.command (no Terminal, no typing except the password
-- macOS itself asks for). Built by build-xps.command with osacompile; the script and its files are in
-- Contents/Resources/payload.

on run
	set appIcon to path to resource "applet.icns"
	set payload to (POSIX path of (path to me)) & "Contents/Resources/payload/"
	set installer to payload & "install-xps-efi.command"
	set homePath to POSIX path of (path to home folder)
	set backups to homePath & "XPSSMC-EFI-backups"
	set me_ to do shell script "id -un"
	set envBase to "XPSSMC_GUI=1 XPSSMC_BACKUP_DIR=" & quoted form of backups & " XPSSMC_OWNER=" & quoted form of me_ & " "

	set r to display dialog "This puts the Dell XPS 15 changes (SD card reader, XPSSMC) on this Mac's startup EFI." & return & return & "Nothing else on the EFI changes, and the current one is saved first, so it can always be put back." with title "Install XPS EFI" buttons {"Quit", "Put Back a Saved EFI...", "Install..."} default button "Install..." cancel button "Quit" with icon appIcon
	if button returned of r is "Put Back a Saved EFI..." then
		my restoreBackup(installer, backups, envBase, appIcon)
		return
	end if

	set r to display dialog "How should this Mac start up?" & return & return & "Normal: quiet and fast, for everyday use." & return & return & "Troubleshooting: shows the startup text and writes detailed logs, so problems (like the SD card) can be found. Switch back to Normal later." with title "Install XPS EFI" buttons {"Cancel", "Troubleshooting", "Normal"} default button "Normal" cancel button "Cancel" with icon appIcon
	set bootMode to "release"
	if button returned of r is "Troubleshooting" then set bootMode to "debug"
	set extra to ""
	if bootMode is "debug" then
		set r to display dialog "Also turn on the Thunderbolt test buttons in XPSSMC?" & return & return & "Only for Thunderbolt experiments. If you are not sure, choose No." with title "Install XPS EFI" 	buttons {"Yes", "No"} default button "No" with icon appIcon
		if button returned of r is "Yes" then
			set extra to "XPSSMC_TBTEST=1 "
		else
			set extra to "XPSSMC_TBTEST=0 "
		end if
	else
		set extra to "XPSSMC_TBTEST=0 "
	end if

	-- plan (asks for the password once; macOS remembers it for the next step)
	try
		set plan to do shell script envBase & extra & "XPSSMC_PLAN_ONLY=1 /bin/bash " & quoted form of installer & " " & bootMode with administrator privileges
	on error errMsg number errNum
		if errNum is -128 then return
		my showLog("The EFI could not be read.", appIcon)
		return
	end try
	set r to display dialog "These changes will be made:" & return & return & plan with title "Install XPS EFI" buttons {"Cancel", "Install"} default button "Install" cancel button "Cancel" with icon appIcon
	try
		set doneMsg to do shell script envBase & extra & "XPSSMC_YES=1 /bin/bash " & quoted form of installer & " " & bootMode with administrator privileges
	on error errMsg number errNum
		if errNum is -128 then return
		my showLog("Installing did not finish. The saved EFI is in your home folder, XPSSMC-EFI-backups.", appIcon)
		return
	end try
	my finish("Installed. Restart the Mac to use it." & return & return & "The EFI from before is saved in your home folder, in XPSSMC-EFI-backups.", appIcon)
end run

on restoreBackup(installer, backups, envBase, appIcon)
	try
		set backupList to paragraphs of (do shell script "cd " & quoted form of backups & " && ls -1d EFI-* 2>/dev/null | sort -r")
	on error
		set backupList to {}
	end try
	if (count of backupList) is 0 or backupList is {""} then
		display dialog "There are no saved EFIs yet (they are made each time this installer changes the EFI)." with title 	"Install XPS EFI" buttons {"OK"} default button "OK" with icon appIcon
		return
	end if
	set picked to choose from list backupList with title "Put Back a Saved EFI" with prompt "Pick the saved EFI to put back (the newest is at the top):" default items {item 1 of backupList} OK button name "Put Back" cancel button name "Cancel"
	if picked is false then return
	set folder_ to backups & "/" & (item 1 of picked)
	set r to display dialog "Put back the EFI saved as " & (item 1 of picked) & "?" & return & return & "The EFI on the Mac now is saved first, too." with title "Install XPS EFI" buttons {"Cancel", "Put Back"} default button "Put Back" cancel button "Cancel" with icon appIcon
	try
		do shell script envBase & "XPSSMC_YES=1 /bin/bash " & quoted form of installer & " restore " & quoted form of folder_ with administrator privileges
	on error errMsg number errNum
		if errNum is -128 then return
		my showLog("Putting the saved EFI back did not finish.", appIcon)
		return
	end try
	my finish("The saved EFI is back. Restart the Mac to use it.", appIcon)
end restoreBackup

on showLog(msg, appIcon)
	set tailText to ""
	try
		set tailText to do shell script "tail -n 6 /tmp/xpssmc-install.log"
	end try
	display dialog msg & return & return & "Details:" & return & tailText with title "Install XPS EFI" buttons {"OK"} default button "OK" with icon caution
end showLog

on finish(msg, appIcon)
	set r to display dialog msg with title "Install XPS EFI" buttons {"Later", "Restart Now"} default button "Later" with icon appIcon
	if button returned of r is "Restart Now" then
		tell application "System Events" to restart
	end if
end finish
