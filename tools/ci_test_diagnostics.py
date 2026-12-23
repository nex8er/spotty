import re
import sys
from pathlib import Path

lines = Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace").splitlines()
indices = [i for i, line in enumerate(lines) if re.search(r"(\*\*\*(Failed|Timeout|Exception)|tests FAILED|Error running CTest)", line, re.I)]
if not indices:
    indices = [max(0, len(lines) - 60)]
for i in indices[:20]:
    excerpt = "\n".join(lines[max(0, i - 60):i + 45])[:12000]
    excerpt = excerpt.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
    print("::error title=CTest diagnostics::" + excerpt)
