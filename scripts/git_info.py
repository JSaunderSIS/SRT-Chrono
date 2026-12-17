"""PlatformIO extra script: passes git info to the firmware (shown on the About screen).

Defines the macros GIT_VERSION, GIT_COMMIT and GIT_DATE for the project sources only
(the framework and libraries are not rebuilt when they change). See include/Config.h.

  GIT_VERSION - the latest tag without the leading "v"; "+N" is added when there are N commits
                after the tag (0.1.0-alpha.1+3). "dev" when there is no reachable tag
                (e.g. a shallow clone: use "git fetch --unshallow --tags").
  GIT_COMMIT  - short hash of HEAD, "-dirty" is added when tracked files have uncommitted changes
  GIT_DATE    - date of the HEAD commit (YYYY-MM-DD)

Without git (e.g. a source archive) the fallbacks from Config.h ("dev"/"unknown") are used.
"""
import subprocess

Import("env")  # noqa: F821 - provided by PlatformIO (SCons)
try:
    Import("projenv")  # noqa: F821 - project-only environment, available in "post:" scripts
except Exception:
    projenv = env  # noqa: F821


def git(*args):
    try:
        out = subprocess.check_output(
            ["git", *args], cwd=env["PROJECT_DIR"], stderr=subprocess.DEVNULL  # noqa: F821
        )
        return out.decode("utf-8", "replace").strip()
    except Exception:
        return ""


def collect():
    tag = git("describe", "--tags", "--abbrev=0")
    if tag:
        version = tag[1:] if tag.startswith("v") else tag
        ahead = git("rev-list", "--count", tag + "..HEAD")
        if ahead.isdigit() and int(ahead) > 0:
            version += "+" + ahead
    else:
        version = "dev"

    commit = git("rev-parse", "--short", "HEAD") or "unknown"
    if commit != "unknown" and git("status", "--porcelain", "--untracked-files=no"):
        commit += "-dirty"

    date = git("log", "-1", "--date=short", "--format=%cd") or "unknown"
    return version, commit, date


version, commit, date = collect()
print("git_info: version=%s commit=%s date=%s" % (version, commit, date))

projenv.Append(  # noqa: F821
    CPPDEFINES=[
        ("GIT_VERSION", env.StringifyMacro(version)),  # noqa: F821
        ("GIT_COMMIT", env.StringifyMacro(commit)),  # noqa: F821
        ("GIT_DATE", env.StringifyMacro(date)),  # noqa: F821
    ]
)
