import json
from pathlib import Path
Import("env")
version = json.loads(Path("app.json").read_text())["version"]
env.Append(CPPDEFINES=[("APP_VERSION", env.StringifyMacro(version))])
