# PlatformIO pre-script: VERSION file -> FW_VERSION_STR, and announce what's building.
Import("env")
import os
v = open(os.path.join(env["PROJECT_DIR"], "VERSION")).read().strip()
env.Append(CPPDEFINES=[("FW_VERSION_STR", env.StringifyMacro(v))])
print(f"dpx_cyd_wled_remote v{v}  [{env['PIOENV']}]")
