"""Select PR builds conservatively. Reserve Intel for full runs."""
import os
import re
import subprocess

from reuse import already_tested

ALL = {"linux", "windows", "mac", "intel", "hypr"}
NORMAL = {"linux", "windows", "mac"}
HYPR_ONLY = {"app/hyprland.cmake", "app/tests/hyprland.cpp", "app/tests/run_hyprland.sh",
        ".github/ci/hypr-vm.sh", ".github/ci/hypr-container.sh"}
HYPR_SHARED = {"app/src/target_linux.cpp", "app/src/target_linux.h", "app/src/clipboard.cpp",
        "app/CMakeLists.txt", ".github/workflows/tests.yml"}
LIGHT = {".github/workflows/cla.yml", ".github/workflows/web.yml",
         ".github/pull_request_template.md"}
LINUX = re.compile(r"app/src/(?:[a-z_]+_linux(?:_lend)?|target_kwin|target_gnome|wifi)\.(?:cpp|h|c)")
WINDOWS = re.compile(r"app/src/[a-z_]+_win(?:_use)?\.(?:cpp|h)")


def platforms(paths, full=False):
    if full:
        return ALL
    if not paths:
        return ALL - {"intel"}
    result = set()
    for path in paths:
        if (path in LIGHT or path.startswith(("docs/", ".github/cla/", ".github/ISSUE_TEMPLATE/"))
                or ("/" not in path and path.endswith(".md"))):
            continue
        if path in HYPR_ONLY or path.startswith(("app/src/hypr/", "app/protocols/")):
            result.update(("linux", "hypr"))
            continue
        if path in HYPR_SHARED:
            result.add("hypr")
        if LINUX.fullmatch(path):
            result.add("linux")
        elif WINDOWS.fullmatch(path) or path == "app/build.cmd":
            result.add("windows")
        elif path == "app/src/macos/keys.h":  # also included by the portable tests
            result.update(NORMAL)
        elif path.startswith(("app/macos/", "app/src/macos/")) or path == "app/tests/mac.mm":
            result.add("mac")
        else:
            result.update(NORMAL)
    return result


def changes(base):
    if not base or not re.fullmatch("[0-9a-f]{40}", base):
        return []
    # PR checkout is the merge commit. Compare against its base, including
    # deleted files and both sides of renames, without API pagination limits.
    diff = subprocess.run(["git", "diff", "--no-renames", "--name-only", "-z", base, "HEAD"],
                          stdout=subprocess.PIPE)
    return [os.fsdecode(p) for p in diff.stdout.split(b"\0") if p] if not diff.returncode else []


if __name__ == "__main__":
    event = os.environ["GITHUB_EVENT_NAME"]
    base = os.environ.get("BASE")
    tree = subprocess.check_output(["git", "rev-parse", "HEAD^{tree}"], text=True).strip()
    if event == "push" and already_tested(os.environ["GITHUB_SHA"], base, tree):
        selected = set()
    else:
        selected = platforms(changes(base), event not in ("pull_request", "push"))
    print("Native builds:", sorted(selected))
    with open(os.environ["GITHUB_OUTPUT"], "a") as out:
        print(f"tree={tree}", file=out)
        for key in sorted(ALL):
            print(f"{key}={str(key in selected).lower()}", file=out)
