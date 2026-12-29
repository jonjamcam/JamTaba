"""Stage relocatable per-CPU bundles, then merge, sign and audit every Mach-O."""
import os
import plistlib
import re
import shutil
import subprocess
import sys
from pathlib import Path

PRODUCTS = ("Jamtaba2.app", "JamTaba.component", "JamtabaClassic.vst3")
VIEW = Path("JamTaba.component/Contents/Resources/CocoaJamTabaView.bundle")
CPUS = {"arm64", "x86_64"}
SYSTEM = ("/usr/lib/", "/System/Library/")


def run(*args):
    return subprocess.check_output(args, text=True).strip()


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def macho(path):
    if path.is_symlink() or not path.is_file():
        return False
    with path.open("rb") as f:
        return f.read(4).hex() in {"cffaedfe", "cafebabe", "cafebabf"}


def binaries(root):
    return {p.relative_to(root) for p in root.rglob("*") if macho(p)}


def executable(bundle):
    with (bundle / "Contents/Info.plist").open("rb") as f:
        name = plistlib.load(f)["CFBundleExecutable"]
    path = bundle / "Contents/MacOS" / name
    require(macho(path) and os.access(path, os.X_OK), f"Missing executable {path}")
    return path


def dependencies(path, cpu):
    # Skip LC_ID_DYLIB, which is not a dependency.
    lines = run("otool", "-arch", cpu, "-L", path).splitlines()[1:]
    libs = [line.strip().split(" (compatibility version")[0] for line in lines]
    ids = run("otool", "-arch", cpu, "-D", path).splitlines()[1:]
    return [lib for lib in libs if lib not in ids and not lib.startswith(SYSTEM)]


def resolve(lib, source, qt, prefix):
    if lib.startswith("@loader_path/"):
        return source.parent / lib.split("/", 1)[1]
    if lib.startswith("@rpath/"):
        tail = lib.split("/", 1)[1]
        for base in (qt / "lib", prefix / "lib", source.parent):
            if (base / tail).is_file():
                return base / tail
    if lib.startswith("/"):
        return Path(lib)
    raise RuntimeError(f"Cannot resolve {lib} in {source}")


def library_destination(frameworks, original):
    # Qt 5 looks up org.qt-project.QtCore via CoreFoundation before the
    # host creates QApplication. A bare QtCore binary has no CFBundle.
    if original.name != "QtCore":
        return frameworks / original.name
    framework = frameworks / "QtCore.framework"
    dest = framework / "Versions/5/QtCore"
    if not dest.exists():
        info = original.parent / "Resources/Info.plist"
        require(plistlib.loads(info.read_bytes()).get("CFBundleIdentifier") ==
                "org.qt-project.QtCore", f"Unexpected QtCore metadata in {info}")
        resources = dest.parent / "Resources"
        resources.mkdir(parents=True)
        shutil.copy2(info, resources / "Info.plist")
        (framework / "Versions/Current").symlink_to("5")
        (framework / "Resources").symlink_to("Versions/Current/Resources")
        (framework / "QtCore").symlink_to("Versions/Current/QtCore")
    return dest


