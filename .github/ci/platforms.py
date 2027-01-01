"""Select native builds. Unknown files always get the full matrix."""
import os
import re
import subprocess

ALL = {"linux", "windows", "mac", "intel"}
LIGHT = {".github/workflows/cla.yml", ".github/workflows/web.yml",
         ".github/pull_request_template.md"}
LINUX = re.compile(r"app/src/(?:[a-z_]+_linux(?:_lend)?|target_kwin|target_gnome|wifi)\.(?:cpp|h|c)")
WINDOWS = re.compile(r"app/src/[a-z_]+_win(?:_use)?\.(?:cpp|h)")


def platforms(paths, full=False):
    if full or not paths:
        return ALL
    result = set()
    for path in paths:
        if (path in LIGHT or path.startswith(("docs/", ".github/cla/", ".github/ISSUE_TEMPLATE/"))
                or ("/" not in path and path.endswith(".md"))):
            continue
        if LINUX.fullmatch(path) or path.startswith(("app/src/hypr/", "app/protocols/")) or path in {
                "app/hyprland.cmake", "app/tests/hyprland.cpp"}:
            result.add("linux")
        elif WINDOWS.fullmatch(path) or path == "app/build.cmd":
            result.add("windows")
        elif path == "app/src/macos/keys.h":  # also included by the portable tests
            return ALL
        elif path.startswith(("app/macos/", "app/src/macos/")) or path == "app/tests/mac.mm":
            result.update(("mac", "intel"))
        elif path.startswith(("app/src/", "app/i18n/", "app/tests/")) and path != "app/tests/run_all.sh":
            result.update(("linux", "windows", "mac"))
        else:
            return ALL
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
    selected = platforms(changes(os.environ.get("BASE")), os.environ["GITHUB_EVENT_NAME"]
                         not in ("pull_request", "push"))
    print("Native builds:", sorted(selected))
    with open(os.environ["GITHUB_OUTPUT"], "a") as out:
        for key in sorted(ALL):
            print(f"{key}={str(key in selected).lower()}", file=out)
