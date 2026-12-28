#!/bin/bash

destDir=$(eval echo ~${SUDO_USER})/JamtabaClassic

#create the directory and set permissions
install -d -m 0777 $destDir


echo "Installing Jamtaba Classic in " $destDir

#copy all files preserving attributes
cp -rp . $destDir


#change the _DEST_DIR placeholder text in Jamtaba2.desktop file
sed -i "s|_DEST_DIR|$destDir|" Jamtaba2.desktop

#copy the .desktop file to Applications folder
cp Jamtaba2.desktop /usr/share/applications/JamtabaClassic.desktop


#copy the icon
cp Jamtaba2.png /usr/share/icons/JamtabaClassic.png

#permissions
chmod 755 $destDir/Jamtaba2
chmod 777 $destDir/VstScanner
chmod 777 $destDir/uninstaller.sh
chmod 644 /usr/share/applications/JamtabaClassic.desktop
chmod 644 /usr/share/icons/JamtabaClassic.png