def stage(bundle, cpu):
    qt = Path(os.environ["JT_QT"])
    prefix = Path(run("brew", "--prefix"))
    contents = bundle / "Contents"
    executable(bundle)
    if bundle.suffix != ".component":
        for group in ("platforms", "styles", "imageformats", "iconengines",
                      "mediaservice", "audio", "bearer"):
            for plugin in (Path(os.environ["JT_PLUGINS"]) / group).glob("*.dylib"):
                if group == "platforms" and plugin.name != "libqcocoa.dylib":
                    continue
                dest = contents / "PlugIns" / group / plugin.name
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(plugin, dest)
        require((contents / "PlugIns/platforms/libqcocoa.dylib").is_file(), "Missing Cocoa platform")
        require(list((contents / "PlugIns/mediaservice").glob("*avf*.dylib")), "Missing AVFoundation backend")
    if bundle.suffix == ".app":
        (contents / "Resources/qt.conf").write_text("[Paths]\nPlugins = PlugIns\n")
    # The AU DSP is independent. Its nested Cocoa bundle owns the Qt runtime.
    todo = [(bundle / p, bundle / p) for p in binaries(bundle)
            if bundle.suffix != ".component" or p.parts[1] == "MacOS"]
    copies = {}
    while todo:
        path, source = todo.pop()
        path.chmod(0o755)
        if run("lipo", "-archs", path).split() != [cpu]:
            run("lipo", path, "-thin", cpu, "-output", str(path) + ".thin")
            os.replace(str(path) + ".thin", path)
            path.chmod(0o755)
        changes = []
        for lib in set(dependencies(path, cpu)):
            original = resolve(lib, source, qt, prefix).resolve(strict=True)
            dest = library_destination(contents / "Frameworks", original)
            if dest not in copies:
                dest.parent.mkdir(exist_ok=True)
                shutil.copy2(original, dest)
                copies[dest] = original
                todo.append((dest, original))
            require(copies[dest] == original, f"Library name collision at {dest}")
            changes.extend(["-change", lib, "@loader_path/" + os.path.relpath(dest, path.parent)])
        if path in copies:
            changes.extend(["-id", "@rpath/" + str(path.relative_to(contents / "Frameworks"))])
        commands = run("otool", "-l", path)
        for rpath in set(re.findall(r"cmd LC_RPATH\s+cmdsize \d+\s+path (.*?) \(offset", commands)):
            changes.extend(["-delete_rpath", rpath])
        if changes:
            run("install_name_tool", *changes, path)


def minimum(path, cpu):
    commands = run("otool", "-arch", cpu, "-l", path)
    versions = re.findall(r"(?:minos|cmd LC_VERSION_MIN_MACOSX\s+cmdsize \d+\s+version) (\d+\.\d+(?:\.\d+)?)", commands)
    require(versions, f"No deployment version in {path} ({cpu})")
    return max(tuple(map(int, v.split("."))) for v in versions)


def audit(root, path):
    require(set(run("lipo", "-archs", path).split()) == CPUS, f"Missing CPU in {path}")
    for cpu in CPUS:
        for lib in dependencies(path, cpu):
            require(lib.startswith("@loader_path/"), f"External dependency {lib} in {path}")
            dest = (path.parent / lib.split("/", 1)[1]).resolve(strict=True)
            require(root.resolve() in dest.parents and macho(dest), f"Invalid dependency {dest}")


def selected(product):
    names = dict(zip(("app", "au", "vst3"), PRODUCTS))
    return (names[product],) if product else PRODUCTS


def merge(arm, intel, result, products=PRODUCTS):
    left, right = binaries(arm), binaries(intel)
    require(left == right, f"Different dependency trees: {left ^ right}")
    shutil.copytree(arm, result, symlinks=True)
    for rel in sorted(left):
        output = result / rel
        run("lipo", "-create", arm / rel, intel / rel, "-output", output)
        output.chmod(0o755)
        audit(result, output)
    for name in ((VIEW,) if PRODUCTS[1] in products else ()) + products:
        bundle = result / name
        main = executable(bundle)
        files = [bundle / rel for rel in binaries(bundle)]
        info = bundle / "Contents/Info.plist"
        data = plistlib.loads(info.read_bytes())
        floors = {cpu: ".".join(map(str, max(minimum(p, cpu) for p in files))) for cpu in CPUS}
        data["LSMinimumSystemVersionByArchitecture"] = floors
        data.pop("LSMinimumSystemVersion", None)
        print(name, floors)
        info.write_bytes(plistlib.dumps(data))
        for path in files:
            if path != main and not (bundle.suffix == ".component" and result / VIEW in path.parents):
                target = path.parents[2] if path.name == "QtCore" else path
                run("codesign", "--force", "--sign", "-", target)
        run("codesign", "--force", "--sign", "-", bundle)
        run("codesign", "--verify", "--deep", "--strict", bundle)
    for name in products:
        bundle = result / name
        for rel in binaries(bundle):
            audit(bundle, bundle / rel)


if __name__ == "__main__":
    if sys.argv[1] == "stage":
        base = Path(sys.argv[2])
        products = selected(sys.argv[4] if len(sys.argv) > 4 else None)
        for name in products + ((VIEW,) if PRODUCTS[1] in products else ()):
            stage(base / name, sys.argv[3])
    elif sys.argv[1] == "merge":
        merge(*map(Path, sys.argv[2:5]), products=selected(sys.argv[5] if len(sys.argv) > 5 else None))
    else:
        raise SystemExit("Expected stage or merge")
