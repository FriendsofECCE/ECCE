---
type: pitfall
title: "A Python helper's output on Windows: \\r\\n and the ANSI code page, and its own programs need .exe (#1528)"
area: services
section: "Pitfalls"
paths: ["src/util/genutil/RateRun.C", "src/util/genutil/FragOrbRun.C", "scripts/ecce_rate.py", "scripts/ecce_morse.py", "tests/helpers/run_tests.py"]
issues: [1528]
---
**Three things a helper script that works on Linux gets wrong on Windows, all
seen by the panel only as "could not be run".**

- Python writes to a pipe in the ANSI code page. A sign outside it (Dₑ, H1–H2)
  with `json.dumps(ensure_ascii=False)` ends the script with
  UnicodeEncodeError; a name such as `Åsa` in a message arrives garbled. Call
  `reconfigure(encoding="utf-8")` on stdout and stderr, and give
  `subprocess.run(text=True)` its `encoding="utf-8"`.
- Lines end in `\r\n`: do not search the answer for `"{\n"`.
- `os.path.isfile(".../bin/ecce-thermo")` is false: the file has `.exe`.

Start a script with `Spawn::script(path)`, a program with `Spawn::tool(name)`.
A local address may be `file://C:/dir` or `file:///C:/dir`; `rateLocalPath`
reads both. `PYTHONIOENCODING=cp1252` shows the first point on Linux;
`tests/helpers/run_tests.py` runs the four on every system, on Windows on the
unpacked zip.
