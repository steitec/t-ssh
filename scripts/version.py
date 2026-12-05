# PlatformIO pre-script: version from git tags (vMAJOR.MINOR.PATCH), like T-Boot.
#   tagged commit -> 0.1.0, later commits -> 0.1.0-3-gabc1234, changes -> -dirty
# Without git (or without a tag) the fallback below is used.
import os
import subprocess

Import("env")

FALLBACK = "0.1.0"


def describe():
    try:
        out = subprocess.run(["git", "describe", "--tags", "--dirty", "--match", "v[0-9]*"],
                             cwd=env.subst("$PROJECT_DIR"), capture_output=True, text=True, check=True).stdout
        return out.strip().lstrip("v") or FALLBACK
    except Exception:
        return FALLBACK


version = describe()
gen_dir = os.path.join(env.subst("$BUILD_DIR"), "generated")
os.makedirs(gen_dir, exist_ok=True)
header = os.path.join(gen_dir, "tssh_version.h")
content = '#pragma once\n#define TSSH_VERSION "%s"\n' % version
if not os.path.exists(header) or open(header).read() != content:
    with open(header, "w") as f:
        f.write(content)
env.Append(CPPPATH=[gen_dir])
env["TSSH_VERSION"] = version
print("t-SSH version: " + version)
