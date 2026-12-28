"""Check Universal 2 source inputs without installing dependencies or compiling."""
import plistlib
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def check(condition, message):
    if not condition:
        raise SystemExit(message)


def plist(relative, executable):
    data = plistlib.loads((ROOT / relative).read_bytes())
    check(data.get("CFBundleExecutable") == executable, f"Wrong executable in {relative}")
    return data


def main():
    for script in ("build-universal.sh", "build-slice.sh", "../Standalone/host-sdk.sh"):
        subprocess.run(["bash", "-n", ROOT / "PROJECTS/mac" / script], check=True)
    for relative in (
        "PROJECTS/ThemeEditor/ThemeEditor.pro", "src/Common/vst/Vst3Module.h",
        "src/Standalone/vst/Vst3Plugin.cpp", "src/Scanners/VstScanner/Vst3Scan.cpp",
        "PROJECTS/Standalone/Standalone.pro", "PROJECTS/VstScanner/VstScanner.pro",
        "PROJECTS/AUScanner/AUScanner.pro", "PROJECTS/Vst3/ActivePluginCore.pro",
        "PROJECTS/Vst3/CMakeLists.txt", "PROJECTS/Vst3/mac_view.mm",
        "PROJECTS/Jamtaba.icns", "PROJECTS/mac/TESTING.md",
        "AU_SDK/AUPublic/AUBase/AUBase.cpp", "src/Plugins/AU/AUSource/JamTaba.cpp",
        "src/Common/minimp3/minimp3.c", "src/resources/jamtaba.qrc",
    ):
        check((ROOT / relative).is_file(), f"Missing Mac input: {relative}")
    app = plist("PROJECTS/Standalone/mac/Info.plist", "Jamtaba2")
    for key in ("NSCameraUsageDescription", "NSMicrophoneUsageDescription"):
        check(app.get(key), f"Missing {key}")
    au = plist("PROJECTS/AUPlugin/Info.plist", "JamTaba")["AudioComponents"][0]
    check([au[k] for k in ("type", "subtype", "manufacturer", "factoryFunction")] ==
          ["aufx", "smxr", "JTBA", "JamTabaFactory"], "AU registration and auval disagree")
    view = plist("PROJECTS/AUPlugin/CocoaJamTabaView.plist", "CocoaJamTabaView")
    check(view["NSPrincipalClass"] == "JamTaba_ViewFactory", "Unexpected Cocoa view factory")
    print("Mac source and bundle metadata checks passed")


if __name__ == "__main__":
    main()
